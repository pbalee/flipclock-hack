/*
 * Időjárás az Open-Meteo ingyenes szolgáltatásából (kulcs nélkül).
 * A lekérést a `curl` parancs végzi egy háttérszálon, az eredmény a
 * ~/.cache/flipclock-hack/weather fájlba kerül, így a képernyőkímélő minden
 * indulásakor azonnal megjelenik az utolsó adat.
 */
#include "flipclock.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static weather_t current = { .valid = false, .tmax = NAN, .tmin = NAN };
static char city_name[256];

static const int FRESH_SECONDS = 3 * 60 * 60;   /* ennél régebbit nem mutatunk */
static const int REFRESH_SECONDS = 30 * 60;     /* ilyen gyakran kérünk újat */

static void cache_path(char *buf, size_t n)
{
    const char *xdg = getenv("XDG_CACHE_HOME");
    const char *home = getenv("HOME");
    if (xdg && *xdg) snprintf(buf, n, "%s/flipclock-hack", xdg);
    else snprintf(buf, n, "%s/.cache/flipclock-hack", home ? home : "/tmp");
}

static void load_cache(double *lat, double *lon, bool *have_pos)
{
    char dir[1024], path[1100], line[512];
    cache_path(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/weather", dir);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char cached_city[600] = "";
    weather_t w = { .tmax = NAN, .tmin = NAN };
    long updated = 0;
    int day = 1;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = 0;
        if (!strncmp(line, "city=", 5)) snprintf(cached_city, sizeof cached_city, "%s", line + 5);
        else if (!strncmp(line, "lat=", 4)) *lat = atof(line + 4);
        else if (!strncmp(line, "lon=", 4)) *lon = atof(line + 4);
        else if (!strncmp(line, "temp=", 5)) w.temp = atof(line + 5);
        else if (!strncmp(line, "max=", 4)) w.tmax = atof(line + 4);
        else if (!strncmp(line, "min=", 4)) w.tmin = atof(line + 4);
        else if (!strncmp(line, "code=", 5)) w.code = atoi(line + 5);
        else if (!strncmp(line, "day=", 4)) day = atoi(line + 4);
        else if (!strncmp(line, "updated=", 8)) updated = atol(line + 8);
    }
    fclose(f);
    if (strcmp(cached_city, city_name) != 0) return; /* más település – nem érvényes */
    *have_pos = true;
    if (updated > 0) {
        w.is_day = day != 0;
        w.updated = (time_t)updated;
        w.valid = true;
        pthread_mutex_lock(&lock);
        current = w;
        pthread_mutex_unlock(&lock);
    }
}

static void save_cache(double lat, double lon, const weather_t *w)
{
    char dir[1024], path[1100], tmp[1110];
    cache_path(dir, sizeof dir);
    mkdir(dir, 0755);
    snprintf(path, sizeof path, "%s/weather", dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "city=%s\nlat=%.5f\nlon=%.5f\ntemp=%.2f\nmax=%.2f\nmin=%.2f\ncode=%d\nday=%d\nupdated=%ld\n",
            city_name, lat, lon, w->temp, w->tmax, w->tmin, w->code, w->is_day ? 1 : 0, (long)w->updated);
    fclose(f);
    rename(tmp, path);
}

/* A `curl` kimenete egy pufferbe. Az URL csak biztonságos karaktereket tartalmaz. */
static char *http_get(const char *url)
{
    char cmd[2048];
    snprintf(cmd, sizeof cmd, "curl -s -f -m 15 -A flipclock-hack '%s' 2>/dev/null", url);
    FILE *p = popen(cmd, "r");
    if (!p) return NULL;
    size_t cap = 8192, len = 0;
    char *buf = malloc(cap);
    if (!buf) {
        pclose(p);
        return NULL;
    }
    size_t r;
    while ((r = fread(buf + len, 1, cap - len - 1, p)) > 0) {
        len += r;
        if (cap - len < 2) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (!nb) break;
            buf = nb;
        }
    }
    buf[len] = 0;
    int rc = pclose(p);
    if (rc != 0 || len == 0) {
        free(buf);
        return NULL;
    }
    return buf;
}

static void url_encode(const char *in, char *out, size_t n)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && o + 4 < n; p++) {
        if (isalnum(*p) || *p == '-' || *p == '_' || *p == '.') {
            out[o++] = (char)*p;
        } else {
            out[o++] = '%';
            out[o++] = hex[*p >> 4];
            out[o++] = hex[*p & 15];
        }
    }
    out[o] = 0;
}

/* Egyszerű JSON-kiolvasás: a `key` utáni szám a `from` szakaszon belül. */
static bool json_number(const char *from, const char *key, double *out)
{
    if (!from) return false;
    char pat[96];
    snprintf(pat, sizeof pat, "\"%s\":", key);
    const char *p = strstr(from, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '[') p++;
    char *end;
    double v = strtod(p, &end);
    if (end == p) return false;
    *out = v;
    return true;
}

