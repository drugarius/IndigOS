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
#include "fb_ui.h"

static int g_total_roms_cached = -1;
static int count_all_roms(void);

#define INDIGOS_VERSION "v2.1"
#define MAX_INPUT_FDS 16
#define MAX_RECENT 5

typedef enum {
	ACTION_RETROARCH = 0,
	ACTION_RESUME,
	ACTION_BROWSE,
	ACTION_DRASTIC,
	ACTION_WIFI,
	ACTION_SETTINGS,
	ACTION_POWER,
	ACTION_COUNT
} menu_action_t;

static const char *MENU_LABELS[ACTION_COUNT] = {
	"RetroArch  -  Ready Player 1",
	"Resume Last Game",
	"Browse Games  (Favorites & Systems)",
	"DraStic    (Nintendo DS - Standalone)",
	"Wi-Fi & SSH/SFTP",
	"Settings, Themes & System",
	"Power  (Reboot / Power Off)"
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

typedef struct {
	const char *id;
	const char *name;
} ui_scale_t;

static const ui_scale_t UI_SCALES[] = {
	{ "compact",  "Compact" },
	{ "standard", "Standard (Default)" },
	{ "large",    "Large" }
};

#define UI_SCALE_COUNT ((int)(sizeof(UI_SCALES) / sizeof(UI_SCALES[0])))
static int current_ui_scale = 1; /* Standard */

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
	EV_SELECT,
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
	fb_ui_close();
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

	char sc[32] = "";
	read_first_line("/roms/config/ui_scale", sc, sizeof(sc));
	current_ui_scale = 1; /* Standard default */
	for (int i = 0; i < UI_SCALE_COUNT; i++) {
		if (strcmp(sc, UI_SCALES[i].id) == 0) {
			current_ui_scale = i;
			break;
		}
	}
	fb_ui_set_font_preset(current_ui_scale);

	char c12[16] = "";
	read_first_line("/roms/config/clock_12h", c12, sizeof(c12));
	fb_ui_set_clock_12h(c12[0] == '1');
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

static void set_retroarch_str(const char *key, const char *val)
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
				fprintf(out, "%s = \"%s\"\n", key, val);
				replaced = true;
			} else {
				fputs(line, out);
			}
		}
		fclose(in);
	}
	if (!replaced)
		fprintf(out, "%s = \"%s\"\n", key, val);
	fclose(out);
	rename(tmp, path);
}

