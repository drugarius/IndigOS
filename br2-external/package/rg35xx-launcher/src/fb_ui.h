/*
 * fb_ui.h - Lightweight zero-framework 640x480 /dev/fb0 graphical UI engine
 * for IndigOS (Anbernic RG35XX Pro), powered by public-domain stb_truetype & stb_image.
 */
#ifndef INDIGOS_FB_UI_H
#define INDIGOS_FB_UI_H

#include <fcntl.h>
#include <linux/fb.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define STB_TRUETYPE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "stb_truetype.h"
#pragma GCC diagnostic pop

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#include "stb_image.h"
#pragma GCC diagnostic pop

#define FB_UI_FIRST_CHAR 32
#define FB_UI_LAST_CHAR  126
#define FB_UI_NUM_CHARS  (FB_UI_LAST_CHAR - FB_UI_FIRST_CHAR + 1)

typedef enum {
	UI_FONT_TITLE = 0,  /* Bold 25px */
	UI_FONT_ITEM_B,     /* Bold 21px */
	UI_FONT_ITEM,       /* Regular 21px */
	UI_FONT_SUB,        /* Regular 16px */
	UI_FONT_BADGE,      /* Bold 14px */
	UI_FONT_MONO,       /* Regular 15px (for SysInfo / Tester / Guides) */
	UI_FONT_COUNT
} ui_font_id_t;

typedef struct {
	uint8_t *alpha;
	int w, h;
	int xoff, yoff;
	int advance;
} ui_glyph_t;

typedef struct {
	ui_glyph_t glyphs[FB_UI_NUM_CHARS];
	int ascent;
	int descent;
	int line_height;
	int px_size;
	bool ready;
} ui_font_t;

typedef struct {
	uint32_t bg;
	uint32_t bar_bg;
	uint32_t row_hov;
	uint32_t accent;
	uint32_t acc_soft;
	uint32_t border;
	uint32_t pill_bg;
	uint32_t pill_hov;
	uint32_t txt;
	uint32_t txt_dim;
	uint32_t green;
	uint32_t red;
	uint32_t gold;
} ui_palette_t;

typedef struct {
	int fbfd;
	uint32_t *fb_mem;
	size_t fb_bytes;
	int w, h, stride;
	uint32_t *back;
	bool open;

	ui_font_t fonts[UI_FONT_COUNT];
	bool fonts_loaded;
	int font_preset; /* 0=Compact, 1=Standard, 2=Large */
	bool clock_12h;  /* false=24-hour (15:45), true=12-hour (3:45 PM) */

	uint8_t *icon_rgba;
	int icon_w, icon_h;

	uint8_t *ra_rgba;
	int ra_w, ra_h;

	int osd_kind;          /* 0=none, 1=Volume, 2=Brightness */
	int osd_pct;
	int osd_theme;
	uint64_t osd_until_ms;
} fb_ui_t;

static fb_ui_t g_ui = { .fbfd = -1, .font_preset = 1 };

static inline uint32_t ui_rgb(uint8_t r, uint8_t g, uint8_t b)
{
	return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t ui_blend_px(uint32_t dst, uint32_t src, uint8_t a)
{
	if (a == 0) return dst;
	if (a == 255) return src;
	uint32_t inv = 255u - (uint32_t)a;
	uint32_t sr = (src >> 16) & 0xFFu, sg = (src >> 8) & 0xFFu, sb = src & 0xFFu;
	uint32_t dr = (dst >> 16) & 0xFFu, dg = (dst >> 8) & 0xFFu, db = dst & 0xFFu;
	uint32_t rr = (sr * a + dr * inv + 127u) / 255u;
	uint32_t rg = (sg * a + dg * inv + 127u) / 255u;
	uint32_t rb = (sb * a + db * inv + 127u) / 255u;
	return 0xFF000000u | (rr << 16) | (rg << 8) | rb;
}

static ui_palette_t ui_palette_for_theme(int theme_idx)
{
	ui_palette_t p;
	p.bg      = ui_rgb(10, 9, 16);
	p.bar_bg  = ui_rgb(20, 18, 30);
	p.border  = ui_rgb(42, 38, 60);
	p.pill_bg = ui_rgb(28, 25, 44);
	p.txt     = ui_rgb(242, 242, 250);
	p.txt_dim = ui_rgb(148, 146, 172);
	p.green   = ui_rgb(52, 211, 153);
	p.red     = ui_rgb(248, 113, 113);
	p.gold    = ui_rgb(251, 191, 36);

	switch (theme_idx) {
	case 1: /* Crimson */
		p.row_hov  = ui_rgb(132, 14, 24);
		p.accent   = ui_rgb(239, 68, 68);
		p.acc_soft = ui_rgb(252, 165, 165);
		p.pill_hov = ui_rgb(92, 14, 22);
		break;
	case 2: /* Emerald */
		p.row_hov  = ui_rgb(6, 95, 70);
		p.accent   = ui_rgb(16, 185, 129);
		p.acc_soft = ui_rgb(110, 231, 183);
		p.pill_hov = ui_rgb(8, 68, 52);
		break;
	case 3: /* Amber Gold */
		p.row_hov  = ui_rgb(138, 62, 12);
		p.accent   = ui_rgb(245, 158, 11);
		p.acc_soft = ui_rgb(253, 211, 77);
		p.pill_hov = ui_rgb(96, 44, 10);
		break;
	case 4: /* Ocean Blue */
		p.row_hov  = ui_rgb(30, 58, 138);
		p.accent   = ui_rgb(59, 130, 246);
		p.acc_soft = ui_rgb(147, 197, 253);
		p.pill_hov = ui_rgb(22, 42, 98);
		break;
	case 5: /* Monochrome */
		p.row_hov  = ui_rgb(64, 64, 72);
		p.accent   = ui_rgb(212, 212, 216);
		p.acc_soft = ui_rgb(240, 240, 244);
		p.pill_hov = ui_rgb(44, 44, 52);
		break;
	default: /* 0: Indigo */
		p.row_hov  = ui_rgb(75, 0, 130);
		p.accent   = ui_rgb(139, 92, 246);
		p.acc_soft = ui_rgb(186, 158, 255);
		p.pill_hov = ui_rgb(52, 18, 92);
		break;
	}
	return p;
}

static unsigned char *ui_slurp_file(const char *path, size_t *out_sz)
{
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long sz = ftell(f);
	if (sz <= 0 || sz > 16 * 1024 * 1024) {
		fclose(f);
		return NULL;
	}
	fseek(f, 0, SEEK_SET);
	unsigned char *buf = malloc((size_t)sz);
	if (!buf) {
		fclose(f);
		return NULL;
	}
	if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
		free(buf);
		fclose(f);
		return NULL;
	}
	fclose(f);
	if (out_sz) *out_sz = (size_t)sz;
	return buf;
}

