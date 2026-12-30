/*
 * rg35xx-pad: Unified virtual gamepad + hardware volume daemon for RG35XX Pro.
 * - Combines gpio-keys-gamepad (17 buttons) + adc-joystick (4 analog axes)
 *   into a single uinput device: "Anbernic RG35XX Pro Gamepad".
 * - Auto-calibrates resting stick centers from the first real ADC sample,
 *   applies a drift-free deadzone, and only emits axis changes.
 * - Listens to gpio-keys-volume (Vol+ / Vol-) to adjust ALSA Line Out volume live.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t g_running = 1;

static void on_signal(int sig)
{
	(void)sig;
	g_running = 0;
}

static const unsigned short GAMEPAD_BTNS[] = {
	BTN_SOUTH, BTN_EAST, BTN_NORTH, BTN_WEST,
	BTN_TL, BTN_TR, BTN_TL2, BTN_TR2,
	BTN_SELECT, BTN_START, BTN_MODE,
	BTN_THUMBL, BTN_THUMBR,
	BTN_DPAD_UP, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT
};

static const unsigned short GAMEPAD_AXES[] = {
	ABS_X, ABS_Y, ABS_RX, ABS_RY
};

static int find_input_by_name(const char *target_name)
{
	DIR *dir = opendir("/dev/input");
	if (!dir)
		return -1;

	struct dirent *ent;
	while ((ent = readdir(dir)) != NULL) {
		if (strncmp(ent->d_name, "event", 5) != 0)
			continue;
		char path[300];
		snprintf(path, sizeof(path), "/dev/input/%s", ent->d_name);
		int fd = open(path, O_RDONLY | O_NONBLOCK);
		if (fd < 0)
			continue;
		char name[128] = "";
		if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) >= 0 &&
		    strcmp(name, target_name) == 0) {
			closedir(dir);
			return fd;
		}
		close(fd);
	}
	closedir(dir);
	return -1;
}

static int create_uinput_gamepad(void)
{
	int ufd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
	if (ufd < 0)
		return -1;

	ioctl(ufd, UI_SET_EVBIT, EV_KEY);
	for (size_t i = 0; i < sizeof(GAMEPAD_BTNS) / sizeof(GAMEPAD_BTNS[0]); i++)
		ioctl(ufd, UI_SET_KEYBIT, GAMEPAD_BTNS[i]);

	ioctl(ufd, UI_SET_EVBIT, EV_ABS);
	for (size_t i = 0; i < sizeof(GAMEPAD_AXES) / sizeof(GAMEPAD_AXES[0]); i++) {
		ioctl(ufd, UI_SET_ABSBIT, GAMEPAD_AXES[i]);
		struct uinput_abs_setup abs_setup;
		memset(&abs_setup, 0, sizeof(abs_setup));
		abs_setup.code = GAMEPAD_AXES[i];
		abs_setup.absinfo.minimum = -32768;
		abs_setup.absinfo.maximum = 32767;
		abs_setup.absinfo.fuzz = 256;
		abs_setup.absinfo.flat = 2048;
		ioctl(ufd, UI_ABS_SETUP, &abs_setup);
	}

	struct uinput_setup usetup;
	memset(&usetup, 0, sizeof(usetup));
	usetup.id.bustype = BUS_USB;
	usetup.id.vendor = 0x1209;
	usetup.id.product = 0x3500;
	usetup.id.version = 1;
	snprintf(usetup.name, UINPUT_MAX_NAME_SIZE, "Anbernic RG35XX Pro Gamepad");

	if (ioctl(ufd, UI_DEV_SETUP, &usetup) < 0 || ioctl(ufd, UI_DEV_CREATE) < 0) {
		close(ufd);
		return -1;
	}
	return ufd;
}

static void emit_event(int ufd, uint16_t type, uint16_t code, int32_t value)
{
	struct input_event ev;
	memset(&ev, 0, sizeof(ev));
	ev.type = type;
	ev.code = code;
	ev.value = value;
	if (write(ufd, &ev, sizeof(ev)) < 0) {
		/* ignore transient write errors */
	}
}

static char g_pending_osd[96];
static bool g_osd_pending = false;
static long long g_osd_send_at = 0;

static long long now_ms(void);

static void queue_retroarch_osd(const char *msg)
{
	snprintf(g_pending_osd, sizeof(g_pending_osd), "%s", msg);
	g_osd_pending = true;
	g_osd_send_at = now_ms() + 120;
}

