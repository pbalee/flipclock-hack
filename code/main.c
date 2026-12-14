/*
 * flipclock – lapozós óra.
 *
 * Futtatás:
 *   flipclock                    saját ablakban (F11: teljes képernyő, q/Esc: kilépés)
 *   flipclock -fullscreen        teljes képernyőn
 *   flipclock -window-id 0x...   egy meglévő ablakba rajzol (wxscreensaver így indítja)
 *   flipclock -root              a gyökérablakba, vagy az $XSCREENSAVER_WINDOW ablakba (xscreensaver)
 *
 * A többi kapcsoló: flipclock -help
 */
#include "flipclock.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <cairo/cairo-xlib.h>
#include <locale.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

options opt = {
    .use24h = true,
    .seconds = false,
    .show_date = true,
    .weather = true,
    .nameday = true,
    .fireworks = true,
    .burnin = true,
    .bold = true,
    .font = "Sans",
    .card = { 0.11, 0.11, 0.118 },
    .digit = { 0.95, 0.95, 0.97 },
    .text = { 1, 1, 1 },
    .card_alpha = 1,
    .bg1 = { 0.059, 0.125, 0.153 },
    .bg2 = { 0.173, 0.325, 0.392 },
    .bg = BG_MONTHLY,
    .photo_dim = 0.35,
    .fps = 30,
};

static volatile sig_atomic_t running = 1;
static void on_signal(int s)
{
    (void)s;
    running = 0;
}

/* Ha a képernyőkímélő előbb zárja be az ablakot, csendben kilépünk. */
static int on_x_error(Display *d, XErrorEvent *e)
{
    (void)d;
    if (e->error_code == BadWindow || e->error_code == BadDrawable) running = 0;
    return 0;
}

static int on_x_io_error(Display *d)
{
    (void)d;
    exit(0);
}

static const struct {
    const char *name;
    bg_kind kind;
} BG_NAMES[] = {
    { "solid", BG_SOLID },         { "gradient", BG_GRADIENT },  { "photo", BG_PHOTO },         { "video", BG_VIDEO },
    { "stars", BG_STARS },         { "snow", BG_SNOW },          { "aurora", BG_AURORA },
    { "bubbles", BG_BUBBLES },     { "petals", BG_PETALS },      { "rain", BG_RAIN },
    { "fireflies", BG_FIREFLIES }, { "sunset", BG_SUNSET },      { "meteors", BG_METEORS },
    { "leaves", BG_LEAVES },       { "winterlights", BG_WINTERLIGHTS }, { "monthly", BG_MONTHLY },
};

static void usage(void)
{
    printf(
        "flipclock – lapozós óra (xscreensaver/wxscreensaver hack és önálló program)\n\n"
        "Megjelenítés:\n"
        "  -window-id ID      rajzolás egy meglévő X ablakba\n"
        "  -root              gyökérablak vagy $XSCREENSAVER_WINDOW\n"
        "  -fullscreen        saját ablak teljes képernyőn\n"
        "Óra:\n"
        "  -12 | -24          12 vagy 24 órás formátum (alap: 24)\n"
        "  -seconds           másodpercek mutatása\n"
        "  -no-date           dátum elrejtése\n"
        "  -font NÉV          betűtípus (fontconfig név, alap: Sans)\n"
        "  -no-bold           nem félkövér számok\n"
        "  -card-color #RRGGBB / -digit-color #RRGGBB\n"
        "  -card-alpha 0.1..1 kártyák fedettsége (alap: 1 = nem áttetsző)\n"
        "  -text-color #RRGGBB feliratok színe (dátum, névnap, időjárás)\n"
        "Háttér:\n"
        "  -background TÍPUS  monthly (alap), solid, gradient, photo, video, stars, snow, aurora,\n"
        "                     bubbles, petals, rain, fireflies, sunset, meteors, leaves, winterlights\n"
        "  -bg-color #RRGGBB  egyszínű háttér / színátmenet felső színe\n"
        "  -bg-color2 #RRGGBB színátmenet alsó színe\n"
        "  -photo FÁJL        fénykép (PNG; JPG, WEBP stb. ffmpeg-gel)\n"
        "  -video FÁJL        ismétlődő videó háttér (MP4 stb., ffmpeg kell)\n"
        "  -photo-dim 0..0.8  fénykép/videó sötétítése (alap: 0.35)\n"
        "Extrák:\n"
        "  -city NÉV          település az időjáráshoz (Open-Meteo, internet kell)\n"
        "  -no-weather        időjárás kikapcsolása\n"
        "  -no-nameday        névnap kikapcsolása\n"
        "  -no-fireworks      szilveszteri tűzijáték kikapcsolása\n"
        "  -fireworks-test    tűzijáték azonnal (kipróbáláshoz)\n"
        "  -no-burn-in        beégés elleni elmozdítás kikapcsolása\n"
        "  -fps N             képkocka/másodperc (alap: 30)\n");
}

