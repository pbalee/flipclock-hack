#include "flipclock.h"
#include "namedays.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *HU_MONTHS[12] = {
    "január", "február", "március", "április", "május", "június",
    "július", "augusztus", "szeptember", "október", "november", "december",
};
static const char *HU_DAYS[7] = {
    "vasárnap", "hétfő", "kedd", "szerda", "csütörtök", "péntek", "szombat",
};
static const char *HU_DAYS_CAP[7] = {
    "Vasárnap", "Hétfő", "Kedd", "Szerda", "Csütörtök", "Péntek", "Szombat",
};

static bool is_leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

const char *nameday_for(const struct tm *t)
{
    int month = t->tm_mon + 1;
    int day = t->tm_mday;
    if (is_leap(t->tm_year + 1900) && month == 2 && day >= 24) {
        if (day == 24) return "Szökőnap";
        day -= 1;
    }
    const char *n = NAMEDAYS[month - 1][day - 1];
    return n ? n : "";
}

/* ------------------------------------------------------------------ Kártyák */

typedef struct {
    char shown[8];
    char prev[8];
    double start;
    bool anim;
} flip_state;

static flip_state flips[3];
static const double FLIP_TIME = 0.65;

static void flip_set(flip_state *f, const char *value, double t)
{
    if (f->shown[0] == 0) {
        snprintf(f->shown, sizeof f->shown, "%s", value);
        snprintf(f->prev, sizeof f->prev, "%s", value);
        return;
    }
    if (strcmp(f->shown, value) != 0) {
        snprintf(f->prev, sizeof f->prev, "%s", f->shown);
        snprintf(f->shown, sizeof f->shown, "%s", value);
        f->start = t;
        f->anim = true;
    }
}