static void send_retroarch_osd(const char *msg)
{
	int s = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
	if (s < 0)
		return;
	struct sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(55355);
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sendto(s, msg, strlen(msg), 0, (struct sockaddr *)&addr, sizeof(addr));
	close(s);
}

static void apply_volume(int vol)
{
	int pct = (vol * 100 + 15) / 31;
	if (pct < 0) pct = 0;
	if (pct > 100) pct = 100;

	/* Persist volume % for launcher display and raw value across reboots */
	FILE *vf = fopen("/tmp/rg35xx-vol", "w");
	if (vf) {
		fprintf(vf, "%d\n", pct);
		fclose(vf);
	}
	FILE *sv = fopen("/roms/config/volume", "w");
	if (sv) {
		fprintf(sv, "%d\n", vol);
		fclose(sv);
	}

	/* Build visual bar for RetroArch OSD toast notification */
	int filled = (pct + 5) / 10;
	char bar[11];
	for (int i = 0; i < 10; i++)
		bar[i] = (i < filled) ? '#' : '-';
	bar[10] = '\0';

	char osd[96];
	snprintf(osd, sizeof(osd), "SHOW_MSG Volume: [%s] %d%%\n", bar, pct);
	queue_retroarch_osd(osd);

	pid_t pid = fork();
	if (pid == 0) {
		char val[16];
		snprintf(val, sizeof(val), "%d", vol);
		execl("/usr/bin/amixer", "amixer", "-q", "cset",
		      "name=Line Out Playback Volume", val, NULL);
		_exit(127);
	}
}

static void apply_brightness(int val, int max_val)
{
	if (max_val <= 0)
		return;
	int min_val = max_val / 20;
	if (min_val < 1)
		min_val = 1;
	if (val < min_val)
		val = min_val;
	if (val > max_val)
		val = max_val;

	FILE *bf = fopen("/sys/class/backlight/backlight/brightness", "w");
	if (bf) {
		fprintf(bf, "%d\n", val);
		fclose(bf);
	}

	/* Persist raw brightness across reboots */
	FILE *sf = fopen("/roms/config/brightness", "w");
	if (sf) {
		fprintf(sf, "%d\n", val);
		fclose(sf);
	}

	int pct = (val * 100 + max_val / 2) / max_val;
	if (pct < 0) pct = 0;
	if (pct > 100) pct = 100;

	FILE *pf = fopen("/tmp/rg35xx-bright", "w");
	if (pf) {
		fprintf(pf, "%d\n", pct);
		fclose(pf);
	}

	int filled = (pct + 5) / 10;
	char bar[11];
	for (int i = 0; i < 10; i++)
		bar[i] = (i < filled) ? '#' : '-';
	bar[10] = '\0';

	char osd[96];
	snprintf(osd, sizeof(osd), "SHOW_MSG Brightness: [%s] %d%%\n", bar, pct);
	queue_retroarch_osd(osd);
}

static int read_int_file(const char *path, int fallback)
{
	FILE *f = fopen(path, "r");
	if (!f)
		return fallback;
	int val = fallback;
	if (fscanf(f, "%d", &val) != 1)
		val = fallback;
	fclose(f);
	return val;
}

static long long now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

static void trigger_panic_exit(void)
{
	pid_t pid = fork();
	if (pid == 0) {
		execl("/bin/sh", "sh", "-c",
		      "killall -9 retroarch drastic >/dev/null 2>&1", NULL);
		_exit(127);
	}
}

static void write_str_file(const char *path, const char *val)
{
	FILE *f = fopen(path, "w");
	if (f) {
		fputs(val, f);
		fclose(f);
	}
}

static void set_leds_state(int green_on, int status_on)
{
	static int cur_green = -1;
	static int cur_status = -1;
	if (green_on != cur_green) {
		write_str_file("/sys/class/leds/green:power/brightness", green_on ? "1\n" : "0\n");
		cur_green = green_on;
	}
	if (status_on != cur_status) {
		write_str_file("/sys/class/leds/green:status/brightness", status_on ? "1\n" : "0\n");
		cur_status = status_on;
	}
}

