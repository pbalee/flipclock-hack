#include "flipclock.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------ Segédek */

typedef struct {
    double r, g, b;
} col;

#define C(hex) ((col){ (((hex) >> 16) & 255) / 255.0, (((hex) >> 8) & 255) / 255.0, ((hex) & 255) / 255.0 })

static void vgradient(cairo_t *cr, int h, const col *stops, int n)
{
    cairo_pattern_t *p = cairo_pattern_create_linear(0, 0, 0, h);
    for (int i = 0; i < n; i++)
        cairo_pattern_add_color_stop_rgb(p, n == 1 ? 0 : (double)i / (n - 1), stops[i].r, stops[i].g, stops[i].b);
    cairo_set_source(cr, p);
    cairo_paint(cr);
    cairo_pattern_destroy(p);
}

static void glow(cairo_t *cr, double x, double y, double r, col c, double a)
{
    cairo_pattern_t *p = cairo_pattern_create_radial(x, y, 0, x, y, r);
    cairo_pattern_add_color_stop_rgba(p, 0, c.r, c.g, c.b, a);
    cairo_pattern_add_color_stop_rgba(p, 1, c.r, c.g, c.b, 0);
    cairo_set_source(cr, p);
    cairo_arc(cr, x, y, r, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(p);
}

static void dot(cairo_t *cr, double x, double y, double r, col c, double a)
{
    cairo_set_source_rgba(cr, c.r, c.g, c.b, a);
    cairo_arc(cr, x, y, r, 0, 2 * M_PI);
    cairo_fill(cr);
}

/* Elem-tulajdonságok determinisztikusan: i. elem k. jellemzője. */
#define H(seed, i, k) hash01((seed), (unsigned)(i) * 8u + (k))

static double fmod1(double v, double m)
{
    double r = fmod(v, m);
    return r < 0 ? r + m : r;
}

/* Képpont-egység: a képernyő kisebbik méretéhez igazítva (kb. "dp"). */
static double unit(int w, int h) { return fmin(w, h) / 400.0; }

/* ------------------------------------------------------------------ Fénykép */

static cairo_surface_t *photo;
static char photo_loaded[1024];

static void draw_photo(cairo_t *cr, int w, int h)
{
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_paint(cr);
    if (strcmp(photo_loaded, opt.photo) != 0) {
        if (photo) cairo_surface_destroy(photo);
        photo = NULL;
        snprintf(photo_loaded, sizeof photo_loaded, "%s", opt.photo);
        if (opt.photo[0]) {
            photo = cairo_image_surface_create_from_png(opt.photo);
            if (cairo_surface_status(photo) != CAIRO_STATUS_SUCCESS) {
                fprintf(stderr, "flipclock: a kép nem tölthető be (csak PNG): %s\n", opt.photo);
                cairo_surface_destroy(photo);
                photo = NULL;
            }
        }
    }
    if (photo) {
        int pw = cairo_image_surface_get_width(photo);
        int ph = cairo_image_surface_get_height(photo);
        double s = fmax((double)w / pw, (double)h / ph);
        cairo_save(cr);
        cairo_translate(cr, (w - pw * s) / 2, (h - ph * s) / 2);
        cairo_scale(cr, s, s);
        cairo_set_source_surface(cr, photo, 0, 0);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
        cairo_paint(cr);
        cairo_restore(cr);
    }
    cairo_set_source_rgba(cr, 0, 0, 0, fmin(0.9, fmax(0, opt.photo_dim)));
    cairo_paint(cr);
}

void bg_free(void)
{
    if (photo) cairo_surface_destroy(photo);
    photo = NULL;
}

/* ------------------------------------------------------------------ Klasszikus animált */

static void stars(cairo_t *cr, int w, int h, double t, const col *sky, int nsky)
{
    double u = unit(w, h);
    vgradient(cr, h, sky, nsky);
    for (int i = 0; i < 180; i++) {
        double tw = (sin(t * (0.5 + H(42, i, 3) * 2) + H(42, i, 4) * 6.283) + 1) / 2;
        dot(cr, H(42, i, 0) * w, H(42, i, 1) * h, (0.6 + H(42, i, 2) * 1.6) * u, C(0xFFFFFF), 0.2 + 0.8 * tw);
    }
}

static col hsv(double hh, double s, double v)
{
    hh = fmod1(hh, 360) / 60;
    int i = (int)hh;
    double f = hh - i, p = v * (1 - s), q = v * (1 - s * f), r = v * (1 - s * (1 - f));
    switch (i) {
    case 0: return (col){ v, r, p };
    case 1: return (col){ q, v, p };
    case 2: return (col){ p, v, r };
    case 3: return (col){ p, q, v };
    case 4: return (col){ r, p, v };
    default: return (col){ v, p, q };
    }
}

static void aurora(cairo_t *cr, int w, int h, double t)
{
    double base = fmod(t * 4, 360);
    col sky[3] = { hsv(base, 0.6, 0.12), hsv(base + 60, 0.7, 0.30), hsv(base + 140, 0.6, 0.18) };
    vgradient(cr, h, sky, 3);
    for (int i = 0; i < 5; i++) {
        double cx = (H(3, i, 0) + 0.25 * sin(t * 0.05 * (1 + H(3, i, 3)) + H(3, i, 4) * 6.28)) * w;
        double cy = (H(3, i, 1) + 0.2 * sin(t * 0.04 * (1 + H(3, i, 2)) + H(3, i, 4) * 12.5)) * h;
        double r = (0.35 + H(3, i, 2) * 0.35) * fmax(w, h);
        glow(cr, cx, cy, r, hsv(base + i * 50, 0.8, 0.8), 0.35);
    }
}

static void bubbles(cairo_t *cr, int w, int h, double t)
{
    double u = unit(w, h);
    col sky[3] = { C(0x12002B), C(0x2A0845), C(0x3D1A5B) };
    vgradient(cr, h, sky, 3);
    col pal[5] = { C(0x80D8FF), C(0xB388FF), C(0x84FFFF), C(0xFF80AB), C(0xA7FFEB) };
    for (int i = 0; i < 28; i++) {
        double y = 1.15 - fmod1(H(11, i, 1) + t * (0.015 + H(11, i, 3) * 0.03), 1.3);
        double x = H(11, i, 0) + 0.04 * sin(t * 0.3 + H(11, i, 4) * 6.28);
        double r = (12 + H(11, i, 2) * 48) * u;
        glow(cr, x * w, y * h, r, pal[i % 5], 0.35);
    }
}

/* ------------------------------------------------------------------ Évszakos jelenetek */

typedef enum { SH_FLAKE, SH_PETAL, SH_LEAF } shape;

static void falling(cairo_t *cr, int w, int h, double t, unsigned seed, int n, const col *items, int ni,
                    shape sh, double minfall, double maxfall, double sway)
{
    double u = unit(w, h);
    for (int i = 0; i < n; i++) {
        double sp = H(seed, i, 3);
        double y = fmod1(H(seed, i, 1) + t * (minfall + sp * (maxfall - minfall)), 1.1) - 0.05;
        double x = H(seed, i, 0) * w + sin(t * (0.3 + sp * 0.7) + H(seed, i, 4) * 6.28) * sway * u;
        double sz = H(seed, i, 2);
        col c = items[(int)(H(seed, i, 5) * ni) % ni];
        if (sh == SH_FLAKE) {
            dot(cr, x, y * h, (1.2 + sz * 2.8) * u, c, 0.5 + sz * 0.45);
            continue;
        }
        double ww = (sh == SH_PETAL ? 6 + sz * 6 : 9 + sz * 9) * u;
        double rot = (t * (sh == SH_PETAL ? 30 + sp * 60 : 40 + sp * 80) + H(seed, i, 4) * 360) * M_PI / 180;
        cairo_save(cr);
        cairo_translate(cr, x, y * h);
        cairo_rotate(cr, rot);
        if (sh == SH_PETAL) {
            cairo_scale(cr, ww / 2, ww / 4);
            cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI);
            cairo_restore(cr);
            cairo_set_source_rgba(cr, c.r, c.g, c.b, 0.85);
            cairo_fill(cr);
        } else {
            cairo_set_source_rgba(cr, c.r, c.g, c.b, 0.9);
            cairo_move_to(cr, -ww / 2, 0);
            cairo_curve_to(cr, -ww / 4, -ww * 0.35, ww / 4, -ww * 0.35, ww / 2, 0);
            cairo_curve_to(cr, ww / 4, ww * 0.35, -ww / 4, ww * 0.35, -ww / 2, 0);
            cairo_fill(cr);
            cairo_set_source_rgba(cr, 0, 0, 0, 0.25);
            cairo_set_line_width(cr, u);
            cairo_move_to(cr, -ww / 2, 0);
            cairo_line_to(cr, ww / 2, 0);
            cairo_stroke(cr);
            cairo_restore(cr);
        }
    }
}

