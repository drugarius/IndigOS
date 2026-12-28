#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define MAX_INPUT_FDS 16
#define MAX_RECENT 5

typedef enum {
	ACTION_RETROARCH = 0,
	ACTION_RESUME,
	ACTION_BROWSE,
	ACTION_DRASTIC,
	ACTION_WIFI,
	ACTION_SETTINGS,
	ACTION_REBOOT,
	ACTION_POWEROFF,
	ACTION_COUNT
} menu_action_t;

static const char *MENU_LABELS[ACTION_COUNT] = {
	"RetroArch  -  Ready Player 1",
	"Resume Last Game",
	"Browse Games  (Favorites & Systems)",
	"DraStic    (Nintendo DS - Standalone)",
	"Wi-Fi & SSH/SFTP",
	"Settings, Themes & System",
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

typedef struct {
	const char *id;
	const char *name;
	const char *path;
} splash_opt_t;

static const splash_opt_t SPLASHES[] = {
	{ "pixel",     "Retro Pixel (Default)", "/usr/share/indigos/splashes/pixel.jpg" },
	{ "minimal",   "Minimal Modern",        "/usr/share/indigos/splashes/minimal.jpg" },
	{ "dystopian", "Dystopian Glow",        "/usr/share/indigos/splashes/dystopian.jpg" },
	{ "console",   "90s Console Emblem",    "/usr/share/indigos/splashes/console.jpg" },
	{ "prism",     "Cosmic Indigo Prism",   "/usr/share/indigos/splashes/prism.jpg" },
	{ "custom",    "Custom (/roms/config/boot.jpg)", "" }
};

#define SPLASH_COUNT ((int)(sizeof(SPLASHES) / sizeof(SPLASHES[0])))
static int current_splash = 0;

typedef struct {
	const char *id;
	const char *name;
} cpu_profile_t;

static const cpu_profile_t CPU_PROFILES[] = {
	{ "battery",     "Battery Saver (1.00 GHz max)" },
	{ "balanced",    "Balanced (Default, 1.42 GHz)" },
	{ "performance", "Performance (1.51 GHz Turbo)" }
};

#define CPU_PROFILE_COUNT ((int)(sizeof(CPU_PROFILES) / sizeof(CPU_PROFILES[0])))
static int current_cpu_profile = 1; /* Balanced */

typedef enum {
	EV_NONE = 0,
	EV_UP,
	EV_DOWN,
	EV_LEFT,
	EV_RIGHT,
	EV_CONFIRM,
	EV_BACK,
	EV_X,
	EV_Y,
	EV_L,
	EV_R,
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
			break;
		}
	}

	char sp[32] = "";
	read_first_line("/roms/config/splash", sp, sizeof(sp));
	current_splash = 0;
	for (int i = 0; i < SPLASH_COUNT; i++) {
		if (strcmp(sp, SPLASHES[i].id) == 0) {
			current_splash = i;
			break;
		}
	}

	char cp[32] = "";
	read_first_line("/roms/config/cpu_profile", cp, sizeof(cp));
	current_cpu_profile = 1; /* Balanced default */
	for (int i = 0; i < CPU_PROFILE_COUNT; i++) {
		if (strcmp(cp, CPU_PROFILES[i].id) == 0) {
			current_cpu_profile = i;
			break;
		}
	}
}

