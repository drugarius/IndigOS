#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#define MAX_INPUT_FDS 16

typedef enum {
	ACTION_RETROARCH = 0,
	ACTION_RESUME,
	ACTION_DRASTIC,
	ACTION_WIFI,
	ACTION_SETTINGS,
	ACTION_INPUT_TEST,
	ACTION_SYSINFO,
	ACTION_REBOOT,
	ACTION_POWEROFF,
	ACTION_COUNT
} menu_action_t;

static const char *MENU_LABELS[ACTION_COUNT] = {
	"RetroArch  -  Ready Player 1",
	"Resume Last Game",
	"DraStic    (Nintendo DS - Standalone)",
	"Wi-Fi & SSH/SFTP",
	"Settings & Themes",
	"Button & Stick Tester",
	"System Info (Hardware & Cores)",
	"Reboot",
	"Power Off"
};

typedef struct {
	const char *id;
	const char *name;
	const char *bar_hex;    /* fbcon palette slot 5 (highlight bg) */
	const char *border_hex; /* fbcon palette slot 13 (accent/borders) */
} theme_t;

static const theme_t THEMES[] = {
	{ "indigo",     "Indigo (Default)", "4B0082", "8B5CF6" },
	{ "crimson",    "Crimson",          "8B0000", "EF4444" },
	{ "emerald",    "Emerald",          "065F46", "10B981" },
	{ "gold",       "Amber Gold",       "92400E", "F59E0B" },
	{ "ocean",      "Ocean Blue",       "1E3A8A", "3B82F6" },
	{ "monochrome", "Monochrome",       "404040", "D4D4D4" }
};

#define THEME_COUNT ((int)(sizeof(THEMES) / sizeof(THEMES[0])))
static int current_theme = 0;

typedef enum {
	EV_NONE = 0,
	EV_UP,
	EV_DOWN,
	EV_LEFT,
	EV_RIGHT,
	EV_CONFIRM,
	EV_BACK,
	EV_REFRESH
} nav_event_t;

static struct termios orig_termios;
static bool term_raw = false;

static int get_term_cols(void)
{
	struct winsize ws;
	if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col >= 40)
		return ws.ws_col;
	return 80;
}

static void print_pad(int spaces)
{
	for (int i = 0; i < spaces; i++)
		putchar(' ');
}

static int center_pad(int content_width)
{
	int cols = get_term_cols();
	return (cols > content_width) ? (cols - content_width) / 2 : 0;
}

static void apply_theme(int idx)
{
	if (idx < 0 || idx >= THEME_COUNT)
		idx = 0;
	printf("\033]P5%s\033]PD%s", THEMES[idx].bar_hex, THEMES[idx].border_hex);
}

static void restore_term(void)
{
	if (term_raw) {
		tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios);
		term_raw = false;
	}
	printf("\033[?25h\033[0m");
	fflush(stdout);
}

static void setup_term(void)
{
	if (tcgetattr(STDIN_FILENO, &orig_termios) == 0) {
		struct termios raw = orig_termios;
		raw.c_lflag &= ~(ECHO | ICANON);
		raw.c_cc[VMIN] = 0;
		raw.c_cc[VTIME] = 0;
		tcsetattr(STDIN_FILENO, TCSANOW, &raw);
		term_raw = true;
	}
	printf("\033[?25l");
	fflush(stdout);
}

static int open_input_devices(int fds[MAX_INPUT_FDS])
{
	DIR *dir = opendir("/dev/input");
	if (!dir)
		return 0;

	int count = 0;
	struct dirent *ent;
	while ((ent = readdir(dir)) != NULL && count < MAX_INPUT_FDS) {
		if (strncmp(ent->d_name, "event", 5) != 0)
			continue;
		char path[280];
		snprintf(path, sizeof(path), "/dev/input/%s", ent->d_name);
		int fd = open(path, O_RDONLY | O_NONBLOCK);
		if (fd >= 0)
			fds[count++] = fd;
	}
	closedir(dir);
	return count;
}

static bool has_virtual_gamepad(int fds[MAX_INPUT_FDS], int count)
{
	for (int i = 0; i < count; i++) {
		char name[128] = "";
		if (ioctl(fds[i], EVIOCGNAME(sizeof(name)), name) >= 0 &&
		    strcmp(name, "Anbernic RG35XX Pro Gamepad") == 0)
			return true;
	}
	return false;
}

static void close_input_devices(int fds[MAX_INPUT_FDS], int count)
{
	for (int i = 0; i < count; i++) {
		if (fds[i] >= 0)
			close(fds[i]);
	}
}

static void drain_inputs(int fds[MAX_INPUT_FDS], int count)
{
	struct input_event ev;
	for (int i = 0; i < count; i++) {
		while (read(fds[i], &ev, sizeof(ev)) > 0) {
		}
	}
}

static void read_first_line(const char *path, char *buf, size_t len)
{
	buf[0] = '\0';
	FILE *f = fopen(path, "r");
	if (!f)
		return;
	if (fgets(buf, (int)len, f)) {
		size_t n = strlen(buf);
		while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
			buf[--n] = '\0';
	}
	fclose(f);
}

static void write_text_file(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");
	if (f) {
		fputs(text, f);
		fclose(f);
	}
}

static void load_saved_theme(void)
{
	char saved[32] = "";
	read_first_line("/roms/config/theme", saved, sizeof(saved));
	for (int i = 0; i < THEME_COUNT; i++) {
		if (strcmp(saved, THEMES[i].id) == 0) {
			current_theme = i;
			return;
		}
	}
	current_theme = 0;
}

static bool read_retroarch_bool(const char *key)
{
	const char *path = (access("/roms/config/retroarch.cfg", R_OK) == 0)
		? "/roms/config/retroarch.cfg"
		: "/root/.config/retroarch/retroarch.cfg";
	FILE *f = fopen(path, "r");
	if (!f)
		return false;
	char line[256];
	size_t klen = strlen(key);
	bool found = false;
	while (fgets(line, sizeof(line), f)) {
		if (strncmp(line, key, klen) == 0 &&
		    (line[klen] == ' ' || line[klen] == '=')) {
			if (strstr(line + klen, "\"true\"") != NULL)
				found = true;
			else
				found = false;
			break;
		}
	}
	fclose(f);
	return found;
}