static void select_font(cairo_t *cr, bool bold)
{
    cairo_select_font_face(cr, opt.font, CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
}

/* Fél kártya kirajzolása; scale_y < 1 a lapozó fülnél (a csuklópont körül). */
static void card_half(cairo_t *cr, double x, double y, double w, double h,
                      bool top, const char *text, double font_size,
                      double scale_y, double shade, double visible)
{
    double hinge = fmax(1.0, h * 0.012);
    double half = (h - hinge) / 2;
    double r = w * 0.06;
    double hy = top ? y : y + h - half;
    double pivot = top ? y + half : hy;

    if (scale_y < 0.002 || visible < 0.001) return;

    cairo_save(cr);
    cairo_translate(cr, 0, pivot);
    cairo_scale(cr, 1, scale_y);
    cairo_translate(cr, 0, -pivot);

    /* Csak a csuklóponttól távolabbi, `visible` arányú sáv látszik (a fül alatti rész nem). */
    if (visible < 1) {
        if (top) cairo_rectangle(cr, x, hy, w, half * visible);
        else cairo_rectangle(cr, x, hy + half * (1 - visible), w, half * visible);
        cairo_clip(cr);
    }
    if (top)
        rounded_rect(cr, x, hy, w, half, r, r, 0, 0);
    else
        rounded_rect(cr, x, hy, w, half, 0, 0, r, r);
    cairo_clip_preserve(cr);

    cairo_pattern_t *g = cairo_pattern_create_linear(0, hy, 0, hy + half);
    rgb c = opt.card;
    double a = opt.card_alpha;
    if (top) {
        cairo_pattern_add_color_stop_rgba(g, 0, c.r + (1 - c.r) * 0.07, c.g + (1 - c.g) * 0.07, c.b + (1 - c.b) * 0.07, a);
        cairo_pattern_add_color_stop_rgba(g, 1, c.r, c.g, c.b, a);
    } else {
        cairo_pattern_add_color_stop_rgba(g, 0, c.r, c.g, c.b, a);
        cairo_pattern_add_color_stop_rgba(g, 1, c.r * 0.88, c.g * 0.88, c.b * 0.88, a);
    }
    cairo_set_source(cr, g);
    cairo_fill(cr);
    cairo_pattern_destroy(g);

    /* Számjegyek: vízszintesen a szöveg, függőlegesen a "0" szerint középre. */
    select_font(cr, opt.bold);
    cairo_set_font_size(cr, font_size);
    cairo_text_extents_t te, zero;
    cairo_text_extents(cr, text, &te);
    cairo_text_extents(cr, "0", &zero);
    double tx = x + w / 2 - (te.width / 2 + te.x_bearing);
    double ty = y + h / 2 - (zero.height / 2 + zero.y_bearing);
    set_rgb(cr, opt.digit, 1);
    cairo_move_to(cr, tx, ty);
    cairo_show_text(cr, text);

    if (shade > 0) {
        cairo_set_source_rgba(cr, 0, 0, 0, fmin(0.5, shade * 0.5));
        cairo_paint(cr);
    }
    cairo_restore(cr);
}

static double ease(double p)
{
    return p < 0.5 ? 2 * p * p : 1 - pow(-2 * p + 2, 2) / 2;
}

static void flip_card(cairo_t *cr, flip_state *f, double x, double y, double w, double h, double t)
{
    cairo_save(cr);
    select_font(cr, opt.bold);
    cairo_set_font_size(cr, 100);
    cairo_text_extents_t te;
    cairo_text_extents(cr, "00", &te);
    double fs = fmin(h * 0.78, 100 * (w * 0.84) / fmax(1, te.x_advance));
    cairo_restore(cr);

    double p = 1;
    if (f->anim) {
        p = (t - f->start) / FLIP_TIME;
        if (p >= 1) {
            p = 1;
            f->anim = false;
        }
        p = ease(fmax(0, p));
    }

    /* Az álló felek fül alatti részét nem rajzoljuk ki (áttetsző kártyáknál ne látsszon át). */
    double top_vis = p < 0.5 ? 1 - cos(p * M_PI) : 1;
    double bot_vis = (p >= 0.5 && p < 1) ? 1 - cos((1 - p) * M_PI) : 1;
    card_half(cr, x, y, w, h, true, f->shown, fs, 1, 0, top_vis);
    card_half(cr, x, y, w, h, false, p < 1 ? f->prev : f->shown, fs, 1, 0, bot_vis);
    if (p < 0.5)
        card_half(cr, x, y, w, h, true, f->prev, fs, cos(p * M_PI), p, 1);
    else if (p < 1)
        card_half(cr, x, y, w, h, false, f->shown, fs, cos((1 - p) * M_PI), 1 - p, 1);
}

/* ------------------------------------------------------------------ Szöveg */

/* Egysoros szöveg, a betűméret úgy, hogy beférjen (maxw × maxh). Visszaadja a szélességet. */
static double fit_font(cairo_t *cr, const char *s, double maxw, double maxh, bool bold)
{
    select_font(cr, bold);
    cairo_set_font_size(cr, 100);
    cairo_text_extents_t te;
    cairo_text_extents(cr, s, &te);
    double size = maxh * 0.82;
    if (te.x_advance > 0) size = fmin(size, 100 * maxw / te.x_advance);
    cairo_set_font_size(cr, size);
    cairo_text_extents(cr, s, &te);
    return te.x_advance;
}

/* align: 0 = bal, 1 = közép, 2 = jobb. A (x, y) a doboz bal felső sarka. */
static void draw_text_box(cairo_t *cr, const char *s, double x, double y, double w, double h,
                          bool bold, int align, rgb color)
{
    double tw = fit_font(cr, s, w, h, bold);
    cairo_font_extents_t fe;
    cairo_font_extents(cr, &fe);
    double tx = align == 0 ? x : align == 1 ? x + (w - tw) / 2 : x + w - tw;
    double ty = y + h / 2 + (fe.ascent - fe.descent) / 2;
    double sh = fmax(1, fe.height * 0.05);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.6);
    cairo_move_to(cr, tx + sh * 0.3, ty + sh);
    cairo_show_text(cr, s);
    set_rgb(cr, color, 1);
    cairo_move_to(cr, tx, ty);
    cairo_show_text(cr, s);
}

static void date_long(char *buf, size_t n, const struct tm *now)
{
    snprintf(buf, n, "%d. %s %d., %s%s", now->tm_year + 1900, HU_MONTHS[now->tm_mon],
             now->tm_mday, HU_DAYS[now->tm_wday],
             opt.use24h ? "" : (now->tm_hour < 12 ? " · de." : " · du."));
}

/* ------------------------------------------------------------------ Információs sáv */