static void apply_cpu_profile(int idx)
{
	if (idx < 0 || idx >= CPU_PROFILE_COUNT)
		idx = 1;
	if (idx == 2) {
		/* Performance: unlock 1.512 GHz turbo OPP first, then lock performance */
		write_text_file("/sys/devices/system/cpu/cpufreq/boost", "1\n");
		write_text_file("/sys/devices/system/cpu/cpufreq/policy0/scaling_max_freq", "1512000\n");
		write_text_file("/sys/devices/system/cpu/cpufreq/policy0/scaling_governor", "performance\n");
	} else if (idx == 0) {
		/* Battery Saver: smooth schedutil capped at 1.008 GHz */
		write_text_file("/sys/devices/system/cpu/cpufreq/policy0/scaling_governor", "schedutil\n");
		write_text_file("/sys/devices/system/cpu/cpufreq/boost", "0\n");
		write_text_file("/sys/devices/system/cpu/cpufreq/policy0/scaling_max_freq", "1008000\n");
	} else {
		/* Balanced (default): schedutil 480 MHz - 1.416 GHz */
		write_text_file("/sys/devices/system/cpu/cpufreq/policy0/scaling_governor", "schedutil\n");
		write_text_file("/sys/devices/system/cpu/cpufreq/boost", "0\n");
		write_text_file("/sys/devices/system/cpu/cpufreq/policy0/scaling_max_freq", "1416000\n");
	}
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
					case BTN_NORTH:
						return EV_X;
					case BTN_WEST:
						return EV_Y;
					case BTN_TL:
						return EV_L;
					case BTN_TR:
						return EV_R;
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
				if (ch == 'x')
					return EV_X;
				if (ch == 'y' || ch == 'f')
					return EV_Y;
				if (ch == '[')
					return EV_L;
				if (ch == ']')
					return EV_R;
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

static int load_recent_retroarch(last_game_t *out, int max_items)
{
	FILE *f = fopen("/roms/playlists/builtin/content_history.lpl", "r");
	if (!f)
		return 0;
	char buf[16384];
	size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = '\0';

	const char *items = strstr(buf, "\"items\"");
	if (!items)
		return 0;

	int found = 0;
	const char *cursor = items;
	while (found < max_items) {
		const char *obj_start = strchr(cursor, '{');
		if (!obj_start)
			break;
		const char *obj_end = strchr(obj_start + 1, '}');
		if (!obj_end)
			break;
		cursor = obj_end + 1;

		last_game_t cand;
		memset(&cand, 0, sizeof(cand));
		if (!extract_json_str(obj_start, obj_end, "path", cand.rom_path, sizeof(cand.rom_path)))
			continue;
		if (!extract_json_str(obj_start, obj_end, "core_path", cand.core_path, sizeof(cand.core_path)))
			continue;
		if (strcmp(cand.core_path, "DETECT") == 0 || access(cand.core_path, R_OK) != 0)
			continue;
		if (!rom_file_exists(cand.rom_path))
			continue;

		bool dup = false;
		for (int i = 0; i < found; i++) {
			if (strcmp(out[i].rom_path, cand.rom_path) == 0) {
				dup = true;
				break;
			}
		}
		if (dup)
			continue;

		if (!extract_json_str(obj_start, obj_end, "label", cand.label, sizeof(cand.label)))
			derive_label_from_path(cand.rom_path, cand.label, sizeof(cand.label));

		cand.is_drastic = false;
		cand.valid = true;
		out[found++] = cand;
	}
	return found;
}

static bool load_last_retroarch(last_game_t *lg)
{
	return load_recent_retroarch(lg, 1) > 0;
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

static int load_recent_games(last_game_t out[MAX_RECENT])
{
	memset(out, 0, sizeof(last_game_t) * MAX_RECENT);
	char eng[32] = "";
	read_first_line("/roms/config/last_engine", eng, sizeof(eng));

	last_game_t ds;
	bool has_ds = load_last_drastic(&ds);
	int count = 0;

	if (strcmp(eng, "drastic") == 0 && has_ds) {
		out[count++] = ds;
		count += load_recent_retroarch(out + count, MAX_RECENT - count);
	} else {
		count = load_recent_retroarch(out, MAX_RECENT);
		if (has_ds) {
			if (count < MAX_RECENT)
				out[count++] = ds;
			else
				out[MAX_RECENT - 1] = ds;
		}
	}
	return count;
}

static void draw_menu(int selected, const last_game_t *recent, int nrecent, int resume_idx)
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

	for (int i = 0; i < ACTION_COUNT; i++) {
		char label[128];
		if (i == ACTION_RESUME) {
			if (nrecent > 0) {
				int idx = (resume_idx >= 0 && resume_idx < nrecent) ? resume_idx : 0;
				const last_game_t *g = &recent[idx];
				if (nrecent > 1) {
					if (g->is_drastic)
						snprintf(label, sizeof(label), "Resume (%d/%d): < [NDS] %.38s >",
						         idx + 1, nrecent, g->label);
					else
						snprintf(label, sizeof(label), "Resume (%d/%d): < %.44s >",
						         idx + 1, nrecent, g->label);
				} else {
					if (g->is_drastic)
						snprintf(label, sizeof(label), "Resume: [NDS] %.50s", g->label);
					else
						snprintf(label, sizeof(label), "Resume: %.56s", g->label);
				}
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
	if (selected == ACTION_RESUME && nrecent > 1)
		printf("\033[0;37m       Up/Down: Move     Left/Right: Switch Game     A: Resume            \033[0m\n");
	else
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
	int len = (int)strlen(label);
	if (len > 34) len = 34;
	int lpad = (36 - len) / 2;
	int rpad = 36 - len - lpad;

	apply_theme(current_theme);
	printf("\033[2J\033[H\n\n\n\n\n\n\n\n");
	print_pad(pad); printf("\033[1;35m+------------------------------------+\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m                                    \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m             \033[1;33m.--------.\033[0m             \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m            \033[1;33m/  O    O  \\\033[0m            \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m           \033[1;33m|            |\033[0m           \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m           \033[1;33m|   \\____/   |\033[0m           \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m            \033[1;33m\\__________/\033[0m            \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m                                    \033[1;35m|\033[0m\n");
	print_pad(pad); printf("\033[1;35m|\033[0m%*s\033[1;37m%.*s\033[0m%*s\033[1;35m|\033[0m\n", lpad, "", len, label, rpad, "");
	print_pad(pad); printf("\033[1;35m|\033[0m    \033[0;90mPlease wait a few seconds...\033[0m    \033[1;35m|\033[0m\n");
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

static void show_sysinfo(int fds[MAX_INPUT_FDS], int count);
static void run_input_test(int fds[MAX_INPUT_FDS], int count);

static void preview_current_splash(int fds[MAX_INPUT_FDS], int count)
{
	if (access("/usr/bin/rg35xx-splash", X_OK) != 0)
		return;
	const char *path = SPLASHES[current_splash].path;
	if (strcmp(SPLASHES[current_splash].id, "custom") == 0) {
		if (access("/roms/config/boot.jpg", R_OK) == 0)
			path = "/roms/config/boot.jpg";
		else if (access("/roms/config/boot.png", R_OK) == 0)
			path = "/roms/config/boot.png";
		else {
			int pad = center_pad(74);
			printf("\033[2J\033[H\n\n");
			print_pad(pad);
			printf("\033[1;33mNo custom boot splash found yet.\033[0m\n\n");
			print_pad(pad);
			printf("Copy any 640x480 image to /roms/config/boot.jpg (or boot.png)!\n");
			wait_any_button(fds, count);
			return;
		}
	}
	char cmd[384];
	snprintf(cmd, sizeof(cmd),
	         "/usr/bin/rg35xx-splash 65 \"Preview: %s (Press any button)\" \"%s\" >/dev/null 2>&1",
	         SPLASHES[current_splash].name, path);
	int r = system(cmd);
	(void)r;

	/* Wait for any button without printing text over the framebuffer preview */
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

static void format_bytes(unsigned long long bytes, char *out, size_t out_sz)
{
	if (bytes >= 1024ULL * 1024ULL * 1024ULL)
		snprintf(out, out_sz, "%.2f GB", (double)bytes / (1024.0 * 1024.0 * 1024.0));
	else if (bytes >= 1024ULL * 1024ULL)
		snprintf(out, out_sz, "%.1f MB", (double)bytes / (1024.0 * 1024.0));
	else
		snprintf(out, out_sz, "%.0f KB", (double)bytes / 1024.0);
}

static void run_backup_screen(int fds[MAX_INPUT_FDS], int count)
{
	char status_msg[160] = "";
	bool status_ok = false;

	drain_inputs(fds, count);
	while (1) {
		int pad = center_pad(74);

		/* Count existing backups and find latest by filename */
		int bcount = 0;
		char latest_name[256] = "";
		unsigned long long latest_size = 0;
		DIR *bd = opendir("/roms/backups");
		if (bd) {
			struct dirent *ent;
			while ((ent = readdir(bd)) != NULL) {
				if (ent->d_name[0] == '.')
					continue;
				if (!strstr(ent->d_name, ".tar"))
					continue;
				bcount++;
				if (strcmp(ent->d_name, latest_name) > 0) {
					snprintf(latest_name, sizeof(latest_name), "%s", ent->d_name);
					char fp[320];
					snprintf(fp, sizeof(fp), "/roms/backups/%s", ent->d_name);
					struct stat st;
					if (stat(fp, &st) == 0)
						latest_size = (unsigned long long)st.st_size;
				}
			}
			closedir(bd);
		}

		char free_str[32] = "Unknown";
		struct statvfs vfs;
		if (statvfs("/roms", &vfs) == 0) {
			unsigned long long avail = (unsigned long long)vfs.f_bavail * (unsigned long long)vfs.f_frsize;
			format_bytes(avail, free_str, sizeof(free_str));
		}

		apply_theme(current_theme);
		printf("\033[2J\033[H\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n");
		print_pad(pad);
		printf("\033[1;37m                   IndigOS Save & Config Backup Tool                      \033[0m\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n\n");

		print_pad(pad);
		printf("  \033[1;37mCreates a compressed archive in /roms/backups/ containing:\033[0m\n\n");
		print_pad(pad);
		printf("    \033[1;35m*\033[0m  /roms/saves      (In-game battery & memory card saves)\n");
		print_pad(pad);
		printf("    \033[1;35m*\033[0m  /roms/states     (RetroArch & DraStic save states)\n");
		print_pad(pad);
		printf("    \033[1;35m*\033[0m  /roms/config     (Settings, Favorites, Core Picks, Theme, Splash)\n");
		print_pad(pad);
		printf("    \033[1;35m*\033[0m  /roms/playlists  (Recent games history)\n\n");

		print_pad(pad);
		printf("  \033[1;35mROMS Free Space :\033[0m %s\n", free_str);
		print_pad(pad);
		if (bcount > 0) {
			char sz_str[32];
			format_bytes(latest_size, sz_str, sizeof(sz_str));
			printf("  \033[1;35mSaved Backups   :\033[0m %d  (Latest: %.34s, %s)\n\n", bcount, latest_name, sz_str);
		} else {
			printf("  \033[1;35mSaved Backups   :\033[0m None yet\n\n");
		}

		if (status_msg[0] != '\0') {
			print_pad(pad);
			printf("  %s%s\033[0m\n\n", status_ok ? "\033[1;32m" : "\033[1;31m", status_msg);
		} else {
			print_pad(pad);
			printf("  \033[0;90mTip: To restore later, unzip the .tar.gz into your ROMS partition root.\033[0m\n\n");
		}

		print_pad(pad);
		printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
		print_pad(pad);
		printf("\033[0;37m               A: Create Backup Now            B: Back                    \033[0m\n");
		fflush(stdout);

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_BACK) {
			break;
		} else if (ev == EV_CONFIRM) {
			print_pad(pad);
			printf("\n");
			print_pad(pad);
			printf("  \033[1;33mCompressing saves & configs to /roms/backups/... Please wait.\033[0m\n");
			fflush(stdout);

			mkdir("/roms/backups", 0755);

			char targets[256] = "";
			const char *cands[] = { "saves", "states", "config", "playlists", "wifi.txt" };
			for (size_t i = 0; i < sizeof(cands) / sizeof(cands[0]); i++) {
				char check[128];
				snprintf(check, sizeof(check), "/roms/%s", cands[i]);
				if (access(check, F_OK) == 0) {
					if (targets[0] != '\0')
						strncat(targets, " ", sizeof(targets) - strlen(targets) - 1);
					strncat(targets, cands[i], sizeof(targets) - strlen(targets) - 1);
				}
			}

			if (targets[0] == '\0') {
				snprintf(status_msg, sizeof(status_msg), "Nothing found in /roms/ to back up yet.");
				status_ok = false;
			} else {
				time_t now = time(NULL);
				struct tm tm_now;
				localtime_r(&now, &tm_now);
				char fname[96];
				snprintf(fname, sizeof(fname), "indigos-backup-%04d%02d%02d-%02d%02d%02d.tar.gz",
				         tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday,
				         tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec);
				char dest[256];
				snprintf(dest, sizeof(dest), "/roms/backups/%s", fname);

				char cmd[768];
				snprintf(cmd, sizeof(cmd),
				         "tar -cf - -C /roms %s 2>/dev/null | gzip > '%s'",
				         targets, dest);
				int rc = system(cmd);
				sync();

				struct stat st;
				if (rc == 0 && stat(dest, &st) == 0 && st.st_size > 20) {
					char sz_str[32];
					format_bytes((unsigned long long)st.st_size, sz_str, sizeof(sz_str));
					snprintf(status_msg, sizeof(status_msg),
					         "Backup saved! %s (%s)", fname, sz_str);
					status_ok = true;
				} else {
					unlink(dest);
					snprintf(status_msg, sizeof(status_msg),
					         "Backup failed! Check free space on /roms.");
					status_ok = false;
				}
			}
			drain_inputs(fds, count);
		}
	}
}

static void show_controls_guide(int fds[MAX_INPUT_FDS], int count)
{
	int page = 0;

	drain_inputs(fds, count);
	while (1) {
		int pad = center_pad(74);

		apply_theme(current_theme);
		printf("\033[2J\033[H\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n");
		print_pad(pad);
		if (page == 0)
			printf("\033[1;37m           IndigOS Controls & Hotkeys  (Page 1/2: Cheat Sheet)            \033[0m\n");
		else
			printf("\033[1;37m           IndigOS Controls & Hotkeys  (Page 2/2: Custom Splash)          \033[0m\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n\n");

		if (page == 0) {
			print_pad(pad);
			printf("  \033[1;35mIn-Game RetroArch Hotkeys  (Hold MENU + Button)\033[0m\n");
			print_pad(pad);
			printf("    \033[1;37mMENU + X\033[0m         RetroArch Quick Menu    \033[1;37mMENU + R1\033[0m    Save State\n");
			print_pad(pad);
			printf("    \033[1;37mMENU + START\033[0m     Quit Back to Launcher   \033[1;37mMENU + L1\033[0m    Load State\n");
			print_pad(pad);
			printf("    \033[1;37mMENU + R2\033[0m        Toggle Fast Forward     \033[1;37mMENU + Vol\033[0m   Brightness\n\n");

			print_pad(pad);
			printf("  \033[1;35mDevice & System Controls\033[0m\n");
			print_pad(pad);
			printf("    \033[1;37mVol+ / Vol-\033[0m      Speaker Volume          \033[1;37mPower Tap\033[0m    Sleep / Wake\n");
			print_pad(pad);
			printf("    \033[1;37mResume (L/R)\033[0m     Cycle Last 5 Games      \033[1;37mWi-Fi File\033[0m   /roms/wifi.txt\n\n");

			print_pad(pad);
			printf("  \033[1;35mBuilt-In Game Browser Controls\033[0m\n");
			print_pad(pad);
			printf("    \033[1;37mA\033[0m                Launch Game             \033[1;37mX\033[0m            Pick Core\n");
			print_pad(pad);
			printf("    \033[1;37mY\033[0m                Toggle Favorite (*)     \033[1;37mL1 / R1\033[0m      Jump Page\n\n");

			print_pad(pad);
			printf("  \033[1;35mSSH / SFTP Transfer\033[0m\n");
			print_pad(pad);
			printf("    Enable Wi-Fi -> connect to \033[1;37mroot@<IP>\033[0m (pass: \033[1;37mrg35xx\033[0m) -> \033[1;37m/roms/\033[0m\n\n");
		} else {
			print_pad(pad);
			printf("  \033[1;35mHow to Use Your Own Custom Boot Splash Image\033[0m\n\n");
			print_pad(pad);
			printf("    \033[1;37m1.\033[0m Pick any photo or artwork (\033[1;37m640x480\033[0m 4:3 looks sharpest!).\n");
			print_pad(pad);
			printf("    \033[1;37m2.\033[0m Rename the file to \033[1;37mboot.jpg\033[0m (or \033[1;37mboot.png\033[0m) - all lowercase.\n");
			print_pad(pad);
			printf("    \033[1;37m3.\033[0m Copy it to \033[1;37m/roms/config/boot.jpg\033[0m on your SD card.\n");
			print_pad(pad);
			printf("    \033[1;37m4.\033[0m Open \033[1;37mSettings -> Boot Splash\033[0m, pick \033[1;37mCustom\033[0m, press \033[1;37mA\033[0m to preview!\n\n");

			print_pad(pad);
			printf("  \033[1;33mDISCLAIMER - Custom Bootloader / Splash Screens:\033[0m\n");
			print_pad(pad);
			printf("    \033[1;33m*\033[0m Keep images reasonably sized (standard JPG/PNG under ~2 MB).\n");
			print_pad(pad);
			printf("    \033[1;33m*\033[0m Keep the bottom ~80 px simple so the live loading bar stays\n");
			print_pad(pad);
			printf("      readable if a disk check or boot error ever appears.\n");
			print_pad(pad);
			printf("    \033[1;33m*\033[0m Missing or invalid files safely fall back to the stock splash.\n");
			print_pad(pad);
			printf("    \033[1;33m*\033[0m Custom splash images & extra downloaded cores are user-supplied\n");
			print_pad(pad);
			printf("      and used at your own discretion. Always back up saves first!\n\n");
		}

		print_pad(pad);
		printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
		print_pad(pad);
		printf("\033[0;37m          Left/Right: Switch Page  (1/2 <-> 2/2)        B: Back           \033[0m\n");
		fflush(stdout);

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_L || ev == EV_R) {
			page = 1 - page;
		} else if (ev == EV_BACK || ev == EV_CONFIRM) {
			break;
		}
	}
}

static int days_in_month(int year, int month)
{
	static const int dm[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	if (month < 1 || month > 12)
		return 31;
	int d = dm[month - 1];
	if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0)))
		d = 29;
	return d;
}

static bool fetch_sntp_utc(time_t *out_utc)
{
	static const char *hosts[2] = { "pool.ntp.org", "time.google.com" };
	for (int h = 0; h < 2; h++) {
		struct addrinfo hints;
		memset(&hints, 0, sizeof(hints));
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_DGRAM;
		struct addrinfo *res = NULL;
		if (getaddrinfo(hosts[h], "123", &hints, &res) != 0 || !res)
			continue;

		int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
		if (fd < 0) {
			freeaddrinfo(res);
			continue;
		}
		struct timeval tv = { .tv_sec = 3, .tv_usec = 0 };
		setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
		setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

		unsigned char pkt[48];
		memset(pkt, 0, sizeof(pkt));
		pkt[0] = 0x1B; /* LI=0, VN=3, Mode=3 (client) */

		ssize_t sent = sendto(fd, pkt, sizeof(pkt), 0, res->ai_addr, res->ai_addrlen);
		ssize_t recvd = -1;
		if (sent == (ssize_t)sizeof(pkt))
			recvd = recvfrom(fd, pkt, sizeof(pkt), 0, NULL, NULL);

		close(fd);
		freeaddrinfo(res);

		if (recvd >= 48) {
			uint32_t secs = ((uint32_t)pkt[40] << 24) |
			                ((uint32_t)pkt[41] << 16) |
			                ((uint32_t)pkt[42] << 8)  |
			                ((uint32_t)pkt[43]);
			if (secs > 2208988800UL + 1700000000UL) {
				*out_utc = (time_t)(secs - 2208988800UL);
				return true;
			}
		}
	}
	return false;
}

static bool apply_system_clock(time_t epoch)
{
	struct timespec ts;
	ts.tv_sec = epoch;
	ts.tv_nsec = 0;
	if (clock_settime(CLOCK_REALTIME, &ts) != 0)
		return false;
	if (system("/sbin/hwclock -w >/dev/null 2>&1") != 0) {
		/* RTC write best-effort */
	}
	char buf[32];
	snprintf(buf, sizeof(buf), "%lld\n", (long long)epoch);
	write_text_file("/roms/config/saved_time", buf);
	sync();
	return true;
}

static void run_clock_screen(int fds[MAX_INPUT_FDS], int count)
{
	time_t now = time(NULL);
	struct tm tmv;
	gmtime_r(&now, &tmv);
	int year = tmv.tm_year + 1900;
	int mon  = tmv.tm_mon + 1;
	int day  = tmv.tm_mday;
	int hour = tmv.tm_hour;
	int min  = tmv.tm_min;
	if (year < 2000 || year > 2099)
		year = 2026;

	int tz_off = 0;
	char tz_buf[32] = "";
	read_first_line("/roms/config/tz_offset", tz_buf, sizeof(tz_buf));
	if (tz_buf[0] != '\0') {
		tz_off = atoi(tz_buf);
		if (tz_off < -12) tz_off = -12;
		if (tz_off > 14) tz_off = 14;
	}

	int field = 0; /* 0=year, 1=mon, 2=day, 3=hour, 4=min, 5=tz_off */
	char status_msg[128] = "";
	bool status_ok = false;

	drain_inputs(fds, count);
	while (1) {
		int maxd = days_in_month(year, mon);
		if (day > maxd) day = maxd;
		if (day < 1) day = 1;

		time_t cur = time(NULL);
		struct tm cur_tm;
		gmtime_r(&cur, &cur_tm);

		int pad = center_pad(74);
		apply_theme(current_theme);
		printf("\033[2J\033[H\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n");
		print_pad(pad);
		printf("\033[1;37m                   IndigOS Date & Time  (Custom RTC)                      \033[0m\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n\n");

		print_pad(pad);
		printf("  \033[1;35mCurrent System Clock :\033[0m %04d-%02d-%02d   %02d:%02d:%02d\n\n",
		       cur_tm.tm_year + 1900, cur_tm.tm_mon + 1, cur_tm.tm_mday,
		       cur_tm.tm_hour, cur_tm.tm_min, cur_tm.tm_sec);

		print_pad(pad);
		printf("  \033[0;37mSet Custom Date / Time (Left/Right: Field, Up/Down: Change):\033[0m\n\n");

		char f_yr[16], f_mo[16], f_dy[16], f_hr[16], f_mn[16], f_tz[24];
		snprintf(f_yr, sizeof(f_yr), "%04d", year);
		snprintf(f_mo, sizeof(f_mo), "%02d", mon);
		snprintf(f_dy, sizeof(f_dy), "%02d", day);
		snprintf(f_hr, sizeof(f_hr), "%02d", hour);
		snprintf(f_mn, sizeof(f_mn), "%02d", min);
		snprintf(f_tz, sizeof(f_tz), "UTC%+d", tz_off);

		print_pad(pad);
		printf("     Year    Mon   Day       Hr    Min        Wi-Fi Offset\n");
		print_pad(pad);
		printf("    ");
		printf(field == 0 ? "\033[1;37;45m %s \033[0m" : " %s ", f_yr);
		printf(" - ");
		printf(field == 1 ? "\033[1;37;45m %s \033[0m" : " %s ", f_mo);
		printf(" - ");
		printf(field == 2 ? "\033[1;37;45m %s \033[0m" : " %s ", f_dy);
		printf("     ");
		printf(field == 3 ? "\033[1;37;45m %s \033[0m" : " %s ", f_hr);
		printf(" : ");
		printf(field == 4 ? "\033[1;37;45m %s \033[0m" : " %s ", f_mn);
		printf("       ");
		printf(field == 5 ? "\033[1;37;45m %-6s \033[0m" : " %-6s ", f_tz);
		printf("\n\n\n");

		print_pad(pad);
		printf("  \033[0;90m* Press A to save your custom clock to Linux + hardware RTC.\033[0m\n");
		print_pad(pad);
		printf("  \033[0;90m* Wi-Fi NEVER overwrites your clock automatically - press X anytime\033[0m\n");
		print_pad(pad);
		printf("  \033[0;90m  to snap back to real internet time using your Wi-Fi UTC Offset.\033[0m\n\n");

		if (status_msg[0] != '\0') {
			print_pad(pad);
			printf("  %s%s\033[0m\n\n", status_ok ? "\033[1;32m" : "\033[1;31m", status_msg);
		} else {
			printf("\n\n");
		}

		print_pad(pad);
		printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
		print_pad(pad);
		printf("\033[0;37m       A: Apply & Save       X: Sync via Wi-Fi (NTP)       B: Back        \033[0m\n");
		fflush(stdout);

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_BACK) {
			break;
		} else if (ev == EV_LEFT) {
			field = (field + 5) % 6;
		} else if (ev == EV_RIGHT) {
			field = (field + 1) % 6;
		} else if (ev == EV_UP || ev == EV_DOWN || ev == EV_L || ev == EV_R) {
			int step = (ev == EV_UP) ? 1 : (ev == EV_DOWN) ? -1 : (ev == EV_R) ? 5 : -5;
			if (field == 0) {
				year += step;
				if (year < 2000) year = 2099;
				if (year > 2099) year = 2000;
			} else if (field == 1) {
				mon += (step > 0) ? 1 : -1;
				if (mon < 1) mon = 12;
				if (mon > 12) mon = 1;
			} else if (field == 2) {
				int md = days_in_month(year, mon);
				day += step;
				if (day < 1) day = md;
				if (day > md) day = 1;
			} else if (field == 3) {
				hour = (hour + step + 240) % 24;
			} else if (field == 4) {
				min = (min + step + 600) % 60;
			} else if (field == 5) {
				tz_off += (step > 0) ? 1 : -1;
				if (tz_off < -12) tz_off = 14;
				if (tz_off > 14) tz_off = -12;
			}
			status_msg[0] = '\0';
		} else if (ev == EV_CONFIRM) {
			struct tm set_tm;
			memset(&set_tm, 0, sizeof(set_tm));
			set_tm.tm_year = year - 1900;
			set_tm.tm_mon  = mon - 1;
			set_tm.tm_mday = day;
			set_tm.tm_hour = hour;
			set_tm.tm_min  = min;
			set_tm.tm_sec  = 0;
			time_t epoch = timegm(&set_tm);

			char obuf[16];
			snprintf(obuf, sizeof(obuf), "%d\n", tz_off);
			write_text_file("/roms/config/tz_offset", obuf);

			if (epoch > 0 && apply_system_clock(epoch)) {
				snprintf(status_msg, sizeof(status_msg),
				         "Saved! Clock set to %04d-%02d-%02d %02d:%02d (RTC updated).",
				         year, mon, day, hour, min);
				status_ok = true;
			} else {
				snprintf(status_msg, sizeof(status_msg), "Failed to update system clock.");
				status_ok = false;
			}
		} else if (ev == EV_X) {
			print_pad(pad);
			printf("\n");
			print_pad(pad);
			printf("  \033[1;33mQuerying internet time (pool.ntp.org)...\033[0m\n");
			fflush(stdout);

			char obuf[16];
			snprintf(obuf, sizeof(obuf), "%d\n", tz_off);
			write_text_file("/roms/config/tz_offset", obuf);

			time_t utc = 0;
			if (fetch_sntp_utc(&utc)) {
				time_t local_ep = utc + (time_t)tz_off * 3600;
				if (apply_system_clock(local_ep)) {
					struct tm nt;
					gmtime_r(&local_ep, &nt);
					year = nt.tm_year + 1900;
					mon  = nt.tm_mon + 1;
					day  = nt.tm_mday;
					hour = nt.tm_hour;
					min  = nt.tm_min;
					snprintf(status_msg, sizeof(status_msg),
					         "Synced via Wi-Fi! %04d-%02d-%02d %02d:%02d (UTC%+d).",
					         year, mon, day, hour, min, tz_off);
					status_ok = true;
				} else {
					snprintf(status_msg, sizeof(status_msg), "NTP received, but clock write failed.");
					status_ok = false;
				}
			} else {
				snprintf(status_msg, sizeof(status_msg),
				         "Wi-Fi offline or NTP unreachable. Turn Wi-Fi ON first!");
				status_ok = false;
			}
			drain_inputs(fds, count);
		}
	}
}

static void run_settings_menu(int fds[MAX_INPUT_FDS], int count)
{
	int sel = 0;
	const int item_count = 11;
	bool dirty = false;

	drain_inputs(fds, count);
	while (1) {
		bool debug_on = (access("/roms/debug", F_OK) == 0);
		bool ram_on = read_retroarch_bool("memory_show");
		int pad = center_pad(74);

		time_t now_t = time(NULL);
		struct tm now_tm;
		gmtime_r(&now_t, &now_tm);

		apply_theme(current_theme);
		printf("\033[2J\033[H\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n");
		print_pad(pad);
		printf("\033[1;37m                   IndigOS Settings, Themes & System                      \033[0m\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n\n");

		char line0[96];
		char line1[96];
		char line2[96];
		char line3[96];
		char line4[96];
		char line5[96];
		snprintf(line0, sizeof(line0), "Accent Theme     : < %s >", THEMES[current_theme].name);
		snprintf(line1, sizeof(line1), "Boot Splash      : < %.38s >", SPLASHES[current_splash].name);
		snprintf(line2, sizeof(line2), "CPU Profile      : < %s >", CPU_PROFILES[current_cpu_profile].name);
		snprintf(line3, sizeof(line3), "Date & Time      : %04d-%02d-%02d  %02d:%02d  (A: Edit / Wi-Fi Sync)",
		         now_tm.tm_year + 1900, now_tm.tm_mon + 1, now_tm.tm_mday,
		         now_tm.tm_hour, now_tm.tm_min);
		if (sel == 4)
			snprintf(line4, sizeof(line4), "Debug Logging    : [%s]", debug_on ? "ON" : "OFF");
		else
			snprintf(line4, sizeof(line4), "Debug Logging    : %s[%s]\033[0m",
			         debug_on ? "\033[1;32m" : "\033[1;31m",
			         debug_on ? "ON" : "OFF");

		if (sel == 5)
			snprintf(line5, sizeof(line5), "Live RAM Overlay : [%s]", ram_on ? "ON" : "OFF");
		else
			snprintf(line5, sizeof(line5), "Live RAM Overlay : %s[%s]\033[0m",
			         ram_on ? "\033[1;32m" : "\033[1;31m",
			         ram_on ? "ON" : "OFF");

		const char *items[11] = {
			line0,
			line1,
			line2,
			line3,
			line4,
			line5,
			"Backup Saves & Configs  (/roms/backups/)",
			"Controls & Custom Splash Guide",
			"System Info  (Hardware & Cores)",
			"Button & Stick Tester",
			"Back to Launcher"
		};

		for (int i = 0; i < item_count; i++) {
			if (i == 6)
				printf("\n");
			print_pad(pad);
			if (i == sel)
				printf("  \033[1;37;45m > %-66s \033[0m\n", items[i]);
			else
				printf("     %s\n", items[i]);
		}

		printf("\n");
		print_pad(pad);
		printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
		print_pad(pad);
		if (sel == 1)
			printf("\033[0;37m       Left/Right: Switch Splash       A: Fullscreen Preview    B: Back   \033[0m\n");
		else
			printf("\033[0;37m            Left/Right or A: Select          B: Back to Launcher          \033[0m\n");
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
			write_text_file("/etc/indigos-theme", tbuf);
			dirty = true;
		} else if (sel == 1 && (ev == EV_LEFT || ev == EV_RIGHT)) {
			if (ev == EV_LEFT)
				current_splash = (current_splash + SPLASH_COUNT - 1) % SPLASH_COUNT;
			else
				current_splash = (current_splash + 1) % SPLASH_COUNT;
			char sbuf[40];
			snprintf(sbuf, sizeof(sbuf), "%s\n", SPLASHES[current_splash].id);
			write_text_file("/roms/config/splash", sbuf);
			write_text_file("/etc/indigos-splash", sbuf);
			dirty = true;
		} else if (sel == 1 && ev == EV_CONFIRM) {
			preview_current_splash(fds, count);
			drain_inputs(fds, count);
		} else if (sel == 2 && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			if (ev == EV_LEFT)
				current_cpu_profile = (current_cpu_profile + CPU_PROFILE_COUNT - 1) % CPU_PROFILE_COUNT;
			else
				current_cpu_profile = (current_cpu_profile + 1) % CPU_PROFILE_COUNT;
			apply_cpu_profile(current_cpu_profile);
			char cbuf[32];
			snprintf(cbuf, sizeof(cbuf), "%s\n", CPU_PROFILES[current_cpu_profile].id);
			write_text_file("/roms/config/cpu_profile", cbuf);
			dirty = true;
		} else if (sel == 3 && ev == EV_CONFIRM) {
			run_clock_screen(fds, count);
			drain_inputs(fds, count);
		} else if (sel == 4 && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			if (debug_on)
				unlink("/roms/debug");
			else
				write_text_file("/roms/debug", "1\n");
			dirty = true;
		} else if (sel == 5 && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			set_retroarch_bool("memory_show", !ram_on);
			set_retroarch_bool("menu_enable_widgets", !ram_on);
			dirty = true;
		} else if (sel == 6 && ev == EV_CONFIRM) {
			run_backup_screen(fds, count);
			drain_inputs(fds, count);
		} else if (sel == 7 && ev == EV_CONFIRM) {
			show_controls_guide(fds, count);
			drain_inputs(fds, count);
		} else if (sel == 8 && ev == EV_CONFIRM) {
			show_sysinfo(fds, count);
			drain_inputs(fds, count);
		} else if (sel == 9 && ev == EV_CONFIRM) {
			run_input_test(fds, count);
			drain_inputs(fds, count);
		} else if (sel == 10 && ev == EV_CONFIRM) {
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

/* ============================================================================
 * Built-In Minimal Game Browser + Favorites + Per-Game Core Picker
 * ============================================================================ */

typedef struct {
	const char *name;
	const char *dir;
	const char *exts;
	const char *cores[4];
} system_def_t;

static const system_def_t SYSTEMS[] = {
	{
		"Game Boy Advance", "/roms/GBA", ".gba|.zip",
		{ "/usr/lib/libretro/gpsp_libretro.so",
		  "/usr/lib/libretro/mgba_libretro.so",
		  "/usr/lib/libretro/vbam_libretro.so", NULL }
	},
	{
		"Game Boy Color", "/roms/GBC", ".gbc|.gb|.zip",
		{ "/usr/lib/libretro/gambatte_libretro.so",
		  "/usr/lib/libretro/sameboy_libretro.so", NULL, NULL }
	},
	{
		"Game Boy", "/roms/GB", ".gb|.gbc|.dmg|.zip",
		{ "/usr/lib/libretro/gambatte_libretro.so",
		  "/usr/lib/libretro/sameboy_libretro.so", NULL, NULL }
	},
	{
		"PlayStation 1", "/roms/PS1", ".chd|.cue|.pbp|.m3u|.iso|.img",
		{ "/usr/lib/libretro/swanstation_libretro.so",
		  "/usr/lib/libretro/pcsx_rearmed_libretro.so", NULL, NULL }
	},
	{
		"Nintendo 64", "/roms/N64", ".z64|.n64|.v64|.zip",
		{ "/usr/lib/libretro/parallel_n64_libretro.so",
		  "/usr/lib/libretro/mupen64plus_next_libretro.so", NULL, NULL }
	},
	{
		"Nintendo DS", "/roms/NDS", ".nds|.zip",
		{ "DRASTIC",
		  "/usr/lib/libretro/melonds_libretro.so",
		  "/usr/lib/libretro/desmume_libretro.so", NULL }
	},
	{
		"Super Nintendo (SNES)", "/roms/SNES", ".sfc|.smc|.swc|.fig|.zip",
		{ "/usr/lib/libretro/snes9x_libretro.so", NULL, NULL, NULL }
	},
	{
		"Nintendo (NES)", "/roms/NES", ".nes|.fds|.unf|.zip",
		{ "/usr/lib/libretro/fceumm_libretro.so", NULL, NULL, NULL }
	},
	{
		"Sega Genesis / GG / CD", "/roms/Genesis", ".md|.smd|.gen|.sms|.gg|.sg|.chd|.cue|.zip",
		{ "/usr/lib/libretro/genesis_plus_gx_libretro.so", NULL, NULL, NULL }
	},
	{
		"PC Engine / TG-16", "/roms/PCE", ".pce|.chd|.cue|.ccd|.iso|.zip",
		{ "/usr/lib/libretro/mednafen_pce_fast_libretro.so", NULL, NULL, NULL }
	},
	{
		"Sega Dreamcast", "/roms/Dreamcast", ".chd|.cdi|.gdi|.cue|.m3u",
		{ "/usr/lib/libretro/flycast_libretro.so", NULL, NULL, NULL }
	},
	{
		"PlayStation Portable (PSP)", "/roms/PSP", ".iso|.cso|.chd|.pbp",
		{ "/usr/lib/libretro/ppsspp_libretro.so", NULL, NULL, NULL }
	},
	{
		"GameCube (Experimental)", "/roms/GameCube", ".rvz|.iso|.gcz|.ciso|.gcm",
		{ "/usr/lib/libretro/dolphin_libretro.so", NULL, NULL, NULL }
	}
};

#define SYSTEM_COUNT ((int)(sizeof(SYSTEMS) / sizeof(SYSTEMS[0])))
#define MAX_BROWSE_ROMS 512

static bool find_drastic_bin(const char **bin_out, const char **dir_out)
{
	if (access("/roms/drastic/drastic", X_OK) == 0) {
		*bin_out = "/roms/drastic/drastic";
		*dir_out = "/roms/drastic";
		return true;
	}
	if (access("/opt/drastic/drastic", X_OK) == 0) {
		*bin_out = "/opt/drastic/drastic";
		*dir_out = "/opt/drastic";
		return true;
	}
	return false;
}

static bool ext_matches(const char *filename, const char *exts)
{
	const char *dot = strrchr(filename, '.');
	if (!dot)
		return false;
	const char *p = exts;
	while (*p) {
		const char *bar = strchr(p, '|');
		size_t len = bar ? (size_t)(bar - p) : strlen(p);
		if (strlen(dot) == len && strncasecmp(dot, p, len) == 0)
			return true;
		if (!bar)
			break;
		p = bar + 1;
	}
	return false;
}

static int detect_system_for_path(const char *rom_path)
{
	for (int i = 0; i < SYSTEM_COUNT; i++) {
		size_t dlen = strlen(SYSTEMS[i].dir);
		if (strncmp(rom_path, SYSTEMS[i].dir, dlen) == 0 && rom_path[dlen] == '/')
			return i;
	}
	return -1;
}

static void pretty_core_name(const char *core_path, char *out, size_t sz)
{
	if (strcmp(core_path, "DRASTIC") == 0) {
		snprintf(out, sz, "DraStic (Standalone)");
		return;
	}
	const char *base = strrchr(core_path, '/');
	base = base ? (base + 1) : core_path;
	if (strcmp(base, "gpsp_libretro.so") == 0) snprintf(out, sz, "gpSP (Fast-Forward)");
	else if (strcmp(base, "mgba_libretro.so") == 0) snprintf(out, sz, "mGBA (Accurate)");
	else if (strcmp(base, "vbam_libretro.so") == 0) snprintf(out, sz, "VBA-M");
	else if (strcmp(base, "gambatte_libretro.so") == 0) snprintf(out, sz, "Gambatte");
	else if (strcmp(base, "sameboy_libretro.so") == 0) snprintf(out, sz, "SameBoy");
	else if (strcmp(base, "swanstation_libretro.so") == 0) snprintf(out, sz, "SwanStation (GLES3)");
	else if (strcmp(base, "pcsx_rearmed_libretro.so") == 0) snprintf(out, sz, "PCSX-ReARMed (Fast-Forward)");
	else if (strcmp(base, "parallel_n64_libretro.so") == 0) snprintf(out, sz, "ParaLLEl N64 (Rice)");
	else if (strcmp(base, "mupen64plus_next_libretro.so") == 0) snprintf(out, sz, "Mupen64Plus-Next");
	else if (strcmp(base, "melonds_libretro.so") == 0) snprintf(out, sz, "melonDS");
	else if (strcmp(base, "desmume_libretro.so") == 0) snprintf(out, sz, "DeSmuME");
	else if (strcmp(base, "snes9x_libretro.so") == 0) snprintf(out, sz, "Snes9x");
	else if (strcmp(base, "fceumm_libretro.so") == 0) snprintf(out, sz, "FCEUmm");
	else if (strcmp(base, "genesis_plus_gx_libretro.so") == 0) snprintf(out, sz, "Genesis Plus GX");
	else if (strcmp(base, "mednafen_pce_fast_libretro.so") == 0) snprintf(out, sz, "Beetle PCE FAST");
	else if (strcmp(base, "flycast_libretro.so") == 0) snprintf(out, sz, "Flycast (Dreamcast GLES3)");
	else if (strcmp(base, "ppsspp_libretro.so") == 0) snprintf(out, sz, "PPSSPP (GLES3)");
	else if (strcmp(base, "dolphin_libretro.so") == 0) snprintf(out, sz, "Dolphin (Experimental)");
	else {
		snprintf(out, sz, "%s", base);
		char *suf = strstr(out, "_libretro.so");
		if (suf)
			*suf = '\0';
	}
}

static bool core_is_available(const char *core_path)
{
	if (strcmp(core_path, "DRASTIC") == 0) {
		const char *b = NULL, *d = NULL;
		return find_drastic_bin(&b, &d);
	}
	return access(core_path, R_OK) == 0;
}

static bool get_core_override(const char *rom_path, char *out, size_t sz)
{
	FILE *f = fopen("/roms/config/core_overrides.txt", "r");
	if (!f)
		return false;
	char line[800];
	size_t rlen = strlen(rom_path);
	bool found = false;
	while (fgets(line, sizeof(line), f)) {
		size_t n = strlen(line);
		while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
			line[--n] = '\0';
		if (strncmp(line, rom_path, rlen) == 0 && line[rlen] == '|') {
			const char *c = line + rlen + 1;
			if (core_is_available(c)) {
				snprintf(out, sz, "%s", c);
				found = true;
			}
			break;
		}
	}
	fclose(f);
	return found;
}

static void set_core_override(const char *rom_path, const char *core_path)
{
	const char *path = "/roms/config/core_overrides.txt";
	const char *tmp = "/roms/config/core_overrides.tmp";
	FILE *in = fopen(path, "r");
	FILE *out = fopen(tmp, "w");
	if (!out) {
		if (in) fclose(in);
		return;
	}
	size_t rlen = strlen(rom_path);
	if (in) {
		char line[800];
		while (fgets(line, sizeof(line), in)) {
			if (strncmp(line, rom_path, rlen) == 0 && line[rlen] == '|')
				continue;
			fputs(line, out);
		}
		fclose(in);
	}
	fprintf(out, "%s|%s\n", rom_path, core_path);
	fclose(out);
	rename(tmp, path);
	sync();
}

static void resolve_core_for_rom(int sys_idx, const char *rom_path, char *out, size_t sz)
{
	if (get_core_override(rom_path, out, sz))
		return;
	if (sys_idx < 0)
		sys_idx = detect_system_for_path(rom_path);
	if (sys_idx >= 0 && sys_idx < SYSTEM_COUNT) {
		for (int c = 0; c < 4 && SYSTEMS[sys_idx].cores[c]; c++) {
			if (core_is_available(SYSTEMS[sys_idx].cores[c])) {
				snprintf(out, sz, "%s", SYSTEMS[sys_idx].cores[c]);
				return;
			}
		}
	}
	out[0] = '\0';
}

static bool is_favorite(const char *rom_path)
{
	FILE *f = fopen("/roms/config/favorites.txt", "r");
	if (!f)
		return false;
	char line[600];
	bool found = false;
	while (fgets(line, sizeof(line), f)) {
		size_t n = strlen(line);
		while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
			line[--n] = '\0';
		if (strcmp(line, rom_path) == 0) {
			found = true;
			break;
		}
	}
	fclose(f);
	return found;
}

static void toggle_favorite(const char *rom_path)
{
	const char *path = "/roms/config/favorites.txt";
	const char *tmp = "/roms/config/favorites.tmp";
	bool existed = is_favorite(rom_path);
	FILE *in = fopen(path, "r");
	FILE *out = fopen(tmp, "w");
	if (!out) {
		if (in) fclose(in);
		return;
	}
	if (in) {
		char line[600];
		while (fgets(line, sizeof(line), in)) {
			size_t n = strlen(line);
			while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
				line[--n] = '\0';
			if (line[0] == '\0')
				continue;
			if (existed && strcmp(line, rom_path) == 0)
				continue;
			fprintf(out, "%s\n", line);
		}
		fclose(in);
	}
	if (!existed)
		fprintf(out, "%s\n", rom_path);
	fclose(out);
	rename(tmp, path);
	sync();
}

static int load_favorites_list(char *paths[MAX_BROWSE_ROMS])
{
	FILE *f = fopen("/roms/config/favorites.txt", "r");
	if (!f)
		return 0;
	int count = 0;
	char line[600];
	while (fgets(line, sizeof(line), f) && count < MAX_BROWSE_ROMS) {
		size_t n = strlen(line);
		while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
			line[--n] = '\0';
		if (line[0] != '\0' && access(line, R_OK) == 0)
			paths[count++] = strdup(line);
	}
	fclose(f);
	return count;
}

static int scan_system_roms(int sys_idx, char *paths[MAX_BROWSE_ROMS])
{
	DIR *d = opendir(SYSTEMS[sys_idx].dir);
	if (!d)
		return 0;
	char *names[MAX_BROWSE_ROMS];
	int n = 0;
	struct dirent *ent;
	while ((ent = readdir(d)) != NULL && n < MAX_BROWSE_ROMS) {
		if (ent->d_name[0] == '.')
			continue;
		if (ext_matches(ent->d_name, SYSTEMS[sys_idx].exts))
			names[n++] = strdup(ent->d_name);
	}
	closedir(d);

	for (int a = 0; a < n; a++) {
		for (int b = a + 1; b < n; b++) {
			if (strcasecmp(names[a], names[b]) > 0) {
				char *tmp = names[a];
				names[a] = names[b];
				names[b] = tmp;
			}
		}
	}

	for (int i = 0; i < n; i++) {
		char full[600];
		snprintf(full, sizeof(full), "%s/%s", SYSTEMS[sys_idx].dir, names[i]);
		paths[i] = strdup(full);
		free(names[i]);
	}
	return n;
}

static int count_system_roms(int sys_idx)
{
	DIR *d = opendir(SYSTEMS[sys_idx].dir);
	if (!d)
		return 0;
	int n = 0;
	struct dirent *ent;
	while ((ent = readdir(d)) != NULL) {
		if (ent->d_name[0] == '.')
			continue;
		if (ext_matches(ent->d_name, SYSTEMS[sys_idx].exts))
			n++;
	}
	closedir(d);
	return n;
}

static void launch_rom_with_core(int fds[MAX_INPUT_FDS], int *pcount,
                                 const char *rom_path, const char *core_path)
{
	if (!core_path || core_path[0] == '\0')
		return;

	char label[128];
	derive_label_from_path(rom_path, label, sizeof(label));
	char load_msg[64];
	snprintf(load_msg, sizeof(load_msg), "Loading %.24s...", label);

	if (strcmp(core_path, "DRASTIC") == 0) {
		const char *drastic_bin = NULL, *drastic_dir = NULL;
		if (!find_drastic_bin(&drastic_bin, &drastic_dir))
			return;
		char ds_info[700];
		snprintf(ds_info, sizeof(ds_info), "%s\n%s\n", rom_path, label);
		write_text_file("/roms/config/last_drastic.txt", ds_info);
		write_text_file("/roms/config/last_engine", "drastic\n");

		close_input_devices(fds, *pcount);
		setenv("SDL_VIDEODRIVER", "kmsdrm", 1);
		setenv("SDL_AUDIODRIVER", "dummy", 1);
		setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "0x1209/0x3500", 1);
		const char *args[3] = { drastic_bin, rom_path, NULL };
		run_child(args, drastic_dir, load_msg, "/roms/drastic.log");
		*pcount = open_input_devices(fds);
		drain_inputs(fds, *pcount);
	} else {
		write_text_file("/roms/config/last_engine", "retroarch\n");
		close_input_devices(fds, *pcount);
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
		args[n++] = core_path;
		args[n++] = rom_path;
		args[n] = NULL;
		run_child(args, "/roms", load_msg, NULL);
		*pcount = open_input_devices(fds);
		drain_inputs(fds, *pcount);
	}
}

static bool pick_any_installed_core(int fds[MAX_INPUT_FDS], int count,
                                    const char *game_label, char *chosen_out, size_t sz)
{
	char *cores[128];
	int ncores = 0;
	DIR *d = opendir("/usr/lib/libretro");
	if (d) {
		struct dirent *ent;
		while ((ent = readdir(d)) != NULL && ncores < 128) {
			size_t len = strlen(ent->d_name);
			if (len > 3 && strcmp(ent->d_name + len - 3, ".so") == 0) {
				char full[256];
				snprintf(full, sizeof(full), "/usr/lib/libretro/%s", ent->d_name);
				cores[ncores++] = strdup(full);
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

	bool picked = false;
	if (ncores > 0) {
		int sel = 0;
		const int vis = 15;
		drain_inputs(fds, count);
		while (1) {
			int pad = center_pad(74);
			apply_theme(current_theme);
			printf("\033[2J\033[H\n");
			print_pad(pad);
			printf("\033[1;35m==========================================================================\033[0m\n");
			print_pad(pad);
			printf("\033[1;37m  All Installed Cores - %-48.48s  \033[0m\n", game_label);
			print_pad(pad);
			printf("\033[1;35m==========================================================================\033[0m\n\n");

			int start = (sel >= vis) ? sel - (vis - 1) : 0;
			int end = (start + vis < ncores) ? start + vis : ncores;
			for (int i = start; i < end; i++) {
				char cname[80];
				pretty_core_name(cores[i], cname, sizeof(cname));
				print_pad(pad);
				if (i == sel)
					printf("  \033[1;37;45m > %-66.66s \033[0m\n", cname);
				else
					printf("     %.66s\n", cname);
			}
			for (int i = end - start; i < vis; i++)
				printf("\n");

			printf("\n");
			print_pad(pad);
			printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
			print_pad(pad);
			printf("\033[0;37m           A: Save Core & Launch           B: Cancel                      \033[0m\n");
			fflush(stdout);

			nav_event_t ev = wait_nav_event(fds, count);
			if (ev == EV_UP)
				sel = (sel + ncores - 1) % ncores;
			else if (ev == EV_DOWN)
				sel = (sel + 1) % ncores;
			else if (ev == EV_BACK)
				break;
			else if (ev == EV_CONFIRM) {
				snprintf(chosen_out, sz, "%s", cores[sel]);
				picked = true;
				break;
			}
		}
	}
	for (int i = 0; i < ncores; i++)
		free(cores[i]);
	return picked;
}

static bool pick_core_for_game(int fds[MAX_INPUT_FDS], int count,
                               int sys_idx, const char *rom_path,
                               const char *cur_core, char *chosen_out, size_t sz)
{
	const char *opts[6];
	int nopts = 0;

	if (sys_idx < 0)
		sys_idx = detect_system_for_path(rom_path);

	if (sys_idx >= 0 && sys_idx < SYSTEM_COUNT) {
		for (int c = 0; c < 4 && SYSTEMS[sys_idx].cores[c]; c++) {
			if (core_is_available(SYSTEMS[sys_idx].cores[c]))
				opts[nopts++] = SYSTEMS[sys_idx].cores[c];
		}
	}
	/* Last option always opens full list (including Online Core Downloader cores!) */
	opts[nopts++] = "__ALL__";

	char game_label[128];
	derive_label_from_path(rom_path, game_label, sizeof(game_label));

	int sel = 0;
	for (int i = 0; i < nopts - 1; i++) {
		if (cur_core && strcmp(opts[i], cur_core) == 0) {
			sel = i;
			break;
		}
	}

	drain_inputs(fds, count);
	while (1) {
		int pad = center_pad(74);
		apply_theme(current_theme);
		printf("\033[2J\033[H\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n");
		print_pad(pad);
		printf("\033[1;37m  Choose Core  -  %-54.54s  \033[0m\n", game_label);
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n\n");

		for (int i = 0; i < nopts; i++) {
			char line[112];
			if (strcmp(opts[i], "__ALL__") == 0) {
				snprintf(line, sizeof(line), "Browse All Installed Cores...");
			} else {
				char cname[72];
				pretty_core_name(opts[i], cname, sizeof(cname));
				bool is_cur = (cur_core && strcmp(opts[i], cur_core) == 0);
				if (is_cur)
					snprintf(line, sizeof(line), "%s  [Current]", cname);
				else
					snprintf(line, sizeof(line), "%s", cname);
			}
			print_pad(pad);
			if (i == sel)
				printf("  \033[1;37;45m > %-66.66s \033[0m\n\n", line);
			else
				printf("     %.66s\n\n", line);
		}

		printf("\n");
		print_pad(pad);
		printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
		print_pad(pad);
		printf("\033[0;37m  Your choice is remembered for this game next time you press A!          \033[0m\n");
		print_pad(pad);
		printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n\n");
		print_pad(pad);
		printf("\033[0;37m           A: Save Core & Launch           B: Cancel                      \033[0m\n");
		fflush(stdout);

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_UP) {
			sel = (sel + nopts - 1) % nopts;
		} else if (ev == EV_DOWN) {
			sel = (sel + 1) % nopts;
		} else if (ev == EV_BACK) {
			return false;
		} else if (ev == EV_CONFIRM) {
			if (strcmp(opts[sel], "__ALL__") == 0) {
				if (pick_any_installed_core(fds, count, game_label, chosen_out, sz)) {
					set_core_override(rom_path, chosen_out);
					return true;
				}
			} else {
				snprintf(chosen_out, sz, "%s", opts[sel]);
				set_core_override(rom_path, chosen_out);
				return true;
			}
		}
	}
}

static void browse_rom_list(int fds[MAX_INPUT_FDS], int *pcount,
                            const char *title, int sys_idx, bool is_fav_view)
{
	char *paths[MAX_BROWSE_ROMS];
	int nroms = is_fav_view ? load_favorites_list(paths) : scan_system_roms(sys_idx, paths);

	if (nroms == 0) {
		int pad = center_pad(74);
		apply_theme(current_theme);
		printf("\033[2J\033[H\n\n");
		print_pad(pad);
		printf("\033[1;33mNo games found in %s yet.\033[0m\n\n", title);
		if (is_fav_view) {
			print_pad(pad);
			printf("Press Y on any game in a system folder to add it to Favorites!\n");
		}
		wait_any_button(fds, *pcount);
		return;
	}

	int sel = 0;
	const int vis = 15;
	drain_inputs(fds, *pcount);

	while (nroms > 0) {
		if (sel >= nroms)
			sel = nroms - 1;
		int pad = center_pad(74);
		apply_theme(current_theme);
		printf("\033[2J\033[H\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n");
		print_pad(pad);
		printf("\033[1;37m  %-54.54s  (%3d games)   \033[0m\n", title, nroms);
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n\n");

		int start = (sel >= vis) ? sel - (vis - 1) : 0;
		int end = (start + vis < nroms) ? start + vis : nroms;
		for (int i = start; i < end; i++) {
			char label[128];
			derive_label_from_path(paths[i], label, sizeof(label));
			bool fav = is_favorite(paths[i]);
			print_pad(pad);
			if (i == sel) {
				char row[140];
				snprintf(row, sizeof(row), "%s%.63s", fav ? "* " : "  ", label);
				printf("  \033[1;37;45m > %-66.66s \033[0m\n", row);
			} else {
				if (fav)
					printf("     \033[1;33m*\033[0m %.63s\n", label);
				else
					printf("       %.63s\n", label);
			}
		}
		for (int i = end - start; i < vis; i++)
			printf("\n");

		char cur_core[256] = "";
		char cname[72] = "Unknown";
		resolve_core_for_rom(sys_idx, paths[sel], cur_core, sizeof(cur_core));
		if (cur_core[0])
			pretty_core_name(cur_core, cname, sizeof(cname));

		printf("\n");
		print_pad(pad);
		printf("  \033[1;35mCore:\033[0m %-40.40s  \033[0;90m(%d/%d  L1/R1: Page)\033[0m\n",
		       cname, sel + 1, nroms);
		print_pad(pad);
		printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
		print_pad(pad);
		printf("\033[0;37m     A: Play       X: Choose Core       Y: Favorite       B: Back         \033[0m\n");
		fflush(stdout);

		nav_event_t ev = wait_nav_event(fds, *pcount);
		if (ev == EV_UP) {
			sel = (sel + nroms - 1) % nroms;
		} else if (ev == EV_DOWN) {
			sel = (sel + 1) % nroms;
		} else if (ev == EV_L) {
			sel = (sel >= vis) ? (sel - vis) : 0;
		} else if (ev == EV_R) {
			sel = (sel + vis < nroms) ? (sel + vis) : (nroms - 1);
		} else if (ev == EV_BACK) {
			break;
		} else if (ev == EV_Y) {
			toggle_favorite(paths[sel]);
			if (is_fav_view) {
				/* Reload favorites list since user may have unfavorited it */
				for (int i = 0; i < nroms; i++)
					free(paths[i]);
				nroms = load_favorites_list(paths);
			}
		} else if (ev == EV_X) {
			char chosen[256] = "";
			if (pick_core_for_game(fds, *pcount, sys_idx, paths[sel], cur_core, chosen, sizeof(chosen))) {
				launch_rom_with_core(fds, pcount, paths[sel], chosen);
			}
		} else if (ev == EV_CONFIRM) {
			if (cur_core[0])
				launch_rom_with_core(fds, pcount, paths[sel], cur_core);
		}
	}

	for (int i = 0; i < nroms; i++)
		free(paths[i]);
}

static void run_game_browser(int fds[MAX_INPUT_FDS], int *pcount)
{
	int sel = 0;
	drain_inputs(fds, *pcount);

	while (1) {
		/* Entry 0 is always Favorites; followed by every non-empty system */
		int sys_map[SYSTEM_COUNT + 1];
		int sys_counts[SYSTEM_COUNT + 1];
		int nitems = 0;

		char *tmp_favs[MAX_BROWSE_ROMS];
		int nfavs = load_favorites_list(tmp_favs);
		for (int i = 0; i < nfavs; i++)
			free(tmp_favs[i]);

		sys_map[nitems] = -1; /* Favorites */
		sys_counts[nitems] = nfavs;
		nitems++;

		for (int i = 0; i < SYSTEM_COUNT; i++) {
			int c = count_system_roms(i);
			if (c > 0) {
				sys_map[nitems] = i;
				sys_counts[nitems] = c;
				nitems++;
			}
		}

		if (sel >= nitems)
			sel = 0;

		int pad = center_pad(74);
		apply_theme(current_theme);
		printf("\033[2J\033[H\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n");
		print_pad(pad);
		printf("\033[1;37m                   IndigOS Game Browser  -  Systems                       \033[0m\n");
		print_pad(pad);
		printf("\033[1;35m==========================================================================\033[0m\n\n");

		const int vis = 15;
		int start = (sel >= vis) ? sel - (vis - 1) : 0;
		int end = (start + vis < nitems) ? start + vis : nitems;
		for (int i = start; i < end; i++) {
			char row[112];
			if (sys_map[i] == -1) {
				snprintf(row, sizeof(row), "* Favorites                                            (%3d)",
				         sys_counts[i]);
			} else {
				snprintf(row, sizeof(row), "%-54.54s (%3d)",
				         SYSTEMS[sys_map[i]].name, sys_counts[i]);
			}
			print_pad(pad);
			if (i == sel)
				printf("  \033[1;37;45m > %-66.66s \033[0m\n", row);
			else if (sys_map[i] == -1)
				printf("     \033[1;33m%s\033[0m\n", row);
			else
				printf("     %s\n", row);
		}
		for (int i = end - start; i < vis; i++)
			printf("\n");

		if (nitems == 1) {
			print_pad(pad);
			printf("  \033[0;90mCopy ROMs into /roms/GBA, /roms/PS1, /roms/SNES, etc. to browse!\033[0m\n");
		} else {
			printf("\n");
		}
		print_pad(pad);
		printf("\033[0;90m--------------------------------------------------------------------------\033[0m\n");
		print_pad(pad);
		printf("\033[0;37m        D-Pad: Move          A: Open System          B: Back              \033[0m\n");
		fflush(stdout);

		nav_event_t ev = wait_nav_event(fds, *pcount);
		if (ev == EV_UP) {
			sel = (sel + nitems - 1) % nitems;
		} else if (ev == EV_DOWN) {
			sel = (sel + 1) % nitems;
		} else if (ev == EV_BACK) {
			break;
		} else if (ev == EV_CONFIRM) {
			if (sys_map[sel] == -1)
				browse_rom_list(fds, pcount, "Favorites", -1, true);
			else
				browse_rom_list(fds, pcount, SYSTEMS[sys_map[sel]].name, sys_map[sel], false);
		}
	}
}

int main(void)
{
	signal(SIGINT, SIG_IGN);
	atexit(restore_term);
	setup_term();
	load_saved_theme();
	apply_cpu_profile(current_cpu_profile);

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
	int resume_idx = 0;
	last_game_t recent[MAX_RECENT];
	int nrecent = load_recent_games(recent);

	while (1) {
		if (resume_idx >= nrecent)
			resume_idx = 0;
		draw_menu(selected, recent, nrecent, resume_idx);
		nav_event_t ev = wait_nav_event(fds, count);

		if (ev == EV_UP) {
			selected = (selected + ACTION_COUNT - 1) % ACTION_COUNT;
		} else if (ev == EV_DOWN) {
			selected = (selected + 1) % ACTION_COUNT;
		} else if (selected == ACTION_RESUME && nrecent > 1 && ev == EV_LEFT) {
			resume_idx = (resume_idx + nrecent - 1) % nrecent;
		} else if (selected == ACTION_RESUME && nrecent > 1 && ev == EV_RIGHT) {
			resume_idx = (resume_idx + 1) % nrecent;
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

				nrecent = load_recent_games(recent);
				resume_idx = 0;
				count = open_input_devices(fds);
				drain_inputs(fds, count);
				break;
			}
			case ACTION_RESUME: {
				if (nrecent <= 0) {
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
				last_game_t lg = recent[resume_idx];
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
						write_text_file("/roms/config/last_engine", "drastic\n");
						close_input_devices(fds, count);
						setenv("SDL_VIDEODRIVER", "kmsdrm", 1);
						setenv("SDL_AUDIODRIVER", "dummy", 1);
						setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "0x1209/0x3500", 1);
						const char *args[3] = { drastic_bin, lg.rom_path, NULL };
						run_child(args, drastic_dir, "Resuming NDS game... :)", "/roms/drastic.log");
						nrecent = load_recent_games(recent);
						resume_idx = 0;
						count = open_input_devices(fds);
						drain_inputs(fds, count);
					}
				} else {
					write_text_file("/roms/config/last_engine", "retroarch\n");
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
					nrecent = load_recent_games(recent);
					resume_idx = 0;
					count = open_input_devices(fds);
					drain_inputs(fds, count);
				}
				break;
			}
			case ACTION_BROWSE:
				run_game_browser(fds, &count);
				nrecent = load_recent_games(recent);
				resume_idx = 0;
				drain_inputs(fds, count);
				break;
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
						nrecent = load_recent_games(recent);
						resume_idx = 0;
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
