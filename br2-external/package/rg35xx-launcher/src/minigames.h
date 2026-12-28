/*
 * minigames.h - Built-in IndigOS Originals + Scavenger Hunt Unlock System
 * Pure C /dev/fb0 mini-games matching IndigOS live themes & high scores.
 */
#ifndef INDIGOS_MINIGAMES_H
#define INDIGOS_MINIGAMES_H

#include <linux/input.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define MINIGAME_COUNT 5

enum {
	MG_SNAKE   = 0, /* Unlock: Settings & System */
	MG_2048    = 1, /* Unlock: Date & Time (Custom RTC) */
	MG_BRICK   = 2, /* Unlock: System Info Page 2/2 (Installed Cores) */
	MG_BLOCKS  = 3, /* Unlock: DraStic Menu */
	MG_MINE    = 4  /* Unlock: First clean Reboot from Home */
};

typedef struct {
	const char *name;
	const char *tag;
	const char *tagline;
	const char *cryptic_hint;
	const char *easy_hint;
	const char *hi_path;
	uint8_t bg_r, bg_g, bg_b;
	uint8_t fg_r, fg_g, fg_b;
} minigame_def_t;

static const minigame_def_t MINIGAMES[MINIGAME_COUNT] = {
	{
		"IndigOS Snake", "SNK", "Classic neon arcade snake",
		"Where colors shift and gears turn...",
		"Open 'Settings, Themes & System' from the Home menu!",
		"/roms/config/hi_snake",
		6, 95, 70,   110, 231, 183
	},
	{
		"IndigOS 2048", "2048", "Slide & merge glowing tiles",
		"Seek the keeper of passing hours...",
		"Open 'Settings & System' -> 'Date & Time'!",
		"/roms/config/hi_2048",
		138, 62, 12,  253, 211, 77
	},
	{
		"Brick Breaker", "BRK", "Neon paddle & brick smasher",
		"Look past the surface of the machine...",
		"Open 'System Info' and flip to Page 2/2 (Installed Cores)!",
		"/roms/config/hi_brick",
		136, 24, 28,  252, 165, 165
	},
	{
		"IndigOS Blocks", "BLK", "Falling shapes & line clears",
		"Knock on the door of two screens...",
		"Visit the 'DraStic' (Nintendo DS) menu from Home!",
		"/roms/config/hi_blocks",
		30, 58, 138,  147, 197, 253
	},
	{
		"Minesweeper", "MINE", "Classic logic grid sweeper",
		"To find the last secret, begin again...",
		"Select 'Power' -> 'Reboot' from Home and watch on startup!",
		"/roms/config/hi_mine",
		76, 29, 149,  216, 180, 254
	}
};

/* Helpers provided by rg35xx-launcher.c (already defined before this header is included) */
static unsigned int mg_load_mask(void)
{
	char buf[32] = "";
	read_first_line("/roms/config/minigames_unlocked", buf, sizeof(buf));
	if (buf[0] == '\0')
		return 0;
	return (unsigned int)strtoul(buf, NULL, 0) & 0x1Fu;
}

static void mg_save_mask(unsigned int mask)
{
	char buf[32];
	snprintf(buf, sizeof(buf), "%u\n", mask & 0x1Fu);
	write_text_file("/roms/config/minigames_unlocked", buf);
	sync();
}

static int mg_count_unlocked(void)
{
	unsigned int m = mg_load_mask();
	int c = 0;
	for (int i = 0; i < MINIGAME_COUNT; i++) {
		if (m & (1u << i))
			c++;
	}
	return c;
}

static int mg_load_hi(int idx)
{
	if (idx < 0 || idx >= MINIGAME_COUNT) return 0;
	char buf[32] = "";
	read_first_line(MINIGAMES[idx].hi_path, buf, sizeof(buf));
	return buf[0] ? atoi(buf) : 0;
}

static void mg_save_hi(int idx, int score)
{
	if (idx < 0 || idx >= MINIGAME_COUNT) return;
	char buf[32];
	snprintf(buf, sizeof(buf), "%d\n", score);
	write_text_file(MINIGAMES[idx].hi_path, buf);
	sync();
}

