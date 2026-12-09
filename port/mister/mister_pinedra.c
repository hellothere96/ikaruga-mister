/*
 * mister_pinedra.c  The picture on the Pinedra GPU core: the frame's lists drawn by its OpenGL 1.4 (rd_gl1), from the
 * driver's libGL.so.1, loaded at run time (dlopen, so this needs -ldl on glibc 2.31); shown at the core's vblank.
 * Adapted from CvS2's ports/port/mister/mister_pinedra.c, its synchronous path (CVS2_PIPE's thread is not taken).
 */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "mister_front.h"
#include "rd.h"
#include "rd_gl1.h"
#include "rd_list.h"
#include <pthread.h>
#include <sched.h>

#define PND_LIB "/media/fat/pinedra/lib/libGL.so.1"

static void* lib;
static int (*pnd_open)(int width, int height);
static void (*pnd_swap_interval)(int interval);
static void (*pnd_swap)(void);
static int (*pnd_resize)(int width, int height);    /* NULL: a library without it */
static void (*pnd_close)(void);
static void* (*pnd_get_proc)(const char* name);
static int opened, vsynced;
static int surf_w, surf_h;   static void area_place(void); static void* area_proc(const char* name, void* p);  /* (the end) */

/* the chain's box drawn longer in a picture of fewer lines (host/ta.c's ika_hud_wide; IKA_HUD_WIDE=0: as the game has it) */
extern int ika_hud_wide;
static int chain_large = 1;        /* the OSD's "Chain box": large (the default) or as the game has it */
static int turned;                 /* the OSD's "Rotate" and "Flip", in quarters: a quarter to the left (1) or the right (3), in a
                                       frame on end; half way round (2), in the frame as it is */
static void hud_wide_set(int lines) {
    const char* e = getenv("IKA_HUD_WIDE");
    ika_hud_wide = lines < RD_HEIGHT && chain_large && !(e != NULL && atoi(e) == 0);
}                  /* the core's picture (IKA_RES; the game's 640 by 480 without) */

static void* gl_proc(const char* name) {
    void* p = pnd_get_proc(name);
    return area_proc(name, p != NULL ? p : dlsym(lib, name));
}

static void close_gl(void) {
    if (opened) {
        rd_gl1_quit();
        pnd_close();
        opened = 0;
    }
    if (lib != NULL) {
        dlclose(lib);
        lib = NULL;
    }
}

/* IKA_MISTER_NOGL=1 (a test without the core, e.g. under qemu-arm): no GL, the frame's draw, swap and read are no-ops */
static int nogl;