static bool read_battery_state(int *pct_out, bool *charging_out)
{
	int pct = read_int_file("/sys/class/power_supply/battery/capacity", -1);
	if (pct < 0)
		pct = read_int_file("/sys/class/power_supply/axp20x-battery/capacity", -1);
	if (pct < 0 || pct > 100)
		return false;

	char st[32] = "";
	FILE *f = fopen("/sys/class/power_supply/battery/status", "r");
	if (!f)
		f = fopen("/sys/class/power_supply/axp20x-battery/status", "r");
	if (f) {
		if (!fgets(st, sizeof(st), f))
			st[0] = '\0';
		fclose(f);
	}
	bool chg = (strncmp(st, "Charging", 8) == 0 || strncmp(st, "Full", 4) == 0);
	*pct_out = pct;
	*charging_out = chg;
	return true;
}

static void trigger_sleep(int pwr_fd, int ufd, int32_t last_scaled[4])
{
	/* Temporarily restore SIGCHLD so system() waits for rmmod to finish before freeze */
	signal(SIGCHLD, SIG_DFL);
	int r = system("/usr/bin/rg35xx-wifi off >/dev/null 2>&1; rmmod rtw88_8821cs >/dev/null 2>&1");
	(void)r;
	signal(SIGCHLD, SIG_IGN);

	/* Turn off LEDs while asleep, flush writes, and enter kernel s2idle */
	set_leds_state(0, 0);
	sync();
	write_str_file("/sys/power/state", "freeze\n");

	/* Resumed from sleep: restore power LED, re-zero analog sticks, and drain power bounce */
	set_leds_state(1, 0);
	for (size_t i = 0; i < 4; i++) {
		last_scaled[i] = 0;
		emit_event(ufd, EV_ABS, GAMEPAD_AXES[i], 0);
	}
	emit_event(ufd, EV_SYN, SYN_REPORT, 0);
	if (pwr_fd >= 0) {
		struct input_event ev;
		while (read(pwr_fd, &ev, sizeof(ev)) > 0) {
		}
	}
}

static void trigger_clean_poweroff(void)
{
	/* Ask RetroArch to save SRAM + auto-save state and exit cleanly */
	send_retroarch_osd("SHOW_MSG Powering off...\n");
	send_retroarch_osd("QUIT\n");
	usleep(150000);
	send_retroarch_osd("QUIT\n");

	pid_t pid = fork();
	if (pid == 0) {
		execl("/bin/sh", "sh", "-c",
		      "killall -TERM drastic >/dev/null 2>&1; "
		      "i=0; while [ $i -lt 30 ]; do "
		      "  pidof retroarch drastic >/dev/null 2>&1 || break; "
		      "  usleep 100000 2>/dev/null || sleep 1; "
		      "  i=$((i + 1)); "
		      "done; "
		      "sync; /sbin/poweroff", NULL);
		_exit(127);
	}
}

static int32_t scale_axis(int raw, int center)
{
	int diff = raw - center;
	const int deadzone = 420;
	if (diff > -deadzone && diff < deadzone)
		return 0;

	int span;
	if (center < 0)
		span = (diff > 0) ? (-center) : (4095 + center);
	else
		span = (diff > 0) ? (4095 - center) : center;
	if (span < 800)
		span = 1600;

	int mag = (diff > 0) ? (diff - deadzone) : (-diff - deadzone);
	int eff_span = span - deadzone;
	if (eff_span < 400)
		eff_span = 1200;

	int32_t scaled = (int32_t)((int64_t)mag * 32767 / eff_span);
	if (scaled > 32767)
		scaled = 32767;
	return (diff > 0) ? scaled : -scaled;
}

