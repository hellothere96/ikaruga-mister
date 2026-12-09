/*
 * rd_gl1.h  The frame drawn with OpenGL 1.4's fixed function (the MiSTer's Pinedra GPU)
 */

#ifndef RD_GL1_H
#define RD_GL1_H

#include <stdint.h>

#include "rd_list.h"

/* a GL entry point by name: dlsym on the MiSTer, SDL_GL_GetProcAddress on the PC */
typedef void* (*RD_GL_PROC)(const char* name);

/* 0 when an entry point is missing; the context is current */
int rd_gl1_init(RD_GL_PROC proc);
/* the frame's lists into the bound framebuffer at 0, 0, RD_WIDTH by RD_HEIGHT, or the size set */
void rd_gl1_end_frame(void);
/* f with this palette and fog: a frame the game has handed on, drawn on another thread while it fills the next */
void rd_gl1_draw_frame(RD_FRAME* f, const uint32_t* palette, const RD_FOG* fog);
void rd_gl1_size(int width, int height);
void rd_gl1_place(int x, int y);     /* that picture centred at x, y in a larger frame: its window corners moved (the caller moves the viewport) */
void rd_gl1_turn(int quarter);       /* the picture turned a quarter into a frame on end: 1 to the left, 3 to the right; 2 half way round (its own frame); 0 not */
/* the 3D textures' level in a smaller picture: 0 the sharp one, 1 the one below (softer, lighter on the GPU) */
void rd_gl1_look(int soft);
/* the PC's: the frames drawn into a framebuffer object of the GL's of width by height (made again at a new size), in
   a context another user shares (SDL's renderer). Bound, with the GL's state set as the drawing takes it, and the
   size set: its texture's name, 0 when the GL has no framebuffer objects. rd_gl1_release then leaves the state at the
   GL's defaults, framebuffer 0 bound, for the other user */
unsigned rd_gl1_offscreen(int width, int height);
void rd_gl1_release(void);
/* what it drew, as ARGB rows from the top (drawn larger, averaged; nothing when smaller) */
void rd_gl1_read(uint32_t* argb);
/* a picture made on the CPU, RD_WIDTH by RD_HEIGHT ARGB rows from the top, drawn over the whole frame */
void rd_gl1_show(const uint32_t* argb);
void rd_gl1_quit(void);

/* CVS2_GL1 words, also set by a front end: tex16 (16-bit textures as the GPU takes them, not RGBA8), up (drawn
   bottom row first), less (depth tests the other way, the opaque list nearest first), snap=N (the GPU's grid,
   N a pixel), deep=K, shallow=K (the translucent list's cuts), tl=N, cut=A (its triangles blended by their alpha
   drawn twice, solid texels first), pool (small textures drawn again and again kept), atlas, order, clut */
void rd_gl1_options(const char* words);
int rd_gl1_ordered(void);           /* the driver orders the translucent list */

typedef struct {
    int batches, tris, verts, uploads, textures, skipped, offset_lost;
    int solid;                      /* the batches of the opaque and punch-through lists (the rest translucent) */
    uint32_t us_cpu;                /* the thread's CPU time over the frame's build and draws (the rest: waiting) */
    int list_tris[3];               /* the frame's triangles in the opaque, punch-through and translucent lists */
    int runs, fixed_runs;           /* near_first's runs, and those kept where they were */
    int brk_state, brk_fog, brk_off, brk_list, brk_full;    /* what began each batch after the first */
    int bg_mode;                    /* the background plane: 1 a clear, 2 drawn first, 3 drawn after the opaque lists */
    int tiny;                       /* "tiny=A": triangles left out for their size */
    int direct_strips;              /* "direct": the strips drawn from the corners rd.c made */
    int cutouts;                    /* "cutout": the translucent list's strips drawn as punch-through */
    int slow_why[5];                /* ... by why: a far corner, a bad 1/w, flat shading, an offset not by glow, other */
    int strips, corners, slow_strips;   /* "strips": the frame's strips and their corners; those put a triangle at a time */
    int glow_tris, glow_draws;      /* "glow": the triangles drawn again for their offset colours, and the draws */
    int feed_bad;                   /* "fcheck": what rd.c's feed has that the passes found otherwise */
    int reused;                     /* corners sent once for several triangles of a batch (vertex) */
    int ordered, order_far, order_far_off;  /* the driver ordered the translucent list; its triangles past 4096 (which
                                               stop that), and those of them wholly off one side of the screen */
    uint32_t upload_bytes;
    uint32_t us_build, us_draw;     /* the lists put in order, drawing as it goes, and the last draws: a clock read
                                       a frame, not a draw or an upload (on the MiSTer each is a system call) */
} RD_GL1_STATS;

extern RD_GL1_STATS rd_gl1_stats;   /* the last frame's */

typedef struct {
    int textures;                   /* the GL textures held for the lists' (not the pool's) */
    size_t texels;                  /* their bytes as sent, mips too */
    size_t arrays;                  /* the cache's and the build's own arrays */
} RD_GL1_MEMORY;

void rd_gl1_memory(RD_GL1_MEMORY* m);

#endif