static int gl_open(void) {
    const char* path = getenv("IKA_LIBGL");
    const char* vsync = getenv("IKA_VSYNC");
    lib = dlopen(path != NULL ? path : PND_LIB, RTLD_NOW | RTLD_GLOBAL);
    if (lib == NULL) {
        fprintf(stderr, "gl: %s\n", dlerror());
        return 0;
    }
    *(void**)&pnd_open = dlsym(lib, "pnd_gl_open");
    *(void**)&pnd_swap_interval = dlsym(lib, "pnd_gl_swap_interval");
    *(void**)&pnd_swap = dlsym(lib, "pnd_gl_swap");
    *(void**)&pnd_resize = dlsym(lib, "pnd_gl_resize");
    *(void**)&pnd_close = dlsym(lib, "pnd_gl_close");
    *(void**)&pnd_get_proc = dlsym(lib, "pnd_gl_get_proc");
    if (pnd_open == NULL || pnd_swap == NULL || pnd_close == NULL || pnd_get_proc == NULL) {
        fprintf(stderr, "gl: not the Pinedra library\n");
        close_gl();
        return 0;
    }
    {   /* IKA_RES=WxH: the core's picture that size (640x240, the default: Pinedra's 240p, which a 15 kHz screen shows
           without interlace; the core fills half the pixels: stage 2's and 4's frames, which the core cannot fill at
           640x480 in a sixtieth, are mostly in time). The game's 640x480 is drawn into it whole */
        const char* r = getenv("IKA_RES");
        int ow, oh, osoft, ochain, orot;
        if (mister_options(&ow, &oh, &osoft, &ochain, &orot) != 0 && ow > 0 && oh > 0) {
            /* the OSD's options before IKA_RES: what the menu shows is what is drawn. Read here, once: a change in
               the OSD is for the game's next start */
            surf_w = ow, surf_h = oh, chain_large = ochain, turned = orot;
            fprintf(stderr, "gl: the OSD's options: the core's picture %dx%d, the 3D textures %s, the chain's box %s, %s\n",
                    surf_w, surf_h, osoft ? "soft" : "sharp", ochain ? "large" : "as the game's",
                    orot == 1 ? "turned to the left" : orot == 3 ? "turned to the right" : orot == 2 ? "upside down" : "not turned");
        } else if (r != NULL && sscanf(r, "%dx%d", &surf_w, &surf_h) == 2 && surf_w > 0 && surf_h > 0) {
            fprintf(stderr, "gl: IKA_RES: the core's picture %dx%d\n", surf_w, surf_h);
        } else {
            /* 240 lines unless told (chosen 2026-11-30: over the whole stages 0 to 7% of the frames late
               where 480 lines have up to 17%, and no interlace on a 15 kHz screen; IKA_RES=640x480, or the OSD's
               "Lines", for the 480) */
            surf_w = RD_WIDTH, surf_h = RD_HEIGHT / 2;
            fprintf(stderr, "gl: the core's picture %dx%d (IKA_RES=640x480: every line)\n", surf_w, surf_h);
        }
    }
    {   /* IKA_TURN=1, 2 or 3 (a test's, without the wrapper): turned as the OSD's "Rotate" and "Flip" */
        const char* t = getenv("IKA_TURN");
        if (t != NULL && atoi(t) >= 1 && atoi(t) <= 3) turned = atoi(t);
    }
    if (turned & 1) {
        /* the picture turned a quarter: the frame on end, the game drawn turned into it (rd_gl1_turn), for a screen
           that lies as a television's: 480 by 640 for the game's 640 by 480, 360 by 480 for 640 by 240 (three
           quarters each way: square pixels, about as many to fill). Pinedra's driver (0.5.77) shows a frame on end of
           up to 480 lines in a 4:3 one, 640 by 480 here, in its shape on every screen (before it, an analog screen
           spread it over its width); 480 by 640 is for HDMI alone (as the OSD says: the wrapper's items_set) */
        int w0 = surf_w, h0 = surf_h;
        if (surf_h < RD_HEIGHT) surf_w = 360, surf_h = 480;
        else surf_w = RD_HEIGHT, surf_h = RD_WIDTH;
        if (!pnd_open(surf_w, surf_h)) {
            fprintf(stderr, "gl: no %dx%d context for the turned picture: not turned\n", surf_w, surf_h);
            surf_w = w0, surf_h = h0, turned &= 2;     /* (upside down, if flipped, in the frame as it was) */
        } else {
            fprintf(stderr, "gl: the picture turned: the core's frame %dx%d\n", surf_w, surf_h);
        }
    }
    if (!(turned & 1) && !pnd_open(surf_w, surf_h)) {
        fprintf(stderr, "gl: no %dx%d context\n", surf_w, surf_h);
        if (surf_w == RD_WIDTH && surf_h == RD_HEIGHT) {
            close_gl();
            return 0;
        }
        surf_w = RD_WIDTH, surf_h = RD_HEIGHT;
        if (!pnd_open(surf_w, surf_h)) {
            close_gl();
            return 0;
        }
    }
    opened = 1;
    vsynced = pnd_swap_interval != NULL && (vsync == NULL || atoi(vsync) != 0);
    if (pnd_swap_interval != NULL) {
        pnd_swap_interval(vsynced);
    }
    /* CvS2's settings for the drawing: RGBA8 textures, sprite tiles pooled, the opaque list nearest first, the
       palettes expanded (CVS2_GL1's words, here IKA_GL1's) */
    /* merge (Ikaruga's): the opaque runs that share a GL state drawn together (rd_gl1.c, near_first) */
    /* order: the driver sorts the translucent list (as the PVR does, a pixel at a time): no sort and cuts of our own,
       which cost up to 16 ms in stage 1's heaviest frames; no difference seen in play */
    /* feed: the lists' ranges, runs and corner tests kept as the triangles come (rd.c), not found by passes here */
    /* tiny=0.5: a 3D strip's triangle under half a pixel of area not drawn (rd_gl1.c, strip_culled) */
    /* cutout: the translucent list's strips with a one-bit-alpha texture and opaque corners drawn as punch-through */
    /* strips: the lists kept and drawn as strips, a corner made once (rd.c's strip_store, rd_gl1.c's put_strip) */
    /* direct and sheets (rd_gl1.c, 2026-12-02): mended and checked on the PC's GL, but off: on the cabinet "direct" took
       stage 4 from 0.2% of the frames late to 16.7% (the render's time doubled: its batches drawn from the frame's
       whole array of corners), and "sheets" (100 draws a frame fewer) made no frame sooner. The words turn them on. */
    /* glowt: the offset colours (a lit model's highlights) corner by corner, by a second additive draw (rd_gl1.c,
       draw_glow), the translucent list's too: the PVR's lighting, where one a triangle drew flat bright triangles */
    /* k16m=14 ("keep16", 2026-12-03): the RGB565 and ARGB4444 textures and the palettes kept in the core's memory at
       their 16 bits (the core reads half as much): stage 4 as a game on the cabinet, 35 frames late where 77 were (the
       same build). Not ARGB1555 (1): Pinedra's driver (20261126) draws such a texture kept at 16 bits without its
       see-through texels (stage 2's girders solid); it stays at 32. The others checked against 32 bits on the cabinet,
       stage 2's boss: within 8 levels. "k1555=1" (unproven on the cabinet) sends ARGB1555 in the other order */
    {   /* IKA_GL1: the words; IKA_GL1_ADD: words more, after the ones in use (the launcher's look.txt: "lod=0") */
        static char words[512];
        const char* w = getenv("IKA_GL1"), *add = getenv("IKA_GL1_ADD");
        snprintf(words, sizeof words, "%s %s", w != NULL ? w : "less pool clut merge order feed glowt strips cutout tiny=0.5 k16m=14",
                 add != NULL ? add : "");
        rd_gl1_options(words);
    }
    {   /* the OSD's look after the words (a "lod=" among them is the launcher's of before) */
        int ow, oh, osoft, ochain, orot;
        if (mister_options(&ow, &oh, &osoft, &ochain, &orot) != 0) {
            rd_gl1_look(osoft);
        }
    }
    rd_gl1_turn(turned);
    rd_gl1_size(surf_w, surf_h), area_place();
    hud_wide_set(turned & 1 ? RD_HEIGHT : surf_h);      /* (turned, the game keeps three quarters of its lines at the least: the box as it is) */
    {   /* IKA_VIEW=w,h (a measurement): the picture drawn into that much of the screen's corner, so the core fills
           fewer pixels for the same triangles (is a late frame the core's fill, or its triangles?) */
        const char* v = getenv("IKA_VIEW");
        int w, h;
        if (v != NULL && sscanf(v, "%d,%d", &w, &h) == 2 && w > 0 && h > 0) {
            rd_gl1_size(w, h);
    hud_wide_set(h);
            hud_wide_set(h);
            fprintf(stderr, "gl: IKA_VIEW: the picture in %dx%d of the screen\n", w, h);
        }
    }
    if (!rd_gl1_init(gl_proc)) {
        close_gl();
        return 0;
    }
    return 1;
}