static bool ui_bake_font(ui_font_t *dst, const unsigned char *ttf_data, int px_size)
{
	stbtt_fontinfo info;
	if (!stbtt_InitFont(&info, ttf_data, stbtt_GetFontOffsetForIndex(ttf_data, 0)))
		return false;

	float scale = stbtt_ScaleForPixelHeight(&info, (float)px_size);
	int asc = 0, desc = 0, lgap = 0;
	stbtt_GetFontVMetrics(&info, &asc, &desc, &lgap);
	dst->ascent = (int)roundf((float)asc * scale);
	dst->descent = (int)roundf((float)desc * scale);
	dst->line_height = (int)roundf((float)(asc - desc + lgap) * scale);
	dst->px_size = px_size;

	for (int c = FB_UI_FIRST_CHAR; c <= FB_UI_LAST_CHAR; c++) {
		ui_glyph_t *g = &dst->glyphs[c - FB_UI_FIRST_CHAR];
		int adv = 0, lsb = 0;
		stbtt_GetCodepointHMetrics(&info, c, &adv, &lsb);
		g->advance = (int)roundf((float)adv * scale);

		int gw = 0, gh = 0, xoff = 0, yoff = 0;
		unsigned char *bmp = stbtt_GetCodepointBitmap(&info, 0, scale, c, &gw, &gh, &xoff, &yoff);
		g->alpha = bmp;
		g->w = gw;
		g->h = gh;
		g->xoff = xoff;
		g->yoff = yoff;
	}
	dst->ready = true;
	return true;
}

static void ui_free_font(ui_font_t *dst)
{
	if (!dst->ready)
		return;
	for (int i = 0; i < FB_UI_NUM_CHARS; i++) {
		if (dst->glyphs[i].alpha) {
			stbtt_FreeBitmap(dst->glyphs[i].alpha, NULL);
			dst->glyphs[i].alpha = NULL;
		}
	}
	dst->ready = false;
}

static bool fb_ui_load_assets(void)
{
	if (g_ui.fonts_loaded)
		return true;

	const char *bold_paths[] = {
		"/usr/share/retroarch/assets/ozone/bold.ttf",
		"/usr/share/indigos/ui/bold.ttf",
		"/usr/share/dolphin-sys/Resources/OSD_Font.ttf",
		NULL
	};
	const char *reg_paths[] = {
		"/usr/share/retroarch/assets/ozone/regular.ttf",
		"/usr/share/indigos/ui/regular.ttf",
		"/usr/share/retroarch/assets/ozone/bold.ttf",
		"/usr/share/dolphin-sys/Resources/OSD_Font.ttf",
		NULL
	};

	unsigned char *bold_buf = NULL;
	unsigned char *reg_buf = NULL;
	for (int i = 0; bold_paths[i] && !bold_buf; i++)
		bold_buf = ui_slurp_file(bold_paths[i], NULL);
	for (int i = 0; reg_paths[i] && !reg_buf; i++)
		reg_buf = ui_slurp_file(reg_paths[i], NULL);

	if (!bold_buf && !reg_buf)
		return false;
	if (!bold_buf) bold_buf = reg_buf;
	if (!reg_buf) reg_buf = bold_buf;

	static const int SZ_TITLE[3] = { 24, 26, 28 };
	static const int SZ_ITEM[3]  = { 20, 22, 24 };
	static const int SZ_SUB[3]   = { 16, 18, 20 };
	static const int SZ_BADGE[3] = { 14, 16, 17 };
	static const int SZ_MONO[3]  = { 16, 18, 19 };
	int pi = g_ui.font_preset;
	if (pi < 0 || pi > 2) pi = 1;

	ui_bake_font(&g_ui.fonts[UI_FONT_TITLE],  bold_buf, SZ_TITLE[pi]);
	ui_bake_font(&g_ui.fonts[UI_FONT_ITEM_B], bold_buf, SZ_ITEM[pi]);
	ui_bake_font(&g_ui.fonts[UI_FONT_ITEM],   reg_buf,  SZ_ITEM[pi]);
	ui_bake_font(&g_ui.fonts[UI_FONT_SUB],    reg_buf,  SZ_SUB[pi]);
	ui_bake_font(&g_ui.fonts[UI_FONT_BADGE],  bold_buf, SZ_BADGE[pi]);
	ui_bake_font(&g_ui.fonts[UI_FONT_MONO],   reg_buf,  SZ_MONO[pi]);

	if (reg_buf != bold_buf)
		free(reg_buf);
	free(bold_buf);

	/* Load optional mini pixel IndigOS icon once */
	if (!g_ui.icon_rgba) {
		int iw = 0, ih = 0, ich = 0;
		unsigned char *rgba = stbi_load("/usr/share/indigos/ui/icon.png", &iw, &ih, &ich, 4);
		if (rgba && iw > 0 && ih > 0) {
			g_ui.icon_rgba = rgba;
			g_ui.icon_w = iw;
			g_ui.icon_h = ih;
		}
	}

	/* Load RetroArch Space Invader logo once (already bundled in Ozone assets) */
	if (!g_ui.ra_rgba) {
		int rw = 0, rh = 0, rch = 0;
		unsigned char *ra = stbi_load("/usr/share/retroarch/assets/ozone/png/retroarch.png", &rw, &rh, &rch, 4);
		if (ra && rw > 0 && rh > 0) {
			g_ui.ra_rgba = ra;
			g_ui.ra_w = rw;
			g_ui.ra_h = rh;
		}
	}

	g_ui.fonts_loaded = g_ui.fonts[UI_FONT_ITEM].ready;
	return g_ui.fonts_loaded;
}

