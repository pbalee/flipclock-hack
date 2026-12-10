#include "flipclock.h"

#include <math.h>
#include <stdlib.h>

#define MAXP 6000

typedef struct {
    double x, y, vx, vy, life, max_life, radius, gravity;
    double r, g, b;
    bool rocket;
} particle;

static particle parts[MAXP];
static int count;
static double remaining;   /* ennyi ideig indulnak még rakéták */
static double next_launch;
static bool active;

static const double PAL[8][3] = {
    { 1.0, 0.32, 0.32 }, { 1.0, 0.84, 0.25 }, { 0.41, 0.94, 0.68 }, { 0.25, 0.77, 1.0 },
    { 0.88, 0.25, 0.98 }, { 1.0, 1.0, 1.0 },  { 1.0, 0.43, 0.25 }, { 0.70, 1.0, 0.35 },
};

static double rnd(void) { return rand() / (double)RAND_MAX; }

static particle *add(void)
{
    if (count >= MAXP) return NULL;
    return &parts[count++];
}

void fw_start(double duration)
{
    remaining = duration;
    next_launch = 0;
    active = true;
}

bool fw_active(void) { return active; }

static void launch(int w, int h, double dot)
{
    particle *p = add();
    if (!p) return;
    double g = h * 0.55;
    double target = h * (0.45 + rnd() * 0.35);
    *p = (particle){ .x = w * (0.12 + rnd() * 0.76), .y = h + dot, .vx = (rnd() - 0.5) * w * 0.08,
                     .vy = -sqrt(2 * g * target), .life = 4, .max_life = 4, .radius = dot * 1.1,
                     .gravity = 1, .r = 1, .g = 0.95, .b = 0.77, .rocket = true };
}

static void explode(double x, double y, int h, double dot)
{
    const double *a = PAL[rand() % 8];
    const double *b = rnd() < 0.35 ? PAL[rand() % 8] : a;
    int n = 70 + rand() % 50;
    double power = h * (0.18 + rnd() * 0.14);
    for (int i = 0; i < n; i++) {
        particle *p = add();
        if (!p) return;
        double ang = (double)i / n * 2 * M_PI + rnd() * 0.1;
        double sp = power * (0.75 + rnd() * 0.25);
        double life = 1.3 + rnd() * 0.9;
        const double *c = i % 2 ? b : a;
        *p = (particle){ .x = x, .y = y, .vx = cos(ang) * sp, .vy = sin(ang) * sp, .life = life,
                         .max_life = life, .radius = dot * (0.8 + rnd() * 0.5), .gravity = 0.25,
                         .r = c[0], .g = c[1], .b = c[2], .rocket = false };
    }
}

void fw_update(double dt, int w, int h)
{
    if (!active) return;
    dt = fmin(dt, 0.05);
    double dot = fmax(2, fmin(w, h) / 250.0);
    double g = h * 0.55;

    if (remaining > 0) {
        remaining -= dt;
        next_launch -= dt;
        if (next_launch <= 0) {
            launch(w, h, dot);
            next_launch = 0.25 + rnd() * 0.8;
        }
    }

    double drag = pow(0.985, dt * 60);
    int n = count;
    for (int i = 0; i < n; i++) {
        particle *p = &parts[i];
        p->vy += g * p->gravity * dt;
        if (!p->rocket) {
            p->vx *= drag;
            p->vy *= drag;
        }
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        p->life -= dt;
        if (p->rocket) {
            particle *s = add();
            if (s)
                *s = (particle){ .x = p->x, .y = p->y, .vx = (rnd() - 0.5) * dot * 10, .vy = dot * 8,
                                 .life = 0.35, .max_life = 0.35, .radius = dot * 0.6, .gravity = 0.2,
                                 .r = 1, .g = 0.72, .b = 0.3, .rocket = false };
            if (p->vy >= -h * 0.03 || p->life <= 0) {
                explode(p->x, p->y, h, dot);
                p->life = -1;
            }
        }
    }
    /* Kihunyt részecskék eltávolítása */
    int j = 0;
    for (int i = 0; i < count; i++)
        if (parts[i].life > 0 && parts[i].y < h + 100) parts[j++] = parts[i];
    count = j;

    if (remaining <= 0 && count == 0) active = false;
}

void fw_draw(cairo_t *cr)
{
    for (int i = 0; i < count; i++) {
        particle *p = &parts[i];
        double a = p->rocket ? 1 : fmax(0, fmin(1, p->life / p->max_life));
        cairo_set_source_rgba(cr, p->r, p->g, p->b, a * 0.25);
        cairo_arc(cr, p->x, p->y, p->radius * 2.6, 0, 2 * M_PI);
        cairo_fill(cr);
        cairo_set_source_rgba(cr, p->r, p->g, p->b, a);
        cairo_arc(cr, p->x, p->y, p->radius, 0, 2 * M_PI);
        cairo_fill(cr);
    }
}