/* Fejlesztéshez: egy képkocka PNG-be mentése X nélkül (-snapshot f.png -size 1920x1080). */
static char snapshot[1024];
static int snap_w = 1920, snap_h = 1080;

/* "~/..." kibontása (a képernyőkímélők nem shellen át indítják a hacket). */
static void set_path(char *dst, size_t n, const char *v)
{
    const char *home = getenv("HOME");
    if (v[0] == '~' && v[1] == '/' && home) snprintf(dst, n, "%s%s", home, v + 1);
    else snprintf(dst, n, "%s", v);
}

static void parse_args(int argc, char **argv, Window *wid, bool *root)
{
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        /* Az xscreensaver és a GNU-stílusú kettős kötőjel is elfogadott. */
        if (a[0] == '-' && a[1] == '-') a++;
        const char *next = i + 1 < argc ? argv[i + 1] : NULL;
#define IS(s) (strcmp(a, s) == 0)
#define TAKE() (next ? (i++, next) : "")
        if (IS("-window-id")) *wid = (Window)strtoul(TAKE(), NULL, 0);
        else if (IS("-root")) *root = true;
        else if (IS("-fullscreen")) opt.fullscreen = true;
        else if (IS("-12")) opt.use24h = false;
        else if (IS("-24")) opt.use24h = true;
        else if (IS("-seconds")) opt.seconds = true;
        else if (IS("-no-date")) opt.show_date = false;
        else if (IS("-font")) snprintf(opt.font, sizeof opt.font, "%s", TAKE());
        else if (IS("-no-bold")) opt.bold = false;
        else if (IS("-card-color")) opt.card = parse_color(TAKE(), opt.card);
        else if (IS("-digit-color")) opt.digit = parse_color(TAKE(), opt.digit);
        else if (IS("-text-color")) opt.text = parse_color(TAKE(), opt.text);
        else if (IS("-card-alpha")) opt.card_alpha = fmax(0.1, fmin(1, atof(TAKE())));
        else if (IS("-bg-color")) opt.bg1 = parse_color(TAKE(), opt.bg1);
        else if (IS("-bg-color2")) opt.bg2 = parse_color(TAKE(), opt.bg2);
        else if (IS("-photo")) set_path(opt.photo, sizeof opt.photo, TAKE());
        else if (IS("-photo-dim") || IS("-dim")) opt.photo_dim = atof(TAKE());
        else if (IS("-video")) set_path(opt.video, sizeof opt.video, TAKE());
        else if (IS("-city")) snprintf(opt.city, sizeof opt.city, "%s", TAKE());
        else if (IS("-no-weather")) opt.weather = false;
        else if (IS("-no-nameday")) opt.nameday = false;
        else if (IS("-no-fireworks")) opt.fireworks = false;
        else if (IS("-fireworks-test")) opt.fireworks_test = true;
        else if (IS("-no-burn-in")) opt.burnin = false;
        else if (IS("-snapshot")) snprintf(snapshot, sizeof snapshot, "%s", TAKE());
        else if (IS("-size")) sscanf(TAKE(), "%dx%d", &snap_w, &snap_h);
        else if (IS("-fps")) opt.fps = fmax(5, fmin(60, atof(TAKE())));
        else if (IS("-background")) {
            const char *v = TAKE();
            for (size_t k = 0; k < sizeof BG_NAMES / sizeof BG_NAMES[0]; k++)
                if (!strcmp(v, BG_NAMES[k].name)) opt.bg = BG_NAMES[k].kind;
        } else if (IS("-h") || IS("-help")) {
            usage();
            exit(0);
        } else {
            fprintf(stderr, "flipclock: ismeretlen kapcsoló: %s (lásd: flipclock -help)\n", argv[i]);
        }
#undef IS
#undef TAKE
    }
    /* Fénykép megadva, de háttér nem → fénykép háttér */
    if (opt.photo[0] && opt.bg == BG_MONTHLY) opt.bg = BG_PHOTO;
    /* Videó megadva, de háttér nem → videó háttér */
    if (opt.video[0] && opt.bg == BG_MONTHLY) opt.bg = BG_VIDEO;
}

