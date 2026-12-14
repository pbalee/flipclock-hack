/*
 * flipclock – lapozós óra xscreensaver / wxscreensaver hackként vagy önállóan.
 * MIT licenc.
 */
#pragma once

#include <cairo/cairo.h>
#include <stdbool.h>
#include <time.h>

typedef struct {
    double r, g, b;
} rgb;

typedef enum {
    BG_SOLID,
    BG_GRADIENT,
    BG_PHOTO,
    BG_VIDEO,
    BG_STARS,
    BG_SNOW,
    BG_AURORA,
    BG_BUBBLES,
    BG_PETALS,
    BG_RAIN,
    BG_FIREFLIES,
    BG_SUNSET,
    BG_METEORS,
    BG_LEAVES,
    BG_WINTERLIGHTS,
    BG_MONTHLY,
} bg_kind;

typedef struct {
    bool use24h;
    bool seconds;
    bool show_date;
    bool weather;
    bool nameday;
    bool fireworks;
    bool fireworks_test;
    bool burnin;
    bool bold;
    bool fullscreen;
    char font[128];
    rgb card;
    rgb digit;
    rgb text;
    double card_alpha;
    rgb bg1;
    rgb bg2;
    bg_kind bg;
    char photo[1024];
    char video[1024];
    double photo_dim;
    char city[256];
    double fps;
} options;

extern options opt;

/* Segédfüggvények (util.c) */
double now_seconds(void);
rgb parse_color(const char *s, rgb fallback);
void set_rgb(cairo_t *cr, rgb c, double a);
void rounded_rect(cairo_t *cr, double x, double y, double w, double h,
                  double rtl, double rtr, double rbr, double rbl);
/* Determinisztikus pszeudo-véletlen [0,1) – a háttérelemek helyéhez. */
double hash01(unsigned int seed, unsigned int i);

/* Hátterek (backgrounds.c) */
void bg_draw(cairo_t *cr, int w, int h, double t, const struct tm *now);
void bg_free(void);

/* Videó és képbetöltés ffmpeg-gel (video.c) */
void video_draw(cairo_t *cr, int w, int h);
void video_stop(void);
cairo_surface_t *load_image_any(const char *path);

/* Tűzijáték (fireworks.c) */
void fw_start(double duration);
bool fw_active(void);
void fw_update(double dt, int w, int h);
void fw_draw(cairo_t *cr);

/* Időjárás (weather.c) */
typedef struct {
    bool valid;
    double temp, tmax, tmin;
    int code;
    bool is_day;
    time_t updated;
} weather_t;

void weather_start(const char *city);
bool weather_get(weather_t *out);
const char *weather_desc(int code);
void weather_icon(cairo_t *cr, double x, double y, double s, int code, bool day);

/* Névnapok (render.c) */
const char *nameday_for(const struct tm *t);

/* Kirajzolás (render.c) */
void render_frame(cairo_t *cr, int w, int h, double t, double dt, const struct tm *now);