static void fb_ui_set_font_preset(int preset)
{
	if (preset < 0 || preset > 2)
		preset = 1;
	if (g_ui.fonts_loaded && g_ui.font_preset == preset)
		return;
	for (int i = 0; i < UI_FONT_COUNT; i++)
		ui_free_font(&g_ui.fonts[i]);
	g_ui.fonts_loaded = false;
	g_ui.font_preset = preset;
	if (g_ui.open)
		fb_ui_load_assets();
}

static bool fb_ui_open(void)
{
	if (g_ui.open)
		return true;
	if (!fb_ui_load_assets())
		return false;

	int fd = open("/dev/fb0", O_RDWR);
	if (fd < 0)
		return false;

	struct fb_var_screeninfo vinfo;
	struct fb_fix_screeninfo finfo;
	if (ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) < 0 ||
	    ioctl(fd, FBIOGET_FSCREENINFO, &finfo) < 0 ||
	    vinfo.bits_per_pixel != 32 || vinfo.xres < 320 || vinfo.yres < 240) {
		close(fd);
		return false;
	}

	size_t bytes = (size_t)finfo.line_length * (size_t)vinfo.yres;
	uint32_t *mem = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (mem == MAP_FAILED) {
		close(fd);
		return false;
	}

	if (!g_ui.back || g_ui.w != (int)vinfo.xres || g_ui.h != (int)vinfo.yres) {
		free(g_ui.back);
		g_ui.back = calloc((size_t)vinfo.xres * (size_t)vinfo.yres, sizeof(uint32_t));
		if (!g_ui.back) {
			munmap(mem, bytes);
			close(fd);
			return false;
		}
	}

	g_ui.fbfd = fd;
	g_ui.fb_mem = mem;
	g_ui.fb_bytes = bytes;
	g_ui.w = (int)vinfo.xres;
	g_ui.h = (int)vinfo.yres;
	g_ui.stride = (int)(finfo.line_length / 4);
	g_ui.open = true;

	/* Hide tty1 blinking cursor cleanly */
	printf("\033[?25l");
	fflush(stdout);
	return true;
}

static void fb_ui_close(void)
{
	if (!g_ui.open)
		return;
	if (g_ui.fb_mem && g_ui.fb_mem != MAP_FAILED)
		munmap(g_ui.fb_mem, g_ui.fb_bytes);
	if (g_ui.fbfd >= 0)
		close(g_ui.fbfd);
	g_ui.fb_mem = NULL;
	g_ui.fbfd = -1;
	g_ui.open = false;
}

static uint64_t fb_ui_now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

static void fb_ui_trigger_osd(int kind, int pct, int theme_idx)
{
	if (pct < 0) pct = 0;
	if (pct > 100) pct = 100;
	g_ui.osd_kind = kind;
	g_ui.osd_pct = pct;
	g_ui.osd_theme = theme_idx;
	g_ui.osd_until_ms = fb_ui_now_ms() + 1400ULL;
}

static bool fb_ui_check_osd_expired(void)
{
	if (g_ui.osd_kind != 0 && fb_ui_now_ms() >= g_ui.osd_until_ms) {
		g_ui.osd_kind = 0;
		return true;
	}
	return false;
}

static void fb_ui_draw_osd_if_active(void);

static void fb_ui_present(void)
{
	if (!g_ui.open || !g_ui.fb_mem || !g_ui.back)
		return;
	fb_ui_draw_osd_if_active();
	for (int y = 0; y < g_ui.h; y++)
		memcpy(g_ui.fb_mem + y * g_ui.stride, g_ui.back + y * g_ui.w,
		       (size_t)g_ui.w * sizeof(uint32_t));
}

static inline void fb_put_px(int x, int y, uint32_t col, uint8_t a)
{
	if (x < 0 || x >= g_ui.w || y < 0 || y >= g_ui.h)
		return;
	uint32_t *dst = &g_ui.back[y * g_ui.w + x];
	*dst = ui_blend_px(*dst, col, a);
}