static void mg_show_unlock_popup(int fds[MAX_INPUT_FDS], int count,
                                 const char *headline, const char *game_name, const char *sub)
{
	if (!fb_ui_open())
		return;
	ui_palette_t pal = ui_palette_for_theme(current_theme);
	int bat_pct = -1;
	bool chg = false;
	read_bat_info(&bat_pct, &chg);

	fb_clear(pal.bg);
	fb_draw_top_bar("IndigOS", "Secret Found!", &pal,
	                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

	int cw = 520, ch = 250;
	int cx = (g_ui.w - cw) / 2, cy = (g_ui.h - ch) / 2 - 4;
	fb_draw_rounded_box(cx - 3, cy - 3, cw + 6, ch + 6, 18, pal.row_hov, true, pal.gold, 2);
	fb_draw_rounded_box(cx, cy, cw, ch, 16, pal.bar_bg, true, pal.accent, 2);

	/* Gold stars + headline */
	int hw = fb_measure_text(UI_FONT_BADGE, headline);
	int hx = cx + (cw - hw) / 2;
	fb_draw_star(hx - 20, cy + 40, 9.0f, 3.8f, pal.gold);
	fb_draw_text(UI_FONT_BADGE, hx, cy + 32, headline, pal.gold);
	fb_draw_star(hx + hw + 20, cy + 40, 9.0f, 3.8f, pal.gold);

	/* Big unlocked game title */
	int gw = fb_measure_text(UI_FONT_TITLE, game_name);
	fb_draw_text(UI_FONT_TITLE, cx + (cw - gw) / 2, cy + 84, game_name, pal.txt);

	/* Subtitle */
	int sw = fb_measure_text(UI_FONT_SUB, sub);
	fb_draw_text(UI_FONT_SUB, cx + (cw - sw) / 2, cy + 132, sub, pal.acc_soft);

	/* Progress count */
	char prog[64];
	snprintf(prog, sizeof(prog), "IndigOS Games Unlocked:  %d / %d", mg_count_unlocked(), MINIGAME_COUNT);
	int pw = fb_measure_text(UI_FONT_SUB, prog);
	fb_draw_text(UI_FONT_SUB, cx + (cw - pw) / 2, cy + 174, prog, pal.txt_dim);

	const char *ok = "Press any button to continue";
	int ow = fb_measure_text(UI_FONT_BADGE, ok);
	fb_draw_text(UI_FONT_BADGE, cx + (cw - ow) / 2, cy + 210, ok, pal.green);

	fb_draw_bottom_bar_bg(&pal);
	fb_draw_keycap(18, g_ui.h - 33, "ANY", "Continue", &pal);
	draw_vol_bri_right(&pal);
	fb_ui_present();

	wait_any_key_silent(fds, count);
	drain_inputs(fds, count);
}

static void minigames_try_unlock(int fds[MAX_INPUT_FDS], int count, int idx)
{
	if (idx < 0 || idx >= MINIGAME_COUNT)
		return;
	unsigned int mask = mg_load_mask();
	if (mask & (1u << idx))
		return;
	mask |= (1u << idx);
	mg_save_mask(mask);
	mg_show_unlock_popup(fds, count, "SECRET UNLOCKED!",
	                     MINIGAMES[idx].name,
	                     "Play anytime in Browse Games -> IndigOS Games!");
}

static void minigames_mark_reboot_pending(void)
{
	if (!(mg_load_mask() & (1u << MG_MINE))) {
		write_text_file("/roms/config/pending_reboot_unlock", "1\n");
		sync();
	}
}

static void minigames_check_reboot_unlock(int fds[MAX_INPUT_FDS], int count)
{
	if (access("/roms/config/pending_reboot_unlock", F_OK) == 0) {
		unlink("/roms/config/pending_reboot_unlock");
		sync();
		minigames_try_unlock(fds, count, MG_MINE);
	}
}

static bool mg_key_is_down(int fds[MAX_INPUT_FDS], int count, int keycode)
{
	unsigned char keybits[(KEY_MAX / 8) + 1];
	for (int i = 0; i < count; i++) {
		memset(keybits, 0, sizeof(keybits));
		if (ioctl(fds[i], EVIOCGKEY(sizeof(keybits)), keybits) >= 0) {
			if (keybits[keycode / 8] & (1 << (keycode % 8)))
				return true;
		}
	}
	return false;
}

static void mg_show_hint_modal(int fds[MAX_INPUT_FDS], int count, int idx)
{
	bool show_easy = false;
	drain_inputs(fds, count);
	while (1) {
		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			fb_clear(pal.bg);
			fb_draw_top_bar("IndigOS Games", "Locked Secret", &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			int cw = 540, ch = 264;
			int cx = (g_ui.w - cw) / 2, cy = (g_ui.h - ch) / 2 - 4;
			fb_draw_rounded_box(cx, cy, cw, ch, 16, pal.bar_bg, true, pal.accent, 2);

			char hdr[48];
			snprintf(hdr, sizeof(hdr), "MYSTERY GAME #%d", idx + 1);
			int hw = fb_measure_text(UI_FONT_BADGE, hdr);
			fb_draw_text(UI_FONT_BADGE, cx + (cw - hw) / 2, cy + 26, hdr, pal.acc_soft);

			/* Cryptic riddle */
			int rw = fb_measure_text(UI_FONT_ITEM_B, MINIGAMES[idx].cryptic_hint);
			fb_draw_text_ellipsis(UI_FONT_ITEM_B,
			                      rw < cw - 40 ? cx + (cw - rw) / 2 : cx + 20,
			                      cy + 70, cw - 40, MINIGAMES[idx].cryptic_hint, pal.txt);

			fb_fill_rect(cx + 28, cy + 120, cw - 56, 1, pal.border);

			if (!show_easy) {
				const char *q = "Stuck? Would you like an easier hint?";
				int qw = fb_measure_text(UI_FONT_SUB, q);
				fb_draw_text(UI_FONT_SUB, cx + (cw - qw) / 2, cy + 148, q, pal.txt_dim);

				const char *a_hint = "Press A to reveal an easier clue, or B to keep hunting!";
				int aw = fb_measure_text(UI_FONT_SUB, a_hint);
				fb_draw_text(UI_FONT_SUB, cx + (cw - aw) / 2, cy + 186, a_hint, pal.gold);
			} else {
				const char *elbl = "EASIER HINT:";
				int elw = fb_measure_text(UI_FONT_BADGE, elbl);
				fb_draw_text(UI_FONT_BADGE, cx + (cw - elw) / 2, cy + 142, elbl, pal.gold);

				int ew = fb_measure_text(UI_FONT_SUB, MINIGAMES[idx].easy_hint);
				fb_draw_text_ellipsis(UI_FONT_SUB,
				                      ew < cw - 40 ? cx + (cw - ew) / 2 : cx + 20,
				                      cy + 178, cw - 40, MINIGAMES[idx].easy_hint, pal.txt);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			if (!show_easy)
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Show Easier Hint", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);
		if (ev == EV_BACK)
			break;
		if (ev == EV_CONFIRM) {
			if (!show_easy)
				show_easy = true;
			else
				break;
		}
	}
}

/* ============================================================================
 * GAME #1: IndigOS Snake (640x480 /dev/fb0, theme-matched, persistent hi-score)
 * ============================================================================ */
static void play_game_snake(int fds[MAX_INPUT_FDS], int count)
{
	const int COLS = 28;
	const int ROWS = 18;
	const int CELL = 20;
	const int BX = (640 - COLS * CELL) / 2; /* 40 */
	const int BY = 66;                      /* 66..426 */

	int hi_score = mg_load_hi(MG_SNAKE);
	srand((unsigned)(time(NULL) ^ (unsigned)getpid() ^ (unsigned)fb_ui_now_ms()));

	struct pollfd pfds[MAX_INPUT_FDS];
	for (int i = 0; i < count; i++) {
		pfds[i].fd = fds[i];
		pfds[i].events = POLLIN;
	}

	while (1) {
		int sx[28 * 18], sy[28 * 18];
		int len = 4;
		for (int i = 0; i < len; i++) {
			sx[i] = COLS / 2 - i;
			sy[i] = ROWS / 2;
		}
		int dx = 1, dy = 0;
		int qdx[2], qdy[2], qn = 0; /* 2-deep turn queue prevents rapid-turn self-hit */

		/* Spawn food on free cell */
		int fx = 0, fy = 0;
		for (int tries = 0; tries < 500; tries++) {
			fx = rand() % COLS;
			fy = rand() % ROWS;
			bool hit = false;
			for (int i = 0; i < len; i++)
				if (sx[i] == fx && sy[i] == fy) { hit = true; break; }
			if (!hit) break;
		}

		int score = 0;
		bool paused = false;
		bool game_over = false;
		bool quit_game = false;
		bool new_best = false;
		uint64_t last_step = fb_ui_now_ms();
		int last_ax = 0, last_ay = 0;

		drain_inputs(fds, count);

		int bat_pct = -1;
		bool chg = false;
		read_bat_info(&bat_pct, &chg);
		uint64_t last_bat_ms = last_step;

		while (!quit_game) {
			/* Poll inputs cleanly at ~60 Hz */
			if (poll(pfds, count, 16) > 0) {
				for (int i = 0; i < count; i++) {
					if (!(pfds[i].revents & POLLIN))
						continue;
					struct input_event ev;
					while (read(fds[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
						int ndx = 0, ndy = 0;
						bool dir_ev = false;
						if (ev.type == EV_KEY && ev.value == 1) {
							if (ev.code == BTN_MODE || ev.code == BTN_SOUTH) {
								quit_game = true;
								break;
							}
							if (ev.code == BTN_START && !game_over) {
								paused = !paused;
								last_step = fb_ui_now_ms();
								continue;
							}
							if (ev.code == BTN_EAST && game_over) {
								goto restart_snake;
							}
							if (ev.code == BTN_DPAD_UP)    { ndx = 0;  ndy = -1; dir_ev = true; }
							if (ev.code == BTN_DPAD_DOWN)  { ndx = 0;  ndy = 1;  dir_ev = true; }
							if (ev.code == BTN_DPAD_LEFT)  { ndx = -1; ndy = 0;  dir_ev = true; }
							if (ev.code == BTN_DPAD_RIGHT) { ndx = 1;  ndy = 0;  dir_ev = true; }
						} else if (ev.type == EV_ABS) {
							if (ev.code == ABS_Y) {
								if (ev.value < -16000 && last_ay != -1) { last_ay = -1; ndx = 0; ndy = -1; dir_ev = true; }
								else if (ev.value > 16000 && last_ay != 1) { last_ay = 1; ndx = 0; ndy = 1; dir_ev = true; }
								else if (ev.value > -8000 && ev.value < 8000) last_ay = 0;
							} else if (ev.code == ABS_X) {
								if (ev.value < -16000 && last_ax != -1) { last_ax = -1; ndx = -1; ndy = 0; dir_ev = true; }
								else if (ev.value > 16000 && last_ax != 1) { last_ax = 1; ndx = 1; ndy = 0; dir_ev = true; }
								else if (ev.value > -8000 && ev.value < 8000) last_ax = 0;
							}
						}

						if (dir_ev && !paused && !game_over && qn < 2) {
							int ref_dx = (qn > 0) ? qdx[qn - 1] : dx;
							int ref_dy = (qn > 0) ? qdy[qn - 1] : dy;
							if (!(ndx == -ref_dx && ndy == -ref_dy) &&
							    !(ndx == ref_dx && ndy == ref_dy)) {
								qdx[qn] = ndx;
								qdy[qn] = ndy;
								qn++;
							}
						}
					}
					if (quit_game) break;
				}
			}
			if (quit_game) break;

			/* Step simulation */
			uint64_t now = fb_ui_now_ms();
			uint64_t step_ms = (score < 30) ? (uint64_t)(145 - score * 2) : 85ULL;
			if (!paused && !game_over && now - last_step >= step_ms) {
				last_step = now;
				if (qn > 0) {
					dx = qdx[0];
					dy = qdy[0];
					if (qn == 2) { qdx[0] = qdx[1]; qdy[0] = qdy[1]; }
					qn--;
				}
				int nx = sx[0] + dx;
				int ny = sy[0] + dy;

				if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS) {
					game_over = true;
				} else {
					bool ate = (nx == fx && ny == fy);
					int check_len = ate ? len : (len - 1);
					for (int i = 0; i < check_len; i++) {
						if (sx[i] == nx && sy[i] == ny) {
							game_over = true;
							break;
						}
					}
					if (!game_over) {
						if (ate && len < COLS * ROWS)
							len++;
						for (int i = len - 1; i > 0; i--) {
							sx[i] = sx[i - 1];
							sy[i] = sy[i - 1];
						}
						sx[0] = nx;
						sy[0] = ny;
						if (ate) {
							score++;
							if (score > hi_score) {
								hi_score = score;
								new_best = true;
							}
							/* Place next food */
							if (len < COLS * ROWS) {
								for (int tries = 0; tries < 2000; tries++) {
									fx = rand() % COLS;
									fy = rand() % ROWS;
									bool hit = false;
									for (int i = 0; i < len; i++)
										if (sx[i] == fx && sy[i] == fy) { hit = true; break; }
									if (!hit) break;
								}
							}
						}
					}
				}
			}

			/* Render frame cleanly to /dev/fb0 */
			if (fb_ui_open()) {
				ui_palette_t pal = ui_palette_for_theme(current_theme);
				if (now - last_bat_ms >= 3000ULL) {
					read_bat_info(&bat_pct, &chg);
					last_bat_ms = now;
				}

				char sub_h[48];
				snprintf(sub_h, sizeof(sub_h), "Score: %d   |   Best: %d", score, hi_score);
				fb_clear(pal.bg);
				fb_draw_top_bar("IndigOS Snake", sub_h, &pal,
				                false, 0, bat_pct, chg);

				/* Playfield frame + subtle dark grid */
				fb_draw_rounded_box(BX - 3, BY - 3, COLS * CELL + 6, ROWS * CELL + 6,
				                    8, ui_rgb(6, 5, 11), true, pal.accent, 2);
				for (int gx = 1; gx < COLS; gx++)
					fb_fill_rect(BX + gx * CELL, BY, 1, ROWS * CELL, ui_rgb(18, 16, 26));
				for (int gy = 1; gy < ROWS; gy++)
					fb_fill_rect(BX, BY + gy * CELL, COLS * CELL, 1, ui_rgb(18, 16, 26));

				/* Glowing food orb */
				int fpx = BX + fx * CELL + 3;
				int fpy = BY + fy * CELL + 3;
				fb_draw_rounded_box(fpx - 1, fpy - 1, CELL - 4, CELL - 4, 7, pal.gold, true, pal.txt, 1);

				/* Snake body & head */
				for (int i = len - 1; i >= 0; i--) {
					int px = BX + sx[i] * CELL + 2;
					int py = BY + sy[i] * CELL + 2;
					if (i == 0) {
						fb_draw_rounded_box(px - 1, py - 1, CELL - 2, CELL - 2, 6, pal.acc_soft, true, pal.txt, 1);
						/* Tiny cute eyes facing travel direction */
						int ex1 = px + 4, ey1 = py + 4, ex2 = px + 10, ey2 = py + 4;
						if (dx > 0)      { ex1 = px + 10; ey1 = py + 3;  ex2 = px + 10; ey2 = py + 10; }
						else if (dx < 0) { ex1 = px + 3;  ey1 = py + 3;  ex2 = px + 3;  ey2 = py + 10; }
						else if (dy > 0) { ex1 = px + 3;  ey1 = py + 10; ex2 = px + 10; ey2 = py + 10; }
						else             { ex1 = px + 3;  ey1 = py + 3;  ex2 = px + 10; ey2 = py + 3; }
						fb_fill_rect(ex1, ey1, 3, 3, pal.bg);
						fb_fill_rect(ex2, ey2, 3, 3, pal.bg);
					} else {
						uint32_t scol = (i % 2 == 0) ? pal.accent : pal.row_hov;
						fb_draw_rounded_box(px, py, CELL - 4, CELL - 4, 5, scol, true, pal.accent, 1);
					}
				}

				if (paused && !game_over) {
					int pw = 280, ph = 110;
					int px = (g_ui.w - pw) / 2, py = (g_ui.h - ph) / 2;
					fb_draw_rounded_box(px, py, pw, ph, 14, pal.bar_bg, true, pal.accent, 2);
					int w1 = fb_measure_text(UI_FONT_TITLE, "PAUSED");
					fb_draw_text(UI_FONT_TITLE, px + (pw - w1) / 2, py + 22, "PAUSED", pal.txt);
					const char *ps = "START: Resume   B: Exit";
					int w2 = fb_measure_text(UI_FONT_SUB, ps);
					fb_draw_text(UI_FONT_SUB, px + (pw - w2) / 2, py + 66, ps, pal.txt_dim);
				} else if (game_over) {
					int pw = 360, ph = 176;
					int px = (g_ui.w - pw) / 2, py = (g_ui.h - ph) / 2;
					fb_draw_rounded_box(px, py, pw, ph, 16, pal.bar_bg, true, pal.accent, 2);
					const char *gt = new_best ? "NEW HIGH SCORE!" : "GAME OVER";
					int w1 = fb_measure_text(UI_FONT_TITLE, gt);
					fb_draw_text(UI_FONT_TITLE, px + (pw - w1) / 2, py + 22, gt, new_best ? pal.gold : pal.red);
					char sc[64];
					snprintf(sc, sizeof(sc), "Score: %d    |    Best: %d", score, hi_score);
					int w2 = fb_measure_text(UI_FONT_ITEM, sc);
					fb_draw_text(UI_FONT_ITEM, px + (pw - w2) / 2, py + 72, sc, pal.txt);
					const char *go_hint = "Press A to Play Again   |   B to Exit";
					int w3 = fb_measure_text(UI_FONT_SUB, go_hint);
					fb_draw_text(UI_FONT_SUB, px + (pw - w3) / 2, py + 124, go_hint, pal.acc_soft);
				}

				fb_draw_bottom_bar_bg(&pal);
				int kx = 18;
				kx = fb_draw_keycap(kx, g_ui.h - 33, "D-PAD", "Steer", &pal);
				kx = fb_draw_keycap(kx, g_ui.h - 33, "START", "Pause", &pal);
				fb_draw_keycap(kx, g_ui.h - 33, "B", "Exit", &pal);
				draw_vol_bri_right(&pal);
				fb_ui_present();
			}
		}
		if (new_best)
			mg_save_hi(MG_SNAKE, hi_score);
		break;
restart_snake:
		if (new_best)
			mg_save_hi(MG_SNAKE, hi_score);
		continue;
	}
	drain_inputs(fds, count);
}

/* ============================================================================
 * GAME #2: IndigOS 2048 (Glowing 4x4 sliding tile puzzle, endless + hi-score)
 * ============================================================================ */
static void mg2048_tile_colors(int val, uint32_t *bg, uint32_t *bor, uint32_t *txt, const ui_palette_t *pal)
{
	*txt = pal->txt;
	switch (val) {
	case 0:    *bg = ui_rgb(20, 18, 32);   *bor = ui_rgb(38, 34, 58);   break;
	case 2:    *bg = ui_rgb(38, 35, 62);   *bor = ui_rgb(76, 70, 112);  break;
	case 4:    *bg = ui_rgb(58, 42, 96);   *bor = ui_rgb(108, 82, 168); break;
	case 8:    *bg = ui_rgb(91, 33, 182);  *bor = ui_rgb(167, 139, 250);break;
	case 16:   *bg = ui_rgb(124, 58, 237); *bor = ui_rgb(196, 181, 253);break;
	case 32:   *bg = ui_rgb(15, 118, 110); *bor = ui_rgb(94, 234, 212); break;
	case 64:   *bg = ui_rgb(5, 150, 105);  *bor = ui_rgb(110, 231, 183);break;
	case 128:  *bg = ui_rgb(37, 99, 235);  *bor = ui_rgb(147, 197, 253);break;
	case 256:  *bg = ui_rgb(180, 83, 9);   *bor = ui_rgb(252, 211, 77); break;
	case 512:  *bg = ui_rgb(194, 65, 12);  *bor = ui_rgb(253, 186, 116);break;
	case 1024: *bg = ui_rgb(185, 28, 28);  *bor = ui_rgb(252, 165, 165);break;
	default:   *bg = ui_rgb(161, 98, 7);   *bor = ui_rgb(254, 240, 138); *txt = ui_rgb(255, 255, 255); break;
	}
}

static bool mg2048_spawn(int b[4][4], int *new_r, int *new_c)
{
	int er[16], ec[16], n = 0;
	for (int r = 0; r < 4; r++)
		for (int c = 0; c < 4; c++)
			if (b[r][c] == 0) { er[n] = r; ec[n] = c; n++; }
	if (n == 0) return false;
	int pick = rand() % n;
	b[er[pick]][ec[pick]] = (rand() % 10 == 0) ? 4 : 2;
	if (new_r) *new_r = er[pick];
	if (new_c) *new_c = ec[pick];
	return true;
}

static bool mg2048_has_moves(const int b[4][4])
{
	for (int r = 0; r < 4; r++) {
		for (int c = 0; c < 4; c++) {
			if (b[r][c] == 0) return true;
			if (r < 3 && b[r][c] == b[r + 1][c]) return true;
			if (c < 3 && b[r][c] == b[r][c + 1]) return true;
		}
	}
	return false;
}

typedef struct {
	int val;
	int r0, c0;
	int r1, c1;
} mg2048_anim_t;

static bool mg2048_move_anim(int b[4][4], int dir, int *score_gain,
                             mg2048_anim_t anims[16], int *nanims)
{
	/* dir: 0=left, 1=right, 2=up, 3=down */
	bool moved = false;
	*nanims = 0;

	for (int i = 0; i < 4; i++) {
		int vals[4], src_r[4], src_c[4], cnt = 0;
		for (int j = 0; j < 4; j++) {
			int r = (dir == 0 || dir == 1) ? i : (dir == 2 ? j : 3 - j);
			int c = (dir == 2 || dir == 3) ? i : (dir == 0 ? j : 3 - j);
			if (b[r][c] != 0) {
				vals[cnt]  = b[r][c];
				src_r[cnt] = r;
				src_c[cnt] = c;
				cnt++;
			}
		}

		int out[4] = { 0, 0, 0, 0 };
		int oi = 0;
		for (int k = 0; k < cnt; k++) {
			int dr = (dir == 0 || dir == 1) ? i : (dir == 2 ? oi : 3 - oi);
			int dc = (dir == 2 || dir == 3) ? i : (dir == 0 ? oi : 3 - oi);

			if (k + 1 < cnt && vals[k] == vals[k + 1]) {
				out[oi] = vals[k] * 2;
				*score_gain += out[oi];
				if (*nanims < 16)
					anims[(*nanims)++] = (mg2048_anim_t){ vals[k], src_r[k], src_c[k], dr, dc };
				if (*nanims < 16)
					anims[(*nanims)++] = (mg2048_anim_t){ vals[k + 1], src_r[k + 1], src_c[k + 1], dr, dc };
				k++;
			} else {
				out[oi] = vals[k];
				if (*nanims < 16)
					anims[(*nanims)++] = (mg2048_anim_t){ vals[k], src_r[k], src_c[k], dr, dc };
			}
			oi++;
		}

		for (int j = 0; j < 4; j++) {
			int r = (dir == 0 || dir == 1) ? i : (dir == 2 ? j : 3 - j);
			int c = (dir == 2 || dir == 3) ? i : (dir == 0 ? j : 3 - j);
			if (b[r][c] != out[j]) moved = true;
			b[r][c] = out[j];
		}
	}
	return moved;
}

static void mg2048_animate_slide(const mg2048_anim_t anims[16], int nanims,
                                 int score, int hi_score, int bat_pct, bool chg)
{
	if (!fb_ui_open() || nanims <= 0)
		return;
	const int TILE = 78;
	const int GAP  = 10;
	const int BW   = 4 * TILE + 5 * GAP;
	const int BX   = (g_ui.w - BW) / 2;
	const int BY   = 64;
	const int FRAMES = 7;

	ui_palette_t pal = ui_palette_for_theme(current_theme);
	char sub_h[48];
	snprintf(sub_h, sizeof(sub_h), "Score: %d   |   Best: %d", score, hi_score);

	for (int f = 1; f <= FRAMES; f++) {
		float t = (float)f / (float)FRAMES;
		float e = 1.0f - (1.0f - t) * (1.0f - t); /* smooth ease-out */

		fb_clear(pal.bg);
		fb_draw_top_bar("IndigOS 2048", sub_h, &pal, false, 0, bat_pct, chg);
		fb_draw_rounded_box(BX, BY, BW, BW, 14, ui_rgb(13, 12, 22), true, pal.accent, 2);

		/* Empty background cells */
		uint32_t ebg, ebor, etxt;
		mg2048_tile_colors(0, &ebg, &ebor, &etxt, &pal);
		for (int r = 0; r < 4; r++) {
			for (int c = 0; c < 4; c++) {
				int tx = BX + GAP + c * (TILE + GAP);
				int ty = BY + GAP + r * (TILE + GAP);
				fb_draw_rounded_box(tx, ty, TILE, TILE, 10, ebg, true, ebor, 1);
			}
		}

		/* Gliding tiles */
		for (int i = 0; i < nanims; i++) {
			float x0 = (float)(BX + GAP + anims[i].c0 * (TILE + GAP));
			float y0 = (float)(BY + GAP + anims[i].r0 * (TILE + GAP));
			float x1 = (float)(BX + GAP + anims[i].c1 * (TILE + GAP));
			float y1 = (float)(BY + GAP + anims[i].r1 * (TILE + GAP));
			int tx = (int)roundf(x0 + (x1 - x0) * e);
			int ty = (int)roundf(y0 + (y1 - y0) * e);

			uint32_t tbg, tbor, ttxt;
			mg2048_tile_colors(anims[i].val, &tbg, &tbor, &ttxt, &pal);
			fb_draw_rounded_box(tx, ty, TILE, TILE, 10, tbg, true, tbor, 1);

			char num[16];
			snprintf(num, sizeof(num), "%d", anims[i].val);
			ui_font_id_t fid = (anims[i].val >= 1024) ? UI_FONT_ITEM_B : UI_FONT_TITLE;
			int nw = fb_measure_text(fid, num);
			int nh = g_ui.fonts[fid].px_size;
			fb_draw_text(fid, tx + (TILE - nw) / 2, ty + (TILE - nh) / 2 - 1, num, ttxt);
		}

		fb_draw_bottom_bar_bg(&pal);
		int kx = 18;
		kx = fb_draw_keycap(kx, g_ui.h - 33, "D-PAD", "Slide", &pal);
		kx = fb_draw_keycap(kx, g_ui.h - 33, "Y", "Restart", &pal);
		fb_draw_keycap(kx, g_ui.h - 33, "B", "Exit", &pal);
		draw_vol_bri_right(&pal);
		fb_ui_present();
		usleep(14000); /* ~100ms total silky glide */
	}
}

static void play_game_2048(int fds[MAX_INPUT_FDS], int count)
{
	int hi_score = mg_load_hi(MG_2048);
	srand((unsigned)(time(NULL) ^ (unsigned)getpid() ^ (unsigned)fb_ui_now_ms()));

	while (1) {
		int board[4][4];
		memset(board, 0, sizeof(board));
		int new_r = -1, new_c = -1;
		mg2048_spawn(board, NULL, NULL);
		mg2048_spawn(board, &new_r, &new_c);

		int score = 0;
		bool won_banner = false;
		bool won_ack = false;
		bool game_over = false;
		bool new_best = false;

		drain_inputs(fds, count);

		while (1) {
			if (fb_ui_open()) {
				ui_palette_t pal = ui_palette_for_theme(current_theme);
				int bat_pct = -1;
				bool chg = false;
				read_bat_info(&bat_pct, &chg);

				char sub_h[48];
				snprintf(sub_h, sizeof(sub_h), "Score: %d   |   Best: %d", score, hi_score);
				fb_clear(pal.bg);
				fb_draw_top_bar("IndigOS 2048", sub_h, &pal, false, 0, bat_pct, chg);

				const int TILE = 78;
				const int GAP  = 10;
				const int BW   = 4 * TILE + 5 * GAP; /* 362 */
				const int BX   = (g_ui.w - BW) / 2;
				const int BY   = 64;

				fb_draw_rounded_box(BX, BY, BW, BW, 14, ui_rgb(13, 12, 22), true, pal.accent, 2);

				for (int r = 0; r < 4; r++) {
					for (int c = 0; c < 4; c++) {
						int v = board[r][c];
						int tx = BX + GAP + c * (TILE + GAP);
						int ty = BY + GAP + r * (TILE + GAP);
						uint32_t tbg, tbor, ttxt;
						mg2048_tile_colors(v, &tbg, &tbor, &ttxt, &pal);
						bool is_new = (r == new_r && c == new_c);
						fb_draw_rounded_box(tx, ty, TILE, TILE, 10, tbg, true,
						                    is_new ? pal.txt : tbor, is_new ? 2 : 1);
						if (v > 0) {
							char num[16];
							snprintf(num, sizeof(num), "%d", v);
							ui_font_id_t fid = (v >= 1024) ? UI_FONT_ITEM_B : UI_FONT_TITLE;
							int nw = fb_measure_text(fid, num);
							int nh = g_ui.fonts[fid].px_size;
							fb_draw_text(fid, tx + (TILE - nw) / 2, ty + (TILE - nh) / 2 - 1, num, ttxt);
						}
					}
				}

				if (won_banner) {
					int pw = 400, ph = 176;
					int px = (g_ui.w - pw) / 2, py = (g_ui.h - ph) / 2;
					fb_draw_rounded_box(px, py, pw, ph, 16, pal.bar_bg, true, pal.gold, 2);
					int w1 = fb_measure_text(UI_FONT_TITLE, "YOU HIT 2048!");
					fb_draw_text(UI_FONT_TITLE, px + (pw - w1) / 2, py + 22, "YOU HIT 2048!", pal.gold);
					char sc[64];
					snprintf(sc, sizeof(sc), "Score: %d    |    Best: %d", score, hi_score);
					int w2 = fb_measure_text(UI_FONT_ITEM, sc);
					fb_draw_text(UI_FONT_ITEM, px + (pw - w2) / 2, py + 72, sc, pal.txt);
					const char *h = "A: Keep Going (Endless)  |  Y: New Game";
					int w3 = fb_measure_text(UI_FONT_SUB, h);
					fb_draw_text(UI_FONT_SUB, px + (pw - w3) / 2, py + 124, h, pal.acc_soft);
				} else if (game_over) {
					int pw = 380, ph = 176;
					int px = (g_ui.w - pw) / 2, py = (g_ui.h - ph) / 2;
					fb_draw_rounded_box(px, py, pw, ph, 16, pal.bar_bg, true, pal.accent, 2);
					const char *gt = new_best ? "NEW HIGH SCORE!" : "NO MOVES LEFT";
					int w1 = fb_measure_text(UI_FONT_TITLE, gt);
					fb_draw_text(UI_FONT_TITLE, px + (pw - w1) / 2, py + 22, gt, new_best ? pal.gold : pal.red);
					char sc[64];
					snprintf(sc, sizeof(sc), "Score: %d    |    Best: %d", score, hi_score);
					int w2 = fb_measure_text(UI_FONT_ITEM, sc);
					fb_draw_text(UI_FONT_ITEM, px + (pw - w2) / 2, py + 72, sc, pal.txt);
					const char *h = "A: Play Again   |   B: Exit";
					int w3 = fb_measure_text(UI_FONT_SUB, h);
					fb_draw_text(UI_FONT_SUB, px + (pw - w3) / 2, py + 124, h, pal.acc_soft);
				}

				fb_draw_bottom_bar_bg(&pal);
				int kx = 18;
				kx = fb_draw_keycap(kx, g_ui.h - 33, "D-PAD", "Slide", &pal);
				kx = fb_draw_keycap(kx, g_ui.h - 33, "Y", "Restart", &pal);
				fb_draw_keycap(kx, g_ui.h - 33, "B", "Exit", &pal);
				draw_vol_bri_right(&pal);
				fb_ui_present();
			}

			nav_event_t ev = wait_nav_event(fds, count);
			if (ev == EV_BACK) {
				if (new_best)
					mg_save_hi(MG_2048, hi_score);
				return;
			}
			if (ev == EV_Y)
				break; /* restart */
			if (won_banner) {
				if (ev == EV_CONFIRM) {
					won_banner = false;
					won_ack = true;
				}
				continue;
			}
			if (game_over) {
				if (ev == EV_CONFIRM)
					break; /* restart */
				continue;
			}

			int dir = -1;
			if (ev == EV_LEFT)       dir = 0;
			else if (ev == EV_RIGHT) dir = 1;
			else if (ev == EV_UP)    dir = 2;
			else if (ev == EV_DOWN)  dir = 3;

			if (dir >= 0) {
				int gain = 0;
				mg2048_anim_t anims[16];
				int nanims = 0;
				if (mg2048_move_anim(board, dir, &gain, anims, &nanims)) {
					int bat_pct = -1;
					bool chg = false;
					read_bat_info(&bat_pct, &chg);
					mg2048_animate_slide(anims, nanims, score, hi_score, bat_pct, chg);
					score += gain;
					if (score > hi_score) {
						hi_score = score;
						new_best = true;
					}
					mg2048_spawn(board, &new_r, &new_c);
					if (!won_ack) {
						for (int r = 0; r < 4; r++)
							for (int c = 0; c < 4; c++)
								if (board[r][c] >= 2048)
									won_banner = true;
					}
					if (!mg2048_has_moves(board)) {
						game_over = true;
						if (new_best)
							mg_save_hi(MG_2048, hi_score);
					}
				}
			}
		}
		if (new_best)
			mg_save_hi(MG_2048, hi_score);
	}
}

/* ============================================================================
 * GAME #3: Brick Breaker (60 FPS paddle via D-Pad or Left Stick, levels & hi)
 * ============================================================================ */
static void play_game_brick(int fds[MAX_INPUT_FDS], int count)
{
	const int BX = 30, BY = 62, BW = 580, BH = 364;
	const int ROWS = 5, COLS = 10;
	const int GAP = 6;
	const int BR_W = (BW - 20 - (COLS - 1) * GAP) / COLS; /* 50 */
	const int BR_H = 18;
	const int BR_X0 = BX + (BW - (COLS * BR_W + (COLS - 1) * GAP)) / 2;
	const int BR_Y0 = BY + 26;

	int hi_score = mg_load_hi(MG_BRICK);
	srand((unsigned)(time(NULL) ^ (unsigned)getpid() ^ (unsigned)fb_ui_now_ms()));

	struct pollfd pfds[MAX_INPUT_FDS];
	for (int i = 0; i < count; i++) {
		pfds[i].fd = fds[i];
		pfds[i].events = POLLIN;
	}

	while (1) {
		uint8_t bricks[5][10];
		int level = 1;
		int lives = 3;
		int score = 0;
		bool new_best = false;
		bool paused = false;
		bool game_over = false;
		bool quit_game = false;

		int pad_w = 98, pad_h = 14;
		float pad_x = (float)(BX + (BW - pad_w) / 2);
		float pad_y = (float)(BY + BH - 26);

		float ball_r = 6.0f;
		float ball_x = pad_x + pad_w * 0.5f;
		float ball_y = pad_y - ball_r - 1.0f;
		float ball_vx = 0.0f, ball_vy = 0.0f;
		bool ball_stuck = true;

		int stick_x = 0;
		bool held_left = false, held_right = false;

		int remain = ROWS * COLS;
		memset(bricks, 1, sizeof(bricks));
		drain_inputs(fds, count);

		int bat_pct = -1;
		bool chg = false;
		read_bat_info(&bat_pct, &chg);
		uint64_t last_bat_ms = fb_ui_now_ms();
		uint64_t prev_ms = last_bat_ms;

		while (!quit_game) {
			if (poll(pfds, count, 14) > 0) {
				for (int i = 0; i < count; i++) {
					if (!(pfds[i].revents & POLLIN))
						continue;
					struct input_event ev;
					while (read(fds[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
						if (ev.type == EV_KEY) {
							if (ev.code == BTN_DPAD_LEFT)  held_left  = (ev.value != 0);
							if (ev.code == BTN_DPAD_RIGHT) held_right = (ev.value != 0);
							if (ev.value == 1) {
								if (ev.code == BTN_MODE || ev.code == BTN_SOUTH) {
									quit_game = true;
									break;
								}
								if (ev.code == BTN_START && !game_over) {
									paused = !paused;
									prev_ms = fb_ui_now_ms();
								} else if (ev.code == BTN_EAST) {
									if (game_over)
										goto restart_brick;
									if (ball_stuck && !paused) {
										float spd = 285.0f + (float)(level - 1) * 28.0f;
										if (spd > 440.0f) spd = 440.0f;
										float ang = -1.15f + ((float)(rand() % 100) / 100.0f) * 0.50f;
										if (rand() % 2) ang = -3.14159f - ang;
										/* Keep nicely upward */
										ball_vx = cosf(ang) * spd;
										ball_vy = -fabsf(sinf(ang) * spd);
										if (fabsf(ball_vy) < spd * 0.55f) ball_vy = -spd * 0.75f;
										ball_stuck = false;
									}
								}
							}
						} else if (ev.type == EV_ABS && ev.code == ABS_X) {
							stick_x = ev.value;
						}
					}
					if (quit_game) break;
				}
			}
			if (quit_game) break;

			uint64_t now = fb_ui_now_ms();
			float dt = (float)(now - prev_ms) / 1000.0f;
			prev_ms = now;
			if (dt > 0.04f) dt = 0.04f;

			if (!paused && !game_over) {
				float dir = 0.0f;
				if (held_left)  dir -= 1.0f;
				if (held_right) dir += 1.0f;
				if (dir == 0.0f && (stick_x < -4500 || stick_x > 4500))
					dir = (float)stick_x / 32767.0f;

				pad_x += dir * 430.0f * dt;
				if (pad_x < (float)(BX + 4)) pad_x = (float)(BX + 4);
				if (pad_x + (float)pad_w > (float)(BX + BW - 4))
					pad_x = (float)(BX + BW - 4 - pad_w);

				if (ball_stuck) {
					ball_x = pad_x + (float)pad_w * 0.5f;
					ball_y = pad_y - ball_r - 1.0f;
				} else {
					ball_x += ball_vx * dt;
					ball_y += ball_vy * dt;

					/* Wall bounces */
					if (ball_x - ball_r < (float)(BX + 2)) {
						ball_x = (float)(BX + 2) + ball_r;
						ball_vx = fabsf(ball_vx);
					} else if (ball_x + ball_r > (float)(BX + BW - 2)) {
						ball_x = (float)(BX + BW - 2) - ball_r;
						ball_vx = -fabsf(ball_vx);
					}
					if (ball_y - ball_r < (float)(BY + 2)) {
						ball_y = (float)(BY + 2) + ball_r;
						ball_vy = fabsf(ball_vy);
					}

					/* Paddle bounce */
					if (ball_vy > 0.0f &&
					    ball_y + ball_r >= pad_y &&
					    ball_y - ball_r <= pad_y + (float)pad_h &&
					    ball_x + ball_r >= pad_x &&
					    ball_x - ball_r <= pad_x + (float)pad_w) {
						float spd = sqrtf(ball_vx * ball_vx + ball_vy * ball_vy);
						float hit = ((ball_x - (pad_x + pad_w * 0.5f)) / (pad_w * 0.5f));
						if (hit < -0.92f) hit = -0.92f;
						if (hit >  0.92f) hit =  0.92f;
						float bounce_ang = hit * 1.10f; /* -63..+63 deg from vertical */
						ball_vx = sinf(bounce_ang) * spd;
						ball_vy = -cosf(bounce_ang) * spd;
						ball_y = pad_y - ball_r - 0.5f;
					}

					/* Brick collisions */
					bool hit_any = false;
					for (int r = 0; r < ROWS && !hit_any; r++) {
						for (int c = 0; c < COLS && !hit_any; c++) {
							if (!bricks[r][c]) continue;
							float rx = (float)(BR_X0 + c * (BR_W + GAP));
							float ry = (float)(BR_Y0 + r * (BR_H + GAP));
							float cx = ball_x < rx ? rx : (ball_x > rx + BR_W ? rx + BR_W : ball_x);
							float cy = ball_y < ry ? ry : (ball_y > ry + BR_H ? ry + BR_H : ball_y);
							float ddx = ball_x - cx, ddy = ball_y - cy;
							if (ddx * ddx + ddy * ddy <= ball_r * ball_r) {
								bricks[r][c] = 0;
								remain--;
								score += (ROWS - r) * 10;
								if (score > hi_score) {
									hi_score = score;
									new_best = true;
								}
								if (fabsf(ddx) > fabsf(ddy))
									ball_vx = -ball_vx;
								else
									ball_vy = -ball_vy;
								hit_any = true;
							}
						}
					}

					/* Level clear! */
					if (remain <= 0) {
						level++;
						score += 100;
						if (score > hi_score) {
							hi_score = score;
							new_best = true;
						}
						if (new_best)
							mg_save_hi(MG_BRICK, hi_score);
						memset(bricks, 1, sizeof(bricks));
						remain = ROWS * COLS;
						ball_stuck = true;
					}

					/* Missed paddle */
					if (ball_y - ball_r > (float)(BY + BH)) {
						lives--;
						if (lives <= 0) {
							game_over = true;
						} else {
							ball_stuck = true;
						}
					}
				}
			}

			/* Render frame */
			if (fb_ui_open()) {
				ui_palette_t pal = ui_palette_for_theme(current_theme);
				if (now - last_bat_ms >= 3000ULL) {
					read_bat_info(&bat_pct, &chg);
					last_bat_ms = now;
				}

				char sub_h[64];
				snprintf(sub_h, sizeof(sub_h), "Lv %d  |  Score: %d  |  Best: %d", level, score, hi_score);
				fb_clear(pal.bg);
				fb_draw_top_bar("Brick Breaker", sub_h, &pal, false, 0, bat_pct, chg);

				fb_draw_rounded_box(BX - 2, BY - 2, BW + 4, BH + 4, 10,
				                    ui_rgb(7, 6, 12), true, pal.accent, 2);

				/* Lives dots in top-left of playfield */
				for (int lv = 0; lv < 3; lv++) {
					uint32_t lc = (lv < lives) ? pal.acc_soft : ui_rgb(38, 34, 56);
					fb_draw_rounded_box(BX + 14 + lv * 18, BY + 8, 10, 10, 5, lc, true, 0, 0);
				}

				/* Bricks */
				const uint32_t r_bg[5] = {
					ui_rgb(185, 28, 28), ui_rgb(194, 105, 12),
					ui_rgb(5, 150, 105), ui_rgb(37, 99, 235), pal.row_hov
				};
				const uint32_t r_fg[5] = {
					ui_rgb(252, 165, 165), ui_rgb(253, 224, 71),
					ui_rgb(110, 231, 183), ui_rgb(147, 197, 253), pal.acc_soft
				};
				for (int r = 0; r < ROWS; r++) {
					for (int c = 0; c < COLS; c++) {
						if (!bricks[r][c]) continue;
						int rx = BR_X0 + c * (BR_W + GAP);
						int ry = BR_Y0 + r * (BR_H + GAP);
						fb_draw_rounded_box(rx, ry, BR_W, BR_H, 5, r_bg[r], true, r_fg[r], 1);
					}
				}

				/* Paddle */
				fb_draw_rounded_box((int)pad_x, (int)pad_y, pad_w, pad_h, 7, pal.accent, true, pal.txt, 1);
				fb_draw_rounded_box((int)pad_x + pad_w / 2 - 14, (int)pad_y + 3, 28, pad_h - 6, 3, pal.acc_soft, true, 0, 0);

				/* Glowing ball */
				fb_draw_rounded_box((int)(ball_x - ball_r), (int)(ball_y - ball_r),
				                    (int)(ball_r * 2.0f), (int)(ball_r * 2.0f), 6,
				                    pal.txt, true, pal.acc_soft, 1);

				if (ball_stuck && !paused && !game_over) {
					const char *srv = "Press A to Launch Ball!";
					int sw = fb_measure_text(UI_FONT_ITEM_B, srv);
					fb_draw_text(UI_FONT_ITEM_B, (g_ui.w - sw) / 2, BY + BH - 96, srv, pal.acc_soft);
				}

				if (paused && !game_over) {
					int pw = 280, ph = 110;
					int px = (g_ui.w - pw) / 2, py = (g_ui.h - ph) / 2;
					fb_draw_rounded_box(px, py, pw, ph, 14, pal.bar_bg, true, pal.accent, 2);
					int w1 = fb_measure_text(UI_FONT_TITLE, "PAUSED");
					fb_draw_text(UI_FONT_TITLE, px + (pw - w1) / 2, py + 22, "PAUSED", pal.txt);
					const char *ps = "START: Resume   B: Exit";
					int w2 = fb_measure_text(UI_FONT_SUB, ps);
					fb_draw_text(UI_FONT_SUB, px + (pw - w2) / 2, py + 66, ps, pal.txt_dim);
				} else if (game_over) {
					int pw = 380, ph = 176;
					int px = (g_ui.w - pw) / 2, py = (g_ui.h - ph) / 2;
					fb_draw_rounded_box(px, py, pw, ph, 16, pal.bar_bg, true, pal.accent, 2);
					const char *gt = new_best ? "NEW HIGH SCORE!" : "GAME OVER";
					int w1 = fb_measure_text(UI_FONT_TITLE, gt);
					fb_draw_text(UI_FONT_TITLE, px + (pw - w1) / 2, py + 22, gt, new_best ? pal.gold : pal.red);
					char sc[64];
					snprintf(sc, sizeof(sc), "Level %d   |   Score: %d", level, score);
					int w2 = fb_measure_text(UI_FONT_ITEM, sc);
					fb_draw_text(UI_FONT_ITEM, px + (pw - w2) / 2, py + 72, sc, pal.txt);
					const char *gh = "A: Play Again   |   B: Exit";
					int w3 = fb_measure_text(UI_FONT_SUB, gh);
					fb_draw_text(UI_FONT_SUB, px + (pw - w3) / 2, py + 124, gh, pal.acc_soft);
				}

				fb_draw_bottom_bar_bg(&pal);
				int kx = 18;
				kx = fb_draw_keycap(kx, g_ui.h - 33, "L/R", "Move Paddle", &pal);
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Launch", &pal);
				kx = fb_draw_keycap(kx, g_ui.h - 33, "START", "Pause", &pal);
				fb_draw_keycap(kx, g_ui.h - 33, "B", "Exit", &pal);
				fb_ui_present();
			}
		}
		if (new_best)
			mg_save_hi(MG_BRICK, hi_score);
		break;
restart_brick:
		if (new_best)
			mg_save_hi(MG_BRICK, hi_score);
		continue;
	}
	drain_inputs(fds, count);
}

/* ============================================================================
 * GAME #4: IndigOS Blocks (10x20 falling shapes, 7-bag, ghost drop, wall-kick)
 * ============================================================================ */
static const uint16_t BLOCK_SHAPES[7][4] = {
	/* I */ { 0x0F00, 0x2222, 0x00F0, 0x4444 },
	/* O */ { 0x6600, 0x6600, 0x6600, 0x6600 },
	/* T */ { 0x4E00, 0x4640, 0x0E40, 0x4C40 },
	/* S */ { 0x6C00, 0x4620, 0x06C0, 0x8C40 },
	/* Z */ { 0xC600, 0x2640, 0x0C60, 0x4C80 },
	/* J */ { 0x8E00, 0x6440, 0x0E20, 0x44C0 },
	/* L */ { 0x2E00, 0x4460, 0x0E80, 0xC440 }
};

static void mgblk_piece_colors(int id, uint32_t *bg, uint32_t *bor)
{
	switch (id) {
	case 1: *bg = ui_rgb(14, 116, 144); *bor = ui_rgb(103, 232, 249); break; /* I cyan */
	case 2: *bg = ui_rgb(180, 120, 10); *bor = ui_rgb(253, 224, 71);  break; /* O gold */
	case 3: *bg = ui_rgb(109, 40, 217); *bor = ui_rgb(216, 180, 254); break; /* T indigo */
	case 4: *bg = ui_rgb(5, 150, 105);  *bor = ui_rgb(110, 231, 183); break; /* S emerald */
	case 5: *bg = ui_rgb(185, 28, 28);  *bor = ui_rgb(252, 165, 165); break; /* Z crimson */
	case 6: *bg = ui_rgb(37, 99, 235);  *bor = ui_rgb(147, 197, 253); break; /* J blue */
	default:*bg = ui_rgb(194, 65, 12);  *bor = ui_rgb(253, 186, 116); break; /* L orange */
	}
}

static bool mgblk_fits(const uint8_t board[20][10], int type, int rot, int px, int py)
{
	uint16_t mask = BLOCK_SHAPES[type][rot & 3];
	for (int r = 0; r < 4; r++) {
		for (int c = 0; c < 4; c++) {
			if (!(mask & (0x8000u >> (r * 4 + c))))
				continue;
			int gx = px + c;
			int gy = py + r;
			if (gx < 0 || gx >= 10 || gy >= 20)
				return false;
			if (gy >= 0 && board[gy][gx] != 0)
				return false;
		}
	}
	return true;
}

static void mgblk_shuffle_bag(int bag[7])
{
	for (int i = 0; i < 7; i++) bag[i] = i;
	for (int i = 6; i > 0; i--) {
		int j = rand() % (i + 1);
		int t = bag[i]; bag[i] = bag[j]; bag[j] = t;
	}
}

static void play_game_blocks(int fds[MAX_INPUT_FDS], int count)
{
	const int CELL = 18;
	const int BW = 10 * CELL; /* 180 */
	const int BH = 20 * CELL; /* 360 */
	const int BX = 136;
	const int BY = 64;

	int hi_score = mg_load_hi(MG_BLOCKS);
	srand((unsigned)(time(NULL) ^ (unsigned)getpid() ^ (unsigned)fb_ui_now_ms()));

	struct pollfd pfds[MAX_INPUT_FDS];
	for (int i = 0; i < count; i++) {
		pfds[i].fd = fds[i];
		pfds[i].events = POLLIN;
	}

	while (1) {
		uint8_t board[20][10];
		memset(board, 0, sizeof(board));

		int bag[7], bag_pos = 7;
		mgblk_shuffle_bag(bag);
		bag_pos = 0;

		int cur_type = bag[bag_pos++];
		int next_type = bag[bag_pos++];
		int cur_rot = 0, cur_x = 3, cur_y = 0;

		int score = 0, lines = 0, level = 1;
		bool new_best = false, paused = false, game_over = false, quit_game = false;
		bool held_left = false, held_right = false, held_down = false;
		uint64_t next_das = 0, next_soft = 0;

		int bat_pct = -1;
		bool chg = false;
		read_bat_info(&bat_pct, &chg);
		uint64_t last_bat_ms = fb_ui_now_ms();
		uint64_t last_drop = last_bat_ms;

		drain_inputs(fds, count);

		while (!quit_game) {
			uint64_t now = fb_ui_now_ms();

			if (poll(pfds, count, 14) > 0) {
				for (int i = 0; i < count; i++) {
					if (!(pfds[i].revents & POLLIN))
						continue;
					struct input_event ev;
					while (read(fds[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
						if (ev.type != EV_KEY)
							continue;
						if (ev.code == BTN_DPAD_LEFT) {
							held_left = (ev.value != 0);
							if (ev.value == 1 && !paused && !game_over) {
								if (mgblk_fits(board, cur_type, cur_rot, cur_x - 1, cur_y))
									cur_x--;
								next_das = now + 180ULL;
							}
						} else if (ev.code == BTN_DPAD_RIGHT) {
							held_right = (ev.value != 0);
							if (ev.value == 1 && !paused && !game_over) {
								if (mgblk_fits(board, cur_type, cur_rot, cur_x + 1, cur_y))
									cur_x++;
								next_das = now + 180ULL;
							}
						} else if (ev.code == BTN_DPAD_DOWN) {
							held_down = (ev.value != 0);
							if (ev.value == 1) next_soft = now;
						} else if (ev.value == 1) {
							if (ev.code == BTN_MODE || ev.code == BTN_SOUTH) {
								quit_game = true;
								break;
							}
							if (ev.code == BTN_START && !game_over) {
								paused = !paused;
								last_drop = fb_ui_now_ms();
							} else if (game_over && ev.code == BTN_EAST) {
								goto restart_blocks;
							} else if (!paused && !game_over) {
								if (ev.code == BTN_EAST || ev.code == BTN_NORTH) {
									/* Rotate CW with wall kicks */
									int nrot = (cur_rot + 1) & 3;
									static const int kicks[5] = { 0, -1, 1, -2, 2 };
									for (int k = 0; k < 5; k++) {
										if (mgblk_fits(board, cur_type, nrot, cur_x + kicks[k], cur_y)) {
											cur_rot = nrot;
											cur_x += kicks[k];
											break;
										}
									}
								} else if (ev.code == BTN_WEST) {
									/* Rotate CCW with wall kicks */
									int nrot = (cur_rot + 3) & 3;
									static const int kicks[5] = { 0, 1, -1, 2, -2 };
									for (int k = 0; k < 5; k++) {
										if (mgblk_fits(board, cur_type, nrot, cur_x + kicks[k], cur_y)) {
											cur_rot = nrot;
											cur_x += kicks[k];
											break;
										}
									}
								} else if (ev.code == BTN_DPAD_UP) {
									/* Instant Hard Drop */
									int dropped = 0;
									while (mgblk_fits(board, cur_type, cur_rot, cur_x, cur_y + 1)) {
										cur_y++;
										dropped++;
									}
									score += dropped * 2;
									if (score > hi_score) { hi_score = score; new_best = true; }
									last_drop = 0; /* lock immediately on this frame */
								}
							}
						}
					}
					if (quit_game) break;
				}
			}
			if (quit_game) break;

			now = fb_ui_now_ms();
			if (!paused && !game_over) {
				/* Smooth DAS left/right repeat */
				if ((held_left ^ held_right) && now >= next_das) {
					int step_x = held_left ? -1 : 1;
					if (mgblk_fits(board, cur_type, cur_rot, cur_x + step_x, cur_y))
						cur_x += step_x;
					next_das = now + 55ULL;
				}

				/* Soft drop */
				if (held_down && now >= next_soft) {
					if (mgblk_fits(board, cur_type, cur_rot, cur_x, cur_y + 1)) {
						cur_y++;
						score += 1;
						if (score > hi_score) { hi_score = score; new_best = true; }
						last_drop = now;
					}
					next_soft = now + 45ULL;
				}

				/* Gravity step */
				uint64_t grav_ms = (level <= 12) ? (uint64_t)(650 - (level - 1) * 48) : 95ULL;
				if (now - last_drop >= grav_ms) {
					last_drop = now;
					if (mgblk_fits(board, cur_type, cur_rot, cur_x, cur_y + 1)) {
						cur_y++;
					} else {
						/* Lock piece into board */
						uint16_t mask = BLOCK_SHAPES[cur_type][cur_rot & 3];
						for (int r = 0; r < 4; r++) {
							for (int c = 0; c < 4; c++) {
								if (mask & (0x8000u >> (r * 4 + c))) {
									int gy = cur_y + r, gx = cur_x + c;
									if (gy >= 0 && gy < 20 && gx >= 0 && gx < 10)
										board[gy][gx] = (uint8_t)(cur_type + 1);
								}
							}
						}

						/* Clear full lines */
						int cleared = 0;
						for (int r = 19; r >= 0; r--) {
							bool full = true;
							for (int c = 0; c < 10; c++)
								if (board[r][c] == 0) { full = false; break; }
							if (full) {
								cleared++;
								for (int rr = r; rr > 0; rr--)
									memcpy(board[rr], board[rr - 1], 10);
								memset(board[0], 0, 10);
								r++; /* re-check shifted row */
							}
						}
						if (cleared > 0) {
							static const int pts[5] = { 0, 100, 300, 500, 800 };
							score += pts[cleared <= 4 ? cleared : 4] * level;
							lines += cleared;
							level = 1 + lines / 10;
							if (score > hi_score) { hi_score = score; new_best = true; }
						}

						/* Spawn next piece from 7-bag */
						cur_type = next_type;
						if (bag_pos >= 7) {
							mgblk_shuffle_bag(bag);
							bag_pos = 0;
						}
						next_type = bag[bag_pos++];
						cur_rot = 0;
						cur_x = 3;
						cur_y = 0;
						if (!mgblk_fits(board, cur_type, cur_rot, cur_x, cur_y)) {
							game_over = true;
							if (new_best)
								mg_save_hi(MG_BLOCKS, hi_score);
						}
					}
				}
			}

			/* Render frame */
			if (fb_ui_open()) {
				ui_palette_t pal = ui_palette_for_theme(current_theme);
				if (now - last_bat_ms >= 3000ULL) {
					read_bat_info(&bat_pct, &chg);
					last_bat_ms = now;
				}

				char sub_h[48];
				snprintf(sub_h, sizeof(sub_h), "Lv %d   |   Lines: %d", level, lines);
				fb_clear(pal.bg);
				fb_draw_top_bar("IndigOS Blocks", sub_h, &pal, false, 0, bat_pct, chg);

				/* Playfield border + subtle grid */
				fb_draw_rounded_box(BX - 3, BY - 3, BW + 6, BH + 6, 8,
				                    ui_rgb(6, 5, 11), true, pal.accent, 2);
				for (int gx = 1; gx < 10; gx++)
					fb_fill_rect(BX + gx * CELL, BY, 1, BH, ui_rgb(17, 15, 25));
				for (int gy = 1; gy < 20; gy++)
					fb_fill_rect(BX, BY + gy * CELL, BW, 1, ui_rgb(17, 15, 25));

				/* Locked blocks */
				for (int r = 0; r < 20; r++) {
					for (int c = 0; c < 10; c++) {
						if (!board[r][c]) continue;
						uint32_t bg, bor;
						mgblk_piece_colors(board[r][c], &bg, &bor);
						fb_draw_rounded_box(BX + c * CELL + 1, BY + r * CELL + 1,
						                    CELL - 2, CELL - 2, 4, bg, true, bor, 1);
					}
				}

				/* Ghost landing outline + active piece */
				if (!game_over) {
					int ghost_y = cur_y;
					while (mgblk_fits(board, cur_type, cur_rot, cur_x, ghost_y + 1))
						ghost_y++;
					uint16_t mask = BLOCK_SHAPES[cur_type][cur_rot & 3];
					uint32_t pbg, pbor;
					mgblk_piece_colors(cur_type + 1, &pbg, &pbor);

					if (ghost_y != cur_y) {
						for (int r = 0; r < 4; r++) {
							for (int c = 0; c < 4; c++) {
								if (!(mask & (0x8000u >> (r * 4 + c)))) continue;
								int gy = ghost_y + r, gx = cur_x + c;
								if (gy >= 0 && gy < 20)
									fb_draw_rounded_box(BX + gx * CELL + 2, BY + gy * CELL + 2,
									                    CELL - 4, CELL - 4, 3, 0, false, pbor, 1);
							}
						}
					}

					for (int r = 0; r < 4; r++) {
						for (int c = 0; c < 4; c++) {
							if (!(mask & (0x8000u >> (r * 4 + c)))) continue;
							int gy = cur_y + r, gx = cur_x + c;
							if (gy >= 0 && gy < 20)
								fb_draw_rounded_box(BX + gx * CELL + 1, BY + gy * CELL + 1,
								                    CELL - 2, CELL - 2, 4, pbg, true, pbor, 1);
						}
					}
				}

				/* Right-side sleek Next Piece + Score Panel */
				int px = BX + BW + 32; /* 348 */
				int pw = 180;

				/* Next piece card */
				fb_draw_rounded_box(px, BY, pw, 120, 12, pal.bar_bg, true, pal.border, 1);
				fb_draw_text(UI_FONT_BADGE, px + 16, BY + 12, "NEXT", pal.acc_soft);
				uint16_t nmask = BLOCK_SHAPES[next_type][0];
				uint32_t nbg, nbor;
				mgblk_piece_colors(next_type + 1, &nbg, &nbor);
				for (int r = 0; r < 4; r++) {
					for (int c = 0; c < 4; c++) {
						if (!(nmask & (0x8000u >> (r * 4 + c)))) continue;
						fb_draw_rounded_box(px + 50 + c * 20, BY + 44 + r * 20,
						                    18, 18, 4, nbg, true, nbor, 1);
					}
				}

				/* Stats card */
				fb_draw_rounded_box(px, BY + 136, pw, 224, 12, pal.bar_bg, true, pal.border, 1);
				char v1[24], v2[24], v3[24], v4[24];
				snprintf(v1, sizeof(v1), "%d", score);
				snprintf(v2, sizeof(v2), "%d", hi_score);
				snprintf(v3, sizeof(v3), "%d", level);
				snprintf(v4, sizeof(v4), "%d", lines);
				fb_draw_text(UI_FONT_BADGE, px + 16, BY + 150, "SCORE", pal.txt_dim);
				fb_draw_text(UI_FONT_ITEM_B, px + 16, BY + 170, v1, pal.txt);
				fb_draw_text(UI_FONT_BADGE, px + 16, BY + 204, "BEST", pal.txt_dim);
				fb_draw_text(UI_FONT_ITEM_B, px + 16, BY + 224, v2, pal.gold);
				fb_draw_text(UI_FONT_BADGE, px + 16, BY + 258, "LEVEL", pal.txt_dim);
				fb_draw_text(UI_FONT_ITEM_B, px + 16, BY + 278, v3, pal.acc_soft);
				fb_draw_text(UI_FONT_BADGE, px + 100, BY + 258, "LINES", pal.txt_dim);
				fb_draw_text(UI_FONT_ITEM_B, px + 100, BY + 278, v4, pal.green);

				if (paused && !game_over) {
					int mw = 280, mh = 110;
					int mx = (g_ui.w - mw) / 2, my = (g_ui.h - mh) / 2;
					fb_draw_rounded_box(mx, my, mw, mh, 14, pal.bar_bg, true, pal.accent, 2);
					int w1 = fb_measure_text(UI_FONT_TITLE, "PAUSED");
					fb_draw_text(UI_FONT_TITLE, mx + (mw - w1) / 2, my + 22, "PAUSED", pal.txt);
					const char *ps = "START: Resume   B: Exit";
					int w2 = fb_measure_text(UI_FONT_SUB, ps);
					fb_draw_text(UI_FONT_SUB, mx + (mw - w2) / 2, my + 66, ps, pal.txt_dim);
				} else if (game_over) {
					int mw = 380, mh = 176;
					int mx = (g_ui.w - mw) / 2, my = (g_ui.h - mh) / 2;
					fb_draw_rounded_box(mx, my, mw, mh, 16, pal.bar_bg, true, pal.accent, 2);
					const char *gt = new_best ? "NEW HIGH SCORE!" : "GAME OVER";
					int w1 = fb_measure_text(UI_FONT_TITLE, gt);
					fb_draw_text(UI_FONT_TITLE, mx + (mw - w1) / 2, my + 22, gt, new_best ? pal.gold : pal.red);
					char sc[64];
					snprintf(sc, sizeof(sc), "Score: %d   |   Lines: %d", score, lines);
					int w2 = fb_measure_text(UI_FONT_ITEM, sc);
					fb_draw_text(UI_FONT_ITEM, mx + (mw - w2) / 2, my + 72, sc, pal.txt);
					const char *gh = "A: Play Again   |   B: Exit";
					int w3 = fb_measure_text(UI_FONT_SUB, gh);
					fb_draw_text(UI_FONT_SUB, mx + (mw - w3) / 2, my + 124, gh, pal.acc_soft);
				}

				fb_draw_bottom_bar_bg(&pal);
				int kx = 18;
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A/Y", "Rotate", &pal);
				kx = fb_draw_keycap(kx, g_ui.h - 33, "UP", "Drop", &pal);
				kx = fb_draw_keycap(kx, g_ui.h - 33, "START", "Pause", &pal);
				fb_draw_keycap(kx, g_ui.h - 33, "B", "Exit", &pal);
				fb_ui_present();
			}
		}
		if (new_best)
			mg_save_hi(MG_BLOCKS, hi_score);
		break;
restart_blocks:
		if (new_best)
			mg_save_hi(MG_BLOCKS, hi_score);
		continue;
	}
	drain_inputs(fds, count);
}

/* ============================================================================
 * GAME #5: IndigOS Minesweeper (14x9 grid, safe first click, chord reveal, best time)
 * ============================================================================ */
static uint32_t mgmine_num_color(int n)
{
	switch (n) {
	case 1: return ui_rgb(96,  165, 250); /* blue */
	case 2: return ui_rgb(52,  211, 153); /* emerald */
	case 3: return ui_rgb(248, 113, 113); /* crimson */
	case 4: return ui_rgb(192, 132, 252); /* indigo */
	case 5: return ui_rgb(251, 191, 36);  /* amber */
	case 6: return ui_rgb(34,  211, 238); /* cyan */
	case 7: return ui_rgb(255, 255, 255); /* white */
	default:return ui_rgb(161, 161, 170); /* silver */
	}
}

static void mgmine_flood(int r0, int c0, const uint8_t mines[9][14],
                         const uint8_t adj[9][14], uint8_t state[9][14])
{
	int qr[126], qc[126], qh = 0, qt = 0;
	if (state[r0][c0] != 0 || mines[r0][c0])
		return;
	state[r0][c0] = 1;
	qr[qt] = r0; qc[qt] = c0; qt++;

	while (qh < qt) {
		int r = qr[qh], c = qc[qh]; qh++;
		if (adj[r][c] != 0)
			continue;
		for (int dr = -1; dr <= 1; dr++) {
			for (int dc = -1; dc <= 1; dc++) {
				int nr = r + dr, nc = c + dc;
				if (nr < 0 || nr >= 9 || nc < 0 || nc >= 14) continue;
				if (state[nr][nc] == 0 && !mines[nr][nc]) {
					state[nr][nc] = 1;
					qr[qt] = nr; qc[qt] = nc; qt++;
				}
			}
		}
	}
}

static void play_game_minesweeper(int fds[MAX_INPUT_FDS], int count)
{
	const int ROWS = 9, COLS = 14, TOTAL_MINES = 20;
	const int TILE = 36, GAP = 3;
	const int BW = COLS * TILE + (COLS + 1) * GAP; /* 549 */
	const int BH = ROWS * TILE + (ROWS + 1) * GAP; /* 354 */
	const int BX = (640 - BW) / 2;
	const int BY = 66;

	int best_sec = mg_load_hi(MG_MINE); /* 0 = no win yet, otherwise fastest seconds */
	srand((unsigned)(time(NULL) ^ (unsigned)getpid() ^ (unsigned)fb_ui_now_ms()));

	while (1) {
		uint8_t mines[9][14];
		uint8_t adj[9][14];
		uint8_t state[9][14]; /* 0=hidden, 1=revealed, 2=flagged */
		memset(mines, 0, sizeof(mines));
		memset(adj, 0, sizeof(adj));
		memset(state, 0, sizeof(state));

		bool placed = false;
		bool won = false, lost = false, new_best = false;
		int cur_r = ROWS / 2, cur_c = COLS / 2;
		int flags = 0;
		uint64_t start_ms = 0;
		int elapsed_sec = 0;

		drain_inputs(fds, count);

		while (1) {
			if (placed && !won && !lost)
				elapsed_sec = (int)((fb_ui_now_ms() - start_ms) / 1000ULL);

			if (fb_ui_open()) {
				ui_palette_t pal = ui_palette_for_theme(current_theme);
				int bat_pct = -1;
				bool chg = false;
				read_bat_info(&bat_pct, &chg);

				char sub_h[64];
				if (best_sec > 0)
					snprintf(sub_h, sizeof(sub_h), "Mines: %d  |  %ds  |  Best: %ds",
					         TOTAL_MINES - flags, elapsed_sec, best_sec);
				else
					snprintf(sub_h, sizeof(sub_h), "Mines: %d  |  Time: %ds",
					         TOTAL_MINES - flags, elapsed_sec);

				fb_clear(pal.bg);
				fb_draw_top_bar("Minesweeper", sub_h, &pal, false, 0, bat_pct, chg);

				fb_draw_rounded_box(BX - 2, BY - 2, BW + 4, BH + 4, 10,
				                    ui_rgb(10, 9, 17), true, pal.accent, 2);

				for (int r = 0; r < ROWS; r++) {
					for (int c = 0; c < COLS; c++) {
						int tx = BX + GAP + c * (TILE + GAP);
						int ty = BY + GAP + r * (TILE + GAP);
						bool is_cur = (r == cur_r && c == cur_c);
						uint8_t st = state[r][c];

						if (st == 1) {
							/* Revealed */
							uint32_t cbg = mines[r][c] ? ui_rgb(150, 22, 28) : ui_rgb(16, 14, 26);
							uint32_t cbor = is_cur ? pal.accent : ui_rgb(34, 30, 50);
							fb_draw_rounded_box(tx, ty, TILE, TILE, 6, cbg, true, cbor, is_cur ? 2 : 1);
							if (mines[r][c]) {
								/* Draw crisp glowing mine */
								fb_draw_rounded_box(tx + 9, ty + 9, 18, 18, 9, pal.txt, true, pal.red, 2);
								fb_fill_rect(tx + 17, ty + 5, 2, 26, pal.txt);
								fb_fill_rect(tx + 5, ty + 17, 26, 2, pal.txt);
							} else if (adj[r][c] > 0) {
								char dstr[4];
								snprintf(dstr, sizeof(dstr), "%d", adj[r][c]);
								int nw = fb_measure_text(UI_FONT_ITEM_B, dstr);
								int nh = g_ui.fonts[UI_FONT_ITEM_B].px_size;
								fb_draw_text(UI_FONT_ITEM_B,
								             tx + (TILE - nw) / 2, ty + (TILE - nh) / 2 - 1,
								             dstr, mgmine_num_color(adj[r][c]));
							}
						} else if (st == 2) {
							/* Flagged */
							fb_draw_rounded_box(tx, ty, TILE, TILE, 6, ui_rgb(44, 34, 18), true,
							                    is_cur ? pal.txt : pal.gold, is_cur ? 2 : 1);
							/* Crisp gold flag pole + pennant */
							fb_fill_rect(tx + 12, ty + 8, 2, 20, pal.txt);
							fb_fill_rect(tx + 9, ty + 26, 10, 2, pal.txt);
							fb_draw_rounded_box(tx + 14, ty + 8, 13, 10, 3, pal.gold, true, 0, 0);
						} else {
							/* Hidden */
							uint32_t hbg = is_cur ? pal.row_hov : ui_rgb(35, 31, 54);
							uint32_t hbor = is_cur ? pal.acc_soft : ui_rgb(62, 56, 92);
							fb_draw_rounded_box(tx, ty, TILE, TILE, 6, hbg, true, hbor, is_cur ? 2 : 1);
							if (lost && mines[r][c]) {
								/* Reveal unflagged mines on loss */
								fb_draw_rounded_box(tx + 10, ty + 10, 16, 16, 8, pal.red, true, pal.txt, 1);
							}
						}
					}
				}

				if (won || lost) {
					int pw = 380, ph = 176;
					int px = (g_ui.w - pw) / 2, py = (g_ui.h - ph) / 2;
					fb_draw_rounded_box(px, py, pw, ph, 16, pal.bar_bg, true,
					                    won ? pal.gold : pal.red, 2);
					const char *gt = won ? (new_best ? "NEW BEST TIME!" : "BOARD CLEARED!") : "BOOM! MINE HIT";
					int w1 = fb_measure_text(UI_FONT_TITLE, gt);
					fb_draw_text(UI_FONT_TITLE, px + (pw - w1) / 2, py + 22, gt,
					             won ? pal.gold : pal.red);
					char sc[64];
					if (best_sec > 0)
						snprintf(sc, sizeof(sc), "Time: %ds   |   Best: %ds", elapsed_sec, best_sec);
					else
						snprintf(sc, sizeof(sc), "Time: %ds", elapsed_sec);
					int w2 = fb_measure_text(UI_FONT_ITEM, sc);
					fb_draw_text(UI_FONT_ITEM, px + (pw - w2) / 2, py + 72, sc, pal.txt);
					const char *gh = "A / Y: New Board   |   B: Exit";
					int w3 = fb_measure_text(UI_FONT_SUB, gh);
					fb_draw_text(UI_FONT_SUB, px + (pw - w3) / 2, py + 124, gh, pal.acc_soft);
				}

				fb_draw_bottom_bar_bg(&pal);
				int kx = 18;
				kx = fb_draw_keycap(kx, g_ui.h - 33, "A", "Reveal", &pal);
				kx = fb_draw_keycap(kx, g_ui.h - 33, "X", "Flag", &pal);
				kx = fb_draw_keycap(kx, g_ui.h - 33, "Y", "Reset", &pal);
				fb_draw_keycap(kx, g_ui.h - 33, "B", "Exit", &pal);
				draw_vol_bri_right(&pal);
				fb_ui_present();
			}

			nav_event_t ev = wait_nav_event(fds, count);
			if (ev == EV_BACK)
				return;
			if (ev == EV_Y)
				break; /* new board */
			if (won || lost) {
				if (ev == EV_CONFIRM)
					break;
				continue;
			}

			if (ev == EV_UP)         cur_r = (cur_r + ROWS - 1) % ROWS;
			else if (ev == EV_DOWN)  cur_r = (cur_r + 1) % ROWS;
			else if (ev == EV_LEFT)  cur_c = (cur_c + COLS - 1) % COLS;
			else if (ev == EV_RIGHT) cur_c = (cur_c + 1) % COLS;
			else if (ev == EV_X) {
				if (state[cur_r][cur_c] == 0) {
					state[cur_r][cur_c] = 2;
					flags++;
				} else if (state[cur_r][cur_c] == 2) {
					state[cur_r][cur_c] = 0;
					flags--;
				}
			} else if (ev == EV_CONFIRM) {
				if (!placed) {
					/* Place mines keeping a safe 3x3 zone around first click */
					int p = 0;
					while (p < TOTAL_MINES) {
						int mr = rand() % ROWS, mc = rand() % COLS;
						if (mines[mr][mc]) continue;
						if (abs(mr - cur_r) <= 1 && abs(mc - cur_c) <= 1) continue;
						mines[mr][mc] = 1;
						p++;
					}
					for (int r = 0; r < ROWS; r++) {
						for (int c = 0; c < COLS; c++) {
							int a = 0;
							for (int dr = -1; dr <= 1; dr++)
								for (int dc = -1; dc <= 1; dc++) {
									int nr = r + dr, nc = c + dc;
									if (nr >= 0 && nr < ROWS && nc >= 0 && nc < COLS && mines[nr][nc])
										a++;
								}
							adj[r][c] = (uint8_t)a;
						}
					}
					placed = true;
					start_ms = fb_ui_now_ms();
				}

				if (state[cur_r][cur_c] == 0) {
					if (mines[cur_r][cur_c]) {
						state[cur_r][cur_c] = 1;
						lost = true;
					} else {
						mgmine_flood(cur_r, cur_c, mines, adj, state);
					}
				} else if (state[cur_r][cur_c] == 1 && adj[cur_r][cur_c] > 0) {
					/* Chord reveal if adjacent flags == adj[cur_r][cur_c] */
					int fcnt = 0;
					for (int dr = -1; dr <= 1; dr++)
						for (int dc = -1; dc <= 1; dc++) {
							int nr = cur_r + dr, nc = cur_c + dc;
							if (nr >= 0 && nr < ROWS && nc >= 0 && nc < COLS && state[nr][nc] == 2)
								fcnt++;
						}
					if (fcnt == adj[cur_r][cur_c]) {
						for (int dr = -1; dr <= 1; dr++)
							for (int dc = -1; dc <= 1; dc++) {
								int nr = cur_r + dr, nc = cur_c + dc;
								if (nr < 0 || nr >= ROWS || nc < 0 || nc >= COLS) continue;
								if (state[nr][nc] == 0) {
									if (mines[nr][nc]) {
										state[nr][nc] = 1;
										lost = true;
									} else {
										mgmine_flood(nr, nc, mines, adj, state);
									}
								}
							}
					}
				}

				/* Check win: all non-mine cells revealed */
				if (!lost) {
					int rev = 0;
					for (int r = 0; r < ROWS; r++)
						for (int c = 0; c < COLS; c++)
							if (state[r][c] == 1 && !mines[r][c]) rev++;
					if (rev == ROWS * COLS - TOTAL_MINES) {
						won = true;
						elapsed_sec = (int)((fb_ui_now_ms() - start_ms) / 1000ULL);
						if (elapsed_sec < 1) elapsed_sec = 1;
						if (best_sec == 0 || elapsed_sec < best_sec) {
							best_sec = elapsed_sec;
							mg_save_hi(MG_MINE, best_sec);
							new_best = true;
						}
					}
				}
			}
		}
	}
}

static void run_builtin_games_menu(int fds[MAX_INPUT_FDS], int count)
{
	int sel = 0;
	drain_inputs(fds, count);

	while (1) {
		unsigned int mask = mg_load_mask();
		int unlocked_n = mg_count_unlocked();

		if (fb_ui_open()) {
			ui_palette_t pal = ui_palette_for_theme(current_theme);
			int bat_pct = -1;
			bool chg = false;
			read_bat_info(&bat_pct, &chg);

			char hdr_sub[40];
			snprintf(hdr_sub, sizeof(hdr_sub), "%d / %d Unlocked", unlocked_n, MINIGAME_COUNT);
			fb_clear(pal.bg);
			fb_draw_top_bar("IndigOS Games", hdr_sub, &pal,
			                read_retroarch_bool("memory_show"), read_ram_used_mb(), bat_pct, chg);

			int y0 = 68, row_h = 56;
			for (int i = 0; i < MINIGAME_COUNT; i++) {
				bool is_open = ((mask & (1u << i)) != 0);
				int ry = y0 + i * (row_h + 6);
				if (is_open) {
					int hi = mg_load_hi(i);
					char badge[32];
					if (hi > 0 && i == MG_MINE)
						snprintf(badge, sizeof(badge), "Best: %ds", hi);
					else if (hi > 0)
						snprintf(badge, sizeof(badge), "Best: %d", hi);
					else
						snprintf(badge, sizeof(badge), "PLAY");
					uint32_t tbg = ui_rgb(MINIGAMES[i].bg_r, MINIGAMES[i].bg_g, MINIGAMES[i].bg_b);
					uint32_t tfg = ui_rgb(MINIGAMES[i].fg_r, MINIGAMES[i].fg_g, MINIGAMES[i].fg_b);
					fb_draw_tagged_menu_row(ry, row_h, (i == sel),
					                        MINIGAMES[i].tag, tbg, tfg, false,
					                        MINIGAMES[i].name, MINIGAMES[i].tagline,
					                        badge, hi > 0 ? 2 : 1, &pal);
				} else {
					fb_draw_tagged_menu_row(ry, row_h, (i == sel),
					                        "???", pal.pill_bg, pal.txt_dim, false,
					                        "Locked Secret", MINIGAMES[i].cryptic_hint,
					                        "HINT", 0, &pal);
				}
			}

			if (unlocked_n < MINIGAME_COUNT) {
				const char *tip = "Explore IndigOS to unlock all 5 - or hold L1 + R1 + START to unlock all!";
				int tw = fb_measure_text(UI_FONT_SUB, tip);
				fb_draw_text_ellipsis(UI_FONT_SUB,
				                      tw < g_ui.w - 32 ? (g_ui.w - tw) / 2 : 16,
				                      g_ui.h - 74, g_ui.w - 32, tip, pal.txt_dim);
			} else {
				const char *tip = "All 5 IndigOS Originals unlocked! Have fun!";
				int tw = fb_measure_text(UI_FONT_SUB, tip);
				fb_draw_text(UI_FONT_SUB, (g_ui.w - tw) / 2, g_ui.h - 74, tip, pal.green);
			}

			fb_draw_bottom_bar_bg(&pal);
			int kx = 18;
			bool sel_open = ((mask & (1u << sel)) != 0);
			kx = fb_draw_keycap(kx, g_ui.h - 33, "A", sel_open ? "Play" : "Hint", &pal);
			fb_draw_keycap(kx, g_ui.h - 33, "B", "Back", &pal);
			draw_vol_bri_right(&pal);
			fb_ui_present();
		}

		nav_event_t ev = wait_nav_event(fds, count);

		/* Instant unlock cheat code: hold L1 + R1 and press START! */
		if (unlocked_n < MINIGAME_COUNT &&
		    mg_key_is_down(fds, count, BTN_TL) &&
		    mg_key_is_down(fds, count, BTN_TR) &&
		    (ev == EV_CONFIRM || mg_key_is_down(fds, count, BTN_START))) {
			mg_save_mask(0x1Fu);
			mg_show_unlock_popup(fds, count, "CHEAT CODE ACTIVATED!",
			                     "All 5 IndigOS Games",
			                     "Every IndigOS Original is now unlocked & ready to play!");
			continue;
		}

		if (ev == EV_UP) {
			sel = (sel + MINIGAME_COUNT - 1) % MINIGAME_COUNT;
		} else if (ev == EV_DOWN) {
			sel = (sel + 1) % MINIGAME_COUNT;
		} else if (ev == EV_BACK) {
			break;
		} else if (ev == EV_CONFIRM) {
			if (!(mask & (1u << sel))) {
				mg_show_hint_modal(fds, count, sel);
			} else if (sel == MG_SNAKE) {
				play_game_snake(fds, count);
			} else if (sel == MG_2048) {
				play_game_2048(fds, count);
			} else if (sel == MG_BRICK) {
				play_game_brick(fds, count);
			} else if (sel == MG_BLOCKS) {
				play_game_blocks(fds, count);
			} else if (sel == MG_MINE) {
				play_game_minesweeper(fds, count);
			}
		}
	}
}

#endif /* INDIGOS_MINIGAMES_H */