static void set_retroarch_bool(const char *key, bool val)
{
	set_retroarch_str(key, val ? "true" : "false");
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
	time_t prev_min = time(NULL) / 60;

	while (1) {
		int r = poll(pfds, nfds, 75);

		/* Check live Volume / Brightness slider updates, OSD auto-hide, and minute tick */
		char cur_vol[16] = "";
		char cur_bri[16] = "";
		read_first_line("/tmp/rg35xx-vol", cur_vol, sizeof(cur_vol));
		read_first_line("/tmp/rg35xx-bright", cur_bri, sizeof(cur_bri));
		if (cur_vol[0] != '\0' && strcmp(cur_vol, prev_vol) != 0) {
			fb_ui_trigger_osd(1, atoi(cur_vol), current_theme);
			return EV_REFRESH;
		}
		if (cur_bri[0] != '\0' && strcmp(cur_bri, prev_bri) != 0) {
			fb_ui_trigger_osd(2, atoi(cur_bri), current_theme);
			return EV_REFRESH;
		}
		if (fb_ui_check_osd_expired())
			return EV_REFRESH;
		time_t cur_min = time(NULL) / 60;
		if (cur_min != prev_min)
			return EV_REFRESH;

		if (r <= 0)
			continue;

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
					case BTN_SELECT:
						return EV_SELECT;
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

static int read_ram_used_mb(void)
{
	FILE *f = fopen("/proc/meminfo", "r");
	if (!f) return 0;
	long mem_total = 0, mem_avail = 0;
	char line[128];
	while (fgets(line, sizeof(line), f)) {
		if (strncmp(line, "MemTotal:", 9) == 0)
			sscanf(line + 9, "%ld", &mem_total);
		else if (strncmp(line, "MemAvailable:", 13) == 0)
			sscanf(line + 13, "%ld", &mem_avail);
	}
	fclose(f);
	if (mem_total <= 0) return 0;
	long used = (mem_total - mem_avail) / 1024;
	return used > 0 ? (int)used : 0;
}

static void read_bat_info(int *pct_out, bool *charging_out)
{
	char bat_cap[32] = "";
	char bat_stat[32] = "";
	read_first_line("/sys/class/power_supply/battery/capacity", bat_cap, sizeof(bat_cap));
	if (bat_cap[0] == '\0')
		read_first_line("/sys/class/power_supply/axp20x-battery/capacity", bat_cap, sizeof(bat_cap));
	read_first_line("/sys/class/power_supply/battery/status", bat_stat, sizeof(bat_stat));
	if (bat_stat[0] == '\0')
		read_first_line("/sys/class/power_supply/axp20x-battery/status", bat_stat, sizeof(bat_stat));

	*pct_out = (bat_cap[0] != '\0') ? atoi(bat_cap) : -1;
	*charging_out = (strcasecmp(bat_stat, "Charging") == 0);
}

static void draw_vol_bri_right(const ui_palette_t *pal)
{
	char vol_buf[16] = "84";
	read_first_line("/tmp/rg35xx-vol", vol_buf, sizeof(vol_buf));
	if (vol_buf[0] == '\0') strcpy(vol_buf, "84");

	char bri_buf[16] = "--";
	read_first_line("/tmp/rg35xx-bright", bri_buf, sizeof(bri_buf));
	if (bri_buf[0] == '\0') strcpy(bri_buf, "--");

	char s[48];
	snprintf(s, sizeof(s), "Vol %s%%   |   Bri %s%%", vol_buf, bri_buf);
	int w = fb_measure_text(UI_FONT_BADGE, s);
	fb_draw_text(UI_FONT_BADGE, g_ui.w - 18 - w, g_ui.h - 29, s, pal->txt_dim);
}

static void wait_any_key_silent(int fds[MAX_INPUT_FDS], int count)
{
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

static void show_ui_notice(int fds[MAX_INPUT_FDS], int count,
                           const char *title, const char *line1, const char *line2)
{
	if (!fb_ui_open()) {
		printf("\033[2J\033[H\n\n  %s\n  %s\n  %s\n", title, line1, line2 ? line2 : "");
		fflush(stdout);
		wait_any_key_silent(fds, count);
		return;
	}
	ui_palette_t pal = ui_palette_for_theme(current_theme);
	int bat_pct = -1;
	bool chg = false;
	read_bat_info(&bat_pct, &chg);

	fb_clear(pal.bg);
	fb_draw_top_bar("IndigOS", title, &pal, read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

	int cw = 520, ch = 170;
	int cx = (g_ui.w - cw) / 2, cy = (g_ui.h - ch) / 2;
	fb_draw_rounded_box(cx, cy, cw, ch, 14, pal.bar_bg, true, pal.accent, 2);

	int w1 = fb_measure_text(UI_FONT_ITEM_B, line1);
	fb_draw_text(UI_FONT_ITEM_B, cx + (cw - w1) / 2, cy + 42, line1, pal.gold);
	if (line2 && line2[0] != '\0') {
		int w2 = fb_measure_text(UI_FONT_SUB, line2);
		fb_draw_text(UI_FONT_SUB, cx + (cw - w2) / 2, cy + 84, line2, pal.txt_dim);
	}
	const char *hint = "Press any button to continue";
	int w3 = fb_measure_text(UI_FONT_SUB, hint);
	fb_draw_text(UI_FONT_SUB, cx + (cw - w3) / 2, cy + 126, hint, pal.acc_soft);

	fb_draw_bottom_bar_bg(&pal);
	fb_draw_keycap(18, g_ui.h - 33, "B", "Back", &pal);
	draw_vol_bri_right(&pal);
	fb_ui_present();

	wait_any_key_silent(fds, count);
}

#include "minigames.h"

static void draw_menu(int selected, const last_game_t *recent, int nrecent, int resume_idx)
{
	if (fb_ui_open()) {
		ui_palette_t pal = ui_palette_for_theme(current_theme);
		int bat_pct = -1;
		bool chg = false;
		read_bat_info(&bat_pct, &chg);
		bool show_ram = read_retroarch_bool("memory_show");

		char wifi_state[16] = "";
		read_first_line("/sys/class/net/wlan0/operstate", wifi_state, sizeof(wifi_state));
		bool wifi_on = (strcmp(wifi_state, "up") == 0);

		if (g_total_roms_cached < 0)
			g_total_roms_cached = count_all_roms();

		fb_clear(pal.bg);
		fb_draw_top_bar("IndigOS", INDIGOS_VERSION, &pal, show_ram, read_ram_used_mb(), bat_pct, chg);

		int y0 = 68;
		int row_h = 48;
		for (int i = 0; i < ACTION_COUNT; i++) {
			int ry = y0 + i * (row_h + 4);
			char title[64] = "";
			char sub[160] = "";
			char badge[24] = "";
			int tone = 0;

			switch (i) {
			case ACTION_RETROARCH:
				snprintf(title, sizeof(title), "RetroArch");
				snprintf(sub, sizeof(sub), "Ready Player 1");
				break;
			case ACTION_RESUME:
				if (nrecent > 0) {
					int idx = (resume_idx >= 0 && resume_idx < nrecent) ? resume_idx : 0;
					const last_game_t *g = &recent[idx];
					if (nrecent > 1) {
						snprintf(title, sizeof(title), "Resume (%d/%d)", idx + 1, nrecent);
						if (g->is_drastic)
							snprintf(sub, sizeof(sub), "< [NDS] %s >", g->label);
						else
							snprintf(sub, sizeof(sub), "< %s >", g->label);
						snprintf(badge, sizeof(badge), "L/R");
						tone = 1;
					} else {
						snprintf(title, sizeof(title), "Resume");
						if (g->is_drastic)
							snprintf(sub, sizeof(sub), "[NDS] %s", g->label);
						else
							snprintf(sub, sizeof(sub), "%s", g->label);
					}
				} else {
					snprintf(title, sizeof(title), "Resume Last Game");
					snprintf(sub, sizeof(sub), "No recent game yet");
				}
				break;
			case ACTION_BROWSE:
				snprintf(title, sizeof(title), "Browse Games");
				snprintf(sub, sizeof(sub), "Favorites, Systems & IndigOS Games");
				if (g_total_roms_cached > 0) {
					snprintf(badge, sizeof(badge), "%d", g_total_roms_cached);
					tone = 1;
				}
				break;
			case ACTION_DRASTIC:
				snprintf(title, sizeof(title), "DraStic");
				snprintf(sub, sizeof(sub), "Nintendo DS Standalone");
				break;
			case ACTION_WIFI:
				snprintf(title, sizeof(title), "Wi-Fi & SSH/SFTP");
				snprintf(sub, sizeof(sub), "Wireless file transfer");
				snprintf(badge, sizeof(badge), "%s", wifi_on ? "ON" : "OFF");
				tone = wifi_on ? 2 : 0;
				break;
			case ACTION_SETTINGS:
				snprintf(title, sizeof(title), "Settings, Themes & System");
				snprintf(sub, sizeof(sub), "Splashes, CPU, Clock, Backups");
				break;
			case ACTION_POWER:
				snprintf(title, sizeof(title), "Power");
				snprintf(sub, sizeof(sub), "Reboot or power off");
				break;
			}

			fb_draw_menu_row(ry, row_h, (i == selected), title, sub, badge, tone, false, &pal);
		}

		fb_draw_bottom_bar_bg(&pal);
		int kx = 18;
		kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Launch", &pal);
		if (selected == ACTION_RESUME && nrecent > 1)
			fb_draw_keycap(kx, g_ui.h - 33, "L/R", "Switch Game", &pal);
		draw_vol_bri_right(&pal);

		fb_ui_present();
		return;
	}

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

static void draw_loading_screen(const char *label)
{
	if (fb_ui_open()) {
		ui_palette_t pal = ui_palette_for_theme(current_theme);
		fb_clear(pal.bg);

		int cw = 480, ch = 264;
		int cx = (g_ui.w - cw) / 2, cy = (g_ui.h - ch) / 2;
		fb_draw_rounded_box(cx, cy, cw, ch, 18, pal.bar_bg, true, pal.accent, 2);

		/* Use big theme-tinted RetroArch Space Invader logo when launching RetroArch / games;
		 * use 3x crisp pixel IndigOS handheld logo for Reboot / Power Off / DraStic! */
		bool use_indigos_icon = (strstr(label, "Reboot") || strstr(label, "Power") ||
		                         strstr(label, "DraStic") || strstr(label, "NDS") ||
		                         strstr(label, "Port"));
		if (!use_indigos_icon && g_ui.ra_rgba) {
			fb_draw_retroarch_logo(cx + cw / 2, cy + 84, 128, pal.acc_soft);
		} else if (g_ui.icon_rgba) {
			int sc = 3;
			fb_draw_icon_scaled(cx + (cw - g_ui.icon_w * sc) / 2, cy + 48, sc);
		}

		int tw = fb_measure_text(UI_FONT_TITLE, label);
		if (tw > cw - 36) {
			int fw = fb_measure_text(UI_FONT_ITEM_B, label);
			if (fw > cw - 36)
				fb_draw_text_ellipsis(UI_FONT_ITEM_B, cx + 18, cy + 162, cw - 36, label, pal.txt);
			else
				fb_draw_text(UI_FONT_ITEM_B, cx + (cw - fw) / 2, cy + 162, label, pal.txt);
		} else {
			fb_draw_text(UI_FONT_TITLE, cx + (cw - tw) / 2, cy + 158, label, pal.txt);
		}

		const char *sub = "Please wait a few seconds...";
		int sw = fb_measure_text(UI_FONT_SUB, sub);
		fb_draw_text(UI_FONT_SUB, cx + (cw - sw) / 2, cy + 206, sub, pal.txt_dim);

		fb_ui_present();
		usleep(200000);
		fb_ui_close();
		return;
	}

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

static void render_wifi_card(const char *status_badge, int badge_tone,
                             const char *headline, char lines[][96], int nlines,
                             bool waiting_key)
{
	if (!fb_ui_open())
		return;
	ui_palette_t pal = ui_palette_for_theme(current_theme);
	int bat_pct = -1;
	bool chg = false;
	read_bat_info(&bat_pct, &chg);

	fb_clear(pal.bg);
	fb_draw_top_bar("Wi-Fi & SSH/SFTP", "Manager", &pal,
	                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

	int cx = 24, cy = 72, cw = g_ui.w - 48, ch = g_ui.h - 130;
	fb_draw_rounded_box(cx, cy, cw, ch, 14, pal.bar_bg, true, pal.accent, 2);

	/* Header inside card */
	fb_draw_text(UI_FONT_ITEM_B, cx + 22, cy + 18, headline, pal.txt);
	int bw = fb_measure_text(UI_FONT_BADGE, status_badge) + 20;
	if (bw < 54) bw = 54;
	int bx = cx + cw - 20 - bw;
	uint32_t btxt = (badge_tone == 2) ? pal.green : (badge_tone == 3 ? pal.red : pal.gold);
	fb_draw_rounded_box(bx, cy + 16, bw, 26, 10, pal.pill_bg, true, pal.border, 1);
	int btx = bx + (bw - fb_measure_text(UI_FONT_BADGE, status_badge)) / 2;
	fb_draw_text(UI_FONT_BADGE, btx, cy + 21, status_badge, btxt);

	fb_fill_rect(cx + 18, cy + 54, cw - 36, 1, pal.border);

	int ly = cy + 68;
	int max_vis = (ch - 82) / 24;
	int start = (nlines > max_vis) ? (nlines - max_vis) : 0;
	for (int i = start; i < nlines; i++) {
		uint32_t col = pal.txt_dim;
		ui_font_id_t fid = UI_FONT_SUB;
		if (strstr(lines[i], "IP Address") || strstr(lines[i], "SSH") ||
		    strstr(lines[i], "SFTP") || strstr(lines[i], "Password")) {
			col = pal.acc_soft;
			fid = UI_FONT_BADGE;
		} else if (strstr(lines[i], "are ON!") || strstr(lines[i], "are OFF")) {
			col = pal.green;
			fid = UI_FONT_ITEM_B;
		} else if (strstr(lines[i], "ERROR") || strstr(lines[i], "Could not") ||
		           strstr(lines[i], "Please edit")) {
			col = pal.gold;
		}
		fb_draw_text_ellipsis(fid, cx + 22, ly, cw - 44, lines[i], col);
		ly += 24;
	}

	fb_draw_bottom_bar_bg(&pal);
	if (waiting_key)
		fb_draw_keycap(18, g_ui.h - 33, "ANY", "Return to Launcher", &pal);
	else
		fb_draw_text(UI_FONT_SUB, 20, g_ui.h - 29, "Please wait...", pal.gold);
	draw_vol_bri_right(&pal);
	fb_ui_present();
}

static void toggle_wifi_ssh(int fds[MAX_INPUT_FDS], int count)
{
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

	bool turning_off = (strncmp(status, "ON", 2) == 0);
	char lines[16][96];
	int nlines = 0;

	if (turning_off) {
		snprintf(lines[nlines++], 96, "Current status: %s", status);
		snprintf(lines[nlines++], 96, "Stopping SSH/SFTP and powering down Wi-Fi...");
		render_wifi_card("STOPPING", 1, "Disabling Wi-Fi & SSH", lines, nlines, false);
	} else {
		snprintf(lines[nlines++], 96, "Scanning networks from /roms/wifi.txt...");
		snprintf(lines[nlines++], 96, "Bringing up wlan0 and requesting DHCP IP...");
		render_wifi_card("CONNECTING", 1, "Enabling Wi-Fi & SSH", lines, nlines, false);
	}

	const char *cmd = turning_off ? "/usr/bin/rg35xx-wifi off 2>&1" : "/usr/bin/rg35xx-wifi on 2>&1";
	FILE *rfp = popen(cmd, "r");
	nlines = 0;
	if (rfp) {
		char buf[160];
		while (fgets(buf, sizeof(buf), rfp) && nlines < 16) {
			size_t n = strlen(buf);
			while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
				buf[--n] = '\0';
			if (n == 0)
				continue;
			snprintf(lines[nlines++], 96, "%s", buf);
		}
		pclose(rfp);
	}

	/* Re-check final live status */
	char final_st[64] = "OFF";
	FILE *sfp = popen("/usr/bin/rg35xx-wifi status", "r");
	if (sfp) {
		if (fgets(final_st, sizeof(final_st), sfp)) {
			size_t n = strlen(final_st);
			while (n > 0 && (final_st[n - 1] == '\n' || final_st[n - 1] == '\r'))
				final_st[--n] = '\0';
		}
		pclose(sfp);
	}

	bool is_on = (strncmp(final_st, "ON", 2) == 0);
	render_wifi_card(is_on ? "ONLINE" : "OFFLINE", is_on ? 2 : 0,
	                 is_on ? "Wi-Fi & SSH Ready" : "Wi-Fi & SSH Stopped",
	                 lines, nlines, true);
	wait_any_key_silent(fds, count);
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
			show_ui_notice(fds, count, "Custom Splash",
			               "No custom boot splash found yet!",
			               "Copy any 640x480 image to /roms/config/boot.jpg (or boot.png).");
			return;
		}
	}
	fb_ui_close();
	char cmd[384];
	snprintf(cmd, sizeof(cmd),
	         "/usr/bin/rg35xx-splash 65 \"Preview: %s (Press any button)\" \"%s\" >/dev/null 2>&1",
	         SPLASHES[current_splash].name, path);
	int r = system(cmd);
	(void)r;

	wait_any_key_silent(fds, count);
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

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("Save Backup", "/roms/backups/", &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			int cx = 22, cy = 68, cw = g_ui.w - 44, ch = 352;
			fb_draw_rounded_box(cx, cy, cw, ch, 14, pal.bar_bg, true, pal.border, 1);

			fb_draw_text(UI_FONT_ITEM_B, cx + 20, cy + 16, "Creates a compressed .tar.gz archive containing:", pal.txt);

			const char *bullets[4] = {
				"/roms/saves       In-game battery & memory card saves",
				"/roms/states      RetroArch & DraStic save states",
				"/roms/config      Settings, Favorites, Core Picks, Theme, Splash",
				"/roms/playlists   Recent games history (+ wifi.txt)"
			};
			for (int i = 0; i < 4; i++) {
				int by = cy + 54 + i * 28;
				fb_draw_rounded_box(cx + 22, by + 6, 6, 6, 3, pal.accent, true, 0, 0);
				fb_draw_text(UI_FONT_SUB, cx + 38, by, bullets[i], pal.txt_dim);
			}

			fb_fill_rect(cx + 18, cy + 174, cw - 36, 1, pal.border);

			int x1 = fb_draw_text(UI_FONT_BADGE, cx + 20, cy + 190, "ROMS Free Space:", pal.acc_soft);
			fb_draw_text(UI_FONT_SUB, x1 + 10, cy + 189, free_str, pal.txt);

			int x2 = fb_draw_text(UI_FONT_BADGE, cx + 20, cy + 218, "Saved Backups:", pal.acc_soft);
			char binfo[320];
			if (bcount > 0) {
				char sz_str[32];
				format_bytes(latest_size, sz_str, sizeof(sz_str));
				snprintf(binfo, sizeof(binfo), "%d  (Latest: %.34s, %s)", bcount, latest_name, sz_str);
			} else {
				snprintf(binfo, sizeof(binfo), "None yet");
			}
			fb_draw_text_ellipsis(UI_FONT_SUB, x2 + 10, cy + 217, cw - (x2 - cx) - 28, binfo, pal.txt);

			/* Status / tip banner inside bottom of card */
			if (status_msg[0] != '\0') {
				uint32_t scol = status_ok ? pal.green : pal.red;
				fb_draw_rounded_box(cx + 18, cy + 262, cw - 36, 68, 10, pal.pill_bg, true, scol, 1);
				fb_draw_text_ellipsis(UI_FONT_BADGE, cx + 32, cy + 276, cw - 64, status_msg, scol);
				fb_draw_text(UI_FONT_SUB, cx + 32, cy + 302,
				             "To restore later, extract this archive into your ROMS root.", pal.txt_dim);
			} else {
				fb_draw_rounded_box(cx + 18, cy + 266, cw - 36, 60, 10, pal.pill_bg, true, pal.border, 1);
				fb_draw_text(UI_FONT_SUB, cx + 32, cy + 278,
				             "Tip: Back up before updating IndigOS or swapping SD cards.", pal.txt_dim);
				fb_draw_text(UI_FONT_SUB, cx + 32, cy + 300,
				             "Restore anytime by extracting the .tar.gz into your ROMS root.", pal.txt_dim);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Create Backup Now", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_BACK) {
			break;
		} else if (ev == EV_CONFIRM) {
			if (fb_ui_open()) {
				ui_palette_t pal = ui_palette_for_theme(current_theme);
				fb_draw_rounded_box(40, 330, g_ui.w - 80, 68, 10, pal.pill_bg, true, pal.gold, 2);
				fb_draw_text(UI_FONT_ITEM_B, 58, 350, "Compressing saves & configs... Please wait.", pal.gold);
				fb_ui_present();
			}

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
				gmtime_r(&now, &tm_now);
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
					snprintf(status_msg, sizeof(status_msg), "Saved: %s (%s)", fname, sz_str);
					status_ok = true;
				} else {
					unlink(dest);
					snprintf(status_msg, sizeof(status_msg), "Backup failed! Check free space on /roms.");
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
		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("Controls & Guide", page == 0 ? "Page 1/2: Hotkeys" : "Page 2/2: Custom Splash",
			                &pal, read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			if (page == 0) {
				/* Card 1: In-Game RetroArch Hotkeys */
				fb_draw_rounded_box(18, 62, g_ui.w - 36, 118, 12, pal.bar_bg, true, pal.border, 1);
				fb_draw_text(UI_FONT_BADGE, 32, 71, "IN-GAME RETROARCH HOTKEYS (HOLD MENU + BUTTON)", pal.acc_soft);
				fb_draw_keycap(32, 95, "MENU+X", "Quick Menu", &pal);
				fb_draw_keycap(336, 95, "MENU+R1", "Save State", &pal);
				fb_draw_keycap(32, 123, "MENU+START", "Quit Game", &pal);
				fb_draw_keycap(336, 123, "MENU+L1", "Load State", &pal);
				fb_draw_keycap(32, 151, "MENU+R2", "Fast Forward", &pal);
				fb_draw_keycap(336, 151, "MENU+Vol", "Brightness", &pal);

				/* Card 2: System & Game Browser */
				fb_draw_rounded_box(18, 188, g_ui.w - 36, 148, 12, pal.bar_bg, true, pal.border, 1);
				fb_draw_text(UI_FONT_BADGE, 32, 197, "DEVICE & GAME BROWSER CONTROLS", pal.acc_soft);
				fb_draw_keycap(32, 221, "Power Tap", "Sleep / Wake", &pal);
				fb_draw_keycap(336, 221, "Vol +/-", "Volume", &pal);
				fb_draw_keycap(32, 249, "A / X", "Play / Pick Core", &pal);
				fb_draw_keycap(336, 249, "Y", "Favorite (*)", &pal);
				fb_draw_keycap(32, 277, "SELECT", "Surprise Me!", &pal);
				fb_draw_keycap(336, 277, "L / R", "Recent Games", &pal);
				fb_draw_keycap(32, 305, "L1 / R1", "Jump Page", &pal);
				fb_draw_keycap(336, 305, "MENU+SEL", "Force Quit", &pal);

				/* Card 3: Wi-Fi & SSH */
				fb_draw_rounded_box(18, 344, g_ui.w - 36, 82, 12, pal.bar_bg, true, pal.border, 1);
				fb_draw_text(UI_FONT_BADGE, 32, 354, "WIRELESS FILE TRANSFERS (SSH / SFTP)", pal.acc_soft);
				fb_draw_text(UI_FONT_SUB, 32, 377, "Add Wi-Fi Name + Password to /roms/wifi.txt, then toggle Wi-Fi ON.", pal.txt_dim);
				fb_draw_text(UI_FONT_SUB, 32, 398, "Connect to root@<IP>  (password: rg35xx)  ->  /roms/", pal.txt);
			} else {
				/* Card 1: Custom Splash Steps */
				fb_draw_rounded_box(18, 66, g_ui.w - 36, 164, 12, pal.bar_bg, true, pal.border, 1);
				fb_draw_text(UI_FONT_ITEM_B, 32, 78, "How to Use Your Own Custom Boot Splash", pal.acc_soft);
				fb_draw_text(UI_FONT_SUB, 32, 112, "1. Pick any photo or artwork (640x480 4:3 looks sharpest!).", pal.txt);
				fb_draw_text(UI_FONT_SUB, 32, 138, "2. Rename the file to lowercase  boot.jpg  (or  boot.png).", pal.txt);
				fb_draw_text(UI_FONT_SUB, 32, 164, "3. Copy it into  /roms/config/boot.jpg  on your SD card.", pal.txt);
				fb_draw_text(UI_FONT_SUB, 32, 190, "4. Open Settings -> Boot Splash, pick Custom, press A to preview!", pal.txt);

				/* Card 2: Yellow Disclaimer */
				fb_draw_rounded_box(18, 242, g_ui.w - 36, 182, 12, ui_rgb(28, 22, 14), true, pal.gold, 2);
				fb_draw_text(UI_FONT_ITEM_B, 32, 256, "DISCLAIMER - Custom Bootloader / Splash Screens", pal.gold);
				fb_draw_text(UI_FONT_SUB, 32, 290, "* Keep images reasonably sized (standard JPG/PNG under ~2 MB).", pal.txt);
				fb_draw_text(UI_FONT_SUB, 32, 316, "* Keep the bottom ~80 px simple so the live loading bar stays easy", pal.txt);
				fb_draw_text(UI_FONT_SUB, 44, 336, "to read if a disk check or boot message appears.", pal.txt_dim);
				fb_draw_text(UI_FONT_SUB, 32, 362, "* Missing or invalid images safely fall back to the stock splash.", pal.txt);
				fb_draw_text(UI_FONT_SUB, 32, 388, "* Custom splash files & extra cores are used at your own discretion.", pal.gold);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			kx = fb_draw_keycap(kx, g_ui.h - 33, "L/R", "Switch Page (1/2 <-> 2/2)", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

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
	minigames_try_unlock(fds, count, MG_2048);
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

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("Date & Time", "Custom RTC", &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			int cx = 20, cy = 68, cw = g_ui.w - 40, ch = 354;
			fb_draw_rounded_box(cx, cy, cw, ch, 14, pal.bar_bg, true, pal.border, 1);

			char cur_str[64];
			bool is_12h = fb_ui_get_clock_12h();
			if (is_12h) {
				int ch12 = cur_tm.tm_hour % 12;
				if (ch12 == 0) ch12 = 12;
				snprintf(cur_str, sizeof(cur_str), "%04d-%02d-%02d  %d:%02d:%02d %s",
				         cur_tm.tm_year + 1900, cur_tm.tm_mon + 1, cur_tm.tm_mday,
				         ch12, cur_tm.tm_min, cur_tm.tm_sec,
				         (cur_tm.tm_hour >= 12) ? "PM" : "AM");
			} else {
				snprintf(cur_str, sizeof(cur_str), "%04d-%02d-%02d   %02d:%02d:%02d",
				         cur_tm.tm_year + 1900, cur_tm.tm_mon + 1, cur_tm.tm_mday,
				         cur_tm.tm_hour, cur_tm.tm_min, cur_tm.tm_sec);
			}
			int lx = fb_draw_text(UI_FONT_BADGE, cx + 22, cy + 20, "CLOCK:", pal.acc_soft);
			fb_draw_text(UI_FONT_ITEM_B, lx + 12, cy + 16, cur_str, pal.txt);

			/* Format badge (12-Hour / 24-Hour) on top-right of card */
			const char *fmt_lbl = is_12h ? "12-Hour" : "24-Hour";
			int fw = fb_measure_text(UI_FONT_BADGE, fmt_lbl) + 20;
			int fx = cx + cw - 20 - fw;
			fb_draw_rounded_box(fx, cy + 15, fw, 26, 10, pal.pill_bg, true, pal.accent, 1);
			fb_draw_text(UI_FONT_BADGE, fx + 10, cy + 20, fmt_lbl, pal.acc_soft);

			fb_fill_rect(cx + 18, cy + 54, cw - 36, 1, pal.border);
			fb_draw_text(UI_FONT_SUB, cx + 22, cy + 68, "Left/Right: Select Field   |   Up/Down: Change   |   L1/R1: Jump 5", pal.txt_dim);

			const char *labels[6] = { "Year", "Mon", "Day", "Hour", "Min", "Wi-Fi TZ" };
			char vals[6][16];
			snprintf(vals[0], 16, "%04d", year);
			snprintf(vals[1], 16, "%02d", mon);
			snprintf(vals[2], 16, "%02d", day);
			if (is_12h) {
				int h12 = hour % 12;
				if (h12 == 0) h12 = 12;
				snprintf(vals[3], 16, "%d %s", h12, (hour >= 12) ? "PM" : "AM");
			} else {
				snprintf(vals[3], 16, "%02d", hour);
			}
			snprintf(vals[4], 16, "%02d", min);
			snprintf(vals[5], 16, "UTC%+d", tz_off);

			int bx[6] = { cx + 22, cx + 114, cx + 184, cx + 258, cx + 358, cx + 432 };
			int bw[6] = { 78, 56, 56, 86, 58, 146 };
			int by = cy + 118;
			for (int i = 0; i < 6; i++) {
				int lw = fb_measure_text(UI_FONT_BADGE, labels[i]);
				fb_draw_text(UI_FONT_BADGE, bx[i] + (bw[i] - lw) / 2, by - 22,
				             labels[i], (i == field) ? pal.acc_soft : pal.txt_dim);
				fb_draw_rounded_box(bx[i], by, bw[i], 48, 10,
				                    (i == field) ? pal.row_hov : pal.pill_bg, true,
				                    (i == field) ? pal.accent : pal.border, (i == field) ? 2 : 1);
				int vw = fb_measure_text(UI_FONT_ITEM_B, vals[i]);
				fb_draw_text(UI_FONT_ITEM_B, bx[i] + (bw[i] - vw) / 2, by + 13, vals[i], pal.txt);
			}
			fb_draw_text(UI_FONT_ITEM_B, cx + 104, by + 13, "-", pal.txt_dim);
			fb_draw_text(UI_FONT_ITEM_B, cx + 174, by + 13, "-", pal.txt_dim);
			fb_draw_text(UI_FONT_ITEM_B, cx + 348, by + 13, ":", pal.txt_dim);

			fb_draw_text(UI_FONT_SUB, cx + 22, cy + 188, "* Press A to save your custom clock to Linux + hardware RTC.", pal.txt_dim);
			fb_draw_text(UI_FONT_SUB, cx + 22, cy + 212, "* Wi-Fi NEVER overwrites your clock automatically - press X anytime", pal.txt_dim);
			fb_draw_text(UI_FONT_SUB, cx + 34, cy + 234, "to snap back to real internet time using your Wi-Fi TZ offset.", pal.txt_dim);

			if (status_msg[0] != '\0') {
				uint32_t scol = status_ok ? pal.green : pal.red;
				fb_draw_rounded_box(cx + 18, cy + 276, cw - 36, 54, 10, pal.pill_bg, true, scol, 1);
				fb_draw_text_ellipsis(UI_FONT_BADGE, cx + 32, cy + 294, cw - 64, status_msg, scol);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Save", &pal);
			kx = fb_draw_keycap(kx, g_ui.h - 33, "X", "Sync Wi-Fi", &pal);
			kx = fb_draw_keycap(kx, g_ui.h - 33, "Y", "12h/24h", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_BACK) {
			break;
		} else if (ev == EV_Y) {
			bool next_12h = !fb_ui_get_clock_12h();
			fb_ui_set_clock_12h(next_12h);
			write_text_file("/roms/config/clock_12h", next_12h ? "1\n" : "0\n");
			sync();
			snprintf(status_msg, sizeof(status_msg),
			         next_12h ? "Clock format set to 12-Hour (AM/PM)." : "Clock format set to 24-Hour.");
			status_ok = true;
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
			if (fb_ui_open()) {
				ui_palette_t pal = ui_palette_for_theme(current_theme);
				fb_draw_rounded_box(38, 344, g_ui.w - 76, 54, 10, pal.pill_bg, true, pal.gold, 2);
				fb_draw_text(UI_FONT_BADGE, 54, 362, "Querying internet time (pool.ntp.org)...", pal.gold);
				fb_ui_present();
			}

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
	minigames_try_unlock(fds, count, MG_SNAKE);
	int sel = 0;
	const int item_count = 14;
	const int vis = 8;
	bool dirty = false;

	drain_inputs(fds, count);
	while (1) {
		char blg_buf[16] = "";
		read_first_line("/roms/config/boot_last_game", blg_buf, sizeof(blg_buf));
		bool boot_last = (blg_buf[0] == '1');
		bool auto_state = read_retroarch_bool("savestate_auto_save") &&
		                  read_retroarch_bool("savestate_auto_load");
		bool debug_on = (access("/roms/debug", F_OK) == 0);
		bool ram_on = read_retroarch_bool("memory_show");

		time_t now_t = time(NULL);
		struct tm now_tm;
		gmtime_r(&now_t, &now_tm);

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("Settings & System", THEMES[current_theme].name, &pal,
			                ram_on, read_ram_used_mb(), bat_pct, chg);

			const char *titles[14] = {
				"Accent Theme",
				"Text Size",
				"Boot Splash",
				"CPU Profile",
				"Boot to Last Game",
				"Auto Save & Load State",
				"Date & Time",
				"Debug Logging",
				"Live RAM Overlay",
				"Backup Saves & Configs",
				"Controls & Custom Splash Guide",
				"System Info",
				"Button & Stick Tester",
				"Back to Launcher"
			};
			char subs[14][64];
			char badges[14][48];
			int tones[14];
			memset(subs, 0, sizeof(subs));
			memset(badges, 0, sizeof(badges));
			memset(tones, 0, sizeof(tones));

			snprintf(subs[0], 64, "Syncs Launcher & RetroArch");
			snprintf(badges[0], 48, "< %s >", THEMES[current_theme].name);
			tones[0] = 1;
			snprintf(subs[1], 64, "Menu & label font size");
			snprintf(badges[1], 48, "< %s >", UI_SCALES[current_ui_scale].name);
			tones[1] = 1;
			snprintf(subs[2], 64, "Press A to preview");
			snprintf(badges[2], 48, "< %.22s >", SPLASHES[current_splash].name);
			tones[2] = 1;
			snprintf(badges[3], 48, "< %s >",
			         current_cpu_profile == 0 ? "Battery 1.0GHz" :
			         (current_cpu_profile == 2 ? "Turbo 1.51GHz" : "Balanced 1.42GHz"));
			tones[3] = 1;
			snprintf(subs[4], 64, "Hold B on boot to skip");
			snprintf(badges[4], 48, "%s", boot_last ? "ON" : "OFF");
			tones[4] = boot_last ? 2 : 0;
			snprintf(subs[5], 64, "Auto-save on quit, load on launch");
			snprintf(badges[5], 48, "%s", auto_state ? "ON" : "OFF");
			tones[5] = auto_state ? 2 : 0;
			snprintf(subs[6], 64, "Custom RTC, 12h/24h & Wi-Fi Sync");
			if (fb_ui_get_clock_12h()) {
				int sh12 = now_tm.tm_hour % 12;
				if (sh12 == 0) sh12 = 12;
				snprintf(badges[6], 48, "%04d-%02d-%02d %d:%02d %s",
				         now_tm.tm_year + 1900, now_tm.tm_mon + 1, now_tm.tm_mday,
				         sh12, now_tm.tm_min, (now_tm.tm_hour >= 12) ? "PM" : "AM");
			} else {
				snprintf(badges[6], 48, "%04d-%02d-%02d %02d:%02d",
				         now_tm.tm_year + 1900, now_tm.tm_mon + 1, now_tm.tm_mday,
				         now_tm.tm_hour, now_tm.tm_min);
			}
			tones[6] = 1;
			snprintf(subs[7], 64, "Save RetroArch debug logs");
			snprintf(badges[7], 48, "%s", debug_on ? "ON" : "OFF");
			tones[7] = debug_on ? 2 : 0;
			snprintf(subs[8], 64, "Show live RAM in menu & games");
			snprintf(badges[8], 48, "%s", ram_on ? "ON" : "OFF");
			tones[8] = ram_on ? 2 : 0;
			snprintf(subs[9], 64, "Compress to /roms/backups/");
			snprintf(subs[10], 64, "Hotkeys & boot.jpg instructions");
			snprintf(subs[11], 64, "Hardware stats & 18 cores");
			snprintf(subs[12], 64, "Live buttons & analog sticks");

			int start = (sel >= vis) ? sel - (vis - 1) : 0;
			int end = (start + vis < item_count) ? start + vis : item_count;
			int y0 = 64, row_h = 44;
			for (int i = start; i < end; i++) {
				fb_draw_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
				                 titles[i], subs[i], badges[i], tones[i], false, &pal);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			if (sel == 2) {
				kx = fb_draw_keycap(kx, g_ui.h - 33, "L/R", "Switch", &pal);
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Preview", &pal);
			} else if (sel == 0 || sel == 1 || sel == 3 || sel == 4 ||
			           sel == 5 || sel == 7 || sel == 8) {
				kx = fb_draw_keycap(kx, g_ui.h - 33, "L/R", "Change", &pal);
			} else {
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Open", &pal);
			}
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_UP) {
			sel = (sel + item_count - 1) % item_count;
		} else if (ev == EV_DOWN) {
			sel = (sel + 1) % item_count;
		} else if (ev == EV_L) {
			sel = 0;
		} else if (ev == EV_R) {
			sel = item_count - 1;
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
			/* Auto-sync RetroArch Ozone theme to match (14..19 = IndigOS Indigo..Monochrome) */
			char obuf[16];
			snprintf(obuf, sizeof(obuf), "%d", 14 + current_theme);
			set_retroarch_str("ozone_menu_color_theme", obuf);
			dirty = true;
		} else if (sel == 1 && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			if (ev == EV_LEFT)
				current_ui_scale = (current_ui_scale + UI_SCALE_COUNT - 1) % UI_SCALE_COUNT;
			else
				current_ui_scale = (current_ui_scale + 1) % UI_SCALE_COUNT;
			fb_ui_set_font_preset(current_ui_scale);
			char ubuf[32];
			snprintf(ubuf, sizeof(ubuf), "%s\n", UI_SCALES[current_ui_scale].id);
			write_text_file("/roms/config/ui_scale", ubuf);
			dirty = true;
		} else if (sel == 2 && (ev == EV_LEFT || ev == EV_RIGHT)) {
			if (ev == EV_LEFT)
				current_splash = (current_splash + SPLASH_COUNT - 1) % SPLASH_COUNT;
			else
				current_splash = (current_splash + 1) % SPLASH_COUNT;
			char sbuf[40];
			snprintf(sbuf, sizeof(sbuf), "%s\n", SPLASHES[current_splash].id);
			write_text_file("/roms/config/splash", sbuf);
			write_text_file("/etc/indigos-splash", sbuf);
			dirty = true;
		} else if (sel == 2 && ev == EV_CONFIRM) {
			preview_current_splash(fds, count);
			drain_inputs(fds, count);
		} else if (sel == 3 && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			if (ev == EV_LEFT)
				current_cpu_profile = (current_cpu_profile + CPU_PROFILE_COUNT - 1) % CPU_PROFILE_COUNT;
			else
				current_cpu_profile = (current_cpu_profile + 1) % CPU_PROFILE_COUNT;
			apply_cpu_profile(current_cpu_profile);
			char cbuf[32];
			snprintf(cbuf, sizeof(cbuf), "%s\n", CPU_PROFILES[current_cpu_profile].id);
			write_text_file("/roms/config/cpu_profile", cbuf);
			dirty = true;
		} else if (sel == 4 && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			mkdir("/roms/config", 0755);
			write_text_file("/roms/config/boot_last_game", boot_last ? "0\n" : "1\n");
			dirty = true;
		} else if (sel == 5 && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			set_retroarch_bool("savestate_auto_save", !auto_state);
			set_retroarch_bool("savestate_auto_load", !auto_state);
			dirty = true;
		} else if (sel == 6 && ev == EV_CONFIRM) {
			run_clock_screen(fds, count);
			drain_inputs(fds, count);
		} else if (sel == 7 && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			if (debug_on)
				unlink("/roms/debug");
			else
				write_text_file("/roms/debug", "1\n");
			dirty = true;
		} else if (sel == 8 && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			set_retroarch_bool("memory_show", !ram_on);
			set_retroarch_bool("menu_enable_widgets", !ram_on);
			dirty = true;
		} else if (sel == 9 && ev == EV_CONFIRM) {
			run_backup_screen(fds, count);
			drain_inputs(fds, count);
		} else if (sel == 10 && ev == EV_CONFIRM) {
			show_controls_guide(fds, count);
			drain_inputs(fds, count);
		} else if (sel == 11 && ev == EV_CONFIRM) {
			show_sysinfo(fds, count);
			drain_inputs(fds, count);
		} else if (sel == 12 && ev == EV_CONFIRM) {
			run_input_test(fds, count);
			drain_inputs(fds, count);
		} else if (sel == 13 && ev == EV_CONFIRM) {
			break;
		}
	}

	if (dirty)
		sync();
}

static void draw_stat_bar(int x, int y, int w, const char *label, const char *val_str,
                          int pct, uint32_t fill_col, const ui_palette_t *pal)
{
	if (pct < 0) pct = 0;
	if (pct > 100) pct = 100;
	fb_draw_text(UI_FONT_BADGE, x, y, label, pal->txt);
	int vw = fb_measure_text(UI_FONT_BADGE, val_str);
	fb_draw_text(UI_FONT_BADGE, x + w - vw, y, val_str, pal->txt_dim);
	fb_draw_rounded_box(x, y + 20, w, 12, 6, pal->pill_bg, true, pal->border, 1);
	int fw = ((w - 4) * pct) / 100;
	if (fw > 0)
		fb_draw_rounded_box(x + 2, y + 22, fw < 8 ? 8 : fw, 8, 4, fill_col, true, 0, 0);
}

static void show_sysinfo(int fds[MAX_INPUT_FDS], int count)
{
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

	int page = 0;
	int scroll = 0;
	const int visible_rows = 8;

	drain_inputs(fds, count);
	while (1) {
		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			if (page == 0) {
				fb_draw_top_bar("System Info", "IndigOS " INDIGOS_VERSION, &pal,
				                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

				/* Hardware Card */
				fb_draw_rounded_box(18, 66, g_ui.w - 36, 148, 12, pal.bar_bg, true, pal.border, 1);

				struct utsname un;
				char kbuf[256] = "Linux";
				if (uname(&un) == 0)
					snprintf(kbuf, sizeof(kbuf), "%s %s (%s)", un.sysname, un.release, un.machine);

				char freq_buf[32] = "", gov_buf[32] = "";
				read_first_line("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", freq_buf, sizeof(freq_buf));
				read_first_line("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor", gov_buf, sizeof(gov_buf));
				int mhz = (freq_buf[0] != '\0') ? atoi(freq_buf) / 1000 : 0;

				char temp_buf[32] = "";
				read_first_line("/sys/class/thermal/thermal_zone0/temp", temp_buf, sizeof(temp_buf));
				double temp_c = (temp_buf[0] != '\0') ? (atof(temp_buf) / 1000.0) : 0.0;

				char b_stat[24] = "", b_volt[24] = "";
				read_first_line("/sys/class/power_supply/battery/status", b_stat, sizeof(b_stat));
				if (b_stat[0] == '\0')
					read_first_line("/sys/class/power_supply/axp20x-battery/status", b_stat, sizeof(b_stat));
				read_first_line("/sys/class/power_supply/battery/voltage_now", b_volt, sizeof(b_volt));
				if (b_volt[0] == '\0')
					read_first_line("/sys/class/power_supply/axp20x-battery/voltage_now", b_volt, sizeof(b_volt));
				double volts = (b_volt[0] != '\0') ? (atof(b_volt) / 1000000.0) : 0.0;

				char ip_buf[32] = "OFF";
				FILE *ipf = popen("/usr/bin/rg35xx-wifi status", "r");
				if (ipf) {
					if (fgets(ip_buf, sizeof(ip_buf), ipf)) {
						size_t n = strlen(ip_buf);
						while (n > 0 && (ip_buf[n - 1] == '\n' || ip_buf[n - 1] == '\r'))
							ip_buf[--n] = '\0';
					}
					pclose(ipf);
				}

				char line_cpu[96], line_bat[96], line_net[96];
				snprintf(line_cpu, sizeof(line_cpu), "%d MHz (%s)   |   SoC Temp: %.1f C",
				         mhz, gov_buf[0] ? gov_buf : "?", temp_c);
				snprintf(line_bat, sizeof(line_bat), "%d%% (%s)   |   Voltage: %.2f V",
				         bat_pct >= 0 ? bat_pct : 0, b_stat[0] ? b_stat : "?", volts);
				snprintf(line_net, sizeof(line_net), "%s   |   Theme: %s",
				         ip_buf[0] ? ip_buf : "OFF", THEMES[current_theme].name);

				int lx = 34;
				fb_draw_text(UI_FONT_BADGE, lx, 76, "OS:", pal.acc_soft);
				fb_draw_text_ellipsis(UI_FONT_SUB, lx + 82, 75, 490, "IndigOS " INDIGOS_VERSION "  (Anbernic RG35XX Pro)", pal.txt);
				fb_draw_text(UI_FONT_BADGE, lx, 102, "Kernel:", pal.acc_soft);
				fb_draw_text_ellipsis(UI_FONT_SUB, lx + 82, 101, 490, kbuf, pal.txt);
				fb_draw_text(UI_FONT_BADGE, lx, 128, "CPU:", pal.acc_soft);
				fb_draw_text_ellipsis(UI_FONT_SUB, lx + 82, 127, 490, line_cpu, pal.txt);
				fb_draw_text(UI_FONT_BADGE, lx, 154, "Battery:", pal.acc_soft);
				fb_draw_text_ellipsis(UI_FONT_SUB, lx + 82, 153, 490, line_bat, pal.txt);
				fb_draw_text(UI_FONT_BADGE, lx, 180, "Wi-Fi:", pal.acc_soft);
				fb_draw_text_ellipsis(UI_FONT_SUB, lx + 82, 179, 490, line_net, pal.txt);

				/* Memory & Storage Progress Bars Card */
				fb_draw_rounded_box(18, 224, g_ui.w - 36, 200, 12, pal.bar_bg, true, pal.border, 1);

				long mt = 0, ma = 0, st = 0, sf = 0;
				FILE *mf = fopen("/proc/meminfo", "r");
				if (mf) {
					char ml[128];
					while (fgets(ml, sizeof(ml), mf)) {
						if (strncmp(ml, "MemTotal:", 9) == 0) sscanf(ml + 9, "%ld", &mt);
						else if (strncmp(ml, "MemAvailable:", 13) == 0) sscanf(ml + 13, "%ld", &ma);
						else if (strncmp(ml, "SwapTotal:", 10) == 0) sscanf(ml + 10, "%ld", &st);
						else if (strncmp(ml, "SwapFree:", 9) == 0) sscanf(ml + 9, "%ld", &sf);
					}
					fclose(mf);
				}
				long ram_used = (mt > ma) ? (mt - ma) / 1024 : 0;
				long ram_tot  = mt / 1024;
				int ram_pct   = (ram_tot > 0) ? (int)((ram_used * 100) / ram_tot) : 0;
				long swp_used = (st > sf) ? (st - sf) / 1024 : 0;
				long swp_tot  = st / 1024;
				int swp_pct   = (swp_tot > 0) ? (int)((swp_used * 100) / swp_tot) : 0;

				char rval[48], sval[48];
				snprintf(rval, sizeof(rval), "%ld / %ld MB (%d%%)", ram_used, ram_tot, ram_pct);
				snprintf(sval, sizeof(sval), "%ld / %ld MB (%d%%)", swp_used, swp_tot, swp_pct);
				draw_stat_bar(34, 240, 272, "RAM", rval, ram_pct, pal.accent, &pal);
				draw_stat_bar(334, 240, 272, "zram Swap", sval, swp_pct, pal.green, &pal);

				struct statvfs vroot, vroms;
				char os_val[48] = "--", rom_val[48] = "--";
				int os_pct = 0, rom_pct = 0;
				if (statvfs("/", &vroot) == 0 && vroot.f_blocks > 0) {
					unsigned long long tot = (unsigned long long)vroot.f_blocks * vroot.f_frsize;
					unsigned long long used = tot - (unsigned long long)vroot.f_bfree * vroot.f_frsize;
					os_pct = (int)((used * 100ULL) / tot);
					char u[20], t[20];
					format_bytes(used, u, sizeof(u));
					format_bytes(tot, t, sizeof(t));
					snprintf(os_val, sizeof(os_val), "%s / %s (%d%%)", u, t, os_pct);
				}
				if (statvfs("/roms", &vroms) == 0 && vroms.f_blocks > 0) {
					unsigned long long tot = (unsigned long long)vroms.f_blocks * vroms.f_frsize;
					unsigned long long used = tot - (unsigned long long)vroms.f_bfree * vroms.f_frsize;
					rom_pct = (int)((used * 100ULL) / tot);
					char u[20], t[20];
					format_bytes(used, u, sizeof(u));
					format_bytes(tot, t, sizeof(t));
					snprintf(rom_val, sizeof(rom_val), "%s / %s (%d%%)", u, t, rom_pct);
				}
				draw_stat_bar(34, 304, 572, "OS Partition (/)", os_val, os_pct, pal.acc_soft, &pal);
				draw_stat_bar(34, 364, 572, "ROMS Partition (/roms)", rom_val, rom_pct, pal.gold, &pal);

				fb_draw_bottom_bar_bg(&pal);
				int kx = 18;
				char clbl[32];
				snprintf(clbl, sizeof(clbl), "Cores (%d)", ncores);
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A/R", clbl, &pal);
				fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
				draw_vol_bri_right(&pal);
			} else {
				char sub_h[40];
				snprintf(sub_h, sizeof(sub_h), "Page 2/2: %d Libretro Cores", ncores);
				fb_draw_top_bar("Installed Cores", sub_h, &pal,
				                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

				int end = scroll + visible_rows;
				if (end > ncores) end = ncores;
				int y0 = 62, row_h = 39;
				for (int i = scroll; i < end; i++) {
					char num[16];
					snprintf(num, sizeof(num), "#%d", i + 1);
					fb_draw_menu_row(y0 + (i - scroll) * (row_h + 2), row_h, false,
					                 cores[i], "", num, 1, false, &pal);
				}

				/* Warning strip above bottom bar */
				fb_fill_rect(0, g_ui.h - 74, g_ui.w, 32, ui_rgb(28, 22, 14));
				fb_fill_rect(0, g_ui.h - 74, g_ui.w, 1, pal.gold);
				fb_draw_text(UI_FONT_BADGE, 20, g_ui.h - 66,
				             "Warning: Online Downloader 3D cores are untested & may be unstable!", pal.gold);

				fb_draw_bottom_bar_bg(&pal);
				int kx = 18;
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A/L", "Hardware Info", &pal);
				kx = fb_draw_keycap(kx, g_ui.h - 33, "U/D", "Scroll", &pal);
				fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
				char rng[32];
				snprintf(rng, sizeof(rng), "%d-%d / %d", scroll + 1, end, ncores);
				int rw = fb_measure_text(UI_FONT_BADGE, rng);
				fb_draw_text(UI_FONT_BADGE, g_ui.w - 18 - rw, g_ui.h - 29, rng, pal.txt_dim);
			}
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_BACK) {
			break;
		} else if (ev == EV_CONFIRM) {
			page = 1 - page;
			if (page == 1)
				minigames_try_unlock(fds, count, MG_BRICK);
		} else if (ev == EV_RIGHT && page == 0) {
			page = 1;
			minigames_try_unlock(fds, count, MG_BRICK);
		} else if (ev == EV_LEFT && page == 1) {
			page = 0;
		} else if (page == 1 && ev == EV_DOWN && scroll + visible_rows < ncores) {
			scroll++;
		} else if (page == 1 && ev == EV_UP && scroll > 0) {
			scroll--;
		} else if (page == 1 && ev == EV_R && scroll + visible_rows < ncores) {
			scroll += visible_rows;
			if (scroll + visible_rows > ncores) scroll = ncores - visible_rows;
		} else if (page == 1 && ev == EV_L && scroll > 0) {
			scroll = (scroll >= visible_rows) ? (scroll - visible_rows) : 0;
		}
	}

	for (int i = 0; i < ncores; i++)
		free(cores[i]);
}

static const char *pretty_key_name(unsigned short code)
{
	switch (code) {
	case BTN_SOUTH:      return "B (South)";
	case BTN_EAST:       return "A (East)";
	case BTN_NORTH:      return "X (North)";
	case BTN_WEST:       return "Y (West)";
	case BTN_TL:         return "L1";
	case BTN_TR:         return "R1";
	case BTN_TL2:        return "L2";
	case BTN_TR2:        return "R2";
	case BTN_SELECT:     return "SELECT";
	case BTN_START:      return "START";
	case BTN_MODE:       return "MENU";
	case BTN_THUMBL:     return "L3 (Left Stick)";
	case BTN_THUMBR:     return "R3 (Right Stick)";
	case BTN_DPAD_UP:    return "D-Pad UP";
	case BTN_DPAD_DOWN:  return "D-Pad DOWN";
	case BTN_DPAD_LEFT:  return "D-Pad LEFT";
	case BTN_DPAD_RIGHT: return "D-Pad RIGHT";
	case KEY_VOLUMEUP:   return "VOL +";
	case KEY_VOLUMEDOWN: return "VOL -";
	case KEY_POWER:      return "POWER";
	default:             return NULL;
	}
}

static void run_input_test(int fds[MAX_INPUT_FDS], int count)
{
	char log_lines[13][80];
	bool log_is_abs[13];
	int nlog = 0;
	bool dirty_ui = true;

	drain_inputs(fds, count);
	int b_count = 0;
	struct pollfd pfds[MAX_INPUT_FDS];
	for (int i = 0; i < count; i++) {
		pfds[i].fd = fds[i];
		pfds[i].events = POLLIN;
	}

	while (1) {
		if (dirty_ui && fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("Input Tester", "Live Buttons & Sticks", &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			fb_draw_rounded_box(18, 66, g_ui.w - 36, g_ui.h - 120, 12, pal.bar_bg, true, pal.border, 1);
			if (nlog == 0) {
				const char *msg = "Press any button or move the analog sticks...";
				int mw = fb_measure_text(UI_FONT_ITEM, msg);
				fb_draw_text(UI_FONT_ITEM, (g_ui.w - mw) / 2, 224, msg, pal.txt_dim);
			} else {
				for (int i = 0; i < nlog; i++) {
					int ly = 80 + i * 26;
					uint32_t col = log_is_abs[i] ? pal.gold : ((i == nlog - 1) ? pal.txt : pal.acc_soft);
					fb_draw_text_ellipsis(UI_FONT_SUB, 34, ly, g_ui.w - 68, log_lines[i], col);
				}
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			kx = fb_draw_keycap(kx, g_ui.h - 33, "MENU", "Exit", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B x2", "Exit", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
			dirty_ui = false;
		}

		if (poll(pfds, count, 200) <= 0)
			continue;
		for (int i = 0; i < count; i++) {
			if (!(pfds[i].revents & POLLIN))
				continue;
			struct input_event ev;
			while (read(fds[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
				if (ev.type == EV_KEY) {
					const char *kn = pretty_key_name(ev.code);
					char entry[80];
					if (kn)
						snprintf(entry, sizeof(entry), "[KEY]  %-18s (code %3u)   %s",
						         kn, ev.code, ev.value ? "PRESSED" : "RELEASED");
					else
						snprintf(entry, sizeof(entry), "[KEY]  code=%-3u                        %s",
						         ev.code, ev.value ? "PRESSED" : "RELEASED");
					if (nlog < 13) {
						snprintf(log_lines[nlog], 80, "%s", entry);
						log_is_abs[nlog++] = false;
					} else {
						for (int k = 0; k < 12; k++) {
							strcpy(log_lines[k], log_lines[k + 1]);
							log_is_abs[k] = log_is_abs[k + 1];
						}
						snprintf(log_lines[12], 80, "%s", entry);
						log_is_abs[12] = false;
					}
					dirty_ui = true;
					if (ev.code == BTN_MODE && ev.value == 1)
						return;
					if (ev.code == BTN_SOUTH && ev.value == 1) {
						if (++b_count >= 2)
							return;
					} else if (ev.value == 1) {
						b_count = 0;
					}
				} else if (ev.type == EV_ABS && (ev.value < -8000 || ev.value > 8000)) {
					const char *an = (ev.code == ABS_X) ? "Left Stick X" :
					                 (ev.code == ABS_Y) ? "Left Stick Y" :
					                 (ev.code == ABS_RX) ? "Right Stick X" :
					                 (ev.code == ABS_RY) ? "Right Stick Y" : "Axis";
					char entry[80];
					snprintf(entry, sizeof(entry), "[STICK] %-16s (axis %u)   value = %d",
					         an, ev.code, ev.value);
					if (nlog < 13) {
						snprintf(log_lines[nlog], 80, "%s", entry);
						log_is_abs[nlog++] = true;
					} else {
						for (int k = 0; k < 12; k++) {
							strcpy(log_lines[k], log_lines[k + 1]);
							log_is_abs[k] = log_is_abs[k + 1];
						}
						snprintf(log_lines[12], 80, "%s", entry);
						log_is_abs[12] = true;
					}
					dirty_ui = true;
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
	const char *core_hint;
	const char *tag;
	uint8_t bg_r, bg_g, bg_b;
	uint8_t fg_r, fg_g, fg_b;
	const char *cores[4];
} system_def_t;

static const system_def_t SYSTEMS[] = {
	{
		"Game Boy Advance", "/roms/GBA", ".gba|.zip", "gpSP / mGBA / VBA-M",
		"GBA",  76, 29, 149,  196, 181, 253,
		{ "/usr/lib/libretro/gpsp_libretro.so",
		  "/usr/lib/libretro/mgba_libretro.so",
		  "/usr/lib/libretro/vbam_libretro.so", NULL }
	},
	{
		"Game Boy Color", "/roms/GBC", ".gbc|.gb|.zip", "Gambatte / SameBoy",
		"GBC",  15, 92, 86,   94, 234, 212,
		{ "/usr/lib/libretro/gambatte_libretro.so",
		  "/usr/lib/libretro/sameboy_libretro.so", NULL, NULL }
	},
	{
		"Game Boy", "/roms/GB", ".gb|.gbc|.dmg|.zip", "Gambatte / SameBoy",
		"GB",   54, 83, 20,   190, 242, 100,
		{ "/usr/lib/libretro/gambatte_libretro.so",
		  "/usr/lib/libretro/sameboy_libretro.so", NULL, NULL }
	},
	{
		"PlayStation 1", "/roms/PS1", ".chd|.cue|.pbp|.m3u|.iso|.img", "SwanStation / PCSX",
		"PS1",  29, 64, 152,  147, 197, 253,
		{ "/usr/lib/libretro/swanstation_libretro.so",
		  "/usr/lib/libretro/pcsx_rearmed_libretro.so", NULL, NULL }
	},
	{
		"Nintendo 64", "/roms/N64", ".z64|.n64|.v64|.zip", "ParaLLEl / Mupen64",
		"N64",  136, 24, 28,  252, 165, 165,
		{ "/usr/lib/libretro/parallel_n64_libretro.so",
		  "/usr/lib/libretro/mupen64plus_next_libretro.so", NULL, NULL }
	},
	{
		"Nintendo DS", "/roms/NDS", ".nds|.zip", "DraStic / melonDS",
		"NDS",  12, 74, 110,  125, 211, 252,
		{ "DRASTIC",
		  "/usr/lib/libretro/melonds_libretro.so",
		  "/usr/lib/libretro/desmume_libretro.so", NULL }
	},
	{
		"Super Nintendo", "/roms/SNES", ".sfc|.smc|.swc|.fig|.zip", "Snes9x",
		"SNES", 88, 28, 135,  221, 214, 254,
		{ "/usr/lib/libretro/snes9x_libretro.so", NULL, NULL, NULL }
	},
	{
		"Nintendo (NES)", "/roms/NES", ".nes|.fds|.unf|.zip", "FCEUmm",
		"NES",  127, 29, 29,  254, 202, 202,
		{ "/usr/lib/libretro/fceumm_libretro.so", NULL, NULL, NULL }
	},
	{
		"Sega Genesis / GG / CD", "/roms/Genesis", ".md|.smd|.gen|.sms|.gg|.sg|.chd|.cue|.zip", "Genesis Plus GX",
		"MD",   30, 58, 138,  147, 197, 253,
		{ "/usr/lib/libretro/genesis_plus_gx_libretro.so", NULL, NULL, NULL }
	},
	{
		"PC Engine / TG-16", "/roms/PCE", ".pce|.chd|.cue|.ccd|.iso|.zip", "Beetle PCE FAST",
		"PCE",  140, 48, 14,  253, 186, 116,
		{ "/usr/lib/libretro/mednafen_pce_fast_libretro.so", NULL, NULL, NULL }
	},
	{
		"Sega Dreamcast", "/roms/Dreamcast", ".chd|.cdi|.gdi|.cue|.m3u", "Flycast",
		"DC",   154, 52, 18,  254, 215, 170,
		{ "/usr/lib/libretro/flycast_libretro.so", NULL, NULL, NULL }
	},
	{
		"PlayStation Portable", "/roms/PSP", ".iso|.cso|.chd|.pbp", "PPSSPP",
		"PSP",  45, 56, 74,   226, 232, 240,
		{ "/usr/lib/libretro/ppsspp_libretro.so", NULL, NULL, NULL }
	},
	{
		"GameCube", "/roms/GameCube", ".rvz|.iso|.gcz|.ciso|.gcm", "Dolphin (Exp.)",
		"GC",   76, 29, 149,  216, 180, 254,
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

static int count_all_roms(void)
{
	int total = 0;
	for (int i = 0; i < SYSTEM_COUNT; i++)
		total += count_system_roms(i);
	return total;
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
		const int vis = 8;
		drain_inputs(fds, count);
		while (1) {
			if (fb_ui_open()) {
				ui_palette_t pal = ui_palette_for_theme(current_theme);
				int bat_pct = -1;
				bool chg = false;
				read_bat_info(&bat_pct, &chg);
				fb_clear(pal.bg);
				fb_draw_top_bar("All Cores", game_label, &pal,
				                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

				int start = (sel >= vis) ? sel - (vis - 1) : 0;
				int end = (start + vis < ncores) ? start + vis : ncores;
				int y0 = 64, row_h = 44;
				for (int i = start; i < end; i++) {
					char cname[80];
					pretty_core_name(cores[i], cname, sizeof(cname));
					fb_draw_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
					                 cname, "", "", 0, false, &pal);
				}

				fb_draw_bottom_bar_bg(&pal);
				int kx = 18;
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Save & Launch", &pal);
				fb_draw_keycap(kx, g_ui.h - 33, "B", "Cancel", &pal);
				char pos[24];
				snprintf(pos, sizeof(pos), "%d / %d", sel + 1, ncores);
				int pw = fb_measure_text(UI_FONT_BADGE, pos);
				fb_draw_text(UI_FONT_BADGE, g_ui.w - 18 - pw, g_ui.h - 29, pos, pal.txt_dim);
				fb_ui_present();
			}

			nav_event_t ev = wait_nav_event(fds, count);
			if (ev == EV_UP)
				sel = (sel + ncores - 1) % ncores;
			else if (ev == EV_DOWN)
				sel = (sel + 1) % ncores;
			else if (ev == EV_L)
				sel = (sel >= vis) ? (sel - vis) : 0;
			else if (ev == EV_R)
				sel = (sel + vis < ncores) ? (sel + vis) : (ncores - 1);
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
		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);
			fb_clear(pal.bg);
			fb_draw_top_bar("Choose Core", game_label, &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			int y0 = 74, row_h = 50;
			for (int i = 0; i < nopts; i++) {
				char cname[80] = "";
				const char *sub = "";
				const char *badge = "";
				int tone = 0;
				if (strcmp(opts[i], "__ALL__") == 0) {
					snprintf(cname, sizeof(cname), "Browse All Installed Cores...");
					sub = "Includes downloaded cores";
				} else {
					pretty_core_name(opts[i], cname, sizeof(cname));
					if (cur_core && strcmp(opts[i], cur_core) == 0) {
						badge = "ACTIVE";
						tone = 2;
					}
				}
				fb_draw_menu_row(y0 + i * (row_h + 6), row_h, (i == sel),
				                 cname, sub, badge, tone, false, &pal);
			}

			const char *tip = "Your core choice is remembered automatically for this game.";
			int tw = fb_measure_text(UI_FONT_SUB, tip);
			fb_draw_text(UI_FONT_SUB, (g_ui.w - tw) / 2, g_ui.h - 74, tip, pal.txt_dim);

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Save Core & Launch", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Cancel", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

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

static void run_surprise_me(int fds[MAX_INPUT_FDS], int *pcount, int only_sys_idx)
{
	/* Collect candidate (rom_path, sys_idx) pairs */
	typedef struct {
		char *path;
		int sys_idx;
	} rand_entry_t;

	int cap = 1024;
	rand_entry_t *pool = malloc((size_t)cap * sizeof(rand_entry_t));
	if (!pool)
		return;
	int n = 0;

	int s_start = (only_sys_idx >= 0) ? only_sys_idx : 0;
	int s_end   = (only_sys_idx >= 0) ? (only_sys_idx + 1) : SYSTEM_COUNT;

	for (int s = s_start; s < s_end; s++) {
		DIR *d = opendir(SYSTEMS[s].dir);
		if (!d)
			continue;
		struct dirent *ent;
		while ((ent = readdir(d)) != NULL) {
			if (ent->d_name[0] == '.')
				continue;
			if (!ext_matches(ent->d_name, SYSTEMS[s].exts))
				continue;
			if (n >= cap) {
				int ncap = cap * 2;
				rand_entry_t *np = realloc(pool, (size_t)ncap * sizeof(rand_entry_t));
				if (!np) break;
				pool = np;
				cap = ncap;
			}
			char full[600];
			snprintf(full, sizeof(full), "%s/%s", SYSTEMS[s].dir, ent->d_name);
			pool[n].path = strdup(full);
			pool[n].sys_idx = s;
			if (pool[n].path)
				n++;
		}
		closedir(d);
	}

	if (n == 0) {
		free(pool);
		show_ui_notice(fds, *pcount, "Surprise Me!",
		               "No games found to pick from yet!",
		               "Copy ROMs into /roms/GBA, /roms/PS1, /roms/SNES, etc. first.");
		return;
	}

	static bool seeded = false;
	if (!seeded) {
		srand((unsigned)(time(NULL) ^ (unsigned)getpid() ^ (unsigned)fb_ui_now_ms()));
		seeded = true;
	}

	int cur = rand() % n;
	drain_inputs(fds, *pcount);

	while (1) {
		const char *rpath = pool[cur].path;
		int sidx = pool[cur].sys_idx;

		char label[128];
		derive_label_from_path(rpath, label, sizeof(label));
		char core_path[256] = "";
		char cname[72] = "Default";
		resolve_core_for_rom(sidx, rpath, core_path, sizeof(core_path));
		if (core_path[0])
			pretty_core_name(core_path, cname, sizeof(cname));
		bool fav = is_favorite(rpath);

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("Surprise Me!",
			                (only_sys_idx >= 0) ? SYSTEMS[only_sys_idx].name : "Random Library Pick",
			                &pal, read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			int cw = 540, ch = 264;
			int cx = (g_ui.w - cw) / 2, cy = (g_ui.h - ch) / 2 - 4;
			fb_draw_rounded_box(cx, cy, cw, ch, 16, pal.bar_bg, true, pal.accent, 2);

			/* Console badge pill centered at top of card in that system's signature color */
			char sbadge[80];
			snprintf(sbadge, sizeof(sbadge), "%s  -  %s", SYSTEMS[sidx].tag, SYSTEMS[sidx].name);
			int sw = fb_measure_text(UI_FONT_BADGE, sbadge) + 28;
			int sx = cx + (cw - sw) / 2;
			uint32_t sbg = ui_rgb(SYSTEMS[sidx].bg_r, SYSTEMS[sidx].bg_g, SYSTEMS[sidx].bg_b);
			uint32_t sfg = ui_rgb(SYSTEMS[sidx].fg_r, SYSTEMS[sidx].fg_g, SYSTEMS[sidx].fg_b);
			fb_draw_rounded_box(sx, cy + 28, sw, 30, 14, sbg, true, sfg, 1);
			int stx = sx + (sw - fb_measure_text(UI_FONT_BADGE, sbadge)) / 2;
			fb_draw_text(UI_FONT_BADGE, stx, cy + 35, sbadge, sfg);

			/* Game title centered */
			int tw = fb_measure_text(UI_FONT_TITLE, label);
			int tx_start = cx + 26;
			if (fav) {
				int total_w = (tw > cw - 76 ? cw - 76 : tw) + 24;
				int lx = cx + (cw - total_w) / 2;
				fb_draw_star(lx + 8, cy + 106, 9.0f, 3.8f, pal.gold);
				fb_draw_text_ellipsis(UI_FONT_TITLE, lx + 24, cy + 93, cw - 76, label, pal.txt);
			} else if (tw > cw - 48) {
				fb_draw_text_ellipsis(UI_FONT_TITLE, tx_start, cy + 93, cw - 52, label, pal.txt);
			} else {
				fb_draw_text(UI_FONT_TITLE, cx + (cw - tw) / 2, cy + 93, label, pal.txt);
			}

			/* Core readout */
			char cinfo[112];
			snprintf(cinfo, sizeof(cinfo), "Core: %s", cname);
			int ciw = fb_measure_text(UI_FONT_SUB, cinfo);
			fb_draw_text_ellipsis(UI_FONT_SUB,
			                      ciw < cw - 48 ? cx + (cw - ciw) / 2 : cx + 24,
			                      cy + 148, cw - 48, cinfo, pal.acc_soft);

			/* Pool count footer inside card */
			char pinfo[80];
			snprintf(pinfo, sizeof(pinfo), "Picked randomly from %d %s",
			         n, n == 1 ? "game" : "games");
			int piw = fb_measure_text(UI_FONT_SUB, pinfo);
			fb_draw_text(UI_FONT_SUB, cx + (cw - piw) / 2, cy + 204, pinfo, pal.txt_dim);

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Play", &pal);
			kx = fb_draw_keycap(kx, g_ui.h - 33, "X", "Re-Roll", &pal);
			kx = fb_draw_keycap(kx, g_ui.h - 33, "Y", fav ? "Unfav" : "Fav", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, *pcount);
		if (ev == EV_BACK) {
			break;
		} else if (ev == EV_X || ev == EV_LEFT || ev == EV_RIGHT || ev == EV_SELECT) {
			if (n > 1) {
				int next = rand() % n;
				if (next == cur)
					next = (cur + 1) % n;
				cur = next;
			}
		} else if (ev == EV_Y) {
			toggle_favorite(rpath);
		} else if (ev == EV_CONFIRM) {
			if (core_path[0]) {
				launch_rom_with_core(fds, pcount, rpath, core_path);
				break;
			}
		}
	}

	for (int i = 0; i < n; i++)
		free(pool[i].path);
	free(pool);
}

static void browse_rom_list(int fds[MAX_INPUT_FDS], int *pcount,
                            const char *title, int sys_idx, bool is_fav_view)
{
	char *paths[MAX_BROWSE_ROMS];
	int nroms = is_fav_view ? load_favorites_list(paths) : scan_system_roms(sys_idx, paths);

	if (nroms == 0) {
		show_ui_notice(fds, *pcount, title,
		               is_fav_view ? "No Favorites added yet!" : "No games found in this folder.",
		               is_fav_view ? "Press Y on any game to mark it as a Favorite." : "Copy ROMs to /roms/ and try again.");
		return;
	}

	int sel = 0;
	const int vis = 8;
	drain_inputs(fds, *pcount);

	while (nroms > 0) {
		if (sel >= nroms)
			sel = nroms - 1;

		char cur_core[256] = "";
		char cname[72] = "Unknown";
		resolve_core_for_rom(sys_idx, paths[sel], cur_core, sizeof(cur_core));
		if (cur_core[0])
			pretty_core_name(cur_core, cname, sizeof(cname));

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			char sub_hdr[32];
			snprintf(sub_hdr, sizeof(sub_hdr), "%d games", nroms);
			fb_clear(pal.bg);
			fb_draw_top_bar(title, sub_hdr, &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			int start = (sel >= vis) ? sel - (vis - 1) : 0;
			int end = (start + vis < nroms) ? start + vis : nroms;
			int y0 = 62, row_h = 40;
			for (int i = start; i < end; i++) {
				char label[128];
				derive_label_from_path(paths[i], label, sizeof(label));
				bool fav = is_favorite(paths[i]);
				fb_draw_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
				                 label, "", "", 0, fav, &pal);
			}

			/* Sleek core + page strip right above bottom keycap bar */
			fb_fill_rect(0, g_ui.h - 74, g_ui.w, 32, ui_rgb(15, 13, 24));
			fb_fill_rect(0, g_ui.h - 74, g_ui.w, 1, pal.border);
			int cx = fb_draw_text(UI_FONT_BADGE, 20, g_ui.h - 66, "Core:", pal.acc_soft);
			fb_draw_text_ellipsis(UI_FONT_SUB, cx + 8, g_ui.h - 67, 360, cname, pal.txt);
			char pg[64];
			snprintf(pg, sizeof(pg), "%d / %d   (L1/R1: Page)", sel + 1, nroms);
			int pgw = fb_measure_text(UI_FONT_BADGE, pg);
			fb_draw_text(UI_FONT_BADGE, g_ui.w - 18 - pgw, g_ui.h - 66, pg, pal.txt_dim);

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Play", &pal);
			kx = fb_draw_keycap(kx, g_ui.h - 33, "X", "Core", &pal);
			kx = fb_draw_keycap(kx, g_ui.h - 33, "Y", "Fav", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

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
				for (int i = 0; i < nroms; i++)
					free(paths[i]);
				nroms = load_favorites_list(paths);
			}
		} else if (ev == EV_X) {
			char chosen[256] = "";
			if (pick_core_for_game(fds, *pcount, sys_idx, paths[sel], cur_core, chosen, sizeof(chosen))) {
				launch_rom_with_core(fds, pcount, paths[sel], chosen);
			}
		} else if (ev == EV_SELECT && !is_fav_view && sys_idx >= 0) {
			run_surprise_me(fds, pcount, sys_idx);
		} else if (ev == EV_CONFIRM) {
			if (cur_core[0])
				launch_rom_with_core(fds, pcount, paths[sel], cur_core);
		}
	}

	for (int i = 0; i < nroms; i++)
		free(paths[i]);
}

static bool has_portmaster_script(char *out, size_t sz)
{
	if (access("/roms/ports/PortMaster.sh", R_OK) == 0) {
		if (out && sz) snprintf(out, sz, "/roms/ports/PortMaster.sh");
		return true;
	}
	if (access("/roms/ports/PortMaster/PortMaster.sh", R_OK) == 0) {
		if (out && sz) snprintf(out, sz, "/roms/ports/PortMaster/PortMaster.sh");
		return true;
	}
	return false;
}

static int count_ports_entries(bool *has_pm_out)
{
	bool has_pm = has_portmaster_script(NULL, 0);
	if (has_pm_out) *has_pm_out = has_pm;
	int n = 0;
	DIR *d = opendir("/roms/ports");
	if (d) {
		struct dirent *e;
		while ((e = readdir(d)) != NULL) {
			if (e->d_name[0] == '.') continue;
			size_t len = strlen(e->d_name);
			if (len > 3 && strcasecmp(e->d_name + len - 3, ".sh") == 0) {
				if (strcasecmp(e->d_name, "PortMaster.sh") == 0)
					continue;
				n++;
			}
		}
		closedir(d);
	}
	return n;
}

static void launch_port_script(int fds[MAX_INPUT_FDS], int *pcount,
                               const char *script_path, const char *display_name)
{
	close_input_devices(fds, *pcount);
	setenv("HOME", "/root", 1);
	setenv("SDL_VIDEODRIVER", "kmsdrm", 1);
	setenv("SDL_AUDIODRIVER", "alsa", 1);
	setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "0x1209/0x3500", 1);
	setenv("LIBGL_DRIVERS_PATH", "/usr/lib/dri", 1);
	setenv("SSL_CERT_FILE", "/etc/ssl/certs/ca-certificates.crt", 1);
	setenv("REQUESTS_CA_BUNDLE", "/etc/ssl/certs/ca-certificates.crt", 1);
	setenv("ANALOG_STICKS", "2", 1);
	setenv("ANALOGSTICKS", "2", 1);

	const char *shell = (access("/bin/bash", X_OK) == 0) ? "/bin/bash" : "/bin/sh";
	char msg[96];
	if (strstr(display_name, "PortMaster"))
		snprintf(msg, sizeof(msg), "Loading PortMaster...");
	else
		snprintf(msg, sizeof(msg), "Launching Port: %.22s...", display_name);
	const char *args[3] = { shell, script_path, NULL };
	run_child(args, "/roms/ports", msg, "/roms/portmaster.log");

	*pcount = open_input_devices(fds);
	drain_inputs(fds, *pcount);
}

static int cmp_str_ci(const void *a, const void *b)
{
	return strcasecmp(*(const char *const *)a, *(const char *const *)b);
}

static void run_ports_menu(int fds[MAX_INPUT_FDS], int *pcount)
{
	int sel = 0;
	const int vis = 8;
	drain_inputs(fds, *pcount);

	while (1) {
		char *scripts[256];
		char *names[256];
		bool is_pm[256];
		int n = 0;

		char pm_path[256] = "";
		if (has_portmaster_script(pm_path, sizeof(pm_path))) {
			scripts[n] = strdup(pm_path);
			names[n] = strdup("PortMaster");
			is_pm[n] = true;
			n++;
		}

		char *port_files[255];
		int np = 0;
		DIR *d = opendir("/roms/ports");
		if (d) {
			struct dirent *e;
			while ((e = readdir(d)) != NULL && np < 255) {
				if (e->d_name[0] == '.') continue;
				size_t len = strlen(e->d_name);
				if (len > 3 && strcasecmp(e->d_name + len - 3, ".sh") == 0) {
					if (strcasecmp(e->d_name, "PortMaster.sh") == 0)
						continue;
					port_files[np++] = strdup(e->d_name);
				}
			}
			closedir(d);
		}
		if (np > 1)
			qsort(port_files, (size_t)np, sizeof(char *), cmp_str_ci);

		for (int i = 0; i < np && n < 256; i++) {
			char full[512];
			snprintf(full, sizeof(full), "/roms/ports/%s", port_files[i]);
			char lbl[128];
			snprintf(lbl, sizeof(lbl), "%s", port_files[i]);
			size_t ll = strlen(lbl);
			if (ll > 3) lbl[ll - 3] = '\0';
			scripts[n] = strdup(full);
			names[n] = strdup(lbl);
			is_pm[n] = false;
			n++;
			free(port_files[i]);
		}

		if (n == 0) {
			show_ui_notice(fds, *pcount, "PortMaster & Ports",
			               "No ports installed in /roms/ports/ yet.",
			               "Install PortMaster or copy .sh ports into /roms/ports/.");
			break;
		}
		if (sel >= n) sel = n - 1;

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			char sub_h[32];
			int game_cnt = n - (is_pm[0] ? 1 : 0);
			snprintf(sub_h, sizeof(sub_h), "%d port%s", game_cnt, game_cnt == 1 ? "" : "s");
			fb_clear(pal.bg);
			fb_draw_top_bar("PortMaster", sub_h, &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			int start = (sel >= vis) ? sel - (vis - 1) : 0;
			int end = (start + vis < n) ? start + vis : n;
			int y0 = 64, row_h = 44;
			for (int i = start; i < end; i++) {
				if (is_pm[i]) {
					fb_draw_tagged_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
					                        "PM", ui_rgb(92, 22, 84), ui_rgb(244, 143, 220), false,
					                        "PortMaster", "Browse & download ports (Wi-Fi)", "APP", 1, &pal);
				} else {
					fb_draw_tagged_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
					                        "PORT", ui_rgb(56, 30, 92), ui_rgb(196, 165, 255), false,
					                        names[i], "", "PLAY", 2, &pal);
				}
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Launch", &pal);
			kx = fb_draw_keycap(kx, g_ui.h - 33, "L1/R1", "Page", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, *pcount);
		char chosen_script[512] = "";
		char chosen_name[128] = "";
		bool do_launch = false;

		if (ev == EV_UP)
			sel = (sel + n - 1) % n;
		else if (ev == EV_DOWN)
			sel = (sel + 1) % n;
		else if (ev == EV_L)
			sel = (sel >= vis) ? (sel - vis) : 0;
		else if (ev == EV_R)
			sel = (sel + vis < n) ? (sel + vis) : (n - 1);
		else if (ev == EV_BACK) {
			for (int i = 0; i < n; i++) { free(scripts[i]); free(names[i]); }
			break;
		} else if (ev == EV_CONFIRM) {
			snprintf(chosen_script, sizeof(chosen_script), "%s", scripts[sel]);
			snprintf(chosen_name, sizeof(chosen_name), "%s", names[sel]);
			do_launch = true;
		}

		for (int i = 0; i < n; i++) {
			free(scripts[i]);
			free(names[i]);
		}

		if (do_launch)
			launch_port_script(fds, pcount, chosen_script, chosen_name);
	}
}

static void run_game_browser(int fds[MAX_INPUT_FDS], int *pcount)
{
	int sel = 0;
	drain_inputs(fds, *pcount);

	while (1) {
		int sys_map[SYSTEM_COUNT + 4];
		int sys_counts[SYSTEM_COUNT + 4];
		int nitems = 0;
		int total_roms = 0;

		char *tmp_favs[MAX_BROWSE_ROMS];
		int nfavs = load_favorites_list(tmp_favs);
		for (int i = 0; i < nfavs; i++)
			free(tmp_favs[i]);

		sys_map[nitems] = -1; /* Favorites */
		sys_counts[nitems] = nfavs;
		nitems++;

		int surprise_slot = nitems;
		sys_map[nitems] = -2; /* Surprise Me! */
		sys_counts[nitems] = 0;
		nitems++;

		sys_map[nitems] = -3; /* IndigOS Games */
		sys_counts[nitems] = mg_count_unlocked();
		nitems++;

		bool has_pm = false;
		int nports = count_ports_entries(&has_pm);
		if (has_pm || nports > 0) {
			sys_map[nitems] = -4; /* PortMaster & Ports */
			sys_counts[nitems] = nports;
			nitems++;
		}

		for (int i = 0; i < SYSTEM_COUNT; i++) {
			int c = count_system_roms(i);
			if (c > 0) {
				sys_map[nitems] = i;
				sys_counts[nitems] = c;
				total_roms += c;
				nitems++;
			}
		}
		sys_counts[surprise_slot] = total_roms;
		g_total_roms_cached = total_roms;

		if (sel >= nitems)
			sel = 0;

		const int vis = 8;
		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);
			fb_clear(pal.bg);
			fb_draw_top_bar("Browse Games", "Systems", &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			int start = (sel >= vis) ? sel - (vis - 1) : 0;
			int end = (start + vis < nitems) ? start + vis : nitems;
			int y0 = 64, row_h = 44;
			for (int i = start; i < end; i++) {
				char cnt_str[16];
				snprintf(cnt_str, sizeof(cnt_str), "%d", sys_counts[i]);
				if (sys_map[i] == -1) {
					fb_draw_tagged_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
					                        "", ui_rgb(56, 42, 12), pal.gold, true,
					                        "Favorites", "Quick access", cnt_str, 1, &pal);
				} else if (sys_map[i] == -2) {
					fb_draw_tagged_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
					                        "RNG", pal.pill_hov, pal.acc_soft, false,
					                        "Surprise Me!", "Random game from your library", "ROLL", 1, &pal);
				} else if (sys_map[i] == -3) {
					char mg_badge[16];
					snprintf(mg_badge, sizeof(mg_badge), "%d/%d", sys_counts[i], MINIGAME_COUNT);
					fb_draw_tagged_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
					                        "OS", ui_rgb(6, 95, 70), ui_rgb(110, 231, 183), false,
					                        "IndigOS Games", "Originals & Scavenger Hunt", mg_badge,
					                        sys_counts[i] == MINIGAME_COUNT ? 2 : 1, &pal);
				} else if (sys_map[i] == -4) {
					char pm_badge[16];
					if (sys_counts[i] > 0)
						snprintf(pm_badge, sizeof(pm_badge), "%d", sys_counts[i]);
					else
						snprintf(pm_badge, sizeof(pm_badge), "APP");
					fb_draw_tagged_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
					                        "PM", ui_rgb(92, 22, 84), ui_rgb(244, 143, 220), false,
					                        "PortMaster & Ports", "Native PC & indie ports", pm_badge, 1, &pal);
				} else {
					int si = sys_map[i];
					uint32_t tbg = ui_rgb(SYSTEMS[si].bg_r, SYSTEMS[si].bg_g, SYSTEMS[si].bg_b);
					uint32_t tfg = ui_rgb(SYSTEMS[si].fg_r, SYSTEMS[si].fg_g, SYSTEMS[si].fg_b);
					fb_draw_tagged_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
					                        SYSTEMS[si].tag, tbg, tfg, false,
					                        SYSTEMS[si].name, SYSTEMS[si].core_hint, cnt_str, 1, &pal);
				}
			}

			if (nitems == 3) {
				const char *tip = "Copy ROMs into /roms/GBA, /roms/PS1, /roms/SNES, etc. to browse!";
				int tw = fb_measure_text(UI_FONT_SUB, tip);
				fb_draw_text(UI_FONT_SUB, (g_ui.w - tw) / 2, g_ui.h - 86, tip, pal.txt_dim);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Open", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, *pcount);
		if (ev == EV_UP) {
			sel = (sel + nitems - 1) % nitems;
		} else if (ev == EV_DOWN) {
			sel = (sel + 1) % nitems;
		} else if (ev == EV_L) {
			sel = (sel >= vis) ? (sel - vis) : 0;
		} else if (ev == EV_R) {
			sel = (sel + vis < nitems) ? (sel + vis) : (nitems - 1);
		} else if (ev == EV_BACK) {
			break;
		} else if (ev == EV_CONFIRM) {
			if (sys_map[sel] == -1)
				browse_rom_list(fds, pcount, "Favorites", -1, true);
			else if (sys_map[sel] == -2)
				run_surprise_me(fds, pcount, -1);
			else if (sys_map[sel] == -3)
				run_builtin_games_menu(fds, *pcount);
			else if (sys_map[sel] == -4)
				run_ports_menu(fds, pcount);
			else
				browse_rom_list(fds, pcount, SYSTEMS[sys_map[sel]].name, sys_map[sel], false);
		}
	}
}

static int run_power_popup(int fds[MAX_INPUT_FDS], int count)
{
	/* Returns: 0 = Cancel, 1 = Power Off, 2 = Reboot */
	int psel = 0; /* 0 = Power Off, 1 = Reboot, 2 = Cancel */
	drain_inputs(fds, count);

	while (1) {
		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("IndigOS", "Power Options", &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			int cw = 440, ch = 266;
			int cx = (g_ui.w - cw) / 2, cy = (g_ui.h - ch) / 2 - 4;
			fb_draw_rounded_box(cx - 3, cy - 3, cw + 6, ch + 6, 18, pal.row_hov, true, pal.accent, 2);
			fb_draw_rounded_box(cx, cy, cw, ch, 16, pal.bar_bg, true, pal.accent, 2);

			const char *hdr = "Power Options";
			int hw = fb_measure_text(UI_FONT_TITLE, hdr);
			fb_draw_text(UI_FONT_TITLE, cx + (cw - hw) / 2, cy + 20, hdr, pal.txt);

			const char *sub = "Choose an option";
			int sw = fb_measure_text(UI_FONT_SUB, sub);
			fb_draw_text(UI_FONT_SUB, cx + (cw - sw) / 2, cy + 54, sub, pal.txt_dim);

			const char *opts[3] = { "Power Off", "Reboot", "Cancel" };
			for (int i = 0; i < 3; i++) {
				int oy = cy + 92 + i * 54;
				int ow = cw - 56, oh = 44;
				int ox = cx + 28;
				bool is_s = (i == psel);
				uint32_t bg = is_s ? pal.row_hov : pal.pill_bg;
				uint32_t bor = is_s ? pal.accent : pal.border;
				uint32_t tc = (i == 0 && !is_s) ? pal.red : (is_s ? pal.txt : pal.txt_dim);
				fb_draw_rounded_box(ox, oy, ow, oh, 10, bg, true, bor, is_s ? 2 : 1);
				if (is_s)
					fb_draw_rounded_box(ox, oy + 7, 5, oh - 14, 2, pal.acc_soft, true, 0, 0);
				ui_font_id_t fid = is_s ? UI_FONT_ITEM_B : UI_FONT_ITEM;
				int tw = fb_measure_text(fid, opts[i]);
				int th = g_ui.fonts[fid].px_size;
				fb_draw_text(fid, ox + (ow - tw) / 2, oy + (oh - th) / 2 - 1, opts[i], tc);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Confirm", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Cancel", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_UP)
			psel = (psel + 2) % 3;
		else if (ev == EV_DOWN)
			psel = (psel + 1) % 3;
		else if (ev == EV_BACK)
			return 0;
		else if (ev == EV_CONFIRM) {
			if (psel == 0) return 1;
			if (psel == 1) return 2;
			return 0;
		}
	}
}

static void show_welcome_v2_if_needed(int fds[MAX_INPUT_FDS], int count)
{
	if (access("/roms/config/welcomed_v2", F_OK) == 0)
		return;

	if (fb_ui_open()) {
		const char *nums[3]  = { "1", "2", "3" };
		const char *heads[3] = {
			"In-Game Hotkeys",
			"Make It Yours",
			"Psst... Hidden Secrets!"
		};
		const char *desc[3] = {
			"Hold MENU + X for Quick Menu, MENU + R1 to Save State, MENU + L1 to Load State, MENU + R2 for Fast Forward, and MENU + START to quit.",
			"Open Settings for 6 Accent Themes (syncs RetroArch too!), 5 Boot Splashes or your own boot.jpg, Text Size, CPU Profiles & 12h/24h Clock.",
			"5 original IndigOS Games are hidden as Easter eggs across the OS! Open Browse Games -> IndigOS Games to start the scavenger hunt!"
		};

		int sel = 0;
		int scroll_tick = 0;
		int last_axis_y = 0;
		int bat_pct = -1;
		bool chg = false;
		int ram_mb = 0;
		bool show_ram = read_retroarch_bool("memory_show");
		int stat_tick = 0;

		struct pollfd pfds[MAX_INPUT_FDS + 1];
		for (int i = 0; i < count; i++) {
			pfds[i].fd = fds[i];
			pfds[i].events = POLLIN;
		}
		pfds[count].fd = STDIN_FILENO;
		pfds[count].events = POLLIN;

		drain_inputs(fds, count);

		bool done = false;
		while (!done) {
			if (stat_tick % 30 == 0) {
				read_bat_info(&bat_pct, &chg);
				ram_mb = read_ram_used_mb();
			}
			stat_tick++;

			ui_palette_t pal = ui_palette_for_theme(current_theme);
			fb_clear(pal.bg);
			fb_draw_top_bar("IndigOS", INDIGOS_VERSION, &pal,
			                show_ram, ram_mb, bat_pct, chg);

			int cw = 564, ch = 348;
			int cx = (g_ui.w - cw) / 2, cy = 68;
			fb_draw_rounded_box(cx - 3, cy - 3, cw + 6, ch + 6, 18, pal.row_hov, true, pal.accent, 2);
			fb_draw_rounded_box(cx, cy, cw, ch, 16, pal.bar_bg, true, pal.accent, 2);

			/* Header with pixel handheld icon */
			int tx = cx + 26;
			if (g_ui.icon_rgba) {
				fb_draw_icon_scaled(cx + 24, cy + 18, 2);
				tx = cx + 24 + g_ui.icon_w * 2 + 16;
			}
			fb_draw_text(UI_FONT_TITLE, tx, cy + 18, "Welcome to IndigOS " INDIGOS_VERSION "!", pal.txt);
			fb_draw_text(UI_FONT_SUB, tx, cy + 50, "Highlight a tip to read more, then press MENU!", pal.acc_soft);

			fb_fill_rect(cx + 22, cy + 82, cw - 44, 1, pal.border);

			int text_x = cx + 74;
			int text_clip_x1 = cx + cw - 34;
			int text_w = text_clip_x1 - text_x;

			for (int i = 0; i < 3; i++) {
				int ry = cy + 96 + i * 66;
				bool is_sel = (i == sel);
				uint32_t bor = (i == 2) ? pal.gold : (is_sel ? pal.accent : pal.border);
				uint32_t bg  = is_sel ? pal.row_hov : pal.pill_bg;
				fb_draw_rounded_box(cx + 22, ry, cw - 44, 56, 10, bg, true, bor, is_sel ? 2 : 1);
				if (is_sel)
					fb_draw_rounded_box(cx + 22, ry + 8, 5, 40, 2, (i == 2) ? pal.gold : pal.acc_soft, true, 0, 0);

				uint32_t ncol = (i == 2) ? pal.gold : (is_sel ? pal.txt : pal.acc_soft);
				fb_draw_rounded_box(cx + 34, ry + 14, 28, 28, 8, is_sel ? pal.pill_bg : pal.row_hov, true, ncol, 1);
				int nw = fb_measure_text(UI_FONT_BADGE, nums[i]);
				fb_draw_text(UI_FONT_BADGE, cx + 34 + (28 - nw) / 2, ry + 19, nums[i], ncol);

				fb_draw_text(UI_FONT_ITEM_B, text_x, ry + 7, heads[i], (i == 2) ? pal.gold : pal.txt);

				int full_w = fb_measure_text(UI_FONT_SUB, desc[i]);
				if (is_sel && full_w > text_w) {
					int max_off = full_w - text_w + 18;
					int pause_start = 22;
					int scroll_frames = (max_off + 1) / 2;
					int pause_end = 30;
					int cycle = pause_start + scroll_frames + pause_end;
					int t = scroll_tick % cycle;
					int off = 0;
					if (t > pause_start) {
						int st = t - pause_start;
						off = st * 2;
						if (off > max_off) off = max_off;
					}
					fb_draw_text_clipped(UI_FONT_SUB, text_x - off, ry + 32,
					                     text_x, text_clip_x1, desc[i], pal.txt);
				} else {
					fb_draw_text_ellipsis(UI_FONT_SUB, text_x, ry + 32, text_w, desc[i],
					                      is_sel ? pal.txt : pal.txt_dim);
				}
			}

			const char *foot = "Press MENU to enter IndigOS";
			int fw = fb_measure_text(UI_FONT_BADGE, foot);
			fb_draw_text(UI_FONT_BADGE, cx + (cw - fw) / 2, cy + ch - 32, foot, pal.acc_soft);

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			kx = fb_draw_keycap(kx, g_ui.h - 33, "UP/DN", "Select Tip", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "MENU", "Continue", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();

			int r = poll(pfds, (nfds_t)(count + 1), 33);
			scroll_tick++;
			if (r <= 0)
				continue;

			for (int i = 0; i < count; i++) {
				if (!(pfds[i].revents & POLLIN))
					continue;
				struct input_event ev;
				while (read(fds[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
					if (ev.type == EV_KEY && ev.value == 1) {
						if (ev.code == BTN_DPAD_UP || ev.code == KEY_UP) {
							sel = (sel + 2) % 3;
							scroll_tick = 0;
						} else if (ev.code == BTN_DPAD_DOWN || ev.code == KEY_DOWN ||
						           ev.code == BTN_EAST) {
							sel = (sel + 1) % 3;
							scroll_tick = 0;
						} else if (ev.code == BTN_MODE || ev.code == KEY_ESC) {
							done = true;
						}
					} else if (ev.type == EV_ABS && ev.code == ABS_Y) {
						if (ev.value < -16000 && last_axis_y != -1) {
							last_axis_y = -1;
							sel = (sel + 2) % 3;
							scroll_tick = 0;
						} else if (ev.value > 16000 && last_axis_y != 1) {
							last_axis_y = 1;
							sel = (sel + 1) % 3;
							scroll_tick = 0;
						} else if (ev.value >= -8000 && ev.value <= 8000) {
							last_axis_y = 0;
						}
					}
				}
			}

			if (pfds[count].revents & POLLIN) {
				unsigned char kch = 0;
				if (read(STDIN_FILENO, &kch, 1) == 1) {
					if (kch == 'w' || kch == 'k') { sel = (sel + 2) % 3; scroll_tick = 0; }
					else if (kch == 's' || kch == 'j') { sel = (sel + 1) % 3; scroll_tick = 0; }
					else if (kch == 27 || kch == 'q') done = true;
				}
			}
		}
		drain_inputs(fds, count);
	}

	mkdir("/roms/config", 0755);
	write_text_file("/roms/config/welcomed_v2", "1\n");
	sync();
}

static bool is_skip_boot_held(int fds[MAX_INPUT_FDS], int count)
{
	unsigned char bits[(KEY_MAX + 7) / 8];
	for (int i = 0; i < count; i++) {
		memset(bits, 0, sizeof(bits));
		if (ioctl(fds[i], EVIOCGKEY(sizeof(bits)), bits) >= 0) {
			if ((bits[BTN_SOUTH / 8] & (1u << (BTN_SOUTH % 8))) ||
			    (bits[BTN_MODE / 8]  & (1u << (BTN_MODE % 8))))
				return true;
		}
	}
	return false;
}

static void launch_last_game(int fds[MAX_INPUT_FDS], int *count, const last_game_t *lg)
{
	if (!lg || !lg->valid || access(lg->rom_path, R_OK) != 0)
		return;
	if (lg->is_drastic) {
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
			close_input_devices(fds, *count);
			setenv("SDL_VIDEODRIVER", "kmsdrm", 1);
			setenv("SDL_AUDIODRIVER", "dummy", 1);
			setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "0x1209/0x3500", 1);
			const char *args[3] = { drastic_bin, lg->rom_path, NULL };
			run_child(args, drastic_dir, "Resuming NDS game... :)", "/roms/drastic.log");
			*count = open_input_devices(fds);
			drain_inputs(fds, *count);
		}
	} else {
		if (access(lg->core_path, R_OK) != 0)
			return;
		write_text_file("/roms/config/last_engine", "retroarch\n");
		close_input_devices(fds, *count);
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
		args[n++] = lg->core_path;
		args[n++] = lg->rom_path;
		args[n] = NULL;
		run_child(args, "/roms", "Resuming last game... :)", NULL);
		*count = open_input_devices(fds);
		drain_inputs(fds, *count);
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

	show_welcome_v2_if_needed(fds, count);
	minigames_check_reboot_unlock(fds, count);

	/* Optional Boot to Last Game: runs at most once per real boot, hold B or MENU to skip */
	if (access("/tmp/indigos-boot-resume-done", F_OK) != 0) {
		write_text_file("/tmp/indigos-boot-resume-done", "1\n");
		char blg[16] = "";
		read_first_line("/roms/config/boot_last_game", blg, sizeof(blg));
		if (blg[0] == '1' && nrecent > 0 && !is_skip_boot_held(fds, count)) {
			launch_last_game(fds, &count, &recent[0]);
			nrecent = load_recent_games(recent);
			resume_idx = 0;
		}
	}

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
					show_ui_notice(fds, count, "Resume",
					               "No recently played game found yet.",
					               "Launch a game in RetroArch or Browse Games first!");
					drain_inputs(fds, count);
					break;
				}
				launch_last_game(fds, &count, &recent[resume_idx]);
				nrecent = load_recent_games(recent);
				resume_idx = 0;
				break;
			}
			case ACTION_BROWSE:
				run_game_browser(fds, &count);
				nrecent = load_recent_games(recent);
				resume_idx = 0;
				drain_inputs(fds, count);
				break;
			case ACTION_DRASTIC: {
				minigames_try_unlock(fds, count, MG_BLOCKS);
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
						const int vis = 8;
						drain_inputs(fds, count);
						while (1) {
							if (fb_ui_open()) {
								ui_palette_t pal = ui_palette_for_theme(current_theme);
								int bat_pct = -1;
								bool chg = false;
								read_bat_info(&bat_pct, &chg);
								char sub_h[32];
								snprintf(sub_h, sizeof(sub_h), "%d NDS games", nroms);
								fb_clear(pal.bg);
								fb_draw_top_bar("DraStic", sub_h, &pal,
								                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

								int start = (rsel >= vis) ? rsel - (vis - 1) : 0;
								int end = (start + vis < nroms) ? start + vis : nroms;
								int y0 = 64, row_h = 44;
								for (int i = start; i < end; i++) {
									char lbl[128];
									derive_label_from_path(roms[i], lbl, sizeof(lbl));
									fb_draw_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == rsel),
									                 lbl, "", "", 0, false, &pal);
								}

								fb_draw_bottom_bar_bg(&pal);
								int kx = 18;
								kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Launch", &pal);
								kx = fb_draw_keycap(kx, g_ui.h - 33, "L1/R1", "Page", &pal);
								fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
								char pos[24];
								snprintf(pos, sizeof(pos), "%d / %d", rsel + 1, nroms);
								int pw = fb_measure_text(UI_FONT_BADGE, pos);
								fb_draw_text(UI_FONT_BADGE, g_ui.w - 18 - pw, g_ui.h - 29, pos, pal.txt_dim);
								fb_ui_present();
							}
							nav_event_t rev = wait_nav_event(fds, count);
							if (rev == EV_UP)
								rsel = (rsel + nroms - 1) % nroms;
							else if (rev == EV_DOWN)
								rsel = (rsel + 1) % nroms;
							else if (rev == EV_L)
								rsel = (rsel >= vis) ? (rsel - vis) : 0;
							else if (rev == EV_R)
								rsel = (rsel + vis < nroms) ? (rsel + vis) : (nroms - 1);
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
						run_child(args, drastic_dir, "Loading DraStic (NDS)...", "/roms/drastic.log");
						nrecent = load_recent_games(recent);
						resume_idx = 0;
						count = open_input_devices(fds);
						drain_inputs(fds, count);
					}
				} else {
					show_ui_notice(fds, count, "DraStic",
					               "DraStic binary not installed yet.",
					               "Copy your aarch64 DraStic files into /roms/drastic/ to enable.");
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
			case ACTION_POWER: {
				int choice = run_power_popup(fds, count);
				if (choice == 2) {
					minigames_mark_reboot_pending();
					draw_loading_screen("Rebooting IndigOS...");
					sync();
					if (system("/sbin/reboot") != 0) {
						/* fallback */
					}
					sleep(5);
				} else if (choice == 1) {
					draw_loading_screen("Powering off IndigOS...");
					sync();
					if (system("/sbin/poweroff") != 0) {
						/* fallback */
					}
					sleep(5);
				}
				drain_inputs(fds, count);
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