static void rain(cairo_t *cr, int w, int h, double t, const col *sky, col drop)
{
    double u = unit(w, h);
    vgradient(cr, h, sky, 3);
    double len = h * 0.045, slant = w * 0.012;
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    for (int i = 0; i < 110; i++) {
        double sz = H(21, i, 2);
        double y = (fmod1(H(21, i, 1) + t * (0.55 + H(21, i, 3) * 0.5), 1.1) - 0.05) * h;
        double x = H(21, i, 0) * w;
        cairo_set_source_rgba(cr, drop.r, drop.g, drop.b, 0.18 + sz * 0.3);
        cairo_set_line_width(cr, (0.8 + sz * 1.2) * u);
        cairo_move_to(cr, x, y);
        cairo_line_to(cr, x - slant, y + len * (0.6 + sz * 0.6));
        cairo_stroke(cr);
    }
}

static void fireflies(cairo_t *cr, int w, int h, double t)
{
    double u = unit(w, h);
    col sky[3] = { C(0x020B10), C(0x0B2A24), C(0x16402F) };
    col pal[3] = { C(0xE6FF7A), C(0xFFF59D), C(0xB2FF59) };
    vgradient(cr, h, sky, 3);
    for (int i = 0; i < 40; i++) {
        double ph = H(31, i, 4) * 6.28;
        double x = (H(31, i, 0) + 0.06 * sin(t * (0.08 + H(31, i, 3) * 0.12) + ph)) * w;
        double y = (0.25 + H(31, i, 1) * 0.75 + 0.05 * sin(t * (0.07 + H(31, i, 2) * 0.1) + ph * 1.7)) * h;
        double b = pow(fmax(0, sin(t * (0.6 + H(31, i, 3)) + ph)), 3);
        if (b < 0.02) continue;
        col c = pal[i % 3];
        glow(cr, x, y, (10 + H(31, i, 2) * 10) * u, c, 0.55 * b);
        dot(cr, x, y, 1.8 * u, c, b);
    }
}