static void fb_clear(uint32_t col)
{
	int n = g_ui.w * g_ui.h;
	for (int i = 0; i < n; i++)
		g_ui.back[i] = col;
}

static void fb_fill_rect(int x, int y, int w, int h, uint32_t col)
{
	int x0 = x < 0 ? 0 : x;
	int y0 = y < 0 ? 0 : y;
	int x1 = x + w > g_ui.w ? g_ui.w : x + w;
	int y1 = y + h > g_ui.h ? g_ui.h : y + h;
	for (int yy = y0; yy < y1; yy++) {
		uint32_t *row = &g_ui.back[yy * g_ui.w];
		for (int xx = x0; xx < x1; xx++)
			row[xx] = col;
	}
}

/* Smooth anti-aliased signed-distance rounded rectangle (fill + optional border) */
static void fb_draw_rounded_box(int x, int y, int w, int h, int radius,
                                uint32_t fill_col, bool do_fill,
                                uint32_t border_col, int border_w)
{
	if (w <= 0 || h <= 0) return;
	if (radius > w / 2) radius = w / 2;
	if (radius > h / 2) radius = h / 2;

	int x0 = x < 0 ? 0 : x;
	int y0 = y < 0 ? 0 : y;
	int x1 = (x + w > g_ui.w) ? g_ui.w : (x + w);
	int y1 = (y + h > g_ui.h) ? g_ui.h : (y + h);

	float cx_l = (float)(x + radius);
	float cx_r = (float)(x + w - 1 - radius);
	float cy_t = (float)(y + radius);
	float cy_b = (float)(y + h - 1 - radius);
	float rf = (float)radius;
	float bw = (float)border_w;

	for (int yy = y0; yy < y1; yy++) {
		float dy = 0.0f;
		if ((float)yy < cy_t) dy = cy_t - (float)yy;
		else if ((float)yy > cy_b) dy = (float)yy - cy_b;

		for (int xx = x0; xx < x1; xx++) {
			float dx = 0.0f;
			if ((float)xx < cx_l) dx = cx_l - (float)xx;
			else if ((float)xx > cx_r) dx = (float)xx - cx_r;

			float d_out;
			if (dx > 0.0f && dy > 0.0f) {
				d_out = sqrtf(dx * dx + dy * dy) - rf;
			} else {
				float ex = (float)xx - (float)x;
				float rx = (float)(x + w - 1) - (float)xx;
				float ey = (float)yy - (float)y;
				float by = (float)(y + h - 1) - (float)yy;
				float m = ex < rx ? ex : rx;
				if (ey < m) m = ey;
				if (by < m) m = by;
				d_out = -m;
			}

			if (d_out > 0.75f)
				continue;

			float cov_out = 0.5f - d_out;
			if (cov_out < 0.0f) cov_out = 0.0f;
			if (cov_out > 1.0f) cov_out = 1.0f;

			if (border_w > 0) {
				float d_in = d_out + bw;
				if (d_in > -0.75f) {
					if (do_fill && d_in < 0.75f) {
						float cov_in = 0.5f - d_in;
						if (cov_in < 0.0f) cov_in = 0.0f;
						if (cov_in > 1.0f) cov_in = 1.0f;
						uint32_t mixed = ui_blend_px(border_col, fill_col, (uint8_t)(cov_in * 255.0f));
						fb_put_px(xx, yy, mixed, (uint8_t)(cov_out * 255.0f));
					} else {
						float b_alpha = cov_out;
						if (!do_fill) {
							float cov_in = 0.5f - d_in;
							if (cov_in < 0.0f) cov_in = 0.0f;
							if (cov_in > 1.0f) cov_in = 1.0f;
							b_alpha = cov_out * (1.0f - cov_in);
						}
						fb_put_px(xx, yy, border_col, (uint8_t)(b_alpha * 255.0f));
					}
					continue;
				}
			}

			if (do_fill)
				fb_put_px(xx, yy, fill_col, (uint8_t)(cov_out * 255.0f));
		}
	}
}

static int fb_measure_text(ui_font_id_t fid, const char *text)
{
	if (!text || fid < 0 || fid >= UI_FONT_COUNT || !g_ui.fonts[fid].ready)
		return 0;
	const ui_font_t *f = &g_ui.fonts[fid];
	int w = 0;
	for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
		unsigned char c = *p;
		if (c < FB_UI_FIRST_CHAR || c > FB_UI_LAST_CHAR)
			c = ' ';
		w += f->glyphs[c - FB_UI_FIRST_CHAR].advance;
	}
	return w;
}

static int fb_draw_text(ui_font_id_t fid, int x, int y_top, const char *text, uint32_t col)
{
	if (!text || fid < 0 || fid >= UI_FONT_COUNT || !g_ui.fonts[fid].ready)
		return x;
	const ui_font_t *f = &g_ui.fonts[fid];
	int baseline = y_top + f->ascent;
	int pen_x = x;

	for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
		unsigned char c = *p;
		if (c < FB_UI_FIRST_CHAR || c > FB_UI_LAST_CHAR)
			c = ' ';
		const ui_glyph_t *g = &f->glyphs[c - FB_UI_FIRST_CHAR];
		if (g->alpha && g->w > 0 && g->h > 0) {
			int gx = pen_x + g->xoff;
			int gy = baseline + g->yoff;
			for (int row = 0; row < g->h; row++) {
				int dy = gy + row;
				if (dy < 0 || dy >= g_ui.h) continue;
				const uint8_t *src_row = g->alpha + row * g->w;
				uint32_t *dst_row = &g_ui.back[dy * g_ui.w];
				for (int col_i = 0; col_i < g->w; col_i++) {
					int dx = gx + col_i;
					if (dx < 0 || dx >= g_ui.w) continue;
					uint8_t a = src_row[col_i];
					if (a)
						dst_row[dx] = ui_blend_px(dst_row[dx], col, a);
				}
			}
		}
		pen_x += g->advance;
	}
	return pen_x;
}