extern volatile const char *mister_phase;

/* ---- the drawing on a thread of its own (IKA_GLTHREAD=1; off by default, see mister_gl_init) ----
   As the PowerVR does on the board, a frame is drawn while the game makes the next: at kmRender the game's lists
   (rd's frame, with copies of the palette and the fog) are handed to the thread, which owns the GL (its context made
   there), draws them and shows them at the next vblank; the game goes on into the next frame in rd's other frame
   (rd_frame_flip). The game waits only for the frame before to be done: at kmRender before handing a new one, and at
   its vblank for the swap before (which keeps it to the display's rate, as the swap's own wait did). The picture is
   shown one frame later than before. ta.c keeps the textures a frame being drawn uses until it is done. */
static int threaded;
static pthread_t rthread;
static pthread_mutex_t rmx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t rcv = PTHREAD_COND_INITIALIZER;
static int r_init_done, r_init_ok, r_quit, r_read;
static RD_FRAME* r_frame;                   /* a frame to draw, NULL none */
static unsigned r_swaps_wanted, r_swaps_done;
static uint32_t r_pal[1024];
static RD_FOG r_fog;
static uint32_t* r_read_to;
RD_GL1_STATS mister_gl_stats;               /* the last frame drawn's, for the frame-time log (video.c) */
/* the thread's last frame, in microseconds, for the same log: from the hand-over to the draw's start, the draw, from
   its end to the swap's start, the swap */