static void sunset(cairo_t *cr, int w, int h, double t)
{
    col sky[4] = { C(0x2E1A47), C(0x8E3B6B), C(0xF2734B), C(0xFFC66B) };
    vgradient(cr, h, sky, 4);
    double sx = w * 0.5, sy = h * 0.78;
    double r = fmin(w, h) * 0.22 * (1 + 0.04 * sin(t * 0.4));
    glow(cr, sx, sy, r * 2.6, C(0xFFE0A0), 0.67);
    cairo_pattern_t *p = cairo_pattern_create_radial(sx, sy, 0, sx, sy, r);
    cairo_pattern_add_color_stop_rgb(p, 0, 1.0, 0.95, 0.75);
    cairo_pattern_add_color_stop_rgb(p, 1, 1.0, 0.62, 0.31);
    cairo_set_source(cr, p);
    cairo_arc(cr, sx, sy, r, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(p);
    for (int i = 0; i < 6; i++) {
        double cw = w * (0.35 + H(41, i, 2) * 0.4);
        double ch = h * (0.025 + H(41, i, 2) * 0.03);
        double x = (fmod1(H(41, i, 0) + t * (0.004 + H(41, i, 3) * 0.006), 1.4) - 0.2) * w;
        double y = h * (0.35 + H(41, i, 1) * 0.5);
        cairo_set_source_rgba(cr, 0.23, 0.13, 0.31, 0.55);
        rounded_rect(cr, x - cw / 2, y, cw, ch, ch / 2, ch / 2, ch / 2, ch / 2);
        cairo_fill(cr);
    }
}

static void meteors(cairo_t *cr, int w, int h, double t)
{
    col sky[3] = { C(0x01020A), C(0x0A0F2E), C(0x1B1F4A) };
    stars(cr, w, h, t, sky, 3);
    double u = unit(w, h);
    for (int k = 0; k < 3; k++) {
        double period = 5 + k * 2.3;
        double tt = t + k * 1.7;
        double p = fmod1(tt, period) / period;
        if (p > 0.18) continue;
        unsigned seed = (unsigned)(tt / period) * 7u + (unsigned)k;
        double x0 = w * (0.2 + hash01(seed, 1) * 0.7), y0 = h * hash01(seed, 2) * 0.4;
        double dx = -w * 0.35, dy = h * 0.22;
        double q = p / 0.18;
        double hx = x0 + dx * q, hy = y0 + dy * q;
        double tx = hx - dx * 0.25, ty = hy - dy * 0.25;
        cairo_pattern_t *g = cairo_pattern_create_linear(tx, ty, hx, hy);
        cairo_pattern_add_color_stop_rgba(g, 0, 1, 1, 1, 0);
        cairo_pattern_add_color_stop_rgba(g, 1, 1, 1, 1, 1 - q);
        cairo_set_source(cr, g);
        cairo_set_line_width(cr, 2 * u);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        cairo_move_to(cr, tx, ty);
        cairo_line_to(cr, hx, hy);
        cairo_stroke(cr);
        cairo_pattern_destroy(g);
    }
}

static void winter_lights(cairo_t *cr, int w, int h, double t)
{
    double u = unit(w, h);
    col sky[3] = { C(0x050A1A), C(0x0C1A33), C(0x1A2D4F) };
    col pal[4] = { C(0xFF5252), C(0xFFD740), C(0x69F0AE), C(0xFFFFFF) };
    vgradient(cr, h, sky, 3);
    for (int i = 0; i < 70; i++) {
        double ph = H(51, i, 4) * 6.28;
        if (i % 2 == 0) {
            double x = (H(51, i, 0) + 0.03 * sin(t * 0.1 + ph)) * w;
            double y = fmod1(H(51, i, 1) - t * (0.004 + H(51, i, 3) * 0.008), 1.0) * h;
            glow(cr, x, y, (18 + H(51, i, 2) * 34) * u, pal[(i / 2) % 4], 0.18 + 0.14 * sin(t * (0.5 + H(51, i, 3)) + ph));
        } else {
            double y = fmod1(H(51, i, 1) + t * (0.02 + H(51, i, 3) * 0.03), 1.05);
            double x = H(51, i, 0) * w + sin(t * 0.5 + ph) * 12 * u;
            dot(cr, x, y * h, (1 + H(51, i, 2) * 2) * u, C(0xFFFFFF), 0.5 + H(51, i, 2) * 0.4);
        }
    }
}

/* ------------------------------------------------------------------ Hónap szerint */

static void scene_petals(cairo_t *cr, int w, int h, double t)
{
    col sky[3] = { C(0x9ED8DB), C(0xC9E4CA), C(0xF6D6E8) };
    col items[4] = { C(0xFFC1D9), C(0xFFFFFF), C(0xF8A5C2), C(0xFFE3EE) };
    vgradient(cr, h, sky, 3);
    falling(cr, w, h, t, 61, 45, items, 4, SH_PETAL, 0.02, 0.05, 40);
}

static void scene_leaves(cairo_t *cr, int w, int h, double t, bool early)
{
    col sky_e[3] = { C(0x6B8E6B), C(0xC9B458), C(0xE8C37A) };
    col it_e[4] = { C(0xE5C100), C(0xB5C342), C(0xE09B2D), C(0x9C7A3C) };
    col sky_l[3] = { C(0x3E2723), C(0x8D4A1F), C(0xD9822B) };
    col it_l[4] = { C(0xE65100), C(0xC62828), C(0xFFB300), C(0x8D6E63) };
    vgradient(cr, h, early ? sky_e : sky_l, 3);
    falling(cr, w, h, t, 71, 35, early ? it_e : it_l, 4, SH_LEAF, 0.025, 0.06, 55);
}

static void scene_snow(cairo_t *cr, int w, int h, double t, bool violet)
{
    col jan[3] = { C(0x0D1B2A), C(0x1B263B), C(0x415A77) };
    col feb[3] = { C(0x1A1033), C(0x3B2A5E), C(0x6A5A8E) };
    col items[2] = { C(0xFFFFFF), C(0xE3F2FD) };
    vgradient(cr, h, violet ? feb : jan, 3);
    falling(cr, w, h, t, 7, 140, items, 2, SH_FLAKE, 0.025, 0.085, 18);
}

static void monthly(cairo_t *cr, int w, int h, double t, int month)
{
    const col spring_rain[3] = { C(0x37474F), C(0x4E6E58), C(0x7A9E7E) };
    const col autumn_rain[3] = { C(0x263238), C(0x455A64), C(0x6D6A5F) };
    switch (month) {
    case 1: scene_snow(cr, w, h, t, false); break;
    case 2: scene_snow(cr, w, h, t, true); break;
    case 3: rain(cr, w, h, t, spring_rain, C(0xCFE8FF)); break;
    case 4: case 5: scene_petals(cr, w, h, t); break;
    case 6: fireflies(cr, w, h, t); break;
    case 7: sunset(cr, w, h, t); break;
    case 8: meteors(cr, w, h, t); break;
    case 9: scene_leaves(cr, w, h, t, true); break;
    case 10: scene_leaves(cr, w, h, t, false); break;
    case 11: rain(cr, w, h, t, autumn_rain, C(0xB0BEC5)); break;
    default: winter_lights(cr, w, h, t); break;
    }
}

/* ------------------------------------------------------------------ Belépési pont */

void bg_draw(cairo_t *cr, int w, int h, double t, const struct tm *now)
{
    const col night[3] = { C(0x02030A), C(0x0B1033), C(0x1B1446) };
    const col spring_rain[3] = { C(0x37474F), C(0x4E6E58), C(0x7A9E7E) };
    cairo_save(cr);
    switch (opt.bg) {
    case BG_SOLID:
        set_rgb(cr, opt.bg1, 1);
        cairo_paint(cr);
        break;
    case BG_GRADIENT: {
        col g[2] = { { opt.bg1.r, opt.bg1.g, opt.bg1.b }, { opt.bg2.r, opt.bg2.g, opt.bg2.b } };
        vgradient(cr, h, g, 2);
        break;
    }
    case BG_PHOTO: draw_photo(cr, w, h); break;
    case BG_STARS: stars(cr, w, h, t, night, 3); break;
    case BG_SNOW: scene_snow(cr, w, h, t, false); break;
    case BG_AURORA: aurora(cr, w, h, t); break;
    case BG_BUBBLES: bubbles(cr, w, h, t); break;
    case BG_PETALS: scene_petals(cr, w, h, t); break;
    case BG_RAIN: rain(cr, w, h, t, spring_rain, C(0xCFE8FF)); break;
    case BG_FIREFLIES: fireflies(cr, w, h, t); break;
    case BG_SUNSET: sunset(cr, w, h, t); break;
    case BG_METEORS: meteors(cr, w, h, t); break;
    case BG_LEAVES: scene_leaves(cr, w, h, t, false); break;
    case BG_WINTERLIGHTS: winter_lights(cr, w, h, t); break;
    case BG_MONTHLY: monthly(cr, w, h, t, now->tm_mon + 1); break;
    }
    cairo_restore(cr);
}