static void set_retroarch_bool(const char *key, bool val)
{
	const char *path = "/roms/config/retroarch.cfg";
	const char *tmp = "/roms/config/retroarch.cfg.tmp";
	FILE *in = fopen(path, "r");
	FILE *out = fopen(tmp, "w");
	if (!out) {
		if (in) fclose(in);
		return;
	}
	size_t klen = strlen(key);
	bool replaced = false;
	if (in) {
		char line[512];
		while (fgets(line, sizeof(line), in)) {
			if (!replaced && strncmp(line, key, klen) == 0 &&
			    (line[klen] == ' ' || line[klen] == '=')) {
				fprintf(out, "%s = \"%s\"\n", key, val ? "true" : "false");
				replaced = true;
			} else {
				fputs(line, out);
			}
		}
		fclose(in);
	}
	if (!replaced)
		fprintf(out, "%s = \"%s\"\n", key, val ? "true" : "false");
	fclose(out);
	rename(tmp, path);
}

static void read_ram_overlay_line(char *out, size_t len)
{
	long mem_total = 0, mem_avail = 0, swap_total = 0, swap_free = 0;
	FILE *f = fopen("/proc/meminfo", "r");
	if (f) {
		char line[128];
		while (fgets(line, sizeof(line), f)) {
			if (sscanf(line, "MemTotal: %ld kB", &mem_total) == 1) continue;
			if (sscanf(line, "MemAvailable: %ld kB", &mem_avail) == 1) continue;
			if (sscanf(line, "SwapTotal: %ld kB", &swap_total) == 1) continue;
			if (sscanf(line, "SwapFree: %ld kB", &swap_free) == 1) continue;
		}
		fclose(f);
	}
	long mem_used_mb = (mem_total > mem_avail) ? (mem_total - mem_avail) / 1024 : 0;
	long mem_tot_mb = mem_total / 1024;
	long swp_used_mb = (swap_total > swap_free) ? (swap_total - swap_free) / 1024 : 0;
	long swp_tot_mb = swap_total / 1024;
	snprintf(out, len, "RAM: %ld/%ld MB  |  Swap: %ld/%ld MB",
	         mem_used_mb, mem_tot_mb, swp_used_mb, swp_tot_mb);
}