static void info_panel(cairo_t *cr, double x, double y, double w, double h,
                       const struct tm *now, const weather_t *wt, const char *nameday)
{
    const rgb white = opt.text;
    char bottom[256] = "";
    if (opt.show_date) {
        snprintf(bottom, sizeof bottom, "%s, %s %d.%s", HU_DAYS_CAP[now->tm_wday],
                 HU_MONTHS[now->tm_mon], now->tm_mday,
                 opt.use24h ? "" : (now->tm_hour < 12 ? " (de.)" : " (du.)"));
    }
    if (nameday && *nameday) {
        size_t l = strlen(bottom);
        snprintf(bottom + l, sizeof bottom - l, "%sNévnap: %s", l ? "   ·   " : "", nameday);
    }

    cairo_save(cr);
    rounded_rect(cr, x, y, w, h, h * 0.14, h * 0.14, h * 0.14, h * 0.14);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.3);
    cairo_fill(cr);

    double px = x + h * 0.1, pw = w - h * 0.2;
    double py = y + h * 0.06, ph = h - h * 0.12;

    if (wt) {
        double rowh = bottom[0] ? ph * 0.7 : ph;
        double icon = rowh;
        double colw = (pw - icon) / 2;

        /* Bal: település, leírás */
        char desc[64];
        snprintf(desc, sizeof desc, "%s", weather_desc(wt->code));
        if (desc[0] >= 'a' && desc[0] <= 'z') desc[0] -= 32;
        draw_text_box(cr, opt.city, px, py + rowh * 0.06, colw, rowh * 0.46, true, 0, white);
        draw_text_box(cr, desc, px, py + rowh * 0.56, colw, rowh * 0.34, false, 0, white);

        /* Ikon */
        weather_icon(cr, px + colw, py, icon, wt->code, wt->is_day);

        /* Jobb: hőfok, max/min */
        char temp[16], mx[24], mn[24];
        snprintf(temp, sizeof temp, "%.0f°", wt->temp);
        bool range = !isnan(wt->tmax) && !isnan(wt->tmin);
        double rx = px + colw + icon;
        if (range) {
            snprintf(mx, sizeof mx, "max %.0f°", wt->tmax);
            snprintf(mn, sizeof mn, "min %.0f°", wt->tmin);
            double tw = colw * 0.5;
            draw_text_box(cr, temp, rx, py + rowh * 0.08, tw, rowh * 0.84, true, 2, white);
            double gx = rx + tw + rowh * 0.08;
            double gw = colw - tw - rowh * 0.08;
            draw_text_box(cr, mx, gx, py + rowh * 0.18, gw, rowh * 0.32, false, 0, white);
            draw_text_box(cr, mn, gx, py + rowh * 0.52, gw, rowh * 0.32, false, 0, white);
        } else {
            draw_text_box(cr, temp, rx, py + rowh * 0.08, colw, rowh * 0.84, true, 2, white);
        }
        if (bottom[0])
            draw_text_box(cr, bottom, px, py + rowh, pw, ph - rowh, false, 1, white);
    } else if (bottom[0]) {
        draw_text_box(cr, bottom, px, py + ph * 0.25, pw, ph * 0.5, false, 1, white);
    }
    cairo_restore(cr);
}

/* ------------------------------------------------------------------ Képkocka */

static double shift_x, shift_y, target_x, target_y;
static int last_minute = -1;
static int fireworks_year = -1;

