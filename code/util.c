#include "flipclock.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

double now_seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

rgb parse_color(const char *s, rgb fallback)
{
    unsigned int r, g, b;
    if (!s) return fallback;
    if (*s == '#') s++;
    if (strlen(s) == 6 && sscanf(s, "%2x%2x%2x", &r, &g, &b) == 3)
        return (rgb){ r / 255.0, g / 255.0, b / 255.0 };
    return fallback;
}

void set_rgb(cairo_t *cr, rgb c, double a)
{
    cairo_set_source_rgba(cr, c.r, c.g, c.b, a);
}

void rounded_rect(cairo_t *cr, double x, double y, double w, double h,
                  double rtl, double rtr, double rbr, double rbl)
{
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - rtr, y + rtr, rtr, -M_PI / 2, 0);
    cairo_arc(cr, x + w - rbr, y + h - rbr, rbr, 0, M_PI / 2);
    cairo_arc(cr, x + rbl, y + h - rbl, rbl, M_PI / 2, M_PI);
    cairo_arc(cr, x + rtl, y + rtl, rtl, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
}

double hash01(unsigned int seed, unsigned int i)
{
    unsigned int x = seed * 0x9E3779B1u ^ (i + 0x7F4A7C15u) * 0x85EBCA6Bu;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return (x & 0xFFFFFF) / (double)0x1000000;
}