static void set_fullscreen(Display *dpy, Window win, bool on)
{
    Atom state = XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom fs = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
    XEvent e = { 0 };
    e.xclient.type = ClientMessage;
    e.xclient.window = win;
    e.xclient.message_type = state;
    e.xclient.format = 32;
    e.xclient.data.l[0] = on ? 1 : 0;
    e.xclient.data.l[1] = (long)fs;
    e.xclient.data.l[3] = 1;
    XSendEvent(dpy, DefaultRootWindow(dpy), False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
}

static void hide_cursor(Display *dpy, Window win)
{
    static char empty[8] = { 0 };
    Pixmap pm = XCreateBitmapFromData(dpy, win, empty, 8, 8);
    XColor black = { 0 };
    Cursor c = XCreatePixmapCursor(dpy, pm, pm, &black, &black, 0, 0);
    XDefineCursor(dpy, win, c);
    XFreeCursor(dpy, c);
    XFreePixmap(dpy, pm);
}

int main(int argc, char **argv)
{
    setlocale(LC_ALL, "");
    srand((unsigned)time(NULL) ^ (unsigned)getpid());

    Window wid = 0;
    bool root = false;
    parse_args(argc, argv, &wid, &root);

    if (snapshot[0]) {
        if (opt.weather && opt.city[0]) weather_start(opt.city);
        if (opt.fireworks_test) fw_start(15);
        usleep(200000);
        cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_RGB24, snap_w, snap_h);
        time_t wall = time(NULL);
        struct tm now;
        localtime_r(&wall, &now);
        for (int i = 0; i < 60; i++) {
            cairo_t *cr = cairo_create(img);
            render_frame(cr, snap_w, snap_h, 20 + i / 30.0, 1 / 30.0, &now);
            cairo_destroy(cr);
        }
        cairo_surface_write_to_png(img, snapshot);
        cairo_surface_destroy(img);
        return 0;
    }

    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    signal(SIGHUP, on_signal);

    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) {
        fprintf(stderr, "flipclock: nem érhető el az X kijelző (DISPLAY=%s)\n", getenv("DISPLAY") ?: "");
        return 1;
    }

    XSetErrorHandler(on_x_error);
    XSetIOErrorHandler(on_x_io_error);

    Window win;
    bool own = false;
    Atom wm_delete = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    const char *env = getenv("XSCREENSAVER_WINDOW");

    if (wid) {
        win = wid;
    } else if (root) {
        win = env && *env ? (Window)strtoul(env, NULL, 0) : DefaultRootWindow(dpy);
    } else {
        int scr = DefaultScreen(dpy);
        win = XCreateSimpleWindow(dpy, RootWindow(dpy, scr), 0, 0, 1024, 600, 0, 0, BlackPixel(dpy, scr));
        XStoreName(dpy, win, "Flip óra");
        Atom net_name = XInternAtom(dpy, "_NET_WM_NAME", False);
        Atom utf8 = XInternAtom(dpy, "UTF8_STRING", False);
        const char *title = "Flip óra";
        XChangeProperty(dpy, win, net_name, utf8, 8, PropModeReplace, (const unsigned char *)title,
                        (int)strlen(title));
        XClassHint ch = { (char *)"flipclock", (char *)"Flipclock" };
        XSetClassHint(dpy, win, &ch);
        XSetWMProtocols(dpy, win, &wm_delete, 1);
        if (opt.fullscreen) {
            Atom state = XInternAtom(dpy, "_NET_WM_STATE", False);
            Atom fs = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
            XChangeProperty(dpy, win, state, XA_ATOM, 32, PropModeReplace, (unsigned char *)&fs, 1);
            hide_cursor(dpy, win);
        }
        XSelectInput(dpy, win, KeyPressMask | StructureNotifyMask | ExposureMask);
        XMapRaised(dpy, win);
        own = true;
    }
    if (!own) XSelectInput(dpy, win, StructureNotifyMask | ExposureMask);

    XWindowAttributes wa;
    if (!XGetWindowAttributes(dpy, win, &wa)) {
        fprintf(stderr, "flipclock: az ablak (0x%lx) nem érhető el\n", (unsigned long)win);
        return 1;
    }
    int w = wa.width, h = wa.height;

    cairo_surface_t *xs = cairo_xlib_surface_create(dpy, win, wa.visual, w, h);
    cairo_surface_t *back = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);

    if (opt.weather && opt.city[0]) weather_start(opt.city);
    if (opt.fireworks_test) fw_start(15);

    bool is_fullscreen = opt.fullscreen;
    double t0 = now_seconds(), last = t0;
    double frame = 1.0 / opt.fps;

    while (running) {
        while (XPending(dpy)) {
            XEvent ev;
            XNextEvent(dpy, &ev);
            if (ev.type == ConfigureNotify && ev.xconfigure.window == win) {
                if (ev.xconfigure.width != w || ev.xconfigure.height != h) {
                    w = ev.xconfigure.width;
                    h = ev.xconfigure.height;
                    cairo_xlib_surface_set_size(xs, w, h);
                    cairo_surface_destroy(back);
                    back = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
                }
            } else if (ev.type == DestroyNotify && ev.xdestroywindow.window == win) {
                running = 0;
            } else if (ev.type == ClientMessage && (Atom)ev.xclient.data.l[0] == wm_delete) {
                running = 0;
            } else if (ev.type == KeyPress && own) {
                KeySym ks = XLookupKeysym(&ev.xkey, 0);
                if (ks == XK_q || ks == XK_Escape) running = 0;
                else if (ks == XK_F11 || ks == XK_f) {
                    is_fullscreen = !is_fullscreen;
                    set_fullscreen(dpy, win, is_fullscreen);
                } else if (ks == XK_t) fw_start(15);
            }
        }
        if (!running) break;

        double t = now_seconds();
        double dt = t - last;
        last = t;
        time_t wall = time(NULL);
        struct tm now;
        localtime_r(&wall, &now);

        cairo_t *cr = cairo_create(back);
        render_frame(cr, w, h, t - t0, dt, &now);
        cairo_destroy(cr);

        cairo_t *xcr = cairo_create(xs);
        cairo_set_source_surface(xcr, back, 0, 0);
        cairo_set_operator(xcr, CAIRO_OPERATOR_SOURCE);
        cairo_paint(xcr);
        cairo_destroy(xcr);
        cairo_surface_flush(xs);
        XFlush(dpy);

        double spent = now_seconds() - t;
        if (spent < frame) usleep((useconds_t)((frame - spent) * 1e6));
    }

    bg_free();
    cairo_surface_destroy(back);
    cairo_surface_destroy(xs);
    if (own) XDestroyWindow(dpy, win);
    XCloseDisplay(dpy);
    return 0;
}
