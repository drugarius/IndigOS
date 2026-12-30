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

#define INDIGOS_VERSION "v2.2"
#define MAX_INPUT_FDS 16
#define MAX_RECENT 5

typedef enum {
	ACTION_BROWSE = 0,
	ACTION_RESUME,
	ACTION_RETROARCH,
	ACTION_DRASTIC,
	ACTION_SETTINGS,
	ACTION_POWER,
	ACTION_COUNT
} menu_action_t;

static const char *MENU_LABELS[ACTION_COUNT] = {
	"Browse Games  (Favorites & Systems)",
	"Resume Last Game",
	"RetroArch  -  Ready Player 1",
	"DraStic    (Nintendo DS - Standalone)",
	"Settings",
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
			case ACTION_SETTINGS:
				snprintf(title, sizeof(title), "Settings");
				snprintf(sub, sizeof(sub), "System, Wi-Fi, Themes & Game Options");
				if (wifi_on) {
					snprintf(badge, sizeof(badge), "Wi-Fi ON");
					tone = 2;
				}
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
		while (fgets(buf, sizeof(buf), rfp)) {
			size_t n = strlen(buf);
			while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
				buf[--n] = '\0';
			if (n == 0)
				continue;
			if (nlines < 16) {
				snprintf(lines[nlines++], 96, "%s", buf);
			} else {
				memmove(lines[0], lines[1], 15 * 96);
				snprintf(lines[15], 96, "%s", buf);
			}
			render_wifi_card(turning_off ? "STOPPING" : "CONNECTING", 1,
			                 turning_off ? "Disabling Wi-Fi & SSH" : "Enabling Wi-Fi & SSH",
			                 lines, nlines, false);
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

#define MAX_WIFI_SAVED 24
#define MAX_WIFI_SCAN  30

typedef struct {
	char ssid[96];
	char pass[96];
} wifi_saved_t;

typedef struct {
	int signal_dbm;
	bool is_open;
	char ssid[96];
} wifi_scan_item_t;

static int wifi_load_saved(wifi_saved_t out[MAX_WIFI_SAVED])
{
	FILE *f = fopen("/roms/wifi.txt", "r");
	if (!f)
		return 0;
	int count = 0;
	char line[256];
	char cur_ssid[96] = "";
	bool have_ssid = false;
	while (fgets(line, sizeof(line), f)) {
		size_t n = strlen(line);
		while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
			line[--n] = '\0';
		char *p = line;
		while (*p == ' ' || *p == '\t')
			p++;
		if (*p == '\0' || *p == '#')
			continue;
		if (!have_ssid) {
			snprintf(cur_ssid, sizeof(cur_ssid), "%s", p);
			have_ssid = true;
		} else {
			if (strcmp(cur_ssid, "YOUR_WIFI_NAME") != 0 && count < MAX_WIFI_SAVED) {
				snprintf(out[count].ssid, sizeof(out[count].ssid), "%s", cur_ssid);
				snprintf(out[count].pass, sizeof(out[count].pass), "%s", p);
				count++;
			}
			have_ssid = false;
		}
	}
	fclose(f);
	return count;
}

static bool wifi_write_saved(const wifi_saved_t *items, int count)
{
	FILE *f = fopen("/roms/wifi.txt", "w");
	if (!f)
		return false;
	fprintf(f, "# IndigOS Wi-Fi Networks (SSID on line 1, Password on line 2; __OPEN__ for open Wi-Fi)\n");
	for (int i = 0; i < count; i++) {
		fprintf(f, "%s\n%s\n\n", items[i].ssid, items[i].pass);
	}
	fclose(f);
	sync();
	return true;
}

static bool wifi_upsert_saved(const char *ssid, const char *pass)
{
	wifi_saved_t list[MAX_WIFI_SAVED];
	int count = wifi_load_saved(list);
	const char *stored_pass = (pass && pass[0]) ? pass : "__OPEN__";
	for (int i = 0; i < count; i++) {
		if (strcmp(list[i].ssid, ssid) == 0) {
			snprintf(list[i].pass, sizeof(list[i].pass), "%s", stored_pass);
			return wifi_write_saved(list, count);
		}
	}
	if (count >= MAX_WIFI_SAVED)
		count = MAX_WIFI_SAVED - 1;
	/* Put newest network first so it's easy to spot */
	for (int i = count; i > 0; i--)
		list[i] = list[i - 1];
	snprintf(list[0].ssid, sizeof(list[0].ssid), "%s", ssid);
	snprintf(list[0].pass, sizeof(list[0].pass), "%s", stored_pass);
	count++;
	return wifi_write_saved(list, count);
}

static bool wifi_is_saved(const wifi_saved_t *saved, int nsaved, const char *ssid)
{
	for (int i = 0; i < nsaved; i++) {
		if (strcmp(saved[i].ssid, ssid) == 0)
			return true;
	}
	return false;
}

/* Reusable 640x480 theme-matched On-Screen Keyboard (returns true on Done, false on Cancel) */
static bool ui_osk_prompt(int fds[MAX_INPUT_FDS], int count,
                          const char *title, const char *subtitle,
                          char *buf, size_t buf_sz, bool allow_empty)
{
	static const char *PAGES[3][4] = {
		{ "1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm_.@" },
		{ "!@#$%^&*()", "QWERTYUIOP", "ASDFGHJKL+", "ZXCVBNM/?!" },
		{ "~`!@#$%^&*", "()-_=+[]{}", ";:'\",.<>/?", "\\|12345678" }
	};
	static const char *PAGE_LABELS[3] = { "abc", "ABC", "Sym" };
	static const char *ACT_LABELS[4]  = { "SHIFT", "SPACE", "DEL", "DONE" };

	if (!fb_ui_open())
		return false;

	int page = 0;
	int row = 1, col = 0; /* start on 'q' */
	size_t len = strlen(buf);
	if (len >= buf_sz) {
		len = buf_sz - 1;
		buf[len] = '\0';
	}

	while (1) {
		ui_palette_t pal = ui_palette_for_theme(current_theme);
		int bat_pct = -1;
		bool chg = false;
		read_bat_info(&bat_pct, &chg);

		fb_clear(pal.bg);
		fb_draw_top_bar(title, PAGE_LABELS[page], &pal,
		                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

		/* Subtitle + text input box */
		if (subtitle && subtitle[0])
			fb_draw_text_ellipsis(UI_FONT_SUB, 24, 62, g_ui.w - 48, subtitle, pal.txt_dim);

		int bx = 24, by = 86, bw = g_ui.w - 48, bh = 46;
		fb_draw_rounded_box(bx, by, bw, bh, 10, pal.bar_bg, true, pal.accent, 2);

		char disp[128];
		snprintf(disp, sizeof(disp), "%s_", buf);
		/* Keep right end visible if text is long */
		const char *show = disp;
		while (*show && fb_measure_text(UI_FONT_ITEM_B, show) > bw - 28)
			show++;
		fb_draw_text(UI_FONT_ITEM_B, bx + 14, by + 12, show, pal.txt);

		/* 4 rows x 10 character keys */
		int kx0 = 24, ky0 = 148;
		int kw = 55, kh = 46, gap_x = 4, gap_y = 6;
		for (int r = 0; r < 4; r++) {
			for (int c = 0; c < 10; c++) {
				int x = kx0 + c * (kw + gap_x);
				int y = ky0 + r * (kh + gap_y);
				bool sel = (row == r && col == c);
				uint32_t bg = sel ? pal.row_hov : pal.pill_bg;
				uint32_t bd = sel ? pal.accent : pal.border;
				fb_draw_rounded_box(x, y, kw, kh, 8, bg, true, bd, sel ? 2 : 1);
				char ch_s[2] = { PAGES[page][r][c], '\0' };
				int tw = fb_measure_text(UI_FONT_ITEM_B, ch_s);
				fb_draw_text(UI_FONT_ITEM_B, x + (kw - tw) / 2, y + 11, ch_s,
				             sel ? pal.txt : pal.acc_soft);
			}
		}

		/* Row 4: 4 wide action keys */
		int ay = ky0 + 4 * (kh + gap_y) + 4;
		int aw = 142, ah = 46, agap = 8;
		for (int c = 0; c < 4; c++) {
			int x = kx0 + c * (aw + agap);
			bool sel = (row == 4 && col == c);
			bool is_done = (c == 3);
			uint32_t bg = sel ? pal.row_hov : (is_done ? pal.bar_bg : pal.pill_bg);
			uint32_t bd = sel ? pal.accent : (is_done ? pal.green : pal.border);
			fb_draw_rounded_box(x, ay, aw, ah, 9, bg, true, bd, sel ? 2 : 1);
			char lbl[24];
			if (c == 0)
				snprintf(lbl, sizeof(lbl), "CASE (%s)", PAGE_LABELS[(page + 1) % 3]);
			else
				snprintf(lbl, sizeof(lbl), "%s", ACT_LABELS[c]);
			int tw = fb_measure_text(UI_FONT_BADGE, lbl);
			uint32_t tc = is_done ? pal.green : (sel ? pal.txt : pal.txt_dim);
			fb_draw_text(UI_FONT_BADGE, x + (aw - tw) / 2, ay + 14, lbl, tc);
		}

		fb_draw_bottom_bar_bg(&pal);
		int fx = 12;
		fx += fb_draw_keycap(fx, g_ui.h - 33, "A", "Type", &pal) + 8;
		fx += fb_draw_keycap(fx, g_ui.h - 33, "Y", "Del", &pal) + 8;
		fx += fb_draw_keycap(fx, g_ui.h - 33, "X", "Space", &pal) + 8;
		fx += fb_draw_keycap(fx, g_ui.h - 33, "L1", "Case", &pal) + 8;
		fx += fb_draw_keycap(fx, g_ui.h - 33, "SEL", "Done", &pal) + 8;
		fb_draw_keycap(fx, g_ui.h - 33, "B", "Cancel", &pal);
		fb_ui_present();

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_UP) {
			if (row == 4) {
				row = 3;
				col = (col * 10 + 1) / 4;
				if (col > 9) col = 9;
			} else if (row == 0) {
				row = 4;
				col = (col * 4) / 10;
			} else {
				row--;
			}
		} else if (ev == EV_DOWN) {
			if (row == 3) {
				row = 4;
				col = (col * 4) / 10;
			} else if (row == 4) {
				row = 0;
				col = (col * 10 + 1) / 4;
				if (col > 9) col = 9;
			} else {
				row++;
			}
		} else if (ev == EV_LEFT) {
			int ncols = (row == 4) ? 4 : 10;
			col = (col + ncols - 1) % ncols;
		} else if (ev == EV_RIGHT) {
			int ncols = (row == 4) ? 4 : 10;
			col = (col + 1) % ncols;
		} else if (ev == EV_L) {
			page = (page + 1) % 3;
		} else if (ev == EV_R) {
			row = 4;
			col = 3; /* Jump straight to DONE */
		} else if (ev == EV_Y) {
			if (len > 0)
				buf[--len] = '\0';
		} else if (ev == EV_X) {
			if (len + 1 < buf_sz) {
				buf[len++] = ' ';
				buf[len] = '\0';
			}
		} else if (ev == EV_SELECT) {
			if (len > 0 || allow_empty)
				return true;
		} else if (ev == EV_BACK) {
			return false;
		} else if (ev == EV_CONFIRM) {
			if (row < 4) {
				if (len + 1 < buf_sz) {
					buf[len++] = PAGES[page][row][col];
					buf[len] = '\0';
				}
			} else {
				if (col == 0) {
					page = (page + 1) % 3;
				} else if (col == 1) {
					if (len + 1 < buf_sz) {
						buf[len++] = ' ';
						buf[len] = '\0';
					}
				} else if (col == 2) {
					if (len > 0)
						buf[--len] = '\0';
				} else if (col == 3) {
					if (len > 0 || allow_empty)
						return true;
				}
			}
		}
	}
}

static void wifi_post_save_prompt(int fds[MAX_INPUT_FDS], int count,
                                  const char *ssid, bool was_online)
{
	char lines[8][96];
	int nlines = 0;
	snprintf(lines[nlines++], 96, "Saved '%s' to /roms/wifi.txt!", ssid);
	snprintf(lines[nlines++], 96, " ");
	if (was_online) {
		snprintf(lines[nlines++], 96, "Press A  ->  Reconnect Wi-Fi now using updated list");
		snprintf(lines[nlines++], 96, "Press B  ->  Return to Wi-Fi Manager");
	} else {
		snprintf(lines[nlines++], 96, "Wi-Fi radio is currently OFF (0%% battery used).");
		snprintf(lines[nlines++], 96, "Press A  ->  Turn Wi-Fi & SSH ON and connect now");
		snprintf(lines[nlines++], 96, "Press B  ->  Save Only (keep Wi-Fi OFF)");
	}
	render_wifi_card("SAVED", 2, "Network Saved", lines, nlines, false);

	/* Re-draw bottom bar with clear A / B choices */
	if (fb_ui_open()) {
		ui_palette_t pal = ui_palette_for_theme(current_theme);
		fb_draw_bottom_bar_bg(&pal);
		int fx = 18;
		fx += fb_draw_keycap(fx, g_ui.h - 33, "A", was_online ? "Reconnect" : "Connect Now", &pal) + 14;
		fb_draw_keycap(fx, g_ui.h - 33, "B", was_online ? "Done" : "Keep Wi-Fi OFF", &pal);
		draw_vol_bri_right(&pal);
		fb_ui_present();
	}

	while (1) {
		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_CONFIRM) {
			if (was_online) {
				int rc = system("/usr/bin/rg35xx-wifi off >/dev/null 2>&1");
				(void)rc;
			}
			toggle_wifi_ssh(fds, count);
			return;
		}
		if (ev == EV_BACK)
			return;
	}
}

static void wifi_scan_and_add(int fds[MAX_INPUT_FDS], int count, bool was_online)
{
	char msg[4][96];
	snprintf(msg[0], 96, "Scanning nearby Wi-Fi networks...");
	snprintf(msg[1], 96, was_online ? "Keeping current connection active."
	                                : "Radio will power right back OFF once scan finishes.");
	render_wifi_card("SCANNING", 1, "Scanning Nearby Wi-Fi", msg, 2, false);

	wifi_scan_item_t found[MAX_WIFI_SCAN];
	int nfound = 0;
	FILE *fp = popen("/usr/bin/rg35xx-wifi scan 2>/dev/null", "r");
	if (fp) {
		char line[192];
		while (fgets(line, sizeof(line), fp) && nfound < MAX_WIFI_SCAN) {
			size_t n = strlen(line);
			while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
				line[--n] = '\0';
			char *t1 = strchr(line, '\t');
			if (!t1) continue;
			*t1++ = '\0';
			char *t2 = strchr(t1, '\t');
			if (!t2) continue;
			*t2++ = '\0';
			if (*t2 == '\0') continue;
			found[nfound].signal_dbm = atoi(line);
			found[nfound].is_open = (strcmp(t1, "OPEN") == 0);
			snprintf(found[nfound].ssid, sizeof(found[nfound].ssid), "%s", t2);
			nfound++;
		}
		pclose(fp);
	}

	if (nfound == 0) {
		char err[4][96];
		snprintf(err[0], 96, "No Wi-Fi networks found nearby.");
		snprintf(err[1], 96, was_online ? "Try again or use Enter Network Manually."
		                                : "Wi-Fi radio has been powered back OFF.");
		render_wifi_card("NONE", 0, "No Networks Found", err, 2, true);
		wait_any_key_silent(fds, count);
		return;
	}

	wifi_saved_t saved[MAX_WIFI_SAVED];
	int nsaved = wifi_load_saved(saved);
	int sel = 0;
	const int per_page = 7;

	while (1) {
		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			char sub[48];
			snprintf(sub, sizeof(sub), "%d found", nfound);
			fb_draw_top_bar("Select Wi-Fi Network", sub, &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			int page_start = (sel / per_page) * per_page;
			int page_end = page_start + per_page;
			if (page_end > nfound) page_end = nfound;

			int ry = 66;
			for (int i = page_start; i < page_end; i++) {
				bool is_sel = (i == sel);
				int rh = 48;
				fb_draw_rounded_box(18, ry, g_ui.w - 36, rh, 10,
				                    is_sel ? pal.row_hov : pal.bar_bg, true,
				                    is_sel ? pal.accent : pal.border, is_sel ? 2 : 1);
				if (is_sel)
					fb_fill_rect(22, ry + 10, 4, rh - 20, pal.accent);

				const char *sig_txt = (found[i].signal_dbm >= -60) ? "Strong" :
				                      (found[i].signal_dbm >= -72) ? "Good" :
				                      (found[i].signal_dbm >= -82) ? "Fair" : "Weak";
				uint32_t sig_col = (found[i].signal_dbm >= -72) ? pal.green :
				                   (found[i].signal_dbm >= -82) ? pal.gold : pal.red;
				bool already = wifi_is_saved(saved, nsaved, found[i].ssid);

				char badge[48];
				snprintf(badge, sizeof(badge), "%s%s  %s",
				         already ? "Saved  " : "",
				         found[i].is_open ? "OPEN" : "WPA", sig_txt);
				int bw = fb_measure_text(UI_FONT_BADGE, badge) + 20;
				int bx = g_ui.w - 28 - bw;
				fb_draw_rounded_box(bx, ry + 11, bw, 26, 8, pal.pill_bg, true, pal.border, 1);
				fb_draw_text(UI_FONT_BADGE, bx + 10, ry + 16, badge, sig_col);

				fb_draw_text_ellipsis(is_sel ? UI_FONT_ITEM_B : UI_FONT_ITEM,
				                      36, ry + 14, bx - 48, found[i].ssid,
				                      is_sel ? pal.txt : pal.txt_dim);
				ry += 52;
			}

			fb_draw_bottom_bar_bg(&pal);
			int fx = 18;
			fx += fb_draw_keycap(fx, g_ui.h - 33, "A", "Select", &pal) + 12;
			fx += fb_draw_keycap(fx, g_ui.h - 33, "X", "Rescan", &pal) + 12;
			fb_draw_keycap(fx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_UP)
			sel = (sel + nfound - 1) % nfound;
		else if (ev == EV_DOWN)
			sel = (sel + 1) % nfound;
		else if (ev == EV_L) {
			sel -= per_page;
			if (sel < 0) sel = 0;
		} else if (ev == EV_R) {
			sel += per_page;
			if (sel >= nfound) sel = nfound - 1;
		} else if (ev == EV_X) {
			wifi_scan_and_add(fds, count, was_online);
			return;
		} else if (ev == EV_BACK) {
			return;
		} else if (ev == EV_CONFIRM) {
			char pass[96] = "";
			if (!found[sel].is_open) {
				char sub[128];
				snprintf(sub, sizeof(sub), "Network: %s  (leave blank if open)", found[sel].ssid);
				if (!ui_osk_prompt(fds, count, "Enter Wi-Fi Password", sub, pass, sizeof(pass), true))
					continue;
			}
			wifi_upsert_saved(found[sel].ssid, pass);
			wifi_post_save_prompt(fds, count, found[sel].ssid, was_online);
			return;
		}
	}
}

static void wifi_enter_manual(int fds[MAX_INPUT_FDS], int count, bool was_online)
{
	char ssid[96] = "";
	if (!ui_osk_prompt(fds, count, "Enter Network Name (SSID)",
	                   "Type exact Wi-Fi name (case-sensitive; radio stays OFF)",
	                   ssid, sizeof(ssid), false))
		return;

	char pass[96] = "";
	char sub[128];
	snprintf(sub, sizeof(sub), "Password for '%s' (leave blank for Open Wi-Fi)", ssid);
	if (!ui_osk_prompt(fds, count, "Enter Wi-Fi Password", sub, pass, sizeof(pass), true))
		return;

	wifi_upsert_saved(ssid, pass);
	wifi_post_save_prompt(fds, count, ssid, was_online);
}

static void wifi_manage_saved(int fds[MAX_INPUT_FDS], int count)
{
	wifi_saved_t saved[MAX_WIFI_SAVED];
	int nsaved = wifi_load_saved(saved);
	int sel = 0;
	const int per_page = 7;

	while (1) {
		if (sel >= nsaved && nsaved > 0)
			sel = nsaved - 1;

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			char sub[32];
			snprintf(sub, sizeof(sub), "%d saved", nsaved);
			fb_draw_top_bar("Saved Wi-Fi Networks", sub, &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			if (nsaved == 0) {
				fb_draw_rounded_box(24, 96, g_ui.w - 48, 120, 12, pal.bar_bg, true, pal.border, 1);
				fb_draw_text(UI_FONT_ITEM_B, 46, 124, "No saved Wi-Fi networks yet.", pal.txt);
				fb_draw_text(UI_FONT_SUB, 46, 158, "Use 'Scan & Add' or 'Enter Network Manually' to add one.", pal.txt_dim);
			} else {
				int page_start = (sel / per_page) * per_page;
				int page_end = page_start + per_page;
				if (page_end > nsaved) page_end = nsaved;
				int ry = 66;
				for (int i = page_start; i < page_end; i++) {
					bool is_sel = (i == sel);
					fb_draw_rounded_box(18, ry, g_ui.w - 36, 48, 10,
					                    is_sel ? pal.row_hov : pal.bar_bg, true,
					                    is_sel ? pal.accent : pal.border, is_sel ? 2 : 1);
					if (is_sel)
						fb_fill_rect(22, ry + 10, 4, 28, pal.accent);
					bool is_open = (strcmp(saved[i].pass, "__OPEN__") == 0);
					const char *badge = is_open ? "OPEN" : "WPA Saved";
					int bw = fb_measure_text(UI_FONT_BADGE, badge) + 20;
					int bx = g_ui.w - 28 - bw;
					fb_draw_rounded_box(bx, ry + 11, bw, 26, 8, pal.pill_bg, true, pal.border, 1);
					fb_draw_text(UI_FONT_BADGE, bx + 10, ry + 16, badge,
					             is_open ? pal.gold : pal.green);
					fb_draw_text_ellipsis(is_sel ? UI_FONT_ITEM_B : UI_FONT_ITEM,
					                      36, ry + 14, bx - 48, saved[i].ssid,
					                      is_sel ? pal.txt : pal.txt_dim);
					ry += 52;
				}
			}

			fb_draw_bottom_bar_bg(&pal);
			int fx = 18;
			if (nsaved > 0)
				fx += fb_draw_keycap(fx, g_ui.h - 33, "Y", "Remove Network", &pal) + 14;
			fb_draw_keycap(fx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_BACK)
			return;
		if (nsaved == 0)
			continue;
		if (ev == EV_UP)
			sel = (sel + nsaved - 1) % nsaved;
		else if (ev == EV_DOWN)
			sel = (sel + 1) % nsaved;
		else if (ev == EV_Y) {
			for (int i = sel; i + 1 < nsaved; i++)
				saved[i] = saved[i + 1];
			nsaved--;
			wifi_write_saved(saved, nsaved);
		}
	}
}

static void open_wifi_manager(int fds[MAX_INPUT_FDS], int count)
{
	int sel = 0;
	while (1) {
		/* Read live status without ever turning Wi-Fi on */
		char status[64] = "OFF";
		FILE *fp = popen("/usr/bin/rg35xx-wifi status", "r");
		if (fp) {
			if (fgets(status, sizeof(status), fp)) {
				size_t n = strlen(status);
				while (n > 0 && (status[n - 1] == '\n' || status[n - 1] == '\r'))
					status[--n] = '\0';
			}
			pclose(fp);
		}
		bool is_on = (strncmp(status, "ON", 2) == 0);
		wifi_saved_t saved[MAX_WIFI_SAVED];
		int nsaved = wifi_load_saved(saved);

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("Wi-Fi & SSH/SFTP", is_on ? "ONLINE" : "OFFLINE", &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			/* Status summary card */
			fb_draw_rounded_box(18, 64, g_ui.w - 36, 76, 12, pal.bar_bg, true,
			                    is_on ? pal.green : pal.border, is_on ? 2 : 1);
			if (is_on) {
				char ip[48] = "";
				const char *lp = strchr(status, '(');
				const char *rp = lp ? strchr(lp, ')') : NULL;
				if (lp && rp && rp > lp + 1) {
					size_t m = (size_t)(rp - lp - 1);
					if (m >= sizeof(ip)) m = sizeof(ip) - 1;
					memcpy(ip, lp + 1, m);
					ip[m] = '\0';
				}
				char l1[96], l2[96];
				snprintf(l1, sizeof(l1), "Connected  -  IP: %s", ip[0] ? ip : "Active");
				snprintf(l2, sizeof(l2), "SSH/SFTP: root@%s  (pass: rg35xx)  ->  /roms/", ip[0] ? ip : "<IP>");
				fb_draw_text(UI_FONT_ITEM_B, 34, 76, l1, pal.green);
				fb_draw_text_ellipsis(UI_FONT_SUB, 34, 106, g_ui.w - 68, l2, pal.acc_soft);
			} else {
				fb_draw_text(UI_FONT_ITEM_B, 34, 76, "Wi-Fi & SSH are OFF", pal.txt);
				fb_draw_text(UI_FONT_SUB, 34, 106, "Radio stays powered down (0% battery/RAM) until you turn it ON.", pal.txt_dim);
			}

			/* 4 Menu Items */
			const char *titles[4] = {
				is_on ? "Turn Wi-Fi & SSH OFF" : "Turn Wi-Fi & SSH ON",
				"Scan & Add Wi-Fi Network",
				"Enter Network Manually",
				"Saved Networks"
			};
			char subs[4][96];
			snprintf(subs[0], 96, "%s", is_on
			         ? "Disconnect Wi-Fi, stop SSH/SFTP, and power down the radio"
			         : "Connect to your saved network(s) and start SSH/SFTP");
			snprintf(subs[1], 96, "Briefly scan nearby Wi-Fi, type password (radio turns back OFF)");
			snprintf(subs[2], 96, "Type SSID & password completely offline (great for hidden Wi-Fi)");
			snprintf(subs[3], 96, "%d network%s saved in /roms/wifi.txt  (view or remove)",
			         nsaved, nsaved == 1 ? "" : "s");

			int ry = 156;
			for (int i = 0; i < 4; i++) {
				bool is_sel = (i == sel);
				fb_draw_rounded_box(18, ry, g_ui.w - 36, 62, 11,
				                    is_sel ? pal.row_hov : pal.bar_bg, true,
				                    is_sel ? pal.accent : pal.border, is_sel ? 2 : 1);
				if (is_sel)
					fb_fill_rect(22, ry + 12, 4, 38, pal.accent);

				uint32_t tcol = (i == 0 && !is_on) ? pal.green :
				                (i == 0 && is_on)  ? pal.red : pal.txt;
				fb_draw_text(UI_FONT_ITEM_B, 36, ry + 10, titles[i], tcol);
				fb_draw_text_ellipsis(UI_FONT_SUB, 36, ry + 36, g_ui.w - 72, subs[i], pal.txt_dim);
				ry += 68;
			}

			fb_draw_bottom_bar_bg(&pal);
			int fx = 18;
			fx += fb_draw_keycap(fx, g_ui.h - 33, "A", "Select", &pal) + 14;
			fb_draw_keycap(fx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_UP)
			sel = (sel + 3) % 4;
		else if (ev == EV_DOWN)
			sel = (sel + 1) % 4;
		else if (ev == EV_BACK)
			return;
		else if (ev == EV_CONFIRM) {
			if (sel == 0)
				toggle_wifi_ssh(fds, count);
			else if (sel == 1)
				wifi_scan_and_add(fds, count, is_on);
			else if (sel == 2)
				wifi_enter_manual(fds, count, is_on);
			else if (sel == 3)
				wifi_manage_saved(fds, count);
		}
	}
}

static bool tf2_is_mounted(void)
{
	struct stat st_root, st_r2;
	if (stat("/", &st_root) != 0 || stat("/roms2", &st_r2) != 0)
		return false;
	return (st_root.st_dev != st_r2.st_dev);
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
					/* Mirror backup automatically onto TF2 (/roms2/backups) if mounted */
					bool mirrored = false;
					if (tf2_is_mounted()) {
						mkdir("/roms2/backups", 0755);
						char mcmd[512];
						snprintf(mcmd, sizeof(mcmd), "cp -f '%s' '/roms2/backups/%s' 2>/dev/null", dest, fname);
						if (system(mcmd) == 0) {
							sync();
							mirrored = true;
						}
					}
					snprintf(status_msg, sizeof(status_msg), "Saved: %s (%s)%s",
					         fname, sz_str, mirrored ? " + TF2" : "");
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
				fb_draw_text(UI_FONT_SUB, 32, 377, "Open Wi-Fi & SSH/SFTP on Home to scan, add networks, or toggle ON/OFF.", pal.txt_dim);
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

static void draw_stat_bar(int x, int y, int w, const char *label, const char *val_str,
                          int pct, uint32_t fill_col, const ui_palette_t *pal);

static void render_transfer_progress(const char *hdr, const char *sub,
                                     const char *fname, int idx, int total,
                                     unsigned long long done_b, unsigned long long tot_b)
{
	if (!fb_ui_open())
		return;
	ui_palette_t pal = ui_palette_for_theme(current_theme);
	int bat_pct = -1;
	bool chg = false;
	read_bat_info(&bat_pct, &chg);

	fb_clear(pal.bg);
	fb_draw_top_bar(hdr, sub, &pal,
	                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

	fb_draw_rounded_box(28, 120, g_ui.w - 56, 200, 14, pal.bar_bg, true, pal.accent, 2);
	char step_s[64];
	snprintf(step_s, sizeof(step_s), "File %d of %d", idx, total);
	fb_draw_text(UI_FONT_BADGE, 48, 140, step_s, pal.acc_soft);
	fb_draw_text_ellipsis(UI_FONT_ITEM_B, 48, 168, g_ui.w - 96, fname, pal.txt);

	int pct = (tot_b > 0) ? (int)((done_b * 100ULL) / tot_b) : 100;
	if (pct > 100) pct = 100;
	char db[24], tb[24], stat_s[80];
	format_bytes(done_b, db, sizeof(db));
	format_bytes(tot_b, tb, sizeof(tb));
	snprintf(stat_s, sizeof(stat_s), "%s / %s  (%d%%)", db, tb, pct);
	draw_stat_bar(48, 224, g_ui.w - 96, "Transferring (verifies size before deleting)...", stat_s, pct, pal.green, &pal);

	fb_draw_bottom_bar_bg(&pal);
	fb_draw_text(UI_FONT_SUB, 20, g_ui.h - 29, "Please wait - do not remove SD cards...", pal.gold);
	draw_vol_bri_right(&pal);
	fb_ui_present();
}

static bool safe_transfer_file(const char *src, const char *dst, bool delete_src,
                               const char *hdr, const char *sub,
                               int idx, int total, char *err_out, size_t err_sz)
{
	struct stat st;
	if (stat(src, &st) != 0 || !S_ISREG(st.st_mode)) {
		snprintf(err_out, err_sz, "Cannot read source file.");
		return false;
	}
	unsigned long long fsize = (unsigned long long)st.st_size;

	/* Check free space on destination mount */
	char dst_dir[512];
	snprintf(dst_dir, sizeof(dst_dir), "%s", dst);
	char *slash = strrchr(dst_dir, '/');
	if (slash) *slash = '\0';
	mkdir(dst_dir, 0755);

	struct statvfs vfs;
	if (statvfs(dst_dir, &vfs) == 0) {
		unsigned long long avail = (unsigned long long)vfs.f_bavail * vfs.f_frsize;
		if (avail < fsize + 4ULL * 1024 * 1024) {
			snprintf(err_out, err_sz, "Not enough free space on destination card!");
			return false;
		}
	}

	char tmp_dst[640];
	snprintf(tmp_dst, sizeof(tmp_dst), "%s.indigos_part", dst);

	int in_fd = open(src, O_RDONLY);
	if (in_fd < 0) {
		snprintf(err_out, err_sz, "Failed to open source file.");
		return false;
	}
	int out_fd = open(tmp_dst, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (out_fd < 0) {
		close(in_fd);
		snprintf(err_out, err_sz, "Failed to create file on destination card.");
		return false;
	}

	static uint8_t io_buf[262144]; /* 256 KB streaming buffer */
	unsigned long long copied = 0;
	unsigned long long last_draw = 0;
	const char *bname = strrchr(src, '/');
	bname = bname ? (bname + 1) : src;
	render_transfer_progress(hdr, sub, bname, idx, total, 0, fsize);

	bool ok = true;
	while (1) {
		ssize_t r = read(in_fd, io_buf, sizeof(io_buf));
		if (r == 0) break;
		if (r < 0) { ok = false; break; }
		ssize_t off = 0;
		while (off < r) {
			ssize_t w = write(out_fd, io_buf + off, (size_t)(r - off));
			if (w <= 0) { ok = false; break; }
			off += w;
		}
		if (!ok) break;
		copied += (unsigned long long)r;
		if (copied - last_draw >= 1024 * 1024 || copied == fsize) {
			last_draw = copied;
			render_transfer_progress(hdr, sub, bname, idx, total, copied, fsize);
		}
	}

	if (ok && fsync(out_fd) != 0)
		ok = false;
	close(in_fd);
	close(out_fd);

	struct stat dst_st;
	if (!ok || stat(tmp_dst, &dst_st) != 0 || (unsigned long long)dst_st.st_size != fsize) {
		unlink(tmp_dst);
		snprintf(err_out, err_sz, "Write or size verification failed (original kept safe).");
		return false;
	}

	if (rename(tmp_dst, dst) != 0) {
		unlink(tmp_dst);
		snprintf(err_out, err_sz, "Failed to finalize destination file.");
		return false;
	}
	sync();

	if (delete_src) {
		unlink(src);
		sync();
	}
	return true;
}

static unsigned long long dir_tree_size_depth(const char *path, int depth)
{
	if (depth > 8) return 0;
	DIR *d = opendir(path);
	if (!d) return 0;
	unsigned long long total = 0;
	struct dirent *ent;
	while ((ent = readdir(d)) != NULL) {
		if (ent->d_name[0] == '.') continue;
		char p[600];
		snprintf(p, sizeof(p), "%s/%s", path, ent->d_name);
		struct stat st;
		if (stat(p, &st) != 0) continue;
		if (S_ISDIR(st.st_mode))
			total += dir_tree_size_depth(p, depth + 1);
		else if (S_ISREG(st.st_mode))
			total += (unsigned long long)st.st_size;
	}
	closedir(d);
	return total;
}

static bool transfer_tree_safe(const char *src_root, const char *dst_root, bool delete_src,
                               const char *hdr, const char *sub, int idx, int total,
                               char *err_out, size_t err_sz, int depth)
{
	if (depth > 8) {
		snprintf(err_out, err_sz, "Subfolder nesting too deep.");
		return false;
	}
	DIR *d = opendir(src_root);
	if (!d) {
		snprintf(err_out, err_sz, "Cannot open source folder.");
		return false;
	}
	mkdir(dst_root, 0755);
	struct dirent *ent;
	bool all_ok = true;
	while ((ent = readdir(d)) != NULL) {
		if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
			continue;
		if (strstr(ent->d_name, ".indigos_part"))
			continue;
		char sp[600], dp[600];
		snprintf(sp, sizeof(sp), "%s/%s", src_root, ent->d_name);
		snprintf(dp, sizeof(dp), "%s/%s", dst_root, ent->d_name);
		struct stat st;
		if (stat(sp, &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) {
			if (!transfer_tree_safe(sp, dp, delete_src, hdr, sub, idx, total,
			                        err_out, err_sz, depth + 1)) {
				all_ok = false;
				break;
			}
		} else if (S_ISREG(st.st_mode)) {
			if (!safe_transfer_file(sp, dp, delete_src, hdr, sub, idx, total,
			                        err_out, err_sz)) {
				all_ok = false;
				break;
			}
		}
	}
	closedir(d);
	if (all_ok && delete_src) {
		rmdir(src_root);
		sync();
	}
	return all_ok;
}

static bool is_relink_boundary(char c)
{
	return (c == '"' || c == '#' || c == '/' || c == '\n' || c == '\r' || c == '\0');
}

static int replace_prefix_in_file(const char *filepath, const char *old_p, const char *new_p)
{
	struct stat st;
	if (stat(filepath, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > 8 * 1024 * 1024)
		return 0;
	size_t old_len = strlen(old_p);
	size_t new_len = strlen(new_p);
	if (old_len == 0 || strcmp(old_p, new_p) == 0)
		return 0;

	FILE *f = fopen(filepath, "rb");
	if (!f) return 0;
	size_t sz = (size_t)st.st_size;
	char *buf = malloc(sz + 1);
	if (!buf) { fclose(f); return 0; }
	size_t got = fread(buf, 1, sz, f);
	fclose(f);
	buf[got] = '\0';

	/* Count valid boundary matches first */
	int hits = 0;
	const char *cur = buf;
	while ((cur = strstr(cur, old_p)) != NULL) {
		if (is_relink_boundary(cur[old_len]))
			hits++;
		cur += old_len;
	}
	if (hits == 0) {
		free(buf);
		return 0;
	}

	size_t out_cap = got + (size_t)hits * (new_len > old_len ? (new_len - old_len) : 0) + 1;
	char *out = malloc(out_cap);
	if (!out) { free(buf); return 0; }

	char *dst = out;
	const char *p = buf;
	while (*p) {
		const char *m = strstr(p, old_p);
		if (!m) {
			size_t rem = (size_t)((buf + got) - p);
			memcpy(dst, p, rem);
			dst += rem;
			break;
		}
		size_t chunk = (size_t)(m - p);
		memcpy(dst, p, chunk);
		dst += chunk;
		if (is_relink_boundary(m[old_len])) {
			memcpy(dst, new_p, new_len);
			dst += new_len;
		} else {
			memcpy(dst, old_p, old_len);
			dst += old_len;
		}
		p = m + old_len;
	}

	char tmp[600];
	snprintf(tmp, sizeof(tmp), "%s.tmp", filepath);
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		free(out);
		free(buf);
		return 0;
	}
	size_t out_len = (size_t)(dst - out);
	size_t off = 0;
	bool wok = true;
	while (off < out_len) {
		ssize_t w = write(fd, out + off, out_len - off);
		if (w <= 0) { wok = false; break; }
		off += (size_t)w;
	}
	if (wok && fsync(fd) != 0) wok = false;
	close(fd);
	free(out);
	free(buf);

	if (!wok || rename(tmp, filepath) != 0) {
		unlink(tmp);
		return 0;
	}
	return hits;
}

static int relink_moved_paths(const char *old_p, const char *new_p)
{
	int total = 0;
	const char *pl_dirs[2] = { "/roms/playlists", "/roms/playlists/builtin" };
	for (int di = 0; di < 2; di++) {
		DIR *d = opendir(pl_dirs[di]);
		if (!d) continue;
		struct dirent *ent;
		while ((ent = readdir(d)) != NULL) {
			if (ent->d_name[0] == '.') continue;
			size_t nlen = strlen(ent->d_name);
			if (nlen < 4 || strcasecmp(ent->d_name + nlen - 4, ".lpl") != 0)
				continue;
			char fp[600];
			snprintf(fp, sizeof(fp), "%s/%s", pl_dirs[di], ent->d_name);
			total += replace_prefix_in_file(fp, old_p, new_p);
		}
		closedir(d);
	}
	total += replace_prefix_in_file("/roms/config/favorites.txt", old_p, new_p);
	total += replace_prefix_in_file("/roms/config/last_drastic.txt", old_p, new_p);
	if (total > 0)
		sync();
	return total;
}

static int copy_tree_flat(const char *src_root, const char *dst_root,
                          const char *hdr, const char *sub, int *copied_cnt)
{
	DIR *d = opendir(src_root);
	if (!d) return 0;
	mkdir(dst_root, 0755);
	struct dirent *ent;
	char err[128];
	int failed = 0;
	while ((ent = readdir(d)) != NULL) {
		if (ent->d_name[0] == '.') continue;
		char sp[600], dp[600];
		snprintf(sp, sizeof(sp), "%s/%s", src_root, ent->d_name);
		snprintf(dp, sizeof(dp), "%s/%s", dst_root, ent->d_name);
		struct stat st;
		if (stat(sp, &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) {
			failed += copy_tree_flat(sp, dp, hdr, sub, copied_cnt);
		} else if (S_ISREG(st.st_mode)) {
			(*copied_cnt)++;
			if (!safe_transfer_file(sp, dp, false, hdr, sub, *copied_cnt, *copied_cnt, err, sizeof(err)))
				failed++;
		}
	}
	closedir(d);
	return failed;
}

static void run_sd_transfer_folder(int fds[MAX_INPUT_FDS], int count,
                                   const char *folder_name, bool tf1_to_tf2)
{
	const char *src_base = tf1_to_tf2 ? "/roms" : "/roms2";
	const char *dst_base = tf1_to_tf2 ? "/roms2" : "/roms";
	const char *dir_lbl  = tf1_to_tf2 ? "TF1 -> TF2" : "TF2 -> TF1";

	char src_dir[160], dst_dir[160];
	snprintf(src_dir, sizeof(src_dir), "%s/%s", src_base, folder_name);
	snprintf(dst_dir, sizeof(dst_dir), "%s/%s", dst_base, folder_name);

	char status_msg[128] = "";
	bool status_ok = true;
	int sel = 0;
	const int vis = 7;

	while (1) {
		char *files[512];
		unsigned long long sizes[512];
		bool is_dir[512];
		int nfiles = 0;
		DIR *d = opendir(src_dir);
		if (d) {
			struct dirent *ent;
			while ((ent = readdir(d)) != NULL && nfiles < 512) {
				if (ent->d_name[0] == '.') continue;
				if (strstr(ent->d_name, ".indigos_part")) continue;
				char fp[600];
				snprintf(fp, sizeof(fp), "%s/%s", src_dir, ent->d_name);
				struct stat st;
				if (stat(fp, &st) == 0 && (S_ISREG(st.st_mode) || S_ISDIR(st.st_mode))) {
					files[nfiles] = strdup(ent->d_name);
					is_dir[nfiles] = S_ISDIR(st.st_mode);
					sizes[nfiles] = is_dir[nfiles]
						? dir_tree_size_depth(fp, 0)
						: (unsigned long long)st.st_size;
					nfiles++;
				}
			}
			closedir(d);
		}
		for (int a = 0; a < nfiles; a++) {
			for (int b = a + 1; b < nfiles; b++) {
				if (strcasecmp(files[a], files[b]) > 0) {
					char *tn = files[a]; files[a] = files[b]; files[b] = tn;
					unsigned long long ts = sizes[a]; sizes[a] = sizes[b]; sizes[b] = ts;
					bool td = is_dir[a]; is_dir[a] = is_dir[b]; is_dir[b] = td;
				}
			}
		}
		if (sel >= nfiles && nfiles > 0) sel = nfiles - 1;
		if (nfiles == 0) sel = 0;

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			char hdr[64];
			snprintf(hdr, sizeof(hdr), "%s  (%s)", folder_name, dir_lbl);
			char sub[32];
			snprintf(sub, sizeof(sub), "%d items", nfiles);
			fb_clear(pal.bg);
			fb_draw_top_bar(hdr, sub, &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			if (nfiles == 0) {
				fb_draw_rounded_box(24, 96, g_ui.w - 48, 120, 12, pal.bar_bg, true, pal.border, 1);
				fb_draw_text(UI_FONT_ITEM_B, 44, 124, "No items left in this folder!", pal.txt);
				if (status_msg[0])
					fb_draw_text_ellipsis(UI_FONT_SUB, 44, 160, g_ui.w - 88, status_msg,
					                      status_ok ? pal.green : pal.gold);
			} else {
				int start = (sel >= vis) ? sel - (vis - 1) : 0;
				int end = (start + vis < nfiles) ? start + vis : nfiles;
				int y0 = 62, row_h = 42;
				for (int i = start; i < end; i++) {
					char sz_s[32], bdg[40];
					format_bytes(sizes[i], sz_s, sizeof(sz_s));
					if (is_dir[i])
						snprintf(bdg, sizeof(bdg), "DIR %s", sz_s);
					else
						snprintf(bdg, sizeof(bdg), "%s", sz_s);
					fb_draw_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
					                 files[i], "", bdg, is_dir[i] ? 2 : 1, false, &pal);
				}
				if (status_msg[0]) {
					fb_draw_rounded_box(18, g_ui.h - 78, g_ui.w - 36, 30, 8, pal.bar_bg, true,
					                    status_ok ? pal.green : pal.gold, 1);
					fb_draw_text_ellipsis(UI_FONT_SUB, 30, g_ui.h - 71, g_ui.w - 60, status_msg,
					                      status_ok ? pal.green : pal.gold);
				}
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 14;
			if (nfiles > 0) {
				kx += fb_draw_keycap(kx, g_ui.h - 33, "A", "Move", &pal) + 8;
				kx += fb_draw_keycap(kx, g_ui.h - 33, "Y", "Copy", &pal) + 8;
				kx += fb_draw_keycap(kx, g_ui.h - 33, "SEL", "Move All", &pal) + 8;
			}
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_BACK) {
			for (int i = 0; i < nfiles; i++) free(files[i]);
			return;
		}
		if (nfiles > 0) {
			if (ev == EV_UP) sel = (sel + nfiles - 1) % nfiles;
			else if (ev == EV_DOWN) sel = (sel + 1) % nfiles;
			else if (ev == EV_L) { sel -= vis; if (sel < 0) sel = 0; }
			else if (ev == EV_R) { sel += vis; if (sel >= nfiles) sel = nfiles - 1; }
			else if (ev == EV_CONFIRM || ev == EV_Y) {
				bool do_move = (ev == EV_CONFIRM);
				char sp[600], dp[600], err[128] = "";
				snprintf(sp, sizeof(sp), "%s/%s", src_dir, files[sel]);
				snprintf(dp, sizeof(dp), "%s/%s", dst_dir, files[sel]);
				bool ok = is_dir[sel]
					? transfer_tree_safe(sp, dp, do_move,
					                     do_move ? "Moving Subfolder" : "Copying Subfolder",
					                     dir_lbl, 1, 1, err, sizeof(err), 0)
					: safe_transfer_file(sp, dp, do_move,
					                     do_move ? "Moving File" : "Copying File",
					                     dir_lbl, 1, 1, err, sizeof(err));
				if (ok) {
					int links = 0;
					if (do_move) {
						links = relink_moved_paths(sp, dp);
						if (nfiles == 1)
							links += relink_moved_paths(src_dir, dst_dir);
					}
					if (do_move && links > 0)
						snprintf(status_msg, sizeof(status_msg), "Moved %s (relinked %d)",
						         files[sel], links);
					else
						snprintf(status_msg, sizeof(status_msg), "%s: %s",
						         do_move ? "Moved" : "Copied", files[sel]);
					status_ok = true;
				} else {
					snprintf(status_msg, sizeof(status_msg), "%s", err);
					status_ok = false;
				}
			} else if (ev == EV_SELECT) {
				int moved = 0, failed = 0;
				char err[128] = "";
				for (int i = 0; i < nfiles; i++) {
					char sp[600], dp[600];
					snprintf(sp, sizeof(sp), "%s/%s", src_dir, files[i]);
					snprintf(dp, sizeof(dp), "%s/%s", dst_dir, files[i]);
					bool ok = is_dir[i]
						? transfer_tree_safe(sp, dp, true, "Moving Folder", dir_lbl,
						                     i + 1, nfiles, err, sizeof(err), 0)
						: safe_transfer_file(sp, dp, true, "Moving Folder", dir_lbl,
						                     i + 1, nfiles, err, sizeof(err));
					if (ok) {
						moved++;
					} else {
						failed++;
						break;
					}
				}
				int links = 0;
				if (failed == 0 && moved > 0) {
					/* Whole folder moved cleanly: relink every item + scan_content_dir in one pass */
					links = relink_moved_paths(src_dir, dst_dir);
				} else if (moved > 0) {
					for (int i = 0; i < moved; i++) {
						char sp[600], dp[600];
						snprintf(sp, sizeof(sp), "%s/%s", src_dir, files[i]);
						snprintf(dp, sizeof(dp), "%s/%s", dst_dir, files[i]);
						links += relink_moved_paths(sp, dp);
					}
				}
				if (failed == 0) {
					if (links > 0)
						snprintf(status_msg, sizeof(status_msg), "Moved %d item(s) to %s (relinked %d)!",
						         moved, tf1_to_tf2 ? "TF2" : "TF1", links);
					else
						snprintf(status_msg, sizeof(status_msg), "Moved all %d item(s) to %s!",
						         moved, tf1_to_tf2 ? "TF2" : "TF1");
					status_ok = true;
				} else {
					snprintf(status_msg, sizeof(status_msg), "Moved %d, stopped: %s", moved, err);
					status_ok = false;
				}
			}
		}
		for (int i = 0; i < nfiles; i++) free(files[i]);
	}
}

static void run_sd_transfer_screen(int fds[MAX_INPUT_FDS], int count)
{
	if (!tf2_is_mounted()) {
		char lines[4][96];
		snprintf(lines[0], 96, "No 2nd microSD card (TF2) is currently mounted.");
		snprintf(lines[1], 96, "Insert a FAT32 or exFAT card into slot TF2 and reboot.");
		snprintf(lines[2], 96, "IndigOS will mount it at /roms2 automatically!");
		render_wifi_card("NO TF2", 0, "SD Card Transfer (TF1 <-> TF2)", lines, 3, true);
		wait_any_key_silent(fds, count);
		return;
	}

	static const char *FOLDERS[] = {
		"GBA", "GBC", "GB", "PS1", "N64", "NDS", "PSP",
		"NES", "SNES", "Genesis", "PCE", "Dreamcast", "GameCube"
	};
	const int nfolders = (int)(sizeof(FOLDERS) / sizeof(FOLDERS[0]));
	const int total_rows = nfolders + 1; /* +1 for Copy Saves & States */

	bool tf1_to_tf2 = true;
	int sel = 0;
	const int vis = 7;
	char msg[128] = "";
	bool msg_ok = true;

	drain_inputs(fds, count);
	while (1) {
		const char *src_base = tf1_to_tf2 ? "/roms" : "/roms2";
		const char *dir_lbl  = tf1_to_tf2 ? "TF1 -> TF2" : "TF2 -> TF1";

		int counts[16];
		unsigned long long bytes[16];
		for (int i = 0; i < nfolders; i++) {
			counts[i] = 0;
			bytes[i] = 0;
			char p[160];
			snprintf(p, sizeof(p), "%s/%s", src_base, FOLDERS[i]);
			DIR *d = opendir(p);
			if (d) {
				struct dirent *ent;
				while ((ent = readdir(d)) != NULL) {
					if (ent->d_name[0] == '.') continue;
					char fp[600];
					snprintf(fp, sizeof(fp), "%s/%s", p, ent->d_name);
					struct stat st;
					if (stat(fp, &st) == 0 && (S_ISREG(st.st_mode) || S_ISDIR(st.st_mode))) {
						counts[i]++;
						bytes[i] += S_ISDIR(st.st_mode)
							? dir_tree_size_depth(fp, 0)
							: (unsigned long long)st.st_size;
					}
				}
				closedir(d);
			}
		}

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("SD Card Transfer", dir_lbl, &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			/* Free space banner */
			struct statvfs v1, v2;
			char f1[24] = "--", f2[24] = "--", banner[128];
			if (statvfs("/roms", &v1) == 0)
				format_bytes((unsigned long long)v1.f_bavail * v1.f_frsize, f1, sizeof(f1));
			if (statvfs("/roms2", &v2) == 0)
				format_bytes((unsigned long long)v2.f_bavail * v2.f_frsize, f2, sizeof(f2));
			snprintf(banner, sizeof(banner), "TF1 Free: %s   |   TF2 Free: %s   |   Direction: %s",
			         f1, f2, dir_lbl);
			fb_draw_rounded_box(18, 60, g_ui.w - 36, 30, 8, pal.bar_bg, true, pal.border, 1);
			fb_draw_text_ellipsis(UI_FONT_BADGE, 30, 67, g_ui.w - 60, banner, pal.acc_soft);

			int start = (sel >= vis) ? sel - (vis - 1) : 0;
			int end = (start + vis < total_rows) ? start + vis : total_rows;
			int y0 = 96, row_h = 42;
			for (int i = start; i < end; i++) {
				if (i == 0) {
					char title[64], sub[64];
					snprintf(title, sizeof(title), "Copy Saves & States (%s)", dir_lbl);
					snprintf(sub, sizeof(sub), "Safely copies /saves & /states (keeps originals)");
					fb_draw_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
					                 title, sub, "SAFE COPY", 2, false, &pal);
				} else {
					int fi = i - 1;
					char badge[48];
					if (counts[fi] > 0) {
						char sz_s[20];
						format_bytes(bytes[fi], sz_s, sizeof(sz_s));
						snprintf(badge, sizeof(badge), "%d (%s)", counts[fi], sz_s);
					} else {
						snprintf(badge, sizeof(badge), "Empty");
					}
					fb_draw_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
					                 FOLDERS[fi], "", badge, counts[fi] > 0 ? 1 : 0, false, &pal);
				}
			}

			if (msg[0]) {
				fb_draw_rounded_box(18, g_ui.h - 74, g_ui.w - 36, 26, 8, pal.bar_bg, true,
				                    msg_ok ? pal.green : pal.gold, 1);
				fb_draw_text_ellipsis(UI_FONT_SUB, 30, g_ui.h - 69, g_ui.w - 60, msg,
				                      msg_ok ? pal.green : pal.gold);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 14;
			kx += fb_draw_keycap(kx, g_ui.h - 33, "A", "Open", &pal) + 8;
			kx += fb_draw_keycap(kx, g_ui.h - 33, "X", "Flip Direction", &pal) + 8;
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_UP) sel = (sel + total_rows - 1) % total_rows;
		else if (ev == EV_DOWN) sel = (sel + 1) % total_rows;
		else if (ev == EV_L) { sel -= vis; if (sel < 0) sel = 0; }
		else if (ev == EV_R) { sel += vis; if (sel >= total_rows) sel = total_rows - 1; }
		else if (ev == EV_X) {
			tf1_to_tf2 = !tf1_to_tf2;
			msg[0] = '\0';
		} else if (ev == EV_BACK) {
			return;
		} else if (ev == EV_CONFIRM) {
			if (sel == 0) {
				const char *sb = tf1_to_tf2 ? "/roms" : "/roms2";
				const char *db = tf1_to_tf2 ? "/roms2" : "/roms";
				char s1[128], d1[128], s2[128], d2[128];
				snprintf(s1, sizeof(s1), "%s/saves", sb);
				snprintf(d1, sizeof(d1), "%s/saves", db);
				snprintf(s2, sizeof(s2), "%s/states", sb);
				snprintf(d2, sizeof(d2), "%s/states", db);
				int copied = 0, failed = 0;
				failed += copy_tree_flat(s1, d1, "Copying Saves", dir_lbl, &copied);
				failed += copy_tree_flat(s2, d2, "Copying States", dir_lbl, &copied);
				sync();
				if (copied == 0) {
					snprintf(msg, sizeof(msg), "No save/state files found on %s.", tf1_to_tf2 ? "TF1" : "TF2");
					msg_ok = false;
				} else if (failed == 0) {
					snprintf(msg, sizeof(msg), "Copied %d save/state file(s) (%s)!", copied, dir_lbl);
					msg_ok = true;
				} else {
					snprintf(msg, sizeof(msg), "Copied %d file(s), %d failed.", copied, failed);
					msg_ok = false;
				}
			} else {
				run_sd_transfer_folder(fds, count, FOLDERS[sel - 1], tf1_to_tf2);
				drain_inputs(fds, count);
			}
		}
	}
}

static void run_ram_health_test(int fds[MAX_INPUT_FDS], int count)
{
	/* Determine safe scan size: MemAvailable - 140 MB, capped at 512 MB */
	long avail_kb = 0;
	FILE *mf = fopen("/proc/meminfo", "r");
	if (mf) {
		char ml[128];
		while (fgets(ml, sizeof(ml), mf)) {
			if (strncmp(ml, "MemAvailable:", 13) == 0) {
				sscanf(ml + 13, "%ld", &avail_kb);
				break;
			}
		}
		fclose(mf);
	}
	int target_mb = (int)(avail_kb / 1024) - 140;
	if (target_mb > 512) target_mb = 512;
	if (target_mb < 64) target_mb = 64;
	size_t total_bytes = (size_t)target_mb * 1024ULL * 1024ULL;
	size_t chunk_bytes = 16ULL * 1024ULL * 1024ULL;
	int nchunks = (int)(total_bytes / chunk_bytes);
	if (nchunks < 1) nchunks = 1;

	render_transfer_progress("Hardware RAM Test", "Allocating physical memory...",
	                         "Preparing LPDDR3 bit-flip scan", 0, nchunks, 0, total_bytes);

	uint32_t **chunks = calloc((size_t)nchunks, sizeof(uint32_t *));
	if (!chunks)
		return;

	int alloc_chunks = 0;
	for (int c = 0; c < nchunks; c++) {
		chunks[c] = malloc(chunk_bytes);
		if (!chunks[c]) break;
		memset(chunks[c], 0xFF, chunk_bytes);
		alloc_chunks++;
		render_transfer_progress("Hardware RAM Test", "Writing 0xFFFFFFFF test pattern...",
		                         "Scanning physical LPDDR3 pages", c + 1, nchunks,
		                         (unsigned long long)(c + 1) * chunk_bytes / 2, total_bytes);
	}

	/* Brief retention dwell so weak DRAM cells leak charge (1 -> 0) */
	usleep(120000);

	int pm_fd = open("/proc/self/pagemap", O_RDONLY);
	unsigned long long word_errs = 0;
	unsigned long long bad_pages = 0;
	unsigned long long min_phys = ~0ULL, max_phys = 0;
	uint32_t xor_mask = 0;

	for (int c = 0; c < alloc_chunks; c++) {
		uint32_t *buf = chunks[c];
		size_t words_per_page = 4096 / sizeof(uint32_t);
		size_t pages_in_chunk = chunk_bytes / 4096;
		for (size_t pg = 0; pg < pages_in_chunk; pg++) {
			uint32_t *p = buf + pg * words_per_page;
			bool page_bad = false;
			for (size_t w = 0; w < words_per_page; w++) {
				if (p[w] != 0xFFFFFFFFU) {
					word_errs++;
					xor_mask |= (p[w] ^ 0xFFFFFFFFU);
					page_bad = true;
				}
			}
			if (page_bad) {
				bad_pages++;
				if (pm_fd >= 0) {
					uint64_t entry = 0;
					off_t off = (off_t)(((uintptr_t)p / 4096ULL) * 8ULL);
					if (pread(pm_fd, &entry, sizeof(entry), off) == (ssize_t)sizeof(entry) &&
					    (entry & (1ULL << 63))) {
						unsigned long long pfn = entry & ((1ULL << 55) - 1ULL);
						unsigned long long phys = pfn * 4096ULL;
						if (phys < min_phys) min_phys = phys;
						if (phys + 4095ULL > max_phys) max_phys = phys + 4095ULL;
					}
				}
			}
		}
		render_transfer_progress("Hardware RAM Test", "Verifying physical RAM integrity...",
		                         "Checking for bit-flips", c + 1, alloc_chunks,
		                         total_bytes / 2 + (unsigned long long)(c + 1) * chunk_bytes / 2, total_bytes);
	}

	if (pm_fd >= 0) close(pm_fd);
	for (int c = 0; c < alloc_chunks; c++) free(chunks[c]);
	free(chunks);

	int scanned_mb = alloc_chunks * 16;
	unsigned long long scanned_pages = (unsigned long long)alloc_chunks * (chunk_bytes / 4096ULL);

	char lines[8][96];
	int nlines = 0;
	if (word_errs == 0) {
		snprintf(lines[nlines++], 96, "Scanned %d MB (%llu physical pages) — 0 errors!",
		         scanned_mb, scanned_pages);
		snprintf(lines[nlines++], 96, " ");
		snprintf(lines[nlines++], 96, "Your RG35XX Pro LPDDR3 memory is 100%% healthy!");
		snprintf(lines[nlines++], 96, "No defective memory cells or bit-flips detected.");
		render_wifi_card("HEALTHY", 2, "Hardware RAM Test Passed", lines, nlines, true);
	} else {
		/* Save full hardware diagnostic report to /roms/ram-health-report.txt */
		FILE *rf = fopen("/roms/ram-health-report.txt", "w");
		if (rf) {
			fprintf(rf, "IndigOS %s Hardware RAM Health Report\n", INDIGOS_VERSION);
			fprintf(rf, "Scanned: %d MB (%llu pages)\n", scanned_mb, scanned_pages);
			fprintf(rf, "Bad 4KB Pages: %llu\n", bad_pages);
			fprintf(rf, "Total Word Errors: %llu\n", word_errs);
			fprintf(rf, "XOR Bit Mask: 0x%08x\n", xor_mask);
			if (min_phys <= max_phys) {
				unsigned long long align_start = min_phys & ~0xFFFFFFULL;
				unsigned long long align_end   = (max_phys | 0xFFFFFFULL);
				fprintf(rf, "Faulty Physical Range: 0x%llx .. 0x%llx\n", min_phys, max_phys);
				fprintf(rf, "Suggested DTB no-map fence: 0x%llx (size 0x%llx)\n",
				        align_start, (align_end - align_start) + 1ULL);
			}
			fclose(rf);
			sync();
		}
		snprintf(lines[nlines++], 96, "ERROR: Found %llu bad page(s) (%llu bit-flips) in %d MB!",
		         bad_pages, word_errs, scanned_mb);
		if (min_phys <= max_phys) {
			snprintf(lines[nlines++], 96, "Faulty RAM: 0x%llx - 0x%llx (mask 0x%08x)",
			         min_phys, max_phys, xor_mask);
		}
		snprintf(lines[nlines++], 96, " ");
		snprintf(lines[nlines++], 96, "Your board has a defective RAM block (hardware fault).");
		snprintf(lines[nlines++], 96, "Report saved to: /roms/ram-health-report.txt");
		snprintf(lines[nlines++], 96, "Reach out at github.com/drugarius/IndigOS with that");
		snprintf(lines[nlines++], 96, "file and we can build you a custom DTB fix!");
		render_wifi_card("BAD RAM", 3, "Defective RAM Detected!", lines, nlines, true);
	}
	wait_any_key_silent(fds, count);
}

static void run_settings_system(int fds[MAX_INPUT_FDS], int count)
{
	enum {
		SYS_INFO = 0,
		SYS_RAM_TEST,
		SYS_CPU,
		SYS_CLOCK,
		SYS_DEBUG,
		SYS_RAM_OSD,
		SYS_INPUT_TEST,
		SYS_BACK,
		SYS_COUNT
	};
	int sel = 0;
	bool dirty = false;
	drain_inputs(fds, count);

	while (1) {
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
			fb_draw_top_bar("System", "Settings > System", &pal,
			                ram_on, read_ram_used_mb(), bat_pct, chg);

			const char *titles[SYS_COUNT] = {
				"System Info",
				"Hardware RAM Test",
				"CPU Profile Mode",
				"Date & Time",
				"Debug Logging",
				"Live RAM Overlay",
				"Button & Stick Tester",
				"Back to Settings"
			};
			char subs[SYS_COUNT][64];
			char badges[SYS_COUNT][48];
			int tones[SYS_COUNT];
			memset(subs, 0, sizeof(subs));
			memset(badges, 0, sizeof(badges));
			memset(tones, 0, sizeof(tones));

			snprintf(subs[SYS_INFO], 64, "Hardware stats, SD storage & cores");
			snprintf(subs[SYS_RAM_TEST], 64, "Quick 4s physical LPDDR3 defect scanner");
			snprintf(badges[SYS_RAM_TEST], 48, "SCAN");
			tones[SYS_RAM_TEST] = 1;
			snprintf(subs[SYS_CPU], 64, "Battery saver, balanced, or turbo");
			snprintf(badges[SYS_CPU], 48, "< %s >",
			         current_cpu_profile == 0 ? "Battery 1.0GHz" :
			         (current_cpu_profile == 2 ? "Turbo 1.51GHz" : "Balanced 1.42GHz"));
			tones[SYS_CPU] = 1;
			snprintf(subs[SYS_CLOCK], 64, "Custom RTC, 12h/24h & Wi-Fi Sync");
			if (fb_ui_get_clock_12h()) {
				int sh12 = now_tm.tm_hour % 12;
				if (sh12 == 0) sh12 = 12;
				snprintf(badges[SYS_CLOCK], 48, "%04d-%02d-%02d %d:%02d %s",
				         now_tm.tm_year + 1900, now_tm.tm_mon + 1, now_tm.tm_mday,
				         sh12, now_tm.tm_min, (now_tm.tm_hour >= 12) ? "PM" : "AM");
			} else {
				snprintf(badges[SYS_CLOCK], 48, "%04d-%02d-%02d %02d:%02d",
				         now_tm.tm_year + 1900, now_tm.tm_mon + 1, now_tm.tm_mday,
				         now_tm.tm_hour, now_tm.tm_min);
			}
			tones[SYS_CLOCK] = 1;
			snprintf(subs[SYS_DEBUG], 64, "Save RetroArch & boot debug logs");
			snprintf(badges[SYS_DEBUG], 48, "%s", debug_on ? "ON" : "OFF");
			tones[SYS_DEBUG] = debug_on ? 2 : 0;
			snprintf(subs[SYS_RAM_OSD], 64, "Show live RAM in menu & games");
			snprintf(badges[SYS_RAM_OSD], 48, "%s", ram_on ? "ON" : "OFF");
			tones[SYS_RAM_OSD] = ram_on ? 2 : 0;
			snprintf(subs[SYS_INPUT_TEST], 64, "Live buttons & dual analog sticks");

			int y0 = 64, row_h = 44;
			for (int i = 0; i < SYS_COUNT; i++) {
				fb_draw_menu_row(y0 + i * (row_h + 2), row_h, (i == sel),
				                 titles[i], subs[i], badges[i], tones[i], false, &pal);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			if (sel == SYS_CPU || sel == SYS_DEBUG || sel == SYS_RAM_OSD)
				kx = fb_draw_keycap(kx, g_ui.h - 33, "L/R", "Change", &pal);
			else
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Open", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_UP) sel = (sel + SYS_COUNT - 1) % SYS_COUNT;
		else if (ev == EV_DOWN) sel = (sel + 1) % SYS_COUNT;
		else if (ev == EV_BACK || (sel == SYS_BACK && ev == EV_CONFIRM)) break;
		else if (sel == SYS_INFO && ev == EV_CONFIRM) {
			show_sysinfo(fds, count);
			drain_inputs(fds, count);
		} else if (sel == SYS_RAM_TEST && ev == EV_CONFIRM) {
			run_ram_health_test(fds, count);
			drain_inputs(fds, count);
		} else if (sel == SYS_CPU && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			current_cpu_profile = (ev == EV_LEFT)
				? (current_cpu_profile + CPU_PROFILE_COUNT - 1) % CPU_PROFILE_COUNT
				: (current_cpu_profile + 1) % CPU_PROFILE_COUNT;
			apply_cpu_profile(current_cpu_profile);
			char cbuf[32];
			snprintf(cbuf, sizeof(cbuf), "%s\n", CPU_PROFILES[current_cpu_profile].id);
			write_text_file("/roms/config/cpu_profile", cbuf);
			dirty = true;
		} else if (sel == SYS_CLOCK && ev == EV_CONFIRM) {
			run_clock_screen(fds, count);
			drain_inputs(fds, count);
		} else if (sel == SYS_DEBUG && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			if (debug_on) unlink("/roms/debug");
			else write_text_file("/roms/debug", "1\n");
			dirty = true;
		} else if (sel == SYS_RAM_OSD && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			set_retroarch_bool("memory_show", !ram_on);
			set_retroarch_bool("menu_enable_widgets", !ram_on);
			dirty = true;
		} else if (sel == SYS_INPUT_TEST && ev == EV_CONFIRM) {
			run_input_test(fds, count);
			drain_inputs(fds, count);
		}
	}
	if (dirty) sync();
}

static void run_settings_customization(int fds[MAX_INPUT_FDS], int count)
{
	enum {
		CUS_THEME = 0,
		CUS_SCALE,
		CUS_SPLASH,
		CUS_BACK,
		CUS_COUNT
	};
	int sel = 0;
	bool dirty = false;
	drain_inputs(fds, count);

	while (1) {
		bool ram_on = read_retroarch_bool("memory_show");
		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("Customization", "Settings > Customization", &pal,
			                ram_on, read_ram_used_mb(), bat_pct, chg);

			const char *titles[CUS_COUNT] = {
				"Accent Theme",
				"Text Size",
				"Boot Splash",
				"Back to Settings"
			};
			char subs[CUS_COUNT][64];
			char badges[CUS_COUNT][48];
			int tones[CUS_COUNT];
			memset(subs, 0, sizeof(subs));
			memset(badges, 0, sizeof(badges));
			memset(tones, 0, sizeof(tones));

			snprintf(subs[CUS_THEME], 64, "Syncs Launcher & RetroArch");
			snprintf(badges[CUS_THEME], 48, "< %s >", THEMES[current_theme].name);
			tones[CUS_THEME] = 1;
			snprintf(subs[CUS_SCALE], 64, "Menu & label font size");
			snprintf(badges[CUS_SCALE], 48, "< %s >", UI_SCALES[current_ui_scale].name);
			tones[CUS_SCALE] = 1;
			snprintf(subs[CUS_SPLASH], 64, "Press A to preview");
			snprintf(badges[CUS_SPLASH], 48, "< %.22s >", SPLASHES[current_splash].name);
			tones[CUS_SPLASH] = 1;

			int y0 = 64, row_h = 48;
			for (int i = 0; i < CUS_COUNT; i++) {
				fb_draw_menu_row(y0 + i * (row_h + 4), row_h, (i == sel),
				                 titles[i], subs[i], badges[i], tones[i], false, &pal);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			if (sel == CUS_SPLASH) {
				kx = fb_draw_keycap(kx, g_ui.h - 33, "L/R", "Switch", &pal);
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Preview", &pal);
			} else if (sel == CUS_THEME || sel == CUS_SCALE) {
				kx = fb_draw_keycap(kx, g_ui.h - 33, "L/R", "Change", &pal);
			} else {
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Select", &pal);
			}
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_UP) sel = (sel + CUS_COUNT - 1) % CUS_COUNT;
		else if (ev == EV_DOWN) sel = (sel + 1) % CUS_COUNT;
		else if (ev == EV_BACK || (sel == CUS_BACK && ev == EV_CONFIRM)) break;
		else if (sel == CUS_THEME && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			current_theme = (ev == EV_LEFT)
				? (current_theme + THEME_COUNT - 1) % THEME_COUNT
				: (current_theme + 1) % THEME_COUNT;
			char tbuf[40];
			snprintf(tbuf, sizeof(tbuf), "%s\n", THEMES[current_theme].id);
			write_text_file("/roms/config/theme", tbuf);
			write_text_file("/etc/indigos-theme", tbuf);
			char obuf[16];
			snprintf(obuf, sizeof(obuf), "%d", 14 + current_theme);
			set_retroarch_str("ozone_menu_color_theme", obuf);
			dirty = true;
		} else if (sel == CUS_SCALE && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			current_ui_scale = (ev == EV_LEFT)
				? (current_ui_scale + UI_SCALE_COUNT - 1) % UI_SCALE_COUNT
				: (current_ui_scale + 1) % UI_SCALE_COUNT;
			fb_ui_set_font_preset(current_ui_scale);
			char ubuf[32];
			snprintf(ubuf, sizeof(ubuf), "%s\n", UI_SCALES[current_ui_scale].id);
			write_text_file("/roms/config/ui_scale", ubuf);
			dirty = true;
		} else if (sel == CUS_SPLASH && (ev == EV_LEFT || ev == EV_RIGHT)) {
			current_splash = (ev == EV_LEFT)
				? (current_splash + SPLASH_COUNT - 1) % SPLASH_COUNT
				: (current_splash + 1) % SPLASH_COUNT;
			char sbuf[40];
			snprintf(sbuf, sizeof(sbuf), "%s\n", SPLASHES[current_splash].id);
			write_text_file("/roms/config/splash", sbuf);
			write_text_file("/etc/indigos-splash", sbuf);
			dirty = true;
		} else if (sel == CUS_SPLASH && ev == EV_CONFIRM) {
			preview_current_splash(fds, count);
			drain_inputs(fds, count);
		}
	}
	if (dirty) sync();
}

static void run_settings_game_options(int fds[MAX_INPUT_FDS], int count)
{
	enum {
		GAME_BOOT_LAST = 0,
		GAME_AUTO_STATE,
		GAME_SD_TRANSFER,
		GAME_BACKUP,
		GAME_BACK,
		GAME_COUNT
	};
	int sel = 0;
	bool dirty = false;
	drain_inputs(fds, count);

	while (1) {
		char blg_buf[16] = "";
		read_first_line("/roms/config/boot_last_game", blg_buf, sizeof(blg_buf));
		bool boot_last = (blg_buf[0] == '1');
		bool auto_state = read_retroarch_bool("savestate_auto_save") &&
		                  read_retroarch_bool("savestate_auto_load");
		bool ram_on = read_retroarch_bool("memory_show");
		bool has_tf2 = tf2_is_mounted();

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("Game Options", "Settings > Game Options", &pal,
			                ram_on, read_ram_used_mb(), bat_pct, chg);

			const char *titles[GAME_COUNT] = {
				"Boot to Last Game",
				"Auto Save & Load State",
				"SD Card Transfer (TF1 <-> TF2)",
				"Backup Saves & Configs",
				"Back to Settings"
			};
			char subs[GAME_COUNT][64];
			char badges[GAME_COUNT][48];
			int tones[GAME_COUNT];
			memset(subs, 0, sizeof(subs));
			memset(badges, 0, sizeof(badges));
			memset(tones, 0, sizeof(tones));

			snprintf(subs[GAME_BOOT_LAST], 64, "Hold B on boot to skip");
			snprintf(badges[GAME_BOOT_LAST], 48, "%s", boot_last ? "ON" : "OFF");
			tones[GAME_BOOT_LAST] = boot_last ? 2 : 0;
			snprintf(subs[GAME_AUTO_STATE], 64, "Auto-save on quit, load on launch");
			snprintf(badges[GAME_AUTO_STATE], 48, "%s", auto_state ? "ON" : "OFF");
			tones[GAME_AUTO_STATE] = auto_state ? 2 : 0;
			snprintf(subs[GAME_SD_TRANSFER], 64, "Move/copy games & saves between cards");
			snprintf(badges[GAME_SD_TRANSFER], 48, "%s", has_tf2 ? "TF2 Ready" : "No TF2");
			tones[GAME_SD_TRANSFER] = has_tf2 ? 2 : 0;
			snprintf(subs[GAME_BACKUP], 64, has_tf2 ? "Saves to /roms/backups + TF2" : "Compress to /roms/backups/");

			int y0 = 64, row_h = 48;
			for (int i = 0; i < GAME_COUNT; i++) {
				fb_draw_menu_row(y0 + i * (row_h + 4), row_h, (i == sel),
				                 titles[i], subs[i], badges[i], tones[i], false, &pal);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			if (sel == GAME_BOOT_LAST || sel == GAME_AUTO_STATE)
				kx = fb_draw_keycap(kx, g_ui.h - 33, "L/R", "Change", &pal);
			else
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Open", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_UP) sel = (sel + GAME_COUNT - 1) % GAME_COUNT;
		else if (ev == EV_DOWN) sel = (sel + 1) % GAME_COUNT;
		else if (ev == EV_BACK || (sel == GAME_BACK && ev == EV_CONFIRM)) break;
		else if (sel == GAME_BOOT_LAST && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			mkdir("/roms/config", 0755);
			write_text_file("/roms/config/boot_last_game", boot_last ? "0\n" : "1\n");
			dirty = true;
		} else if (sel == GAME_AUTO_STATE && (ev == EV_LEFT || ev == EV_RIGHT || ev == EV_CONFIRM)) {
			set_retroarch_bool("savestate_auto_save", !auto_state);
			set_retroarch_bool("savestate_auto_load", !auto_state);
			dirty = true;
		} else if (sel == GAME_SD_TRANSFER && ev == EV_CONFIRM) {
			run_sd_transfer_screen(fds, count);
			drain_inputs(fds, count);
		} else if (sel == GAME_BACKUP && ev == EV_CONFIRM) {
			run_backup_screen(fds, count);
			drain_inputs(fds, count);
		}
	}
	if (dirty) sync();
}

static void run_settings_menu(int fds[MAX_INPUT_FDS], int count)
{
	minigames_try_unlock(fds, count, MG_SNAKE);
	enum {
		SET_SYSTEM = 0,
		SET_CUSTOM,
		SET_GAME_OPTS,
		SET_WIFI,
		SET_GUIDE,
		SET_BACK,
		SET_COUNT
	};
	int sel = 0;
	const int item_count = SET_COUNT;

	drain_inputs(fds, count);
	while (1) {
		bool ram_on = read_retroarch_bool("memory_show");
		bool wifi_on = (system("pidof sshd >/dev/null 2>&1 && ip -4 addr show wlan0 2>/dev/null | grep -q 'inet '") == 0);

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("Settings", THEMES[current_theme].name, &pal,
			                ram_on, read_ram_used_mb(), bat_pct, chg);

			const char *titles[SET_COUNT] = {
				"System",
				"Customization",
				"Game Options",
				"Wi-Fi & SSH/SFTP",
				"Controls & Custom Splash Guide",
				"Back to Launcher"
			};
			char subs[SET_COUNT][64];
			char badges[SET_COUNT][48];
			int tones[SET_COUNT];
			memset(subs, 0, sizeof(subs));
			memset(badges, 0, sizeof(badges));
			memset(tones, 0, sizeof(tones));

			snprintf(subs[SET_SYSTEM], 64, "Info, RAM Test, CPU, Clock, Logs & Tester");
			snprintf(badges[SET_SYSTEM], 48, "OPEN >");
			tones[SET_SYSTEM] = 1;
			snprintf(subs[SET_CUSTOM], 64, "Accent Theme, Text Size & Boot Splash");
			snprintf(badges[SET_CUSTOM], 48, "OPEN >");
			tones[SET_CUSTOM] = 1;
			snprintf(subs[SET_GAME_OPTS], 64, "Boot Last Game, Auto-State, SD Transfer & Backups");
			snprintf(badges[SET_GAME_OPTS], 48, "OPEN >");
			tones[SET_GAME_OPTS] = 1;
			snprintf(subs[SET_WIFI], 64, "Connect, scan networks & wireless file transfer");
			snprintf(badges[SET_WIFI], 48, "%s", wifi_on ? "ON" : "OFF");
			tones[SET_WIFI] = wifi_on ? 2 : 0;
			snprintf(subs[SET_GUIDE], 64, "Hotkeys & boot.jpg instructions");

			int y0 = 64, row_h = 48;
			for (int i = 0; i < item_count; i++) {
				fb_draw_menu_row(y0 + i * (row_h + 4), row_h, (i == sel),
				                 titles[i], subs[i], badges[i], tones[i], false, &pal);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Open", &pal);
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
		} else if (ev == EV_BACK || (sel == SET_BACK && ev == EV_CONFIRM)) {
			break;
		} else if (sel == SET_SYSTEM && ev == EV_CONFIRM) {
			run_settings_system(fds, count);
			drain_inputs(fds, count);
		} else if (sel == SET_CUSTOM && ev == EV_CONFIRM) {
			run_settings_customization(fds, count);
			drain_inputs(fds, count);
		} else if (sel == SET_GAME_OPTS && ev == EV_CONFIRM) {
			run_settings_game_options(fds, count);
			drain_inputs(fds, count);
		} else if (sel == SET_WIFI && ev == EV_CONFIRM) {
			open_wifi_manager(fds, count);
			drain_inputs(fds, count);
		} else if (sel == SET_GUIDE && ev == EV_CONFIRM) {
			show_controls_guide(fds, count);
			drain_inputs(fds, count);
		}
	}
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
				if (tf2_is_mounted()) {
					struct statvfs vroms2;
					char rom2_val[48] = "--";
					int rom2_pct = 0;
					if (statvfs("/roms2", &vroms2) == 0 && vroms2.f_blocks > 0) {
						unsigned long long tot = (unsigned long long)vroms2.f_blocks * vroms2.f_frsize;
						unsigned long long used = tot - (unsigned long long)vroms2.f_bfree * vroms2.f_frsize;
						rom2_pct = (int)((used * 100ULL) / tot);
						char u[20], t[20];
						format_bytes(used, u, sizeof(u));
						format_bytes(tot, t, sizeof(t));
						snprintf(rom2_val, sizeof(rom2_val), "%s / %s (%d%%)", u, t, rom2_pct);
					}
					draw_stat_bar(34, 364, 272, "TF1 (/roms)", rom_val, rom_pct, pal.gold, &pal);
					draw_stat_bar(334, 364, 272, "TF2 (/roms2)", rom2_val, rom2_pct, pal.green, &pal);
				} else {
					draw_stat_bar(34, 364, 572, "ROMS Partition (/roms)", rom_val, rom_pct, pal.gold, &pal);
				}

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

static bool roms2_dir_for(const char *dir1, char *out, size_t out_sz)
{
	if (!tf2_is_mounted() || strncmp(dir1, "/roms/", 6) != 0)
		return false;
	snprintf(out, out_sz, "/roms2/%s", dir1 + 6);
	return true;
}

static const char *path_basename_ptr(const char *p)
{
	const char *s = strrchr(p, '/');
	return s ? (s + 1) : p;
}

static int scan_system_roms(int sys_idx, char *paths[MAX_BROWSE_ROMS])
{
	int n = 0;
	const char *dirs[2];
	int ndirs = 1;
	dirs[0] = SYSTEMS[sys_idx].dir;
	char dir2[128];
	if (roms2_dir_for(SYSTEMS[sys_idx].dir, dir2, sizeof(dir2)))
		dirs[ndirs++] = dir2;

	for (int di = 0; di < ndirs; di++) {
		DIR *d = opendir(dirs[di]);
		if (!d)
			continue;
		struct dirent *ent;
		while ((ent = readdir(d)) != NULL && n < MAX_BROWSE_ROMS) {
			if (ent->d_name[0] == '.')
				continue;
			char full[600];
			snprintf(full, sizeof(full), "%s/%s", dirs[di], ent->d_name);
			struct stat st;
			if (stat(full, &st) != 0)
				continue;
			if (S_ISREG(st.st_mode)) {
				if (ext_matches(ent->d_name, SYSTEMS[sys_idx].exts))
					paths[n++] = strdup(full);
			} else if (S_ISDIR(st.st_mode)) {
				DIR *sd = opendir(full);
				if (!sd) continue;
				struct dirent *sent;
				while ((sent = readdir(sd)) != NULL && n < MAX_BROWSE_ROMS) {
					if (sent->d_name[0] == '.') continue;
					if (!ext_matches(sent->d_name, SYSTEMS[sys_idx].exts)) continue;
					char sfull[1024];
					snprintf(sfull, sizeof(sfull), "%s/%s", full, sent->d_name);
					struct stat sst;
					if (stat(sfull, &sst) == 0 && S_ISREG(sst.st_mode))
						paths[n++] = strdup(sfull);
				}
				closedir(sd);
			}
		}
		closedir(d);
	}

	for (int a = 0; a < n; a++) {
		for (int b = a + 1; b < n; b++) {
			if (strcasecmp(path_basename_ptr(paths[a]), path_basename_ptr(paths[b])) > 0) {
				char *tmp = paths[a];
				paths[a] = paths[b];
				paths[b] = tmp;
			}
		}
	}
	return n;
}

static int count_system_roms(int sys_idx)
{
	int n = 0;
	const char *dirs[2];
	int ndirs = 1;
	dirs[0] = SYSTEMS[sys_idx].dir;
	char dir2[128];
	if (roms2_dir_for(SYSTEMS[sys_idx].dir, dir2, sizeof(dir2)))
		dirs[ndirs++] = dir2;

	for (int di = 0; di < ndirs; di++) {
		DIR *d = opendir(dirs[di]);
		if (!d)
			continue;
		struct dirent *ent;
		while ((ent = readdir(d)) != NULL) {
			if (ent->d_name[0] == '.')
				continue;
			char full[600];
			snprintf(full, sizeof(full), "%s/%s", dirs[di], ent->d_name);
			struct stat st;
			if (stat(full, &st) != 0)
				continue;
			if (S_ISREG(st.st_mode)) {
				if (ext_matches(ent->d_name, SYSTEMS[sys_idx].exts))
					n++;
			} else if (S_ISDIR(st.st_mode)) {
				DIR *sd = opendir(full);
				if (!sd) continue;
				struct dirent *sent;
				while ((sent = readdir(sd)) != NULL) {
					if (sent->d_name[0] == '.') continue;
					if (!ext_matches(sent->d_name, SYSTEMS[sys_idx].exts)) continue;
					char sfull[1024];
					snprintf(sfull, sizeof(sfull), "%s/%s", full, sent->d_name);
					struct stat sst;
					if (stat(sfull, &sst) == 0 && S_ISREG(sst.st_mode))
						n++;
				}
				closedir(sd);
			}
		}
		closedir(d);
	}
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
		char *sys_paths[MAX_BROWSE_ROMS];
		int nsys = scan_system_roms(s, sys_paths);
		for (int i = 0; i < nsys; i++) {
			if (n >= cap) {
				int ncap = cap * 2;
				rand_entry_t *np = realloc(pool, (size_t)ncap * sizeof(rand_entry_t));
				if (!np) {
					for (int j = i; j < nsys; j++) free(sys_paths[j]);
					break;
				}
				pool = np;
				cap = ncap;
			}
			pool[n].path = sys_paths[i]; /* transfer ownership */
			pool[n].sys_idx = s;
			n++;
		}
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
			bool on_sd2 = (strncmp(rpath, "/roms2/", 7) == 0);
			char sbadge[96];
			if (on_sd2)
				snprintf(sbadge, sizeof(sbadge), "%s  -  %s  [SD2]", SYSTEMS[sidx].tag, SYSTEMS[sidx].name);
			else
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
				bool on_sd2 = (strncmp(paths[i], "/roms2/", 7) == 0);
				fb_draw_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == sel),
				                 label, "", on_sd2 ? "SD2" : "", on_sd2 ? 2 : 0, fav, &pal);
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
					const char *nds_dirs[2] = { "/roms/NDS", "/roms2/NDS" };
					int n_nds_dirs = tf2_is_mounted() ? 2 : 1;
					for (int di = 0; di < n_nds_dirs; di++) {
						DIR *d = opendir(nds_dirs[di]);
						if (!d) continue;
						struct dirent *ent;
						while ((ent = readdir(d)) != NULL && nroms < 256) {
							size_t len = strlen(ent->d_name);
							if (ent->d_name[0] != '.' && len > 4 &&
							    (strcasecmp(ent->d_name + len - 4, ".nds") == 0 ||
							     strcasecmp(ent->d_name + len - 4, ".zip") == 0)) {
								char full[600];
								snprintf(full, sizeof(full), "%s/%s", nds_dirs[di], ent->d_name);
								roms[nroms++] = strdup(full);
							}
						}
						closedir(d);
					}
					for (int a = 0; a < nroms; a++) {
						for (int b = a + 1; b < nroms; b++) {
							if (strcasecmp(path_basename_ptr(roms[a]), path_basename_ptr(roms[b])) > 0) {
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
									bool on_sd2 = (strncmp(roms[i], "/roms2/", 7) == 0);
									fb_draw_menu_row(y0 + (i - start) * (row_h + 2), row_h, (i == rsel),
									                 lbl, "", on_sd2 ? "SD2" : "", on_sd2 ? 2 : 0, false, &pal);
								}

								fb_draw_bottom_bar_bg(&pal);
								int kx = 18;
								kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Launch", &pal);
								kx = fb_draw_keycap(kx, g_ui.h - 33, "L1/R1", "Page", &pal);
								fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
								char pos[32];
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
								snprintf(rom_path, sizeof(rom_path), "%s", roms[rsel]);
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