int main(void)
{
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	signal(SIGCHLD, SIG_IGN);

	int btn_fd = -1;
	int joy_fd = -1;
	int vol_fd = -1;
	int pwr_fd = -1;

	/* Wait up to 5 seconds for udev/kernel to create input devices */
	for (int attempt = 0; attempt < 50 && g_running; attempt++) {
		if (btn_fd < 0)
			btn_fd = find_input_by_name("gpio-keys-gamepad");
		if (joy_fd < 0)
			joy_fd = find_input_by_name("adc-joystick");
		if (vol_fd < 0)
			vol_fd = find_input_by_name("gpio-keys-volume");
		if (pwr_fd < 0)
			pwr_fd = find_input_by_name("axp20x-pek");
		if (btn_fd >= 0 && joy_fd >= 0 && vol_fd >= 0 && pwr_fd >= 0)
			break;
		usleep(100000);
	}

	if (btn_fd < 0 && joy_fd < 0) {
		fprintf(stderr, "rg35xx-pad: no hardware gamepad devices found\n");
		return 1;
	}

	int ufd = create_uinput_gamepad();
	if (ufd < 0) {
		fprintf(stderr, "rg35xx-pad: failed to create uinput device: %s\n", strerror(errno));
		if (btn_fd >= 0) close(btn_fd);
		if (joy_fd >= 0) close(joy_fd);
		if (vol_fd >= 0) close(vol_fd);
		if (pwr_fd >= 0) close(pwr_fd);
		return 1;
	}

	/* Grab underlying hardware input devices so apps only see our unified gamepad
	 * and volume/power keys never leak into the console or launcher */
	if (btn_fd >= 0)
		ioctl(btn_fd, EVIOCGRAB, (void *)1);
	if (joy_fd >= 0)
		ioctl(joy_fd, EVIOCGRAB, (void *)1);
	if (vol_fd >= 0)
		ioctl(vol_fd, EVIOCGRAB, (void *)1);
	if (pwr_fd >= 0)
		ioctl(pwr_fd, EVIOCGRAB, (void *)1);

	/* Read real resting hardware stick centers via EVIOCGABS (supports both 0..4096 and -4096..0) */
	int center[4] = { 2048, 2048, -2048, 2048 };
	int32_t last_scaled[4] = { 0, 0, 0, 0 };
	if (joy_fd >= 0) {
		for (int i = 0; i < 4; i++) {
			struct input_absinfo abs;
			if (ioctl(joy_fd, EVIOCGABS(GAMEPAD_AXES[i]), &abs) == 0) {
				if ((abs.value >= 1650 && abs.value <= 2450) ||
				    (abs.value <= -1650 && abs.value >= -2450)) {
					center[i] = abs.value;
				} else if (abs.minimum < 0) {
					center[i] = -2048;
				} else {
					center[i] = 2048;
				}
			}
		}
	}
	int volume = read_int_file("/roms/config/volume", 26); /* 0..31 */
	if (volume < 0) volume = 0;
	if (volume > 31) volume = 31;
	int max_bright = read_int_file("/sys/class/backlight/backlight/max_brightness", 0);
	int brightness = read_int_file("/sys/class/backlight/backlight/brightness", 0);
	if (max_bright > 0) {
		int pct = (brightness * 100 + max_bright / 2) / max_bright;
		FILE *pf = fopen("/tmp/rg35xx-bright", "w");
		if (pf) {
			fprintf(pf, "%d\n", pct);
			fclose(pf);
		}
	}
	bool menu_held = false;
	bool select_held = false;
	bool panic_fired = false;
	long long combo_start_ms = 0;
	bool pwr_held = false;
	bool pwr_shutdown_fired = false;
	long long pwr_press_ms = 0;
	long long wake_cooldown_until = 0;

	struct pollfd pfds[4];
	int nfds = 0;
	int btn_idx = -1, joy_idx = -1, vol_idx = -1, pwr_idx = -1;
	if (btn_fd >= 0) {
		btn_idx = nfds;
		pfds[nfds].fd = btn_fd;
		pfds[nfds].events = POLLIN;
		nfds++;
	}
	if (joy_fd >= 0) {
		joy_idx = nfds;
		pfds[nfds].fd = joy_fd;
		pfds[nfds].events = POLLIN;
		nfds++;
	}
	if (vol_fd >= 0) {
		vol_idx = nfds;
		pfds[nfds].fd = vol_fd;
		pfds[nfds].events = POLLIN;
		nfds++;
	}
	if (pwr_fd >= 0) {
		pwr_idx = nfds;
		pfds[nfds].fd = pwr_fd;
		pfds[nfds].events = POLLIN;
		nfds++;
	}

	long long last_bat_poll = 0;
	long long last_crit_toast = 0;
	long long last_led_toggle = 0;
	int bat_pct = 100;
	bool bat_chg = false;
	bool warned_15 = false;
	bool warned_10 = false;
	int crit_ticks = 0;
	bool crit_shutdown_fired = false;
	bool led_alert_phase = false;

	while (g_running) {
		bool any_axis_active = (last_scaled[0] || last_scaled[1] || last_scaled[2] || last_scaled[3]);
		int timeout = (g_osd_pending || pwr_held || any_axis_active) ? 50 : 200;
		int r = poll(pfds, nfds, timeout);
		long long loop_now = now_ms();

		/* Poll battery every 5s: in-game RetroArch OSD toasts + <=3% safe auto-save shutdown */
		if (loop_now - last_bat_poll >= 5000) {
			last_bat_poll = loop_now;
			int p = -1;
			bool chg = false;
			if (read_battery_state(&p, &chg)) {
				bat_pct = p;
				bat_chg = chg;
				if (chg || p > 15) {
					warned_15 = false;
					warned_10 = false;
					crit_ticks = 0;
					last_crit_toast = 0;
					set_leds_state(1, 0);
				} else {
					char msg[96];
					if (p <= 3) {
						crit_ticks++;
						if (crit_ticks >= 2 && !crit_shutdown_fired) {
							crit_shutdown_fired = true;
							send_retroarch_osd("SHOW_MSG CRITICAL BATTERY - Saving & powering off...\n");
							trigger_clean_poweroff();
						}
					} else {
						crit_ticks = 0;
					}
					if (p <= 5) {
						if (last_crit_toast == 0 || (loop_now - last_crit_toast) >= 30000) {
							last_crit_toast = loop_now;
							snprintf(msg, sizeof(msg),
							         "SHOW_MSG CRITICAL BATTERY (%d%%) - Plug in NOW!\n", p);
							send_retroarch_osd(msg);
						}
						warned_10 = true;
						warned_15 = true;
					} else if (p <= 10 && !warned_10) {
						warned_10 = true;
						warned_15 = true;
						snprintf(msg, sizeof(msg),
						         "SHOW_MSG LOW BATTERY (%d%%) - Save your game!\n", p);
						send_retroarch_osd(msg);
					} else if (p <= 15 && !warned_15) {
						warned_15 = true;
						snprintf(msg, sizeof(msg),
						         "SHOW_MSG LOW BATTERY (%d%%) - Plug in charger soon!\n", p);
						send_retroarch_osd(msg);
					}
				}
			}
		}

		/* Hardware LED low-battery blink (works in RetroArch, DraStic, PortMaster, Launcher) */
		if (!bat_chg && bat_pct <= 15) {
			long long interval = (bat_pct <= 5) ? 300 : (led_alert_phase ? 450 : 1200);
			if (loop_now - last_led_toggle >= interval) {
				last_led_toggle = loop_now;
				led_alert_phase = !led_alert_phase;
				if (bat_pct <= 5) {
					/* Urgent critical blink: pure red/status ON <-> both OFF */
					set_leds_state(0, led_alert_phase ? 1 : 0);
				} else {
					/* Warning blink: brief red/status pulse alternating with green */
					set_leds_state(led_alert_phase ? 0 : 1, led_alert_phase ? 1 : 0);
				}
			}
		}
		if (g_osd_pending && now_ms() >= g_osd_send_at) {
			g_osd_pending = false;
			send_retroarch_osd(g_pending_osd);
		}
		/* Reconcile any non-zero virtual axis against real kernel absinfo so a stick can never stay stuck */
		if (joy_fd >= 0 && any_axis_active) {
			bool fixed = false;
			for (int i = 0; i < 4; i++) {
				if (last_scaled[i] == 0)
					continue;
				struct input_absinfo abs;
				if (ioctl(joy_fd, EVIOCGABS(GAMEPAD_AXES[i]), &abs) == 0) {
					int32_t real_scaled = scale_axis(abs.value, center[i]);
					if (i == 1 || i == 2)
						real_scaled = -real_scaled;
					if (real_scaled == 0) {
						last_scaled[i] = 0;
						emit_event(ufd, EV_ABS, GAMEPAD_AXES[i], 0);
						fixed = true;
					}
				}
			}
			if (fixed)
				emit_event(ufd, EV_SYN, SYN_REPORT, 0);
		}
		if (menu_held && select_held && !panic_fired &&
		    (now_ms() - combo_start_ms) >= 1500) {
			panic_fired = true;
			trigger_panic_exit();
		}
		if (pwr_held && !pwr_shutdown_fired &&
		    (now_ms() - pwr_press_ms) >= 2500) {
			pwr_shutdown_fired = true;
			trigger_clean_poweroff();
		}
		if (r <= 0)
			continue;

		if (btn_idx >= 0 && (pfds[btn_idx].revents & POLLIN)) {
			struct input_event ev;
			bool dirty = false;
			while (read(btn_fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
				if (ev.type == EV_KEY) {
					if (ev.code == BTN_MODE)
						menu_held = (ev.value != 0);
					else if (ev.code == BTN_SELECT)
						select_held = (ev.value != 0);

					if (menu_held && select_held) {
						if (combo_start_ms == 0)
							combo_start_ms = now_ms();
					} else {
						combo_start_ms = 0;
						panic_fired = false;
					}

					emit_event(ufd, EV_KEY, ev.code, ev.value);
					dirty = true;
				}
			}
			if (dirty)
				emit_event(ufd, EV_SYN, SYN_REPORT, 0);
		}

		if (joy_idx >= 0 && (pfds[joy_idx].revents & POLLIN)) {
			struct input_event ev;
			bool dirty = false;
			while (read(joy_fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
				if (ev.type == EV_ABS) {
					int idx = -1;
					if (ev.code == ABS_X) idx = 0;
					else if (ev.code == ABS_Y) idx = 1;
					else if (ev.code == ABS_RX) idx = 2;
					else if (ev.code == ABS_RY) idx = 3;
					if (idx >= 0) {
						if (ev.value < -4096 || ev.value > 4096)
							continue;
						int32_t scaled = scale_axis(ev.value, center[idx]);
						if (idx == 1 || idx == 2)
							scaled = -scaled;
						int32_t delta = scaled - last_scaled[idx];
						if (delta < 0) delta = -delta;
						/* Emit on return to center, extremes, or >=512 change to avoid evdev ring spam */
						if (scaled != last_scaled[idx] &&
						    (scaled == 0 || scaled == 32767 || scaled == -32767 || delta >= 512)) {
							last_scaled[idx] = scaled;
							emit_event(ufd, EV_ABS, ev.code, scaled);
							dirty = true;
						}
					}
				}
			}
			if (dirty)
				emit_event(ufd, EV_SYN, SYN_REPORT, 0);
		}

		if (vol_idx >= 0 && (pfds[vol_idx].revents & POLLIN)) {
			struct input_event ev;
			while (read(vol_fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
				if (ev.type == EV_KEY && (ev.value == 1 || ev.value == 2)) {
					if (menu_held && max_bright > 0) {
						int cur = read_int_file("/sys/class/backlight/backlight/brightness", brightness);
						if (cur >= 0 && cur <= max_bright)
							brightness = cur;
						int step = max_bright / 20;
						if (step < 1) step = 1;
						int min_b = step;
						if (ev.code == KEY_VOLUMEUP) {
							brightness += step;
							if (brightness > max_bright) brightness = max_bright;
							apply_brightness(brightness, max_bright);
						} else if (ev.code == KEY_VOLUMEDOWN) {
							brightness -= step;
							if (brightness < min_b) brightness = min_b;
							apply_brightness(brightness, max_bright);
						}
					} else if (ev.code == KEY_VOLUMEUP && volume < 31) {
						volume += 2;
						if (volume > 31) volume = 31;
						apply_volume(volume);
					} else if (ev.code == KEY_VOLUMEDOWN && volume > 0) {
						volume -= 2;
						if (volume < 0) volume = 0;
						apply_volume(volume);
					}
				}
			}
		}

		if (pwr_idx >= 0 && (pfds[pwr_idx].revents & POLLIN)) {
			struct input_event ev;
			while (read(pwr_fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
				if (ev.type == EV_KEY && ev.code == KEY_POWER) {
					long long now = now_ms();
					if (ev.value == 1) {
						if (now >= wake_cooldown_until) {
							pwr_held = true;
							pwr_shutdown_fired = false;
							pwr_press_ms = now;
						}
					} else if (ev.value == 0) {
						if (pwr_held && !pwr_shutdown_fired &&
						    (now - pwr_press_ms) < 1500 &&
						    now >= wake_cooldown_until) {
							pwr_held = false;
							trigger_sleep(pwr_fd, ufd, last_scaled);
							wake_cooldown_until = now_ms() + 2000;
							break;
						}
						pwr_held = false;
						pwr_shutdown_fired = false;
					}
				}
			}
		}
	}

	if (btn_fd >= 0) {
		ioctl(btn_fd, EVIOCGRAB, (void *)0);
		close(btn_fd);
	}
	if (joy_fd >= 0) {
		ioctl(joy_fd, EVIOCGRAB, (void *)0);
		close(joy_fd);
	}
	if (vol_fd >= 0) {
		ioctl(vol_fd, EVIOCGRAB, (void *)0);
		close(vol_fd);
	}
	if (pwr_fd >= 0) {
		ioctl(pwr_fd, EVIOCGRAB, (void *)0);
		close(pwr_fd);
	}
	ioctl(ufd, UI_DEV_DESTROY);
	close(ufd);
	return 0;
}