static bool geocode(double *lat, double *lon)
{
    char enc[800], url[1200];
    url_encode(city_name, enc, sizeof enc);
    snprintf(url, sizeof url,
             "https://geocoding-api.open-meteo.com/v1/search?name=%s&count=1&language=hu&format=json", enc);
    char *json = http_get(url);
    if (!json) return false;
    const char *res = strstr(json, "\"results\":");
    bool ok = res && json_number(res, "latitude", lat) && json_number(res, "longitude", lon);
    free(json);
    return ok;
}

static bool fetch(double lat, double lon, weather_t *w)
{
    char url[512];
    snprintf(url, sizeof url,
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&current=temperature_2m,weather_code,is_day"
             "&daily=temperature_2m_max,temperature_2m_min&forecast_days=1&timezone=auto",
             lat, lon);
    char *json = http_get(url);
    if (!json) return false;
    const char *cur = strstr(json, "\"current\":{");
    const char *daily = strstr(json, "\"daily\":{");
    double temp, code, day = 1, mx = NAN, mn = NAN;
    bool ok = json_number(cur, "temperature_2m", &temp) && json_number(cur, "weather_code", &code);
    if (ok) {
        json_number(cur, "is_day", &day);
        json_number(daily, "temperature_2m_max", &mx);
        json_number(daily, "temperature_2m_min", &mn);
        w->temp = temp;
        w->code = (int)code;
        w->is_day = day != 0;
        w->tmax = mx;
        w->tmin = mn;
        w->updated = time(NULL);
        w->valid = true;
    }
    free(json);
    return ok;
}

static void *worker(void *arg)
{
    (void)arg;
    double lat = 0, lon = 0;
    bool have_pos = false;
    load_cache(&lat, &lon, &have_pos);
    for (;;) {
        pthread_mutex_lock(&lock);
        time_t updated = current.valid ? current.updated : 0;
        pthread_mutex_unlock(&lock);

        int wait = 60; /* hiba esetén egy perc múlva újra */
        if (time(NULL) - updated >= REFRESH_SECONDS) {
            if (!have_pos) have_pos = geocode(&lat, &lon);
            weather_t w = { 0 };
            if (have_pos && fetch(lat, lon, &w)) {
                pthread_mutex_lock(&lock);
                current = w;
                pthread_mutex_unlock(&lock);
                save_cache(lat, lon, &w);
                wait = REFRESH_SECONDS;
            }
        } else {
            wait = (int)(REFRESH_SECONDS - (time(NULL) - updated));
        }
        sleep(wait > 0 ? (unsigned)wait : 60);
    }
    return NULL;
}

void weather_start(const char *city)
{
    if (!city || !*city) return;
    snprintf(city_name, sizeof city_name, "%s", city);
    pthread_t th;
    if (pthread_create(&th, NULL, worker, NULL) == 0) pthread_detach(th);
}

bool weather_get(weather_t *out)
{
    pthread_mutex_lock(&lock);
    weather_t w = current;
    pthread_mutex_unlock(&lock);
    if (!w.valid || time(NULL) - w.updated > FRESH_SECONDS) return false;
    *out = w;
    return true;
}

const char *weather_desc(int code)
{
    switch (code) {
    case 0: return "derült";
    case 1: return "többnyire derült";
    case 2: return "részben felhős";
    case 3: return "borult";
    case 45: case 48: return "köd";
    case 51: case 53: case 55: return "szitálás";
    case 56: case 57: return "ónos szitálás";
    case 61: case 63: case 65: return "eső";
    case 66: case 67: return "ónos eső";
    case 71: case 73: case 75: case 77: return "havazás";
    case 80: case 81: case 82: return "zápor";
    case 85: case 86: return "hózápor";
    case 95: case 96: case 99: return "zivatar";
    default: return "változó";
    }
}

/* ------------------------------------------------------------------ Ikon */