static int fb_draw_text_clipped(ui_font_id_t fid, int x, int y_top,
                                int clip_x0, int clip_x1,
                                const char *text, uint32_t col)
{
	if (!text || fid < 0 || fid >= UI_FONT_COUNT || !g_ui.fonts[fid].ready)
		return x;
	if (clip_x0 < 0) clip_x0 = 0;
	if (clip_x1 > g_ui.w) clip_x1 = g_ui.w;
	if (clip_x0 >= clip_x1) return x;
	const ui_font_t *f = &g_ui.fonts[fid];
	int baseline = y_top + f->ascent;
	int pen_x = x;

	for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
		unsigned char c = *p;
		if (c < FB_UI_FIRST_CHAR || c > FB_UI_LAST_CHAR)
			c = ' ';
		const ui_glyph_t *g = &f->glyphs[c - FB_UI_FIRST_CHAR];
		if (g->alpha && g->w > 0 && g->h > 0) {
			int gx = pen_x + g->xoff;
			int gy = baseline + g->yoff;
			if (gx + g->w > clip_x0 && gx < clip_x1) {
				for (int row = 0; row < g->h; row++) {
					int dy = gy + row;
					if (dy < 0 || dy >= g_ui.h) continue;
					const uint8_t *src_row = g->alpha + row * g->w;
					uint32_t *dst_row = &g_ui.back[dy * g_ui.w];
					for (int col_i = 0; col_i < g->w; col_i++) {
						int dx = gx + col_i;
						if (dx < clip_x0 || dx >= clip_x1) continue;
						uint8_t a = src_row[col_i];
						if (a)
							dst_row[dx] = ui_blend_px(dst_row[dx], col, a);
					}
				}
			}
		}
		pen_x += g->advance;
	}
	return pen_x;
}

static int fb_draw_text_ellipsis(ui_font_id_t fid, int x, int y_top, int max_w,
                                 const char *text, uint32_t col)
{
	if (!text || max_w <= 0) return x;
	if (fb_measure_text(fid, text) <= max_w)
		return fb_draw_text(fid, x, y_top, text, col);

	int dots_w = fb_measure_text(fid, "...");
	char buf[256];
	size_t n = 0;
	int cur_w = 0;
	const ui_font_t *f = &g_ui.fonts[fid];
	for (const unsigned char *p = (const unsigned char *)text; *p && n + 4 < sizeof(buf); p++) {
		unsigned char c = *p;
		if (c < FB_UI_FIRST_CHAR || c > FB_UI_LAST_CHAR) c = ' ';
		int adv = f->glyphs[c - FB_UI_FIRST_CHAR].advance;
		if (cur_w + adv + dots_w > max_w)
			break;
		buf[n++] = (char)c;
		cur_w += adv;
	}
	buf[n] = '\0';
	strcat(buf, "...");
	return fb_draw_text(fid, x, y_top, buf, col);
}

static void fb_draw_icon(int x, int y)
{
	if (!g_ui.icon_rgba) return;
	for (int row = 0; row < g_ui.icon_h; row++) {
		int dy = y + row;
		if (dy < 0 || dy >= g_ui.h) continue;
		for (int col = 0; col < g_ui.icon_w; col++) {
			int dx = x + col;
			if (dx < 0 || dx >= g_ui.w) continue;
			const uint8_t *p = &g_ui.icon_rgba[(row * g_ui.icon_w + col) * 4];
			if (p[3] > 0)
				fb_put_px(dx, dy, ui_rgb(p[0], p[1], p[2]), p[3]);
		}
	}
}

/* Crisp integer-scaled pixel art icon for large loading/power cards */
static void fb_draw_icon_scaled(int x, int y, int scale)
{
	if (!g_ui.icon_rgba || scale < 1) return;
	for (int row = 0; row < g_ui.icon_h; row++) {
		for (int col = 0; col < g_ui.icon_w; col++) {
			const uint8_t *p = &g_ui.icon_rgba[(row * g_ui.icon_w + col) * 4];
			if (p[3] == 0) continue;
			uint32_t c = ui_rgb(p[0], p[1], p[2]);
			for (int sy = 0; sy < scale; sy++) {
				for (int sx = 0; sx < scale; sx++)
					fb_put_px(x + col * scale + sx, y + row * scale + sy, c, p[3]);
			}
		}
	}
}

/* Draw RetroArch Space Invader logo (96x96 -> optional 1.25x or 1x) tinted with theme color */
static void fb_draw_retroarch_logo(int cx, int cy, int target_size, uint32_t tint_col)
{
	if (!g_ui.ra_rgba || g_ui.ra_w <= 0 || g_ui.ra_h <= 0) return;
	int x0 = cx - target_size / 2;
	int y0 = cy - target_size / 2;
	for (int dy = 0; dy < target_size; dy++) {
		int sy = (dy * g_ui.ra_h) / target_size;
		for (int dx = 0; dx < target_size; dx++) {
			int sx = (dx * g_ui.ra_w) / target_size;
			const uint8_t *p = &g_ui.ra_rgba[(sy * g_ui.ra_w + sx) * 4];
			uint8_t a = p[3];
			if (a > 0)
				fb_put_px(x0 + dx, y0 + dy, tint_col, a);
		}
	}
}