static nav_event_t wait_nav_event(int fds[MAX_INPUT_FDS], int count)
{
	struct pollfd pfds[MAX_INPUT_FDS + 1];
	int nfds = 0;
	for (int i = 0; i < count; i++) {
		pfds[nfds].fd = fds[i];
		pfds[nfds].events = POLLIN;
		nfds++;
	}
	pfds[nfds].fd = STDIN_FILENO;
	pfds[nfds].events = POLLIN;
	nfds++;

	static int last_axis_y = 0;
	static int last_axis_x = 0;
	char prev_vol[16] = "";
	char prev_bri[16] = "";
	read_first_line("/tmp/rg35xx-vol", prev_vol, sizeof(prev_vol));
	read_first_line("/tmp/rg35xx-bright", prev_bri, sizeof(prev_bri));

	while (1) {
		int r = poll(pfds, nfds, 200);
		if (r <= 0) {
			char cur_vol[16] = "";
			char cur_bri[16] = "";
			read_first_line("/tmp/rg35xx-vol", cur_vol, sizeof(cur_vol));
			read_first_line("/tmp/rg35xx-bright", cur_bri, sizeof(cur_bri));
			if (strcmp(cur_vol, prev_vol) != 0 || strcmp(cur_bri, prev_bri) != 0)
				return EV_REFRESH;
			continue;
		}

		for (int i = 0; i < count; i++) {
			if (!(pfds[i].revents & POLLIN))
				continue;
			struct input_event ev;
			while (read(fds[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
				if (ev.type == EV_KEY && ev.value == 1) {
					switch (ev.code) {
					case BTN_DPAD_UP:
					case KEY_UP:
						return EV_UP;
					case BTN_DPAD_DOWN:
					case KEY_DOWN:
						return EV_DOWN;
					case BTN_DPAD_LEFT:
					case KEY_LEFT:
						return EV_LEFT;
					case BTN_DPAD_RIGHT:
					case KEY_RIGHT:
						return EV_RIGHT;
					case BTN_EAST:
					case BTN_START:
					case KEY_ENTER:
					case KEY_SPACE:
						return EV_CONFIRM;
					case BTN_SOUTH:
					case BTN_MODE:
					case KEY_ESC:
						return EV_BACK;
					default:
						break;
					}
				} else if (ev.type == EV_ABS && ev.code == ABS_Y) {
					if (ev.value < -16000 && last_axis_y != -1) {
						last_axis_y = -1;
						return EV_UP;
					} else if (ev.value > 16000 && last_axis_y != 1) {
						last_axis_y = 1;
						return EV_DOWN;
					} else if (ev.value >= -8000 && ev.value <= 8000) {
						last_axis_y = 0;
					}
				} else if (ev.type == EV_ABS && ev.code == ABS_X) {
					if (ev.value < -16000 && last_axis_x != -1) {
						last_axis_x = -1;
						return EV_LEFT;
					} else if (ev.value > 16000 && last_axis_x != 1) {
						last_axis_x = 1;
						return EV_RIGHT;
					} else if (ev.value >= -8000 && ev.value <= 8000) {
						last_axis_x = 0;
					}
				}
			}
		}

		if (pfds[count].revents & POLLIN) {
			unsigned char ch = 0;
			if (read(STDIN_FILENO, &ch, 1) == 1) {
				if (ch == '\r' || ch == '\n' || ch == ' ')
					return EV_CONFIRM;
				if (ch == 'k' || ch == 'w')
					return EV_UP;
				if (ch == 'j' || ch == 's')
					return EV_DOWN;
				if (ch == 'h' || ch == 'a')
					return EV_LEFT;
				if (ch == 'l' || ch == 'd')
					return EV_RIGHT;
				if (ch == 'q' || ch == 27)
					return EV_BACK;
			}
		}
	}
}

typedef struct {
	bool valid;
	bool is_drastic;
	char rom_path[512];
	char core_path[256];
	char label[128];
} last_game_t;

static bool extract_json_str(const char *start, const char *end,
                             const char *key, char *out, size_t out_sz)
{
	char pat[64];
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	const char *p = strstr(start, pat);
	if (!p || p >= end)
		return false;
	p += strlen(pat);
	while (p < end && (*p == ' ' || *p == '\t' || *p == ':' || *p == '\r' || *p == '\n'))
		p++;
	if (p >= end || *p != '"')
		return false;
	p++;
	size_t idx = 0;
	while (p < end && *p != '"') {
		if (*p == '\\' && (p + 1) < end)
			p++;
		if (idx + 1 < out_sz)
			out[idx++] = *p;
		p++;
	}
	out[idx] = '\0';
	return idx > 0;
}

static void derive_label_from_path(const char *path, char *out, size_t out_sz)
{
	const char *base = strrchr(path, '/');
	base = base ? (base + 1) : path;
	snprintf(out, out_sz, "%s", base);
	char *hash = strchr(out, '#');
	if (hash)
		*hash = '\0';
	char *dot = strrchr(out, '.');
	if (dot && dot != out)
		*dot = '\0';
}

static bool rom_file_exists(const char *rom_path)
{
	char check[512];
	snprintf(check, sizeof(check), "%s", rom_path);
	char *hash = strchr(check, '#');
	if (hash)
		*hash = '\0';
	return access(check, R_OK) == 0;
}

static bool load_last_retroarch(last_game_t *lg)
{
	FILE *f = fopen("/roms/playlists/builtin/content_history.lpl", "r");
	if (!f)
		return false;
	char buf[4096];
	size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = '\0';

	const char *items = strstr(buf, "\"items\"");
	if (!items)
		return false;
	const char *obj_start = strchr(items, '{');
	if (!obj_start)
		return false;
	const char *obj_end = strchr(obj_start + 1, '}');
	if (!obj_end)
		obj_end = buf + n;

	if (!extract_json_str(obj_start, obj_end, "path", lg->rom_path, sizeof(lg->rom_path)))
		return false;
	if (!extract_json_str(obj_start, obj_end, "core_path", lg->core_path, sizeof(lg->core_path)))
		return false;
	if (strcmp(lg->core_path, "DETECT") == 0 || access(lg->core_path, R_OK) != 0)
		return false;
	if (!rom_file_exists(lg->rom_path))
		return false;

	if (!extract_json_str(obj_start, obj_end, "label", lg->label, sizeof(lg->label)))
		derive_label_from_path(lg->rom_path, lg->label, sizeof(lg->label));

	lg->is_drastic = false;
	lg->valid = true;
	return true;
}

static bool load_last_drastic(last_game_t *lg)
{
	FILE *f = fopen("/roms/config/last_drastic.txt", "r");
	if (!f)
		return false;
	if (!fgets(lg->rom_path, sizeof(lg->rom_path), f)) {
		fclose(f);
		return false;
	}
	size_t n = strlen(lg->rom_path);
	while (n > 0 && (lg->rom_path[n - 1] == '\n' || lg->rom_path[n - 1] == '\r'))
		lg->rom_path[--n] = '\0';

	if (fgets(lg->label, sizeof(lg->label), f)) {
		size_t ln = strlen(lg->label);
		while (ln > 0 && (lg->label[ln - 1] == '\n' || lg->label[ln - 1] == '\r'))
			lg->label[--ln] = '\0';
	} else {
		lg->label[0] = '\0';
	}
	fclose(f);

	if (lg->rom_path[0] == '\0' || access(lg->rom_path, R_OK) != 0)
		return false;
	if (lg->label[0] == '\0')
		derive_label_from_path(lg->rom_path, lg->label, sizeof(lg->label));

	lg->core_path[0] = '\0';
	lg->is_drastic = true;
	lg->valid = true;
	return true;
}

static void load_last_game(last_game_t *lg)
{
	memset(lg, 0, sizeof(*lg));
	char eng[32] = "";
	read_first_line("/roms/config/last_engine", eng, sizeof(eng));

	if (strcmp(eng, "drastic") == 0) {
		if (load_last_drastic(lg))
			return;
		load_last_retroarch(lg);
	} else {
		if (load_last_retroarch(lg))
			return;
		load_last_drastic(lg);
	}
}

static void draw_menu(int selected)
{
	char bat_cap[32] = "";
	char bat_stat[32] = "";
	read_first_line("/sys/class/power_supply/battery/capacity", bat_cap, sizeof(bat_cap));
	if (bat_cap[0] == '\0')
		read_first_line("/sys/class/power_supply/axp20x-battery/capacity", bat_cap, sizeof(bat_cap));
	read_first_line("/sys/class/power_supply/battery/status", bat_stat, sizeof(bat_stat));
	if (bat_stat[0] == '\0')
		read_first_line("/sys/class/power_supply/axp20x-battery/status", bat_stat, sizeof(bat_stat));

	int pad = center_pad(74);

	apply_theme(current_theme);
	printf("\033[2J\033[H");
	if (read_retroarch_bool("memory_show")) {
		char ram_str[128];
		read_ram_overlay_line(ram_str, sizeof(ram_str));
		print_pad(pad);
		printf("\033[0;36m%74s\033[0m\n", ram_str);
	} else {
		printf("\n");
	}
	print_pad(pad);
	printf("\033[1;35m==========================================================================\033[0m\n");
	print_pad(pad);
	printf("\033[1;37m                     IndigOS  -  ANBERNIC RG35XX PRO                      \033[0m\n");
	print_pad(pad);
	printf("\033[1;35m==========================================================================\033[0m\n\n");

	char wifi_state[16] = "";
	read_first_line("/sys/class/net/wlan0/operstate", wifi_state, sizeof(wifi_state));
	bool wifi_on = (strcmp(wifi_state, "up") == 0);

	last_game_t last_game;
	load_last_game(&last_game);

	for (int i = 0; i < ACTION_COUNT; i++) {
		char label[128];
		if (i == ACTION_RESUME) {
			if (last_game.valid) {
				if (last_game.is_drastic)
					snprintf(label, sizeof(label), "Resume: [NDS] %.50s", last_game.label);
				else
					snprintf(label, sizeof(label), "Resume: %.56s", last_game.label);
			} else {
				snprintf(label, sizeof(label), "Resume Last Game (none)");
			}
		} else if (i == ACTION_WIFI) {
			if (i == selected)
				snprintf(label, sizeof(label), "Wi-Fi & SSH/SFTP [%s]", wifi_on ? "ON" : "OFF");
			else
				snprintf(label, sizeof(label), "Wi-Fi & SSH/SFTP %s[%s]\033[0m",
				         wifi_on ? "\033[1;32m" : "\033[1;31m",
				         wifi_on ? "ON" : "OFF");
		} else {
			snprintf(label, sizeof(label), "%s", MENU_LABELS[i]);
		}

		print_pad(pad);
		if (i == selected) {
			printf("  \033[1;37;45m > %-66s \033[0m\n\n", label);
		} else {
			printf("     %s\n\n", label);
		}
	}

	print_pad(pad);
	printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
	print_pad(pad);
	printf("\033[0;37m                D-Pad Up/Down: Move       A / Start: Select               \033[0m\n");
	print_pad(pad);
	printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n\n");

	/* Full-width graphical battery + volume + brightness indicator at bottom */
	char vol_buf[16] = "84";
	read_first_line("/tmp/rg35xx-vol", vol_buf, sizeof(vol_buf));
	if (vol_buf[0] == '\0')
		strcpy(vol_buf, "84");

	char bri_buf[16] = "";
	read_first_line("/tmp/rg35xx-bright", bri_buf, sizeof(bri_buf));
	if (bri_buf[0] == '\0')
		strcpy(bri_buf, "--");

	print_pad(pad);
	if (bat_cap[0] != '\0') {
		int pct = atoi(bat_cap);
		if (pct < 0) pct = 0;
		if (pct > 100) pct = 100;
		int filled = (pct + 5) / 10;
		const char *color = (pct <= 20) ? "\033[1;31m" : (pct <= 50) ? "\033[1;33m" : "\033[1;32m";
		printf("  Bat: %s[", color);
		for (int b = 0; b < 10; b++)
			putchar(b < filled ? '#' : '-');
		printf("]\033[0m \033[1;37m%3d%%\033[0m %-13s   |   Vol: \033[1;35m%3s%%\033[0m   |   Bri: \033[1;33m%3s%%\033[0m\n",
		       pct, bat_stat, vol_buf, bri_buf);
	} else {
		printf("  \033[0;90mBat: [----------]  --%%\033[0m                 |   Vol: \033[1;35m%3s%%\033[0m   |   Bri: \033[1;33m%3s%%\033[0m\n",
		       vol_buf, bri_buf);
	}
	fflush(stdout);
}

static void wait_any_button(int fds[MAX_INPUT_FDS], int count)
{
	int pad = center_pad(74);
	printf("\n");
	print_pad(pad);
	printf("  Press any button to return to launcher...\n");
	fflush(stdout);
	drain_inputs(fds, count);

	struct pollfd pfds[MAX_INPUT_FDS + 1];
	for (int i = 0; i < count; i++) {
		pfds[i].fd = fds[i];
		pfds[i].events = POLLIN;
	}
	pfds[count].fd = STDIN_FILENO;
	pfds[count].events = POLLIN;

	while (1) {
		if (poll(pfds, count + 1, 250) <= 0)
			continue;
		for (int i = 0; i < count; i++) {
			if (!(pfds[i].revents & POLLIN))
				continue;
			struct input_event ev;
			while (read(fds[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
				if (ev.type == EV_KEY && ev.value == 1)
					return;
			}
		}
		if (pfds[count].revents & POLLIN) {
			unsigned char ch = 0;
			if (read(STDIN_FILENO, &ch, 1) == 1)
				return;
		}
	}
}

static void draw_loading_screen(const char *label)
{
	int pad = center_pad(38);
	apply_theme(current_theme);
	printf("\033[2J\033[H\n\n\n\n\n\n\n");
	print_pad(pad); printf("\033[1;35m+------------------------------------+\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m                                    \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m             \033[1;33m.--------.\033[0m             \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m            \033[1;33m/  O    O  \\\033[0m            \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m           \033[1;33m|            |\033[0m           \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m           \033[1;33m|   \\____/   |\033[0m           \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m            \033[1;33m\\__________/\033[0m            \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m                                    \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m   \033[1;37m%-32s\033[0m \033[1;35m|\033[0m\n", label);
	print_pad(pad); printf("\033[1;35m|\033[0m   \033[0;90mPlease wait a few seconds...\033[0m     \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m                                    \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m+------------------------------------+\033[0m\n");
	fflush(stdout);
}

static void run_child(const char *const argv[], const char *workdir,
                      const char *loading_label, const char *log_path)
{
	restore_term();
	if (loading_label)
		draw_loading_screen(loading_label);
	else {
		printf("\033[2J\033[H");
		fflush(stdout);
	}

	pid_t pid = fork();
	if (pid == 0) {
		if (workdir && chdir(workdir) != 0) {
			/* ignore */
		}
		if (log_path) {
			int lfd = open(log_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
			if (lfd >= 0) {
				dup2(lfd, STDOUT_FILENO);
				dup2(lfd, STDERR_FILENO);
				close(lfd);
			}
		}
		execv(argv[0], (char *const *)argv);
		fprintf(stderr, "Failed to launch %s: %s\n", argv[0], strerror(errno));
		_exit(127);
	} else if (pid > 0) {
		int status = 0;
		while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
		}
	}
	setup_term();
}

static void run_cmd_indented(const char *cmd, int pad)
{
	FILE *fp = popen(cmd, "r");
	if (!fp)
		return;
	char line[256];
	while (fgets(line, sizeof(line), fp)) {
		print_pad(pad);
		fputs(line, stdout);
	}
	pclose(fp);
}

static void toggle_wifi_ssh(int fds[MAX_INPUT_FDS], int count)
{
	int pad = center_pad(74);
	apply_theme(current_theme);
	printf("\033[2J\033[H\n");
	print_pad(pad);
	printf("\033[1;35m==========================================================================\033[0m\n");
	print_pad(pad);
	printf("\033[1;37m                         Wi-Fi & SSH/SFTP Manager                         \033[0m\n");
	print_pad(pad);
	printf("\033[1;35m==========================================================================\033[0m\n\n");
	fflush(stdout);

	FILE *fp = popen("/usr/bin/rg35xx-wifi status", "r");
	char status[64] = "OFF";
	if (fp) {
		if (fgets(status, sizeof(status), fp)) {
			size_t n = strlen(status);
			while (n > 0 && (status[n - 1] == '\n' || status[n - 1] == '\r'))
				status[--n] = '\0';
		}
		pclose(fp);
	}

	if (strncmp(status, "ON", 2) == 0) {
		print_pad(pad); printf("Current status: \033[1;32m%s\033[0m\n\n", status);
		print_pad(pad); printf("Turning Wi-Fi & SSH OFF...\n\n");
		fflush(stdout);
		run_cmd_indented("/usr/bin/rg35xx-wifi off", pad);
	} else {
		print_pad(pad); printf("Current status: \033[0;90mOFF\033[0m\n\n");
		print_pad(pad); printf("Turning Wi-Fi & SSH ON...\n\n");
		fflush(stdout);
		run_cmd_indented("/usr/bin/rg35xx-wifi on", pad);
	}
	wait_any_button(fds, count);
}

static void run_settings_menu(int fds[MAX_INPUT_FDS], int count)
{
	int sel = 0;
	const int item_count = 4;
	bool dirty = false;

	drain_inputs(fds, count);
	while (1) {
		bool debug_on = (access("/roms/debug", F_OK) == 0);
		bool ram_on = read_retroarch_bool("memory_show");
		int pad = center_pad(74);

		apply_theme(current_theme);
		printf("\033[2J\033[H\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n");
		print_pad(pad);
		printf("\033[1;37m                        IndigOS Settings & Themes                         \033[0m\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n\n");

		char line0[96];
		char line1[96];
		char line2[96];
		snprintf(line0, sizeof(line0), "Accent Theme     : < %s >", THEMES[current_theme].name);
		if (sel == 1)
			snprintf(line1, sizeof(line1), "Debug Logging    : [%s]", debug_on ? "ON" : "OFF");
		else
			snprintf(line1, sizeof(line1), "Debug Logging    : %s[%s]\033[0m",
			         debug_on ? "\033[1;32m" : "\033[1;31m",
			         debug_on ? "ON" : "OFF");

		if (sel == 2)
			snprintf(line2, sizeof(line2), "Live RAM Overlay : [%s]", ram_on ? "ON" : "OFF");
		else
			snprintf(line2, sizeof(line2), "Live RAM Overlay : %s[%s]\033[0m",
			         ram_on ? "\033[1;32m" : "\033[1;31m",
			         ram_on ? "ON" : "OFF");

		const char *items[4] = { line0, line1, line2, "Back to Launcher" };

		for (int i = 0; i < item_count; i++) {
			print_pad(pad);
			if (i == sel)
				printf("  \033[1;37;45m > %-66s \033[0m\n\n", items[i]);
			else
				printf("     %s\n\n", items[i]);
		}

		printf("\n");
		print_pad(pad);
		printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
		print_pad(pad);
		printf("\033[0;37m  Theme changes preview live and save automatically to /roms/config/theme \033[0m\n");
		print_pad(pad);
		printf("\033[0;37m  Debug Logging writes verbose RetroArch logs to /roms/launcher.log       \033[0m\n");
		print_pad(pad);
		printf("\033[0;37m  Live RAM Overlay shows live RAM usage at the top of launcher & games    \033[0m\n");
		print_pad(pad);
		printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n\n");
		print_pad(pad);
		printf("\033[0;37m            Left/Right or A: Change          B: Back to Launcher          \033[0m\n");
		fflush(stdout);

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_UP) {
			sel = (sel + item_count - 1) % item_count;
		} else if (ev == EV_DOWN) {
			sel = (sel + 1) % item_count;
		} else if (ev == EV_BACK) {
			break;
		} else if (sel == 0 && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			if (ev == EV_LEFT)
				current_theme = (current_theme + THEME_COUNT - 1) % THEME_COUNT;
			else
				current_theme = (current_theme + 1) % THEME_COUNT;
			char tbuf[40];
			snprintf(tbuf, sizeof(tbuf), "%s\n", THEMES[current_theme].id);
			write_text_file("/roms/config/theme", tbuf);
			dirty = true;
		} else if (sel == 1 && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			if (debug_on)
				unlink("/roms/debug");
			else
				write_text_file("/roms/debug", "1\n");
			dirty = true;
		} else if (sel == 2 && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			set_retroarch_bool("memory_show", !ram_on);
			set_retroarch_bool("menu_enable_widgets", !ram_on);
			dirty = true;
		} else if (sel == 3 && ev == EV_CONFIRM) {
			break;
		}
	}

	if (dirty)
		sync();
}

static void show_sysinfo(int fds[MAX_INPUT_FDS], int count)
{
	/* Collect installed libretro cores once for Page 2 */
	char *cores[128];
	int ncores = 0;
	DIR *d = opendir("/usr/lib/libretro");
	if (d) {
		struct dirent *ent;
		while ((ent = readdir(d)) != NULL && ncores < 128) {
			size_t len = strlen(ent->d_name);
			if (len > 3 && strcmp(ent->d_name + len - 3, ".so") == 0) {
				char clean[128];
				snprintf(clean, sizeof(clean), "%s", ent->d_name);
				char *suf = strstr(clean, "_libretro.so");
				if (suf)
					*suf = '\0';
				cores[ncores++] = strdup(clean);
			}
		}
		closedir(d);
	}
	for (int a = 0; a < ncores; a++) {
		for (int b = a + 1; b < ncores; b++) {
			if (strcasecmp(cores[a], cores[b]) > 0) {
				char *tmp = cores[a];
				cores[a] = cores[b];
				cores[b] = tmp;
			}
		}
	}

	int page = 0; /* 0 = Hardware & Storage, 1 = Installed Cores */
	int scroll = 0;
	const int visible_rows = 15;

	drain_inputs(fds, count);
	while (1) {
		int pad = center_pad(74);
		apply_theme(current_theme);
		printf("\033[2J\033[H\n");

		if (page == 0) {
			print_pad(pad);
			printf("\033[1;35m==========================================================================\033[0m\n");
			print_pad(pad);
			printf("\033[1;37m               IndigOS System Info  (Page 1/2: Hardware)                  \033[0m\n");
			print_pad(pad);
			printf("\033[1;35m==========================================================================\033[0m\n\n");

			struct utsname un;
			if (uname(&un) == 0) {
				print_pad(pad);
				printf("\033[1;35mKernel  :\033[0m %s %s (%s)\n", un.sysname, un.release, un.machine);
			}

			char freq_buf[32] = "", gov_buf[32] = "";
			read_first_line("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", freq_buf, sizeof(freq_buf));
			read_first_line("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor", gov_buf, sizeof(gov_buf));
			int mhz = (freq_buf[0] != '\0') ? atoi(freq_buf) / 1000 : 0;

			char temp_buf[32] = "";
			read_first_line("/sys/class/thermal/thermal_zone0/temp", temp_buf, sizeof(temp_buf));
			double temp_c = (temp_buf[0] != '\0') ? (atof(temp_buf) / 1000.0) : 0.0;

			print_pad(pad);
			printf("\033[1;35mCPU     :\033[0m %d MHz (%s)   \033[1;35mSoC Temp:\033[0m %.1f C\n",
			       mhz, gov_buf[0] ? gov_buf : "?", temp_c);

			char b_cap[16] = "", b_stat[24] = "", b_volt[24] = "";
			read_first_line("/sys/class/power_supply/battery/capacity", b_cap, sizeof(b_cap));
			if (b_cap[0] == '\0')
				read_first_line("/sys/class/power_supply/axp20x-battery/capacity", b_cap, sizeof(b_cap));
			read_first_line("/sys/class/power_supply/battery/status", b_stat, sizeof(b_stat));
			if (b_stat[0] == '\0')
				read_first_line("/sys/class/power_supply/axp20x-battery/status", b_stat, sizeof(b_stat));
			read_first_line("/sys/class/power_supply/battery/voltage_now", b_volt, sizeof(b_volt));
			if (b_volt[0] == '\0')
				read_first_line("/sys/class/power_supply/axp20x-battery/voltage_now", b_volt, sizeof(b_volt));
			double volts = (b_volt[0] != '\0') ? (atof(b_volt) / 1000000.0) : 0.0;

			print_pad(pad);
			printf("\033[1;35mBattery :\033[0m %s%% (%s)   \033[1;35mVoltage :\033[0m %.2f V\n",
			       b_cap[0] ? b_cap : "--", b_stat[0] ? b_stat : "?", volts);

			char ip_buf[32] = "";
			FILE *ipf = popen("/usr/bin/rg35xx-wifi status", "r");
			if (ipf) {
				if (fgets(ip_buf, sizeof(ip_buf), ipf)) {
					size_t n = strlen(ip_buf);
					while (n > 0 && (ip_buf[n - 1] == '\n' || ip_buf[n - 1] == '\r'))
						ip_buf[--n] = '\0';
				}
				pclose(ipf);
			}
			print_pad(pad);
			printf("\033[1;35mWi-Fi   :\033[0m %s   \033[1;35mTheme:\033[0m %s\n\n",
			       ip_buf[0] ? ip_buf : "OFF", THEMES[current_theme].name);

			print_pad(pad);
			printf("\033[1;35mMemory & Swap (MB):\033[0m\n");
			print_pad(pad);
			printf("  %-8s %7s %7s %7s %8s %8s\n", "Type", "Total", "Used", "Free", "Cache", "Avail");
			run_cmd_indented(
				"free -m | awk '/^Mem:/ {printf \"  %-8s %7s %7s %7s %8s %8s\\n\", \"RAM\", $2, $3, $4, $6, $7}'",
				pad);
			run_cmd_indented(
				"free -m | awk '/^Swap:/ {printf \"  %-8s %7s %7s %7s %8s %8s\\n\", \"Swap\", $2, $3, $4, \"-\", \"-\"}'",
				pad);

			printf("\n");
			print_pad(pad);
			printf("\033[1;35mStorage:\033[0m\n");
			run_cmd_indented("df -h / /roms 2>/dev/null", pad);

			printf("\n");
			print_pad(pad);
			printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
			print_pad(pad);
			printf("\033[0;37m         A / Right: Installed Cores (%2d)              B: Back             \033[0m\n", ncores);
		} else {
			print_pad(pad);
			printf("\033[1;35m==========================================================================\033[0m\n");
			print_pad(pad);
			printf("\033[1;37m            IndigOS Installed Cores  (Page 2/2: %2d Libretro)             \033[0m\n", ncores);
			print_pad(pad);
			printf("\033[1;35m==========================================================================\033[0m\n\n");

			if (ncores == 0) {
				print_pad(pad);
				printf("  No libretro cores found in /usr/lib/libretro/\n");
			} else {
				int end = scroll + visible_rows;
				if (end > ncores)
					end = ncores;
				for (int i = scroll; i < end; i++) {
					print_pad(pad);
					printf("  \033[1;35m%2d.\033[0m  %s\n", i + 1, cores[i]);
				}
				for (int i = end - scroll; i < visible_rows; i++)
					printf("\n");
			}

			printf("\n");
			print_pad(pad);
			if (ncores > visible_rows) {
				printf("\033[0;90m  Showing %d-%d of %d  (D-Pad Up/Down to scroll)\033[0m\n",
				       scroll + 1,
				       (scroll + visible_rows < ncores) ? scroll + visible_rows : ncores,
				       ncores);
			} else {
				printf("\033[0;90m  All %d installed cores shown.\033[0m\n", ncores);
			}
			print_pad(pad);
			printf("\033[1;33m  Warning: Online Downloader 3D cores are untested & may be unstable!\033[0m\n");
			print_pad(pad);
			printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
			print_pad(pad);
			printf("\033[0;37m         A / Left: Hardware Info (1/2)                B: Back             \033[0m\n");
		}
		fflush(stdout);

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_BACK) {
			break;
		} else if (ev == EV_CONFIRM) {
			page = 1 - page;
		} else if (ev == EV_RIGHT && page == 0) {
			page = 1;
		} else if (ev == EV_LEFT && page == 1) {
			page = 0;
		} else if (page == 1 && ev == EV_DOWN && scroll + visible_rows < ncores) {
			scroll++;
		} else if (page == 1 && ev == EV_UP && scroll > 0) {
			scroll--;
		}
	}

	for (int i = 0; i < ncores; i++)
		free(cores[i]);
}

static void run_input_test(int fds[MAX_INPUT_FDS], int count)
{
	int pad = center_pad(74);
	apply_theme(current_theme);
	printf("\033[2J\033[H\n");
	print_pad(pad);
	printf("\033[1;35m==========================================================================\033[0m\n");
	print_pad(pad);
	printf("\033[1;37m                        Live Button & Stick Tester                        \033[0m\n");
	print_pad(pad);
	printf("\033[1;35m==========================================================================\033[0m\n");
	print_pad(pad);
	printf("Press any button or move sticks.\n");
	print_pad(pad);
	printf("Press MENU (or B twice) to exit.\n\n");
	fflush(stdout);

	drain_inputs(fds, count);
	int b_count = 0;
	struct pollfd pfds[MAX_INPUT_FDS];
	for (int i = 0; i < count; i++) {
		pfds[i].fd = fds[i];
		pfds[i].events = POLLIN;
	}

	while (1) {
		if (poll(pfds, count, 200) <= 0)
			continue;
		for (int i = 0; i < count; i++) {
			if (!(pfds[i].revents & POLLIN))
				continue;
			struct input_event ev;
			while (read(fds[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
				if (ev.type == EV_KEY) {
					print_pad(pad);
					printf("[KEY] code=%3u  state=%s\n",
					       ev.code, ev.value ? "PRESSED" : "RELEASED");
					fflush(stdout);
					if (ev.code == BTN_MODE && ev.value == 1)
						return;
					if (ev.code == BTN_SOUTH && ev.value == 1) {
						if (++b_count >= 2)
							return;
					} else if (ev.value == 1) {
						b_count = 0;
					}
				} else if (ev.type == EV_ABS && (ev.value < -8000 || ev.value > 8000)) {
					print_pad(pad);
					printf("[ABS] axis=%3u  value=%d\n", ev.code, ev.value);
					fflush(stdout);
				}
			}
		}
	}
}

int main(void)
{
	signal(SIGINT, SIG_IGN);
	atexit(restore_term);
	setup_term();
	load_saved_theme();

	/* Wait up to 3s on cold boot for rg35xx-pad to create the unified uinput gamepad */
	int fds[MAX_INPUT_FDS];
	int count = 0;
	for (int attempt = 0; attempt < 30; attempt++) {
		count = open_input_devices(fds);
		if (has_virtual_gamepad(fds, count))
			break;
		if (attempt < 29) {
			close_input_devices(fds, count);
			count = 0;
			usleep(100000);
		}
	}

	int selected = 0;
	while (1) {
		draw_menu(selected);
		nav_event_t ev = wait_nav_event(fds, count);

		if (ev == EV_UP) {
			selected = (selected + ACTION_COUNT - 1) % ACTION_COUNT;
		} else if (ev == EV_DOWN) {
			selected = (selected + 1) % ACTION_COUNT;
		} else if (ev == EV_CONFIRM) {
			switch (selected) {
			case ACTION_RETROARCH: {
				struct stat st_before;
				bool had_hist = (stat("/roms/playlists/builtin/content_history.lpl", &st_before) == 0);
				last_game_t ra_before;
				memset(&ra_before, 0, sizeof(ra_before));
				load_last_retroarch(&ra_before);

				close_input_devices(fds, count);
				const char *cfg = (access("/roms/config/retroarch.cfg", R_OK) == 0)
					? "/roms/config/retroarch.cfg"
					: "/root/.config/retroarch/retroarch.cfg";
				const char *args[5];
				int n = 0;
				args[n++] = "/usr/bin/retroarch";
				if (access("/roms/debug", F_OK) == 0)
					args[n++] = "--verbose";
				args[n++] = "--config";
				args[n++] = cfg;
				args[n] = NULL;
				run_child(args, "/roms", "Loading RetroArch... :)", NULL);

				struct stat st_after;
				last_game_t ra_after;
				memset(&ra_after, 0, sizeof(ra_after));
				if (load_last_retroarch(&ra_after) &&
				    stat("/roms/playlists/builtin/content_history.lpl", &st_after) == 0) {
					if (!had_hist || st_after.st_mtime != st_before.st_mtime ||
					    strcmp(ra_after.rom_path, ra_before.rom_path) != 0) {
						write_text_file("/roms/config/last_engine", "retroarch\n");
					}
				}

				count = open_input_devices(fds);
				drain_inputs(fds, count);
				break;
			}
			case ACTION_RESUME: {
				last_game_t lg;
				load_last_game(&lg);
				if (!lg.valid) {
					int pad = center_pad(54);
					printf("\033[2J\033[H\n\n");
					print_pad(pad);
					printf("\033[1;33mNo recently played game found yet.\033[0m\n\n");
					print_pad(pad);
					printf("Launch a game in RetroArch or DraStic first!\n");
					wait_any_button(fds, count);
					drain_inputs(fds, count);
					break;
				}
				if (lg.is_drastic) {
					const char *drastic_bin = NULL;
					const char *drastic_dir = NULL;
					if (access("/roms/drastic/drastic", X_OK) == 0) {
						drastic_bin = "/roms/drastic/drastic";
						drastic_dir = "/roms/drastic";
					} else if (access("/opt/drastic/drastic", X_OK) == 0) {
						drastic_bin = "/opt/drastic/drastic";
						drastic_dir = "/opt/drastic";
					}
					if (drastic_bin) {
						close_input_devices(fds, count);
						setenv("SDL_VIDEODRIVER", "kmsdrm", 1);
						setenv("SDL_AUDIODRIVER", "dummy", 1);
						setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "0x1209/0x3500", 1);
						const char *args[3] = { drastic_bin, lg.rom_path, NULL };
						run_child(args, drastic_dir, "Resuming NDS game... :)", "/roms/drastic.log");
						count = open_input_devices(fds);
						drain_inputs(fds, count);
					}
				} else {
					close_input_devices(fds, count);
					const char *cfg = (access("/roms/config/retroarch.cfg", R_OK) == 0)
						? "/roms/config/retroarch.cfg"
						: "/root/.config/retroarch/retroarch.cfg";
					const char *args[8];
					int n = 0;
					args[n++] = "/usr/bin/retroarch";
					if (access("/roms/debug", F_OK) == 0)
						args[n++] = "--verbose";
					args[n++] = "--config";
					args[n++] = cfg;
					args[n++] = "-L";
					args[n++] = lg.core_path;
					args[n++] = lg.rom_path;
					args[n] = NULL;
					run_child(args, "/roms", "Resuming last game... :)", NULL);
					count = open_input_devices(fds);
					drain_inputs(fds, count);
				}
				break;
			}
			case ACTION_DRASTIC: {
				const char *drastic_bin = NULL;
				const char *drastic_dir = NULL;
				if (access("/roms/drastic/drastic", X_OK) == 0) {
					drastic_bin = "/roms/drastic/drastic";
					drastic_dir = "/roms/drastic";
				} else if (access("/opt/drastic/drastic", X_OK) == 0) {
					drastic_bin = "/opt/drastic/drastic";
					drastic_dir = "/opt/drastic";
				}

				if (drastic_bin) {
					/* Simple NDS ROM picker from /roms/NDS */
					char *roms[256];
					int nroms = 0;
					DIR *d = opendir("/roms/NDS");
					if (d) {
						struct dirent *ent;
						while ((ent = readdir(d)) != NULL && nroms < 256) {
							size_t len = strlen(ent->d_name);
							if (len > 4 &&
							    (strcasecmp(ent->d_name + len - 4, ".nds") == 0 ||
							     strcasecmp(ent->d_name + len - 4, ".zip") == 0)) {
								roms[nroms++] = strdup(ent->d_name);
							}
						}
						closedir(d);
					}
					/* Sort alphabetically */
					for (int a = 0; a < nroms; a++) {
						for (int b = a + 1; b < nroms; b++) {
							if (strcasecmp(roms[a], roms[b]) > 0) {
								char *tmp = roms[a];
								roms[a] = roms[b];
								roms[b] = tmp;
							}
						}
					}

					char rom_path[512] = "";
					bool launch_it = (nroms == 0);
					if (nroms > 0) {
						int rsel = 0;
						drain_inputs(fds, count);
						while (1) {
							int pad = center_pad(74);
							apply_theme(current_theme);
							printf("\033[2J\033[H\n");
							print_pad(pad);
							printf("\033[1;35m==========================================================================\033[0m\n");
							print_pad(pad);
							printf("\033[1;37m                    DraStic  -  Select Nintendo DS Game                   \033[0m\n");
							print_pad(pad);
							printf("\033[1;35m==========================================================================\033[0m\n\n");
							int start = (rsel >= 10) ? rsel - 9 : 0;
							int end = (start + 14 < nroms) ? start + 14 : nroms;
							for (int i = start; i < end; i++) {
								print_pad(pad);
								if (i == rsel)
									printf("  \033[1;37;45m > %-66.66s \033[0m\n", roms[i]);
								else
									printf("     %.66s\n", roms[i]);
							}
							printf("\n");
							print_pad(pad);
							printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
							print_pad(pad);
							printf("\033[0;37m             D-Pad: Move          A: Launch          B: Back              \033[0m\n");
							fflush(stdout);
							nav_event_t rev = wait_nav_event(fds, count);
							if (rev == EV_UP)
								rsel = (rsel + nroms - 1) % nroms;
							else if (rev == EV_DOWN)
								rsel = (rsel + 1) % nroms;
							else if (rev == EV_BACK)
								break;
							else if (rev == EV_CONFIRM) {
								snprintf(rom_path, sizeof(rom_path), "/roms/NDS/%s", roms[rsel]);
								launch_it = true;
								break;
							}
						}
					}
					for (int i = 0; i < nroms; i++)
						free(roms[i]);

					if (launch_it) {
						if (rom_path[0] != '\0') {
							char ds_label[128];
							derive_label_from_path(rom_path, ds_label, sizeof(ds_label));
							char ds_info[700];
							snprintf(ds_info, sizeof(ds_info), "%s\n%s\n", rom_path, ds_label);
							write_text_file("/roms/config/last_drastic.txt", ds_info);
							write_text_file("/roms/config/last_engine", "drastic\n");
						}
						close_input_devices(fds, count);
						setenv("SDL_VIDEODRIVER", "kmsdrm", 1);
						setenv("SDL_AUDIODRIVER", "dummy", 1);
						setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "0x1209/0x3500", 1);
						const char *args[3] = { drastic_bin, rom_path[0] ? rom_path : NULL, NULL };
						run_child(args, drastic_dir, "Loading DraStic (NDS)... :)", "/roms/drastic.log");
						count = open_input_devices(fds);
						drain_inputs(fds, count);
					}
				} else {
					int pad = center_pad(54);
					printf("\033[2J\033[H\n\n");
					print_pad(pad);
					printf("\033[1;33mDraStic binary not installed yet.\033[0m\n\n");
					print_pad(pad);
					printf("Copy your aarch64 DraStic binary to:\n");
					print_pad(pad);
					printf("  /roms/drastic/drastic  or  /opt/drastic/drastic\n");
					wait_any_button(fds, count);
				}
				break;
			}
			case ACTION_WIFI:
				toggle_wifi_ssh(fds, count);
				drain_inputs(fds, count);
				break;
			case ACTION_SETTINGS:
				run_settings_menu(fds, count);
				drain_inputs(fds, count);
				break;
			case ACTION_INPUT_TEST:
				run_input_test(fds, count);
				drain_inputs(fds, count);
				break;
			case ACTION_SYSINFO:
				show_sysinfo(fds, count);
				drain_inputs(fds, count);
				break;
			case ACTION_REBOOT: {
				int pad = center_pad(30);
				printf("\033[2J\033[H\n\n\n\n\n\n\n\n\n\n");
				print_pad(pad);
				printf("Rebooting RG35XX Pro...\n");
				fflush(stdout);
				sync();
				if (system("/sbin/reboot") != 0) {
					/* fallback */
				}
				sleep(5);
				break;
			}
			case ACTION_POWEROFF: {
				int pad = center_pad(30);
				printf("\033[2J\033[H\n\n\n\n\n\n\n\n\n\n");
				print_pad(pad);
				printf("Powering off RG35XX Pro...\n");
				fflush(stdout);
				sync();
				if (system("/sbin/poweroff") != 0) {
					/* fallback */
				}
				sleep(5);
				break;
			}
			default:
				break;
			}
		}
	}

	close_input_devices(fds, count);
	return 0;
}