uint32_t mister_gl_thr[4];
static uint64_t r_hand_us, r_drawn_us;
extern uint64_t mister_us(void);

static void log_affinity(const char* who) {
    cpu_set_t set;
    int c, n = 0;
    char cpus[32] = "";
    if (pthread_getaffinity_np(pthread_self(), sizeof set, &set) != 0) return;
    for (c = 0; c < 4; c++) if (CPU_ISSET(c, &set)) n += snprintf(cpus + n, sizeof cpus - n, "%s%d", n ? "," : "", c);
    fprintf(stderr, "gl: %s's thread on CPU %s\n", who, cpus);
}

static void* render_main(void* arg) {
    int ok;
    (void)arg;
    pthread_setname_np(pthread_self(), "ikaDraw");
    ok = gl_open();
    log_affinity("the drawing (as the driver left it)");
    {   /* pnd_gl_open pins the thread that opens it to CPU 0, with the game's: this one may run on either (IKA_DRAWCPU=n:
           that one only) */
        cpu_set_t set;
        const char* c = getenv("IKA_DRAWCPU");
        CPU_ZERO(&set);
        if (c != NULL) CPU_SET(atoi(c), &set);
        else CPU_SET(0, &set), CPU_SET(1, &set);
        pthread_setaffinity_np(pthread_self(), sizeof set, &set);
        log_affinity("the drawing");
    }
    pthread_mutex_lock(&rmx);
    r_init_ok = ok, r_init_done = 1;
    pthread_cond_broadcast(&rcv);
    pthread_mutex_unlock(&rmx);
    if (!ok) return 0;
    for (;;) {
        RD_FRAME* f;
        pthread_mutex_lock(&rmx);
        while (r_frame == NULL && r_swaps_done == r_swaps_wanted && !r_read && !r_quit) pthread_cond_wait(&rcv, &rmx);
        f = r_frame;
        pthread_mutex_unlock(&rmx);
        if (f != NULL) {                    /* the frame first, then its swap (asked for after it) */
            uint64_t t0 = mister_us();
            rd_gl1_draw_frame(f, r_pal, &r_fog);
            r_drawn_us = mister_us();
            mister_gl_thr[0] = (uint32_t)(t0 - r_hand_us), mister_gl_thr[1] = (uint32_t)(r_drawn_us - t0);
            pthread_mutex_lock(&rmx);
            mister_gl_stats = rd_gl1_stats;     /* the frame's, whole (the log reads these) */
            r_frame = NULL;
        } else if (r_read) {
            rd_gl1_read(r_read_to);
            pthread_mutex_lock(&rmx);
            r_read = 0;
        } else if (r_swaps_done != r_swaps_wanted) {
            uint64_t t0 = mister_us();
            pnd_swap();
            mister_gl_thr[2] = (uint32_t)(t0 - r_drawn_us), mister_gl_thr[3] = (uint32_t)(mister_us() - t0);
            pthread_mutex_lock(&rmx);
            r_swaps_done++;
        } else {                            /* the quit, with nothing left to do */
            close_gl();
            break;
        }
        pthread_cond_broadcast(&rcv);
        pthread_mutex_unlock(&rmx);
    }
    return 0;
}