/* Crisp filled 5-point star (used for Favorites) */
static void fb_draw_star(int cx, int cy, float r_out, float r_in, uint32_t col)
{
	float vx[10], vy[10];
	for (int i = 0; i < 10; i++) {
		float ang = -1.5707963f + (float)i * 0.6283185f;
		float r = (i % 2 == 0) ? r_out : r_in;
		vx[i] = (float)cx + r * cosf(ang);
		vy[i] = (float)cy + r * sinf(ang);
	}
	int x0 = cx - (int)r_out - 1, x1 = cx + (int)r_out + 1;
	int y0 = cy - (int)r_out - 1, y1 = cy + (int)r_out + 1;
	for (int y = y0; y <= y1; y++) {
		for (int x = x0; x <= x1; x++) {
			bool inside = false;
			float fx = (float)x + 0.5f, fy = (float)y + 0.5f;
			for (int i = 0, j = 9; i < 10; j = i++) {
				if (((vy[i] > fy) != (vy[j] > fy)) &&
				    (fx < (vx[j] - vx[i]) * (fy - vy[i]) / (vy[j] - vy[i]) + vx[i]))
					inside = !inside;
			}
			if (inside)
				fb_put_px(x, y, col, 255);
		}
	}
}

static void fb_draw_battery(int x, int y, int pct, bool charging, const ui_palette_t *pal)
{
	if (pct < 0) pct = 0;
	if (pct > 100) pct = 100;
	bool low = (!charging && pct <= 15);
	uint32_t bcol = low ? pal->red : pal->txt;
	fb_draw_rounded_box(x, y, 30, 16, 3, 0, false, bcol, 2);
	fb_fill_rect(x + 30, y + 4, 3, 8, bcol);
	int fill_w = (24 * pct + 50) / 100;
	if (fill_w < 2 && pct > 0) fill_w = 2;
	uint32_t fcol = charging ? pal->gold : (pct > 30 ? pal->green : (pct > 15 ? pal->gold : pal->red));
	if (fill_w > 0)
		fb_fill_rect(x + 3, y + 3, fill_w, 10, fcol);
}

static int fb_draw_keycap(int x, int y, const char *key, const char *label, const ui_palette_t *pal)
{
	int kw = fb_measure_text(UI_FONT_BADGE, key) + 14;
	if (kw < 26) kw = 26;
	int kh = 26;
	fb_draw_rounded_box(x, y, kw, kh, 11, pal->pill_bg, true, pal->accent, 1);
	int tx = x + (kw - fb_measure_text(UI_FONT_BADGE, key)) / 2;
	int k_py = y + (kh - g_ui.fonts[UI_FONT_BADGE].px_size) / 2;
	fb_draw_text(UI_FONT_BADGE, tx, k_py, key, pal->txt);
	int lx = x + kw + 7;
	int l_py = y + (kh - g_ui.fonts[UI_FONT_SUB].px_size) / 2;
	fb_draw_text(UI_FONT_SUB, lx, l_py, label, pal->txt_dim);
	return lx + fb_measure_text(UI_FONT_SUB, label) + 15;
}

static void fb_ui_set_clock_12h(bool enabled)
{
	g_ui.clock_12h = enabled;
}

static bool fb_ui_get_clock_12h(void)
{
	return g_ui.clock_12h;
}

