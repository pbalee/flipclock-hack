/*
 * Videós háttér és tetszőleges képformátum az `ffmpeg` segítségével.
 *
 * A videót egy ffmpeg folyamat dekódolja végtelenítve (-stream_loop -1), valós
 * időben (-re), a képernyőhöz vágva, nyers BGRA képkockákként egy csövön át.
 * Egy háttérszál olvassa a kockákat; a kirajzolás mindig a legutóbbit használja.
 */
#include "flipclock.h"

#include <errno.h>
#include <math.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

static pthread_mutex_t vlock = PTHREAD_MUTEX_INITIALIZER;
static unsigned char *frame;      /* utolsó teljes kocka (védett: vlock) */
static int fw, fh;                /* a dekódolt kocka mérete */
static bool have_frame;
static pid_t child = -1;
static int pipe_rd = -1;
static pthread_t reader;
static bool reader_running;
static char cur_path[1024];
static int cur_w, cur_h;
static bool failed;               /* ffmpeg nem indult / nem tudta megnyitni */

/* Gyermekfolyamat indítása; a kimenete a visszaadott olvasható fd. */
static pid_t spawn(char *const argv[], int *out_fd)
{
    int fds[2];
    if (pipe(fds) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGTERM); /* ha a hack meghal, az ffmpeg is álljon le */
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, 0);
            dup2(devnull, 2);
        }
        dup2(fds[1], 1);
        close(fds[0]);
        close(fds[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(fds[1]);
    *out_fd = fds[0];
    return pid;
}

static void *read_frames(void *arg)
{
    (void)arg;
    size_t size = (size_t)fw * fh * 4;
    unsigned char *buf = malloc(size);
    if (!buf) return NULL;
    for (;;) {
        size_t got = 0;
        while (got < size) {
            ssize_t r = read(pipe_rd, buf + got, size - got);
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) goto done;
            got += (size_t)r;
        }
        pthread_mutex_lock(&vlock);
        memcpy(frame, buf, size);
        have_frame = true;
        pthread_mutex_unlock(&vlock);
    }
done:
    free(buf);
    pthread_mutex_lock(&vlock);
    if (!have_frame) failed = true;
    pthread_mutex_unlock(&vlock);
    return NULL;
}

void video_stop(void)
{
    if (child > 0) {
        kill(child, SIGTERM);
        waitpid(child, NULL, 0);
        child = -1;
    }
    if (pipe_rd >= 0) {
        close(pipe_rd);
        pipe_rd = -1;
    }
    if (reader_running) {
        pthread_join(reader, NULL);
        reader_running = false;
    }
    pthread_mutex_lock(&vlock);
    free(frame);
    frame = NULL;
    have_frame = false;
    pthread_mutex_unlock(&vlock);
}

static void video_start(const char *path, int w, int h)
{
    video_stop();
    snprintf(cur_path, sizeof cur_path, "%s", path);
    cur_w = w;
    cur_h = h;
    failed = false;

    /* Legfeljebb kb. Full HD-ben dekódolunk; nagyobb kijelzőre a Cairo nagyít. */
    double s = 1.0;
    if ((double)w * h > 1920.0 * 1080.0) s = sqrt(1920.0 * 1080.0 / ((double)w * h));
    fw = ((int)(w * s)) & ~1;
    fh = ((int)(h * s)) & ~1;
    if (fw < 2 || fh < 2) return;

    frame = calloc((size_t)fw * fh, 4);
    if (!frame) return;

    char vf[256], fps[16];
    snprintf(fps, sizeof fps, "%d", (int)opt.fps);
    snprintf(vf, sizeof vf, "scale=%d:%d:force_original_aspect_ratio=increase,crop=%d:%d,fps=%s",
             fw, fh, fw, fh, fps);
    char *argv[] = {
        "ffmpeg", "-nostdin", "-loglevel", "error", "-stream_loop", "-1", "-re",
        "-i", (char *)path, "-an", "-vf", vf, "-pix_fmt", "bgra", "-f", "rawvideo", "-", NULL,
    };
    child = spawn(argv, &pipe_rd);
    if (child < 0) {
        failed = true;
        fprintf(stderr, "flipclock: az ffmpeg nem indítható (telepítsd az ffmpeg csomagot)\n");
        return;
    }
    reader_running = pthread_create(&reader, NULL, read_frames, NULL) == 0;
}

void video_draw(cairo_t *cr, int w, int h)
{
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_paint(cr);
    if (!opt.video[0]) return;

    /* Új fájl vagy méret: újraindítás (hibás fájlnál nem próbálkozunk újra és újra). */
    if (strcmp(cur_path, opt.video) != 0 || ((w != cur_w || h != cur_h) && !failed)) {
        video_start(opt.video, w, h);
    }

    pthread_mutex_lock(&vlock);
    if (have_frame && frame) {
        cairo_surface_t *img = cairo_image_surface_create_for_data(
            frame, CAIRO_FORMAT_RGB24, fw, fh, cairo_format_stride_for_width(CAIRO_FORMAT_RGB24, fw));
        cairo_save(cr);
        cairo_scale(cr, (double)w / fw, (double)h / fh);
        cairo_set_source_surface(cr, img, 0, 0);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
        cairo_paint(cr);
        cairo_restore(cr);
        cairo_surface_destroy(img);
    }
    pthread_mutex_unlock(&vlock);

    cairo_set_source_rgba(cr, 0, 0, 0, fmin(0.9, fmax(0, opt.photo_dim)));
    cairo_paint(cr);
}

/* ------------------------------------------------------------------ Kép bármilyen formátumban */

static cairo_status_t read_fd(void *closure, unsigned char *data, unsigned int length)
{
    int fd = *(int *)closure;
    unsigned int got = 0;
    while (got < length) {
        ssize_t r = read(fd, data + got, length - got);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return CAIRO_STATUS_READ_ERROR;
        got += (unsigned int)r;
    }
    return CAIRO_STATUS_SUCCESS;
}

cairo_surface_t *load_image_any(const char *path)
{
    cairo_surface_t *s = cairo_image_surface_create_from_png(path);
    if (cairo_surface_status(s) == CAIRO_STATUS_SUCCESS) return s;
    cairo_surface_destroy(s);

    /* Nem PNG (pl. JPG, WEBP): az ffmpeg PNG-vé alakítja. */
    char *argv[] = {
        "ffmpeg", "-nostdin", "-loglevel", "error", "-i", (char *)path, "-frames:v", "1",
        "-vf", "scale='min(2560,iw)':-2", "-f", "image2pipe", "-vcodec", "png", "-", NULL,
    };
    int fd = -1;
    pid_t pid = spawn(argv, &fd);
    if (pid < 0) return NULL;
    s = cairo_image_surface_create_from_png_stream(read_fd, &fd);
    close(fd);
    waitpid(pid, NULL, 0);
    if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(s);
        return NULL;
    }
    return s;
}