/* the thread has nothing to do (the frame before drawn and shown) */
static void wait_idle(void) {
    pthread_mutex_lock(&rmx);
    while (r_frame != NULL || r_swaps_done != r_swaps_wanted || r_read) pthread_cond_wait(&rcv, &rmx);
    pthread_mutex_unlock(&rmx);
}

int mister_gl_init(void) {
    const char* t = getenv("IKA_GLTHREAD");
    if (getenv("IKA_MISTER_NOGL") != NULL && atoi(getenv("IKA_MISTER_NOGL")) != 0) {
        nogl = 1;
        return 1;
    }
    /* off by default: with Pinedra's driver the limit (a heavy frame's 12,000-14,000 triangles wait on its worker and the
       core), the thread gained nothing in stage 1 and showed the picture a frame later; IKA_GLTHREAD=1 turns it on */
    threaded = t != NULL && atoi(t) != 0;
    if (!threaded) {
        int ok = gl_open();
        log_affinity("the game (drawing too)");
        return ok;
    }
    if (pthread_create(&rthread, NULL, render_main, NULL) != 0) {
        threaded = 0;
        return gl_open();
    }
    pthread_mutex_lock(&rmx);
    while (!r_init_done) pthread_cond_wait(&rcv, &rmx);
    pthread_mutex_unlock(&rmx);
    log_affinity("the game");
    fprintf(stderr, "gl: the frames drawn on a thread of their own%s\n", r_init_ok ? "" : " (it could not open the GL)");
    if (!r_init_ok) {
        pthread_join(rthread, NULL);
        threaded = 0;
    }
    return r_init_ok;
}

void mister_gl_draw(void) {
    if (nogl) return;
    if (!threaded) {
        mister_phase = "drawing the frame (Pinedra GL)";
        rd_gl1_end_frame();
        mister_gl_stats = rd_gl1_stats;
        return;
    }
    mister_phase = "waiting for the frame before to be drawn";
    wait_idle();
    memcpy(r_pal, rd_palette, sizeof r_pal);
    r_fog = rd_fog;
    pthread_mutex_lock(&rmx);
    r_hand_us = mister_us();
    r_frame = rd_frame;
    pthread_cond_broadcast(&rcv);
    pthread_mutex_unlock(&rmx);
    if (!rd_frame_flip()) {                 /* no room for a second frame: this one drawn before the game goes on */
        wait_idle();
    }
}

/* The picture's size changed while the game runs, for a test only (IKA_RES_AT=frame:dir,...: 1 480 lines, 2 240,
   3 narrower, 4 wider; widths 640, 512, 480, 400, 320: the lines kept, the core's scaler stretching it to the screen).
   pnd_gl_resize keeps the context, its textures and its state; it is made between two frames, before anything is drawn
   into the next. Not with the drawing on its own thread. In play nothing changes while the game runs: the OSD's
   options (mister_options) are read once, as the game starts (above), and a change is for the next start or the OSD's
   "Reset game" (chosen 2026-12-01: nothing looked at frame by frame). Until then the control panel changed
   the size and the look, by Start and a button held with a direction. */