static void fb_draw_top_bar(const char *title, const char *subtitle,
                            const ui_palette_t *pal,
                            bool show_ram, int ram_used_mb,
                            int bat_pct, bool charging)
{
	fb_fill_rect(0, 0, g_ui.w, 54, pal->bar_bg);
	fb_fill_rect(0, 54, g_ui.w, 2, pal->accent);

	/* Right side first so we know exact free space for left title + subtitle */
	int rx = g_ui.w - 48;
	fb_draw_battery(rx, 19, bat_pct >= 0 ? bat_pct : 0, charging, pal);

	char bat_str[24];
	bool bat_low = (!charging && bat_pct >= 0 && bat_pct <= 15);
	if (bat_low)
		snprintf(bat_str, sizeof(bat_str), "LOW %d%%", bat_pct);
	else if (bat_pct >= 0)
		snprintf(bat_str, sizeof(bat_str), "%d%%", bat_pct);
	else
		snprintf(bat_str, sizeof(bat_str), "--%%");
	int bw = fb_measure_text(UI_FONT_BADGE, bat_str);
	if (bat_low) {
		rx -= (bw + 20);
		fb_draw_rounded_box(rx - 6, 15, bw + 14, 24, 10, pal->red, true, 0, 0);
		fb_draw_text(UI_FONT_BADGE, rx + 1, 19, bat_str, pal->txt);
	} else {
		rx -= (bw + 10);
		fb_draw_text(UI_FONT_BADGE, rx, 19, bat_str, pal->txt);
	}

	time_t now = time(NULL);
	struct tm tmv;
	gmtime_r(&now, &tmv);
	char clk[16];
	if (g_ui.clock_12h) {
		int h12 = tmv.tm_hour % 12;
		if (h12 == 0) h12 = 12;
		snprintf(clk, sizeof(clk), "%d:%02d %s", h12, tmv.tm_min,
		         (tmv.tm_hour >= 12) ? "PM" : "AM");
	} else {
		snprintf(clk, sizeof(clk), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
	}
	int cw = fb_measure_text(UI_FONT_BADGE, clk);
	rx -= (cw + 12);
	fb_draw_text(UI_FONT_BADGE, rx, 19, clk, pal->txt_dim);

	if (show_ram && ram_used_mb > 0) {
		char rstr[32];
		snprintf(rstr, sizeof(rstr), "RAM %dM", ram_used_mb);
		int rw = fb_measure_text(UI_FONT_BADGE, rstr) + 16;
		rx -= (rw + 10);
		fb_draw_rounded_box(rx, 14, rw, 26, 10, pal->pill_bg, true, pal->border, 1);
		fb_draw_text(UI_FONT_BADGE, rx + 8, 19, rstr, pal->acc_soft);
	}

	int tx = 18;
	if (g_ui.icon_rgba) {
		fb_draw_icon(16, (54 - g_ui.icon_h) / 2);
		tx = 16 + g_ui.icon_w + 10;
	}
	int end_x = fb_draw_text(UI_FONT_TITLE, tx, 13, title, pal->txt);
	int sub_max = rx - (end_x + 18);
	if (subtitle && subtitle[0] != '\0' && sub_max > 28)
		fb_draw_text_ellipsis(UI_FONT_SUB, end_x + 10, 21, sub_max, subtitle, pal->acc_soft);
}

static void fb_draw_bottom_bar_bg(const ui_palette_t *pal)
{
	fb_fill_rect(0, g_ui.h - 42, g_ui.w, 42, pal->bar_bg);
	fb_fill_rect(0, g_ui.h - 42, g_ui.w, 1, pal->border);
}

static void fb_draw_menu_row(int y, int row_h, bool selected,
                             const char *title, const char *sub,
                             const char *badge, int badge_tone, /* 0=dim, 1=accent, 2=green, 3=red */
                             bool gold_star, const ui_palette_t *pal)
{
	if (selected) {
		fb_draw_rounded_box(14, y, g_ui.w - 28, row_h, 10, pal->row_hov, true, pal->accent, 2);
		fb_draw_rounded_box(14, y + 7, 5, row_h - 14, 2, pal->acc_soft, true, 0, 0);
	}

	int right_limit = g_ui.w - 28;
	if (badge && badge[0] != '\0') {
		int bw = fb_measure_text(UI_FONT_BADGE, badge) + 18;
		if (bw < 40) bw = 40;
		int bx = g_ui.w - 26 - bw;
		uint32_t bfill = selected ? pal->pill_hov : pal->pill_bg;
		uint32_t bbor  = selected ? pal->accent : pal->border;
		uint32_t btxt  = pal->txt_dim;
		if (badge_tone == 2) btxt = pal->green;
		else if (badge_tone == 3) btxt = pal->red;
		else if (selected) btxt = pal->txt;
		else if (badge_tone == 1) btxt = pal->acc_soft;

		int ph = 26;
		fb_draw_rounded_box(bx, y + (row_h - ph) / 2, bw, ph, 10, bfill, true, bbor, 1);
		int btx = bx + (bw - fb_measure_text(UI_FONT_BADGE, badge)) / 2;
		int bty = y + (row_h - g_ui.fonts[UI_FONT_BADGE].px_size) / 2 - 1;
		fb_draw_text(UI_FONT_BADGE, btx, bty, badge, btxt);
		right_limit = bx - 12;
	}

	int tx = 30;
	if (gold_star) {
		fb_draw_star(tx + 7, y + row_h / 2, 8.5f, 3.6f, pal->gold);
		tx += 22;
	}

	ui_font_id_t tf = (selected || gold_star) ? UI_FONT_ITEM_B : UI_FONT_ITEM;
	uint32_t tcol = (gold_star && !selected) ? pal->gold : pal->txt;
	int ty = y + (row_h - g_ui.fonts[tf].px_size) / 2 - 1;

	if (sub && sub[0] != '\0') {
		int tw = fb_measure_text(tf, title);
		int avail_title = right_limit - tx;
		if (tw + 14 > avail_title) {
			fb_draw_text_ellipsis(tf, tx, ty, avail_title, title, tcol);
		} else {
			int end_t = fb_draw_text(tf, tx, ty, title, tcol);
			int sx = end_t + 12;
			int avail_sub = right_limit - sx;
			if (avail_sub > 24) {
				uint32_t scol = selected ? ui_rgb(235, 224, 255) : pal->txt_dim;
				int sy = y + (row_h - g_ui.fonts[UI_FONT_SUB].px_size) / 2;
				fb_draw_text_ellipsis(UI_FONT_SUB, sx, sy, avail_sub, sub, scol);
			}
		}
	} else {
		fb_draw_text_ellipsis(tf, tx, ty, right_limit - tx, title, tcol);
	}
}

static void fb_draw_tagged_menu_row(int y, int row_h, bool selected,
                                    const char *tag, uint32_t tag_bg, uint32_t tag_fg,
                                    bool tag_star,
                                    const char *title, const char *sub,
                                    const char *badge, int badge_tone,
                                    const ui_palette_t *pal)
{
	if (selected) {
		fb_draw_rounded_box(14, y, g_ui.w - 28, row_h, 10, pal->row_hov, true, pal->accent, 2);
		fb_draw_rounded_box(14, y + 7, 5, row_h - 14, 2, pal->acc_soft, true, 0, 0);
	}

	int right_limit = g_ui.w - 28;
	if (badge && badge[0] != '\0') {
		int bw = fb_measure_text(UI_FONT_BADGE, badge) + 18;
		if (bw < 40) bw = 40;
		int bx = g_ui.w - 26 - bw;
		uint32_t bfill = selected ? pal->pill_hov : pal->pill_bg;
		uint32_t bbor  = selected ? pal->accent : pal->border;
		uint32_t btxt  = pal->txt_dim;
		if (badge_tone == 2) btxt = pal->green;
		else if (badge_tone == 3) btxt = pal->red;
		else if (selected) btxt = pal->txt;
		else if (badge_tone == 1) btxt = pal->acc_soft;

		int ph = 26;
		fb_draw_rounded_box(bx, y + (row_h - ph) / 2, bw, ph, 10, bfill, true, bbor, 1);
		int btx = bx + (bw - fb_measure_text(UI_FONT_BADGE, badge)) / 2;
		int bty = y + (row_h - g_ui.fonts[UI_FONT_BADGE].px_size) / 2 - 1;
		fb_draw_text(UI_FONT_BADGE, btx, bty, badge, btxt);
		right_limit = bx - 12;
	}

	/* Crisp uniform-width console tag pill on the left (x=28..84) */
	int tag_x = 28, tag_w = 56, tag_h = 26;
	int tag_y = y + (row_h - tag_h) / 2;
	fb_draw_rounded_box(tag_x, tag_y, tag_w, tag_h, 7, tag_bg, true, tag_fg, 1);
	if (tag_star) {
		fb_draw_star(tag_x + tag_w / 2, tag_y + tag_h / 2, 8.0f, 3.4f, tag_fg);
	} else if (tag && tag[0] != '\0') {
		int tw_tag = fb_measure_text(UI_FONT_BADGE, tag);
		int ttx = tag_x + (tag_w - tw_tag) / 2;
		int tty = tag_y + (tag_h - g_ui.fonts[UI_FONT_BADGE].px_size) / 2 - 1;
		fb_draw_text(UI_FONT_BADGE, ttx, tty, tag, tag_fg);
	}

	int tx = tag_x + tag_w + 14;
	ui_font_id_t tf = (selected || tag_star) ? UI_FONT_ITEM_B : UI_FONT_ITEM;
	uint32_t tcol = (tag_star && !selected) ? pal->gold : pal->txt;
	int ty = y + (row_h - g_ui.fonts[tf].px_size) / 2 - 1;

	if (sub && sub[0] != '\0') {
		int tw = fb_measure_text(tf, title);
		int avail_title = right_limit - tx;
		if (tw + 14 > avail_title) {
			fb_draw_text_ellipsis(tf, tx, ty, avail_title, title, tcol);
		} else {
			int end_t = fb_draw_text(tf, tx, ty, title, tcol);
			int sx = end_t + 12;
			int avail_sub = right_limit - sx;
			if (avail_sub > 24) {
				uint32_t scol = selected ? ui_rgb(235, 224, 255) : pal->txt_dim;
				int sy = y + (row_h - g_ui.fonts[UI_FONT_SUB].px_size) / 2;
				fb_draw_text_ellipsis(UI_FONT_SUB, sx, sy, avail_sub, sub, scol);
			}
		}
	} else {
		fb_draw_text_ellipsis(tf, tx, ty, right_limit - tx, title, tcol);
	}
}

static void fb_ui_draw_osd_if_active(void)
{
	if (g_ui.osd_kind == 0)
		return;
	if (fb_ui_now_ms() >= g_ui.osd_until_ms) {
		g_ui.osd_kind = 0;
		return;
	}
	ui_palette_t pal = ui_palette_for_theme(g_ui.osd_theme);
	uint32_t col = pal.accent;
	const char *title = (g_ui.osd_kind == 2) ? "Brightness" : "Volume";

	int ow = 300, oh = 56;
	int ox = (g_ui.w - ow) / 2;
	int oy = 64;

	/* Subtle outer shadow + sleek rounded glowing pill card */
	fb_draw_rounded_box(ox - 2, oy - 2, ow + 4, oh + 4, 14, ui_rgb(0, 0, 0), true, 0, 0);
	fb_draw_rounded_box(ox, oy, ow, oh, 12, ui_rgb(16, 14, 26), true, col, 2);

	fb_draw_text(UI_FONT_BADGE, ox + 16, oy + 10, title, pal.txt);
	char pstr[16];
	snprintf(pstr, sizeof(pstr), "%d%%", g_ui.osd_pct);
	int pw = fb_measure_text(UI_FONT_BADGE, pstr);
	fb_draw_text(UI_FONT_BADGE, ox + ow - 16 - pw, oy + 10, pstr, col);

	int bx = ox + 16, by = oy + 34, bw = ow - 32, bh = 10;
	fb_draw_rounded_box(bx, by, bw, bh, 5, pal.pill_bg, true, pal.border, 1);
	int fw = ((bw - 4) * g_ui.osd_pct) / 100;
	if (fw > 0)
		fb_draw_rounded_box(bx + 2, by + 2, fw < 6 ? 6 : fw, bh - 4, 3, col, true, 0, 0);
}

#endif /* INDIGOS_FB_UI_H */