static void cloud(cairo_t *cr, double cx, double cy, double w, double r, double g, double b)
{
    double h = w * 0.32;
    cairo_set_source_rgb(cr, r, g, b);
    rounded_rect(cr, cx - w / 2, cy, w, h, h / 2, h / 2, h / 2, h / 2);
    cairo_fill(cr);
    cairo_arc(cr, cx - w * 0.2, cy + h * 0.15, w * 0.2, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_arc(cr, cx + w * 0.08, cy - h * 0.05, w * 0.27, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_arc(cr, cx + w * 0.32, cy + h * 0.3, w * 0.16, 0, 2 * M_PI);
    cairo_fill(cr);
}

static void celestial(cairo_t *cr, bool day, double cx, double cy, double r)
{
    cairo_pattern_t *p = cairo_pattern_create_radial(cx, cy, 0, cx, cy, r);
    if (day) {
        cairo_set_source_rgb(cr, 1.0, 0.79, 0.16);
        cairo_set_line_width(cr, r * 0.16);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        for (int i = 0; i < 8; i++) {
            double a = i * M_PI / 4;
            cairo_move_to(cr, cx + cos(a) * r * 1.3, cy + sin(a) * r * 1.3);
            cairo_line_to(cr, cx + cos(a) * r * 1.65, cy + sin(a) * r * 1.65);
            cairo_stroke(cr);
        }
        cairo_pattern_add_color_stop_rgb(p, 0, 1.0, 0.95, 0.46);
        cairo_pattern_add_color_stop_rgb(p, 1, 1.0, 0.70, 0.0);
    } else {
        cairo_pattern_add_color_stop_rgb(p, 0, 0.96, 0.96, 0.96);
        cairo_pattern_add_color_stop_rgb(p, 1, 0.74, 0.74, 0.74);
    }
    cairo_set_source(cr, p);
    cairo_arc(cr, cx, cy, r, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(p);
    if (!day) {
        cairo_set_source_rgba(cr, 0, 0, 0, 0.18);
        cairo_arc(cr, cx - r * 0.3, cy - r * 0.2, r * 0.18, 0, 2 * M_PI);
        cairo_fill(cr);
        cairo_arc(cr, cx + r * 0.35, cy + r * 0.1, r * 0.12, 0, 2 * M_PI);
        cairo_fill(cr);
        cairo_arc(cr, cx - r * 0.05, cy + r * 0.45, r * 0.1, 0, 2 * M_PI);
        cairo_fill(cr);
    }
}

void weather_icon(cairo_t *cr, double x, double y, double s, int code, bool day)
{
    cairo_save(cr);
    cairo_translate(cr, x, y);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    if (code == 0) {
        celestial(cr, day, s * 0.5, s * 0.5, s * 0.28);
    } else if (code == 1 || code == 2) {
        celestial(cr, day, s * 0.38, s * 0.36, s * 0.22);
        cloud(cr, s * 0.58, s * 0.62, s * 0.6, 1, 1, 1);
    } else if (code == 45 || code == 48) {
        cloud(cr, s * 0.5, s * 0.42, s * 0.6, 0.81, 0.85, 0.86);
        cairo_set_line_width(cr, s * 0.045);
        for (int i = 0; i < 3; i++) {
            double yy = s * (0.68 + i * 0.1);
            cairo_move_to(cr, s * 0.18, yy);
            cairo_line_to(cr, s * 0.82, yy);
            cairo_stroke(cr);
        }
    } else if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) {
        bool rain = code >= 61;
        cloud(cr, s * 0.5, s * 0.42, s * 0.66, 0.81, 0.85, 0.86);
        int n = rain ? 4 : 3;
        cairo_set_source_rgb(cr, 0.39, 0.71, 0.96);
        cairo_set_line_width(cr, s * (rain ? 0.05 : 0.035));
        for (int i = 0; i < n; i++) {
            double xx = s * (0.3 + i * 0.4 / (n - 1));
            cairo_move_to(cr, xx, s * 0.66);
            cairo_line_to(cr, xx - s * 0.06, s * 0.86);
            cairo_stroke(cr);
        }
    } else if ((code >= 71 && code <= 77) || code == 85 || code == 86) {
        cloud(cr, s * 0.5, s * 0.42, s * 0.66, 0.93, 0.94, 0.95);
        cairo_set_source_rgb(cr, 1, 1, 1);
        for (int i = 0; i < 4; i++) {
            cairo_arc(cr, s * (0.28 + i * 0.15), s * (i % 2 == 0 ? 0.72 : 0.84), s * 0.04, 0, 2 * M_PI);
            cairo_fill(cr);
        }
    } else if (code >= 95) {
        cloud(cr, s * 0.5, s * 0.4, s * 0.66, 0.56, 0.64, 0.68);
        cairo_set_source_rgb(cr, 1.0, 0.84, 0.31);
        cairo_move_to(cr, s * 0.52, s * 0.6);
        cairo_line_to(cr, s * 0.4, s * 0.78);
        cairo_line_to(cr, s * 0.5, s * 0.78);
        cairo_line_to(cr, s * 0.44, s * 0.95);
        cairo_line_to(cr, s * 0.62, s * 0.72);
        cairo_line_to(cr, s * 0.52, s * 0.72);
        cairo_line_to(cr, s * 0.58, s * 0.6);
        cairo_close_path(cr);
        cairo_fill(cr);
    } else {
        cloud(cr, s * 0.38, s * 0.42, s * 0.5, 0.69, 0.75, 0.77);
        cloud(cr, s * 0.56, s * 0.6, s * 0.62, 0.93, 0.94, 0.95);
    }
    cairo_restore(cr);
}