void mister_res_poll(void) {
    static const int widths[] = { 640, 512, 480, 400, 320 };
    static const char* at;
    static int at_done;
    extern int ika_frame_count;
    int dir = 0, w = surf_w, h = surf_h, i, k = 0;
    if (!at_done) {
        at = getenv("IKA_RES_AT"), at_done = 1;
    }
    if (at == NULL) return;
    while (*at != 0 && dir == 0) {                 /* frame:dir,... in the frames' order */
        int f = 0, d = 0;
        if (sscanf(at, "%d:%d", &f, &d) != 2 || ika_frame_count < f) break;
        dir = d;
        at = strchr(at, ',');
        if (at == NULL) at = "";
        else at++;
    }
    if (dir == 0 || nogl || threaded || pnd_resize == NULL || !opened) return;
    for (i = 0; i < (int)(sizeof widths / sizeof widths[0]); i++) {
        if (widths[i] == w) k = i;
    }
    if (dir == 1) h = 480;
    else if (dir == 2) h = 240;
    else if (dir == 3 && k + 1 < (int)(sizeof widths / sizeof widths[0])) w = widths[k + 1];
    else if (dir == 4 && k > 0) w = widths[k - 1];
    if (w == surf_w && h == surf_h) return;
    pnd_resize(w, h);                       /* (a size the core cannot show keeps the framebuffer: none of these) */
    surf_w = w, surf_h = h;
    rd_gl1_size(w, h);
    hud_wide_set(h);
    fprintf(stderr, "gl: the core's picture now %dx%d (frame %d)\n", w, h, ika_frame_count);
}

void mister_gl_swap(void) {
    if (nogl) return;
    if (!threaded) {
        mister_phase = "swapping the frame (pnd_gl_swap)";
        pnd_swap();
        return;
    }
    mister_phase = "waiting for the swap before";
    pthread_mutex_lock(&rmx);
    while (r_swaps_done != r_swaps_wanted) pthread_cond_wait(&rcv, &rmx);
    r_swaps_wanted++;
    pthread_cond_broadcast(&rcv);
    pthread_mutex_unlock(&rmx);
}

int mister_gl_vsynced(void) {
    return opened && vsynced;
}

void mister_gl_read(uint32_t* argb) {
    if (nogl) return;
    if (!threaded) {
        rd_gl1_read(argb);
        return;
    }
    wait_idle();
    pthread_mutex_lock(&rmx);
    r_read_to = argb, r_read = 1;
    pthread_cond_broadcast(&rcv);
    while (r_read) pthread_cond_wait(&rcv, &rmx);
    pthread_mutex_unlock(&rmx);
}

void mister_gl_exit(void) {
    if (!threaded) {
        close_gl();
        return;
    }
    wait_idle();
    pthread_mutex_lock(&rmx);
    r_quit = 1;
    pthread_cond_broadcast(&rcv);
    pthread_mutex_unlock(&rmx);
    pthread_join(rthread, NULL);
    threaded = 0;
}

/* ---- A CRT's visible area (Pinedra's Video page in the OSD, "CRT visible area", 80 to 99%: the wrapper's IKA_OSD_AREA;
   or PND_SAFE, 50 to 99, which wins as it does in the driver) ----
   Pinedra's driver reduces a 640 by 480 window only, into the middle of its frame. The picture of fewer lines (640 by
   240, or narrower) is reduced here the same way: drawn that much smaller in the middle of the core's frame, black
   around it. Not the picture turned a quarter (a frame on end). Read once, as the game starts: a change in the OSD is
   for the next start, as the driver's is. rd_gl1 draws its picture as if it were the frame's corner; the corners it
   sends in window coordinates it moves itself (rd_gl1_place), the rest is done here, in the GL's calls it is given
   (area_proc): the viewport moved, the scissor kept to the picture, the frame cleared black whole in the first frames
   (the driver's framebuffers keep it: nothing is drawn outside the scissor), the reads moved. So the drawing of each
   frame is the same code, and the profile-guided build's counts stay its. (At the file's end: lines added above would
   move the functions the counts are kept for) */