void render_frame(cairo_t *cr, int w, int h, double t, double dt, const struct tm *now)
{
    /* Szilveszter éjfél */
    if (opt.fireworks && now->tm_yday == 0 && now->tm_hour == 0 && now->tm_min == 0 &&
        fireworks_year != now->tm_year) {
        fireworks_year = now->tm_year;
        fw_start(60);
    }

    /* Beégés elleni elmozdítás percenként */
    if (now->tm_min != last_minute) {
        last_minute = now->tm_min;
        double m = fmin(w, h) * 0.012;
        target_x = opt.burnin ? (rand() / (double)RAND_MAX * 2 - 1) * m : 0;
        target_y = opt.burnin ? (rand() / (double)RAND_MAX * 2 - 1) * m : 0;
    }
    double k = fmin(1, dt / 3.0);
    shift_x += (target_x - shift_x) * k;
    shift_y += (target_y - shift_y) * k;

    bg_draw(cr, w, h, t, now);

    char hh[8], mm[8], ss[8];
    int hour = now->tm_hour;
    if (opt.use24h) snprintf(hh, sizeof hh, "%02d", hour);
    else snprintf(hh, sizeof hh, "%d", hour % 12 == 0 ? 12 : hour % 12);
    snprintf(mm, sizeof mm, "%02d", now->tm_min);
    snprintf(ss, sizeof ss, "%02d", now->tm_sec);
    flip_set(&flips[0], hh, t);
    flip_set(&flips[1], mm, t);
    flip_set(&flips[2], ss, t);

    weather_t wt;
    bool have_weather = opt.weather && opt.city[0] && weather_get(&wt);
    const char *nd = opt.nameday ? nameday_for(now) : NULL;
    bool panel = have_weather || (nd && *nd);

    cairo_save(cr);
    cairo_translate(cr, shift_x, shift_y);

    double margin = fmin(w, h) * 0.04;
    double aw = w - 2 * margin, ah = h - 2 * margin;
    bool landscape = w > h;
    bool sec = opt.seconds;
    double secs = 0.45;

    if (landscape) {
        double ratio = 0.82;
        double gap = aw * 0.03;
        double units = sec ? 2 + secs : 2;
        double cw = (aw * 0.94 - gap * (sec ? 2 : 1)) / units;
        double ch = cw * ratio;
        double maxh = ah * (panel ? 0.6 : opt.show_date ? 0.72 : 0.9);
        if (ch > maxh) {
            ch = maxh;
            cw = ch / ratio;
        }
        double roww = cw * units + gap * (sec ? 2 : 1);
        double panelh = panel ? fmin(ch * 0.45, ah * 0.3) : opt.show_date ? fmin(ch * 0.14, aw / 18) : 0;
        double spacing = ch * 0.07;
        double total = ch + (panelh > 0 ? spacing + panelh : 0);
        double x0 = margin + (aw - roww) / 2;
        double y0 = margin + (ah - total) / 2;

        flip_card(cr, &flips[0], x0, y0, cw, ch, t);
        flip_card(cr, &flips[1], x0 + cw + gap, y0, cw, ch, t);
        if (sec) flip_card(cr, &flips[2], x0 + 2 * (cw + gap), y0 + ch * (1 - secs), cw * secs, ch * secs, t);

        double py = y0 + ch + spacing;
        if (panel) {
            info_panel(cr, x0, py, roww, panelh, now, have_weather ? &wt : NULL, nd);
        } else if (opt.show_date) {
            char buf[128];
            date_long(buf, sizeof buf, now);
            draw_text_box(cr, buf, x0, py, roww, panelh, false, 1, opt.text);
        }
    } else {
        double ratio = 0.72;
        double gap = ah * 0.025;
        double rows = sec ? 2 + secs : 2;
        double cw = aw * 0.84;
        double ch = cw * ratio;
        double avail = ah * (panel ? 0.7 : opt.show_date ? 0.8 : 0.92) - gap * (sec ? 2 : 1);
        if (ch * rows > avail) {
            ch = avail / rows;
            cw = ch / ratio;
        }
        double panelh = panel ? fmin(ch * 0.6, aw * 0.36) : opt.show_date ? fmin(ch * 0.16, aw / 16) : 0;
        double total = ch * rows + gap * (sec ? 2 : 1) + (panelh > 0 ? gap + panelh : 0);
        double x0 = margin + (aw - cw) / 2;
        double y = margin + (ah - total) / 2;

        flip_card(cr, &flips[0], x0, y, cw, ch, t);
        y += ch + gap;
        flip_card(cr, &flips[1], x0, y, cw, ch, t);
        y += ch + gap;
        if (sec) {
            flip_card(cr, &flips[2], x0 + (cw - cw * secs) / 2, y, cw * secs, ch * secs, t);
            y += ch * secs + gap;
        }
        if (panel) {
            double pw = aw * 0.98;
            info_panel(cr, margin + (aw - pw) / 2, y, pw, panelh, now, have_weather ? &wt : NULL, nd);
        } else if (opt.show_date) {
            char buf[128];
            date_long(buf, sizeof buf, now);
            draw_text_box(cr, buf, margin, y, aw, panelh, false, 1, opt.text);
        }
    }
    cairo_restore(cr);

    if (fw_active()) {
        fw_update(dt, w, h);
        fw_draw(cr);
        const rgb gold = { 1.0, 0.88, 0.51 };
        draw_text_box(cr, "Boldog új évet!", w * 0.25, h * 0.005, w * 0.5, h * 0.065, true, 1, gold);
    }
}