#define AREA_SCISSOR_TEST 0x0C11u
#define AREA_COLOR_BUFFER_BIT 0x4000u
static int area_x, area_y, area_w, area_h, area_blank;
static void (*area_gl_viewport)(int, int, int, int);
static void (*area_gl_scissor)(int, int, int, int);
static void (*area_gl_enable)(unsigned);
static void (*area_gl_disable)(unsigned);
static void (*area_gl_clear)(unsigned);
static void (*area_gl_clear_color)(float, float, float, float);
static void (*area_gl_read)(int, int, int, int, unsigned, unsigned, void*);

static void* area_lookup(const char* name) {
    void* p = pnd_get_proc(name);
    return p != NULL ? p : dlsym(lib, name);
}

static void area_place(void) {
    const char* e = getenv("PND_SAFE");
    int p, w, h;
    if (e == NULL) e = getenv("IKA_OSD_AREA");
    p = e != NULL ? atoi(e) : 0;
    if (p < 50 || p > 99 || (turned & 1) || (surf_w == RD_WIDTH && surf_h == RD_HEIGHT)) return;
    *(void**)&area_gl_viewport = area_lookup("glViewport");
    *(void**)&area_gl_scissor = area_lookup("glScissor");
    *(void**)&area_gl_enable = area_lookup("glEnable");
    *(void**)&area_gl_disable = area_lookup("glDisable");
    *(void**)&area_gl_clear = area_lookup("glClear");
    *(void**)&area_gl_clear_color = area_lookup("glClearColor");
    *(void**)&area_gl_read = area_lookup("glReadPixels");
    if (area_gl_viewport == NULL || area_gl_scissor == NULL || area_gl_enable == NULL || area_gl_disable == NULL ||
        area_gl_clear == NULL || area_gl_clear_color == NULL || area_gl_read == NULL) {
        fprintf(stderr, "gl: the CRT's visible area %d%%: not drawn (a GL call missing)\n", p);
        return;
    }
    /* even sizes, as the driver's (pnd_area_len): the frame's are even, so the margins above and below are equal */
    w = ((surf_w * p + 50) / 100) & ~1, h = ((surf_h * p + 50) / 100) & ~1;
    area_x = (surf_w - w) / 2, area_y = (surf_h - h) / 2, area_w = w, area_h = h;
    area_blank = 8;                         /* (more frames than the driver's ring of framebuffers) */
    rd_gl1_size(w, h);
    rd_gl1_place(area_x, area_y);
    fprintf(stderr, "gl: the CRT's visible area %d%%: the picture %dx%d in the middle of the core's %dx%d\n", p, w, h,
            surf_w, surf_h);
}

/* glViewport: rd_gl1's, at the frame's start (rd_gl1_draw_frame) or a picture's of the front end (rd_gl1_show) */
static void area_viewport(int x, int y, int w, int h) {
    if (area_blank > 0) {
        area_blank--;
        area_gl_disable(AREA_SCISSOR_TEST);
        area_gl_clear_color(0.0f, 0.0f, 0.0f, 1.0f);
        area_gl_clear(AREA_COLOR_BUFFER_BIT);
    }
    area_gl_viewport(x + area_x, y + area_y, w, h);
    area_gl_scissor(area_x, area_y, area_w, area_h);
    area_gl_enable(AREA_SCISSOR_TEST);
}

static void area_read(int x, int y, int w, int h, unsigned format, unsigned type, void* to) {
    area_gl_read(x + area_x, y + area_y, w, h, format, type, to);
}

/* the GL's call rd_gl1 is given for name (p, the library's): with a visible area, the viewport and the reads are ours */
static void* area_proc(const char* name, void* p) {
    if (area_w == 0 || p == NULL) return p;
    if (!strcmp(name, "glViewport")) return (void*)area_viewport;
    if (!strcmp(name, "glReadPixels")) return (void*)area_read;
    return p;
}
