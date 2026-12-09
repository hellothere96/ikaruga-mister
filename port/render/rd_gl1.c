/*
 * rd_gl1.c  The frame's lists drawn by OpenGL 1.4's fixed function, as rd_soft draws them
 *
 * Unit 0 shades with the texture (texture_env_combine), the next adds the offset colour, a constant a batch, and
 * the last mixes in the table fog: a ramp of the table's value over w, which a perspective-correct texture
 * coordinate equal to w reads. Depth: the frame's 1/w values laid out on the depth buffer, the 3D triangles'
 * range evenly and each flat 1/w outside it on a step of its own. A flat triangle goes in at its own pixels,
 * w 1; a 3D one as x * w, y * w, w. Translucent triangles are drawn far to near, in their order where level; those
 * blended by their alpha first where they are solid, with depth written (tl=).
 */

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <time.h>

#include "rd.h"
#include "rd_list.h"
#include "rd_gl1.h"
#include "rd_gl1_tex.h"
#include "rd_sys.h"

#if defined(_WIN32) && !defined(_WIN64)
#define GLCALL __stdcall
#else
#define GLCALL
#endif

typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef float GLfloat;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef double GLclampd;

enum {
    GL_TRIANGLES = 0x0004, GL_CULL_FACE = 0x0B44, GL_LIGHTING = 0x0B50, GL_FOG = 0x0B60, GL_DEPTH_TEST = 0x0B71,
    GL_ALPHA_TEST = 0x0BC0, GL_DITHER = 0x0BD0, GL_BLEND = 0x0BE2, GL_SCISSOR_TEST = 0x0C11, GL_TEXTURE_2D = 0x0DE1,
    GL_PERSPECTIVE_CORRECTION_HINT = 0x0C50, GL_NICEST = 0x1102, GL_UNPACK_ALIGNMENT = 0x0CF5, GL_PACK_ALIGNMENT = 0x0D05,
    GL_UNPACK_ROW_LENGTH = 0x0CF2,
    GL_NEVER = 0x0200, GL_LESS = 0x0201, GL_GEQUAL = 0x0206, GL_ALWAYS = 0x0207,
    GL_SRC_COLOR = 0x0300, GL_ONE_MINUS_SRC_COLOR = 0x0301, GL_SRC_ALPHA = 0x0302, GL_ONE_MINUS_SRC_ALPHA = 0x0303,
    GL_DST_ALPHA = 0x0304, GL_ONE_MINUS_DST_ALPHA = 0x0305, GL_DST_COLOR = 0x0306, GL_ONE_MINUS_DST_COLOR = 0x0307,
    GL_DEPTH_BUFFER_BIT = 0x0100, GL_COLOR_BUFFER_BIT = 0x4000,
    GL_UNSIGNED_BYTE = 0x1401, GL_UNSIGNED_INT = 0x1405, GL_FLOAT = 0x1406, GL_RGB = 0x1907, GL_RGBA = 0x1908,
    GL_UNSIGNED_SHORT_5_6_5 = 0x8363, GL_UNSIGNED_SHORT_4_4_4_4_REV = 0x8365, GL_UNSIGNED_SHORT_1_5_5_5_REV = 0x8366,
    GL_UNSIGNED_SHORT_5_5_5_1 = 0x8034,
    GL_TEXTURE_MAG_FILTER = 0x2800, GL_TEXTURE_MIN_FILTER = 0x2801, GL_TEXTURE_WRAP_S = 0x2802, GL_TEXTURE_WRAP_T = 0x2803,
    GL_NEAREST = 0x2600, GL_LINEAR = 0x2601, GL_NEAREST_MIPMAP_NEAREST = 0x2700, GL_LINEAR_MIPMAP_NEAREST = 0x2701,
    GL_REPEAT = 0x2901, GL_CLAMP_TO_EDGE = 0x812F, GL_MIRRORED_REPEAT = 0x8370, GL_TEXTURE_MAX_LEVEL = 0x813D,
    GL_TEXTURE_ENV = 0x2300, GL_TEXTURE_ENV_MODE = 0x2200, GL_TEXTURE_ENV_COLOR = 0x2201,
    GL_COMBINE = 0x8570, GL_COMBINE_RGB = 0x8571, GL_COMBINE_ALPHA = 0x8572,
    GL_SOURCE0_RGB = 0x8580, GL_SOURCE0_ALPHA = 0x8588, GL_OPERAND0_RGB = 0x8590, GL_OPERAND0_ALPHA = 0x8598,
    GL_REPLACE = 0x1E01, GL_MODULATE = 0x2100, GL_ADD = 0x0104, GL_INTERPOLATE = 0x8575,
    GL_TEXTURE = 0x1702, GL_CONSTANT = 0x8576, GL_PRIMARY_COLOR = 0x8577, GL_PREVIOUS = 0x8578,
    GL_TEXTURE_FILTER_CONTROL = 0x8500, GL_TEXTURE_LOD_BIAS = 0x8501, GL_TEXTURE0 = 0x84C0,
    GL_VERTEX_ARRAY = 0x8074, GL_COLOR_ARRAY = 0x8076, GL_TEXTURE_COORD_ARRAY = 0x8078,
    GL_MODELVIEW = 0x1700, GL_PROJECTION = 0x1701, GL_SMOOTH = 0x1D01,
    GL_MAX_TEXTURE_SIZE = 0x0D33, GL_ALPHA_BITS = 0x0D55, GL_DEPTH_BITS = 0x0D56, GL_MAX_TEXTURE_UNITS = 0x84E2,
    GL_VENDOR = 0x1F00, GL_RENDERER = 0x1F01, GL_VERSION = 0x1F02, GL_EXTENSIONS = 0x1F03,
    /* the Pinedra driver's GL_PND_ordered_translucency and GL_PND_window_vertices (driver 0.5.44) */
    GL_ORDERED_TRANSLUCENCY_PND = 0x1D100, GL_WINDOW_VERTICES_PND = 0x1D105, GL_LOWER_LEFT = 0x8CA1, GL_UPPER_LEFT = 0x8CA2,
    /* GL_EXT_paletted_texture */
    GL_COLOR_INDEX = 0x1900, GL_COLOR_INDEX4_EXT = 0x80E4, GL_COLOR_INDEX8_EXT = 0x80E5, GL_RGBA8 = 0x8058,
    GL_RGBA4 = 0x8056, GL_RGB5_A1 = 0x8057, GL_RGB565 = 0x8D62,
    /* framebuffer objects (GL 3.0, GL_ARB_framebuffer_object, GL_EXT_framebuffer_object) */
    GL_FRAMEBUFFER = 0x8D40, GL_RENDERBUFFER = 0x8D41, GL_COLOR_ATTACHMENT0 = 0x8CE0, GL_DEPTH_ATTACHMENT = 0x8D00,
    GL_FRAMEBUFFER_COMPLETE = 0x8CD5, GL_DEPTH_COMPONENT16 = 0x81A5, GL_DEPTH_COMPONENT24 = 0x81A6,
    GL_TEXTURE_RECTANGLE = 0x84F5
};

#define GL_FUNCS(X) \
    X(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) \
    X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(void, ClearDepth, (GLclampd)) \
    X(void, Clear, (GLbitfield)) \
    X(void, Enable, (GLenum)) \
    X(void, Disable, (GLenum)) \
    X(void, Hint, (GLenum, GLenum)) \
    X(void, DepthFunc, (GLenum)) \
    X(void, DepthMask, (GLboolean)) \
    X(void, BlendFunc, (GLenum, GLenum)) \
    X(void, AlphaFunc, (GLenum, GLfloat)) \
    X(void, ShadeModel, (GLenum)) \
    X(void, MatrixMode, (GLenum)) \
    X(void, LoadIdentity, (void)) \
    X(void, LoadMatrixf, (const GLfloat*)) \
    X(void, TexEnvi, (GLenum, GLenum, GLint)) \
    X(void, TexEnvf, (GLenum, GLenum, GLfloat)) \
    X(void, TexEnvfv, (GLenum, GLenum, const GLfloat*)) \
    X(void, GenTextures, (GLsizei, GLuint*)) \
    X(void, DeleteTextures, (GLsizei, const GLuint*)) \
    X(void, BindTexture, (GLenum, GLuint)) \
    X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
    X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*)) \
    X(void, TexParameteri, (GLenum, GLenum, GLint)) \
    X(void, TexParameterf, (GLenum, GLenum, GLfloat)) \
    X(void, PixelStorei, (GLenum, GLint)) \
    X(void, ActiveTexture, (GLenum)) \
    X(void, ClientActiveTexture, (GLenum)) \
    X(void, EnableClientState, (GLenum)) \
    X(void, DisableClientState, (GLenum)) \
    X(void, VertexPointer, (GLint, GLenum, GLsizei, const void*)) \
    X(void, ColorPointer, (GLint, GLenum, GLsizei, const void*)) \
    X(void, TexCoordPointer, (GLint, GLenum, GLsizei, const void*)) \
    X(void, DrawArrays, (GLenum, GLint, GLsizei)) \
    X(void, DrawElements, (GLenum, GLsizei, GLenum, const void*)) \
    X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*)) \
    X(void, GetIntegerv, (GLenum, GLint*)) \
    X(const unsigned char*, GetString, (GLenum)) \
    X(GLenum, GetError, (void))

/* rd_gl1_offscreen's, by their GL 3.0 names or the extensions' (the same calls) */
#define FBO_FUNCS(X) \
    X(void, GenFramebuffers, (GLsizei, GLuint*)) \
    X(void, DeleteFramebuffers, (GLsizei, const GLuint*)) \
    X(void, BindFramebuffer, (GLenum, GLuint)) \
    X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
    X(void, GenRenderbuffers, (GLsizei, GLuint*)) \
    X(void, DeleteRenderbuffers, (GLsizei, const GLuint*)) \
    X(void, BindRenderbuffer, (GLenum, GLuint)) \
    X(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei)) \
    X(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
    X(GLenum, CheckFramebufferStatus, (GLenum))

#define GL_PTR(ret, name, args) static ret(GLCALL* gl##name) args;
GL_FUNCS(GL_PTR)
FBO_FUNCS(GL_PTR)
static void(GLCALL* glUseProgram)(GLuint);
static RD_GL_PROC gl_proc;

RD_GL1_STATS rd_gl1_stats;

/* order: the translucent list given in its own order as window-space vertices, the driver ordering it as the PVR did
   (GL_PND_ordered_translucency, GL_PND_window_vertices); clut: a paletted texture sent as its indices and its colours,
   the driver making the texels on its own thread (GL_EXT_paletted_texture). Each where the driver has it */
static int order_want, clut_want, ord_on, ord_frame, ord_live, clut_on;
static int feed_check;               /* "fcheck" */
static int glow_on;                  /* "glow": the offset colours by a second draw (draw_glow) */
static int glow_trans;               /* "glowt": the translucent list's too, where the driver orders it */
static int strips_want;              /* "strips" */
/* "direct" (with "strips"): rd.c makes a strip's corners for the GL as it comes (RD_GV) and its triangles' indices,
   for the states state_kind says; a run of such strips is drawn with no more than the calls (put_direct). The depth,
   which is the frame's (layout_depth), comes from the projection matrix: z' = z3_b * z + z3_a * w with z 1. */
static int direct_want, direct_on, proj_direct, direct_matrix;
/* a batch's most triangles: CvS2's 64 kept its vertices in the cache for the GL's copy; "batch=N" another (each draw
   is a call into the driver, and Ikaruga's frames have a hundred times CvS2's triangles) */
static float batch_tris = 64.0f;
static int strip_share;              /* "share": a strip's corner looked for among the batch's (strip_vertex) */
/* "tiny=A" (Ikaruga's): a 3D strip's triangle under A pixels of area is not drawn (the game's own limit is 0.01, the
   PVR's cull value). A fifth of a heavy frame's triangles are under one pixel (the mothership's detail from afar),
   and most of those touch no pixel's centre. tiny2_bits: twice A (the cross product), on its bits; 0 off */
static uint32_t tiny2_bits;
/* "cutout" (Ikaruga's): a translucent strip whose texture has one bit of alpha (ARGB1555) and whose corners are all
   opaque is a cut-out (the mothership's ladders and railings: 1,004 of a frame's 1,490 translucent triangles), each
   texel wholly there or not. The game puts them in the translucent list, where the PVR orders every pixel, and so
   did the driver, at a quarter of its worker's time. Drawn as punch-through (the alpha test at a half, the depth
   written, the state's own blend for the filtered edges) after the opaque lists, they need no order; the translucent
   list's order is then for what is translucent. */
static int cutout_on;
static int far_tri(const RD_TRI* t);
static int winall_want, win_frame, win_live;     /* "winall": the opaque and punch-through lists in window coordinates too */
static void(GLCALL* glWindowOriginPND)(GLenum);
static void(GLCALL* glColorTableEXT)(GLenum, GLenum, GLsizei, GLenum, GLenum, const void*);

static int units;                   /* texture units: 3, offset on 1 and fog on 2; 2, both on 1, the offset lost */
static int fog_unit, offset_unit;
static int depth_bits;
static int lod_bias_ok;
static int tex16, upward, less, atlas, pool_on;
static int sheets_want, sheets_on;  /* "sheets": the small opaque textures drawn from shared pages (below) */
/* "keep16" (Ikaruga's, on Pinedra's driver): a texture stays in the GPU's memory at the 16 bits a texel the game
   has it in (the PVR's own three formats, and a palette whose colours are one of them), not at 32: the driver keeps a
   texture at its internal format's size, and what the core's texture cache misses cost goes by the bytes. The
   texels go as their 16 bits ("tex16") */
static int keep16_want, keep16;
/* "k16m=N" (to find a fault by): only the kinds of N's bits: 1 ARGB1555, 2 RGB565, 4 ARGB4444 textures, 8 palettes */
static float keep16_mask = 15.0f;
/* "k1555=1": ARGB1555's texels sent as 5_5_5_1 (red on top, alpha lowest) in place of 1_5_5_5_REV (alpha on top): on
   Pinedra's driver (20261126) a texture of the REV kind kept at 16 bits (GL_RGB5_A1) loses its see-through texels (the
   girders of stage 2 drawn solid), the REV texels into 32 bits are right; whether 5_5_5_1 is right there too. Not with
   the atlas (its tiles are made in the REV order) */
static float k1555_word;
static GLenum form_type[3];          /* (below: the 16-bit forms' types, form_type[0] set by "k1555") */
static float snap = 256.0f;         /* the GPU's grid, a pixel's parts; 0: corners sent as they are */
/* a translucent triangle whose farthest 1/w is past deep_k times its nearest is cut at the depths of the shallow ones
   (shallow_k) its box meets */
static float deep_k = 1.05f, shallow_k = 1.25f;
/* tl=: the translucent triangles blended by their alpha drawn twice (1: the deep ones, 2: every 3D one, 0: not), their
   texels of alpha cut= (of 255) and over first, each written to the depth buffer as an opaque one's, then the rest
   far to near behind none of them: a model on the translucent list (the desert's rally car), whose triangles no order
   draws right a pixel at a time, drawn as the PVR sorts it where it is solid */
static float tl_mode = 2.0f, tl_cut = 254.0f;
enum { TL_SOLID = RD_TRANS + 1, TL_REST };   /* the batches' lists of the two passes */
static uint32_t frame_no;
static RD_FRAME* fr;                /* the frame drawn, its palette (rd_gl1_pal) and its fog */
static const RD_FOG* frame_fog = &rd_fog;
static int out_w = RD_WIDTH, out_h = RD_HEIGHT, out_x, out_y;   /* (out_x, out_y: rd_gl1_place, at the end) */
uint32_t rd_gl1_cull_bits;          /* (rd_gl1_options; read by the game's strip writers, match/src/nj_cnk_strip.c) */
/* a corner sent in window coordinates (GL_PND_window_vertices: the driver's, in the picture's own pixels) is scaled to
   a picture that is not the game's 640 by 480 (the MiSTer's IKA_RES): the projection does it for the others */
static float win_sx = 1.0f, win_sy = 1.0f;
/* ... and moved half a row (a column) of the game's when the picture has fewer: the game draws its text and HUD texel
   for pixel, a pixel's centre on a texel's, so a picture of half the rows would take every other row of texels and
   none of the rows between (a letter's strokes one row thick gone). Half a row on, a pixel's centre is on the edge
   between two rows, and filtered (tex_params) it takes the half of each */
static float win_ox, win_oy, win_bx, win_by;   /* (win_bx, win_by: the move alone, the projection's) */
/* the picture turned a quarter (rd_gl1_turn: 1 to the left, the game's right side up; 3 to the right), into a frame as
   wide as the game's picture is high (480 by 640 for the game's 640 by 480): for a screen that lies as a television's,
   where the game is drawn for a monitor on its side. 2: turned half way round (upside down, "Flip"), in a frame of its
   own shape: for a monitor on its side the other way up. Drawn turned, at no cost of time; win_xy gives a corner sent
   in window coordinates its place, the projections the others' (a turn is no mirror: the triangles keep their
   winding, and the culling is as it was) */
static int turn;
#define WIN_XY(GX, GY, X, Y) do { \
        float wx_ = (X) + win_ox, wy_ = (Y) + win_oy; \
        if (turn == 0) (GX) = wx_ * win_sx, (GY) = wy_ * win_sy; \
        else if (turn == 1) (GX) = wy_ * win_sy, (GY) = (float)out_h - wx_ * win_sx; \
        else if (turn == 2) (GX) = (float)out_w - wx_ * win_sx, (GY) = (float)out_h - wy_ * win_sy; \
        else (GX) = (float)out_w - wy_ * win_sy, (GY) = wx_ * win_sx; \
    } while (0)
/* the level-of-detail bias for a smaller picture: by default a level sharper for each halving (240 lines: -1), so a
   texture keeps the detail the picture's unshrunk direction can show; IKA_GL1's "lod=N" another (0: the driver's
   own choice, the softest and the lightest on the core's texture cache) */
static float lod_small, lod_word = 99.0f;
static float lod_text;              /* "textlod=N": the bias of what the game draws unfiltered (-1 at 240 lines: its own texels) */
static int sharp_small;             /* "sharp": neither the move nor the filter: the texels as the game asks */
static void win_shift(void);
static int group_on;                /* "merge": the opaque runs drawn by their GL state (near_first) */
static int group_of_state(int st);
static void put_direct(int list, RD_STRIP* r);
static int cutout_state(const RD_STATE* s);
static void put_solid(int list, const RD_TRI* t);
static int by_class(const int* in, const int* cls, int* out, int n);
static GLuint fbo, fbo_tex, fbo_depth;  /* rd_gl1_offscreen's, drawn into in place of framebuffer 0 */
static int fbo_w, fbo_h, fbo_had;
static GLuint dummy_tex, fog_tex;

static void option(const char* words, const char* name, float* value) {
    const char* at = words != NULL ? strstr(words, name) : NULL;
    if (at != NULL) {
        *value = (float)atof(at + strlen(name));
    }
}

/* (win_sx and win_sy are the scales of the game's x and y: turned, its x runs along the frame's height) */
void rd_gl1_size(int width, int height) {
    out_w = width > 0 ? width : RD_WIDTH;
    out_h = height > 0 ? height : RD_HEIGHT;
    win_sx = (float)(turn & 1 ? out_h : out_w) / RD_WIDTH, win_sy = (float)(turn & 1 ? out_w : out_h) / RD_HEIGHT;
    win_shift();
}

/* 0: as the game draws; 1: turned a quarter to the left; 3: to the right; 2: half way round. Before rd_gl1_size */
void rd_gl1_turn(int quarter) {
    turn = quarter >= 1 && quarter <= 3 ? quarter : 0;
    rd_gl1_size(out_w, out_h);
}

void rd_gl1_look(int soft) {
    lod_word = soft ? 0.0f : 99.0f;
    win_shift();
}

static void win_shift(void) {
    {
        float least = win_sx < win_sy ? win_sx : win_sy, l = 0.0f;
        for (; least < 0.75f; least *= 2.0f) {
            l -= 1.0f;
        }
        lod_small = lod_word != 99.0f ? lod_word : l;
    }
    win_bx = !sharp_small && win_sx < 1.0f ? 0.5f : 0.0f, win_ox = win_bx + (turn == 2 ? -out_x : out_x) / win_sx;
    win_by = !sharp_small && win_sy < 1.0f ? 0.5f : 0.0f, win_oy = win_by + (turn == 2 ? -out_y : out_y) / win_sy;
}

void rd_gl1_options(const char* words) {
    tex16 = words != NULL && strstr(words, "tex16") != NULL;
    keep16_want = words != NULL && (strstr(words, "keep16") != NULL || strstr(words, "k16m=") != NULL);
    option(words, "k16m=", &keep16_mask);
    option(words, "k1555=", &k1555_word);
    option(words, "lod=", &lod_word);
    option(words, "hudmip=", &lod_text);
    sharp_small = words != NULL && strstr(words, "sharp") != NULL;
    win_shift();
    atlas = words != NULL && strstr(words, "atlas") != NULL;
    form_type[0] = k1555_word != 0.0f && !atlas ? GL_UNSIGNED_SHORT_5_5_5_1 : GL_UNSIGNED_SHORT_1_5_5_5_REV;
    sheets_want = words != NULL && strstr(words, "sheets") != NULL && strstr(words, "nosheets") == NULL;
    pool_on = words != NULL && strstr(words, "pool") != NULL;
    upward = words != NULL && strstr(words, "up") != NULL;
    less = words != NULL && strstr(words, "less") != NULL;
    order_want = words != NULL && strstr(words, "order") != NULL;
    clut_want = words != NULL && strstr(words, "clut") != NULL;
    group_on = words != NULL && strstr(words, "merge") != NULL;     /* (not "group": it holds "up") */
    winall_want = words != NULL && strstr(words, "winall") != NULL;
    glow_on = words != NULL && strstr(words, "glow") != NULL;
    glow_trans = words != NULL && strstr(words, "glowt") != NULL;
    /* "strips": the lists kept and drawn as strips (rd_list.h's RD_STRIP; needs "feed" and the driver's order) */
    strips_want = words != NULL && strstr(words, "strips") != NULL;
    strip_share = words != NULL && strstr(words, "share") != NULL;
    cutout_on = words != NULL && strstr(words, "cutout") != NULL;
    direct_want = words != NULL && strstr(words, "direct") != NULL;
    direct_matrix = words != NULL && strstr(words, "dmat") != NULL;
    {
        extern int rd_direct_test;
        float t = 0.0f;
        option(words, "dtest=", &t);
        rd_direct_test = (int)t;
    }
    /* "feed": the lists' facts taken from rd.c's feed (rd_list.h's RD_FEED) where the passes here found them;
       "fcheck": the passes made too and compared with it (a test; the frame-time log counts what differs) */
    rd_feed_on = words != NULL && strstr(words, "feed") != NULL;
    feed_check = words != NULL && strstr(words, "fcheck") != NULL;
    option(words, "snap=", &snap);
    option(words, "deep=", &deep_k);
    option(words, "shallow=", &shallow_k);
    option(words, "tl=", &tl_mode);
    option(words, "cut=", &tl_cut);
    option(words, "batch=", &batch_tris);
    {
        float a = 0.0f, d;
        option(words, "tiny=", &a);
        d = 2.0f * a;
        tiny2_bits = 0;
        if (a > 0.0f) {
            memcpy(&tiny2_bits, &d, sizeof d);
        }
        /* what a strip's maker tests its triangles' doubled areas against to leave strip_culled's test out (a strip of
           RD_S_TESTED): under it not drawn. The larger of "tiny" and the cull value, 0.02 */
        rd_gl1_cull_bits = strips_want ? (tiny2_bits > 0x3CA3D70Au ? tiny2_bits : 0x3CA3D70Au) : 0;
    }
}

/* ---- the GL's state, as last set ---- */

typedef struct {
    int on;                         /* GL_TEXTURE_2D */
    GLuint tex;
    int env;                        /* the combine set up, 0 none */
    GLint envv[15];                 /* its TEXTURE_ENV values, as set_combine sends them; 0 not known */
    uint32_t color;                 /* TEXTURE_ENV_COLOR, ARGB */
    float bias;
    int coords;                     /* its coordinate array */
} UNIT;

static struct {
    UNIT u[4];
    int active, client;
    int blend, src, dst;
    int depth_func, depth_mask, alpha_test, alpha_func;
} gs;

static void forget_binds(void) {
    int u;
    for (u = 0; u < 4; u++) {
        gs.u[u].tex = ~0u;
    }
}

static void active(int u) {
    if (gs.active != u) {
        gs.active = u;
        glActiveTexture(GL_TEXTURE0 + (GLenum)u);
    }
}

static void unit_on(int u, int on) {
    if (gs.u[u].on != on) {
        active(u);
        gs.u[u].on = on;
        (on ? glEnable : glDisable)(GL_TEXTURE_2D);
        glClientActiveTexture(GL_TEXTURE0 + (GLenum)u);
        (on ? glEnableClientState : glDisableClientState)(GL_TEXTURE_COORD_ARRAY);
    }
}

static void bind(int u, GLuint tex) {
    if (gs.u[u].tex != tex) {
        active(u);
        gs.u[u].tex = tex;
        glBindTexture(GL_TEXTURE_2D, tex);
    }
}

static void env_color(int u, uint32_t argb) {
    if (gs.u[u].color != argb) {
        float c[4];
        c[0] = (float)(argb >> 16 & 255) / 255.0f;
        c[1] = (float)(argb >> 8 & 255) / 255.0f;
        c[2] = (float)(argb & 255) / 255.0f;
        c[3] = (float)(argb >> 24) / 255.0f;
        active(u);
        gs.u[u].color = argb;
        glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, c);
    }
}

/* a combine: the function and three sources with their operands, for rgb then alpha */
typedef struct {
    GLenum rgb, rs[3], ro[3], alpha, as[3], ao[3];
} COMBINE;

/* only the values that change are sent: each glTexEnvi costs the driver's thread */
static void set_combine(int u, int key, const COMBINE* c) {
    GLenum name[15];
    GLint value[15];
    int i;
    if (gs.u[u].env == key) {
        return;
    }
    gs.u[u].env = key;
    name[0] = GL_TEXTURE_ENV_MODE, value[0] = GL_COMBINE;
    name[1] = GL_COMBINE_RGB, value[1] = (GLint)c->rgb;
    name[2] = GL_COMBINE_ALPHA, value[2] = (GLint)c->alpha;
    for (i = 0; i < 3; i++) {
        name[3 + 4 * i] = GL_SOURCE0_RGB + (GLenum)i, value[3 + 4 * i] = (GLint)c->rs[i];
        name[4 + 4 * i] = GL_OPERAND0_RGB + (GLenum)i, value[4 + 4 * i] = (GLint)c->ro[i];
        name[5 + 4 * i] = GL_SOURCE0_ALPHA + (GLenum)i, value[5 + 4 * i] = (GLint)c->as[i];
        name[6 + 4 * i] = GL_OPERAND0_ALPHA + (GLenum)i, value[6 + 4 * i] = (GLint)c->ao[i];
    }
    for (i = 0; i < 15; i++) {
        if (gs.u[u].envv[i] != value[i]) {
            active(u);
            gs.u[u].envv[i] = value[i];
            glTexEnvi(GL_TEXTURE_ENV, name[i], value[i]);
        }
    }
}

/* unit 0's shading: the TSP's instruction, the texel's alpha taken as 1 without tex_alpha (the constant's) */
static void shading_env(const RD_STATE* s) {
    COMBINE c;
    GLenum ta = s->tex_alpha ? GL_TEXTURE : GL_CONSTANT;
    int i;
    for (i = 0; i < 3; i++) {
        c.rs[i] = c.as[i] = GL_TEXTURE;
        c.ro[i] = GL_SRC_COLOR;
        c.ao[i] = GL_SRC_ALPHA;
    }
    switch (s->shading) {
    case RD_DECAL:
        c.rgb = GL_REPLACE;
        c.alpha = GL_REPLACE, c.as[0] = ta;
        break;
    case RD_MODULATE:
        c.rgb = GL_MODULATE, c.rs[1] = GL_PRIMARY_COLOR;
        c.alpha = GL_REPLACE, c.as[0] = ta;
        break;
    case RD_DECAL_ALPHA:
        if (s->tex_alpha) {
            c.rgb = GL_INTERPOLATE, c.rs[1] = GL_PRIMARY_COLOR, c.ro[2] = GL_SRC_ALPHA;
        } else {
            c.rgb = GL_REPLACE;
        }
        c.alpha = GL_REPLACE, c.as[0] = GL_PRIMARY_COLOR;
        break;
    default:
        c.rgb = GL_MODULATE, c.rs[1] = GL_PRIMARY_COLOR;
        c.alpha = GL_MODULATE, c.as[0] = ta, c.as[1] = GL_PRIMARY_COLOR;
        break;
    }
    set_combine(0, 1 + s->shading + 4 * s->tex_alpha, &c);
}

/* the offset added, the alpha kept */
static void offset_env(int u) {
    static const COMBINE c = { GL_ADD, { GL_PREVIOUS, GL_CONSTANT, GL_CONSTANT },
                               { GL_SRC_COLOR, GL_SRC_COLOR, GL_SRC_COLOR }, GL_REPLACE,
                               { GL_PREVIOUS, GL_PREVIOUS, GL_PREVIOUS }, { GL_SRC_ALPHA, GL_SRC_ALPHA, GL_SRC_ALPHA } };
    set_combine(u, 100, &c);
}

/* table fog: the fog colour mixed in by the ramp's value; table2: the fog colour, the value its alpha */
static void fog_env(int u, int table2) {
    static const COMBINE mix = { GL_INTERPOLATE, { GL_CONSTANT, GL_PREVIOUS, GL_TEXTURE },
                                 { GL_SRC_COLOR, GL_SRC_COLOR, GL_SRC_ALPHA }, GL_REPLACE,
                                 { GL_PREVIOUS, GL_PREVIOUS, GL_PREVIOUS }, { GL_SRC_ALPHA, GL_SRC_ALPHA, GL_SRC_ALPHA } };
    static const COMBINE two = { GL_REPLACE, { GL_CONSTANT, GL_CONSTANT, GL_CONSTANT },
                                 { GL_SRC_COLOR, GL_SRC_COLOR, GL_SRC_COLOR }, GL_REPLACE,
                                 { GL_TEXTURE, GL_TEXTURE, GL_TEXTURE }, { GL_SRC_ALPHA, GL_SRC_ALPHA, GL_SRC_ALPHA } };
    set_combine(u, table2 ? 201 : 200, table2 ? &two : &mix);
}

static void set_blend(int on, int src, int dst) {
    static const GLenum fs[8] = { 0, 1, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                                  GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA };
    static const GLenum fd[8] = { 0, 1, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                                  GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA };
    if (on != gs.blend) {
        gs.blend = on;
        (on ? glEnable : glDisable)(GL_BLEND);
    }
    if (on && (src != gs.src || dst != gs.dst)) {
        gs.src = src, gs.dst = dst;
        glBlendFunc(fs[src & 7], fd[dst & 7]);
    }
}

static void set_depth(int func, int mask) {
    static const int mirrored[8] = { RD_NEVER, RD_GREATER, RD_EQUAL, RD_GEQUAL, RD_LESS, RD_NOTEQUAL, RD_LEQUAL,
                                     RD_ALWAYS };
    func = less ? mirrored[func] : func;
    if (func != gs.depth_func) {
        gs.depth_func = func;
        glDepthFunc(GL_NEVER + (GLenum)func);
    }
    if (mask != gs.depth_mask) {
        gs.depth_mask = mask;
        glDepthMask((GLboolean)mask);
    }
}

/* 0 none; 1 punch-through's; 2 and 3 the solid texels of a translucent triangle drawn twice and the rest */
static void set_alpha_test(int test) {
    if (test != 0 && test != gs.alpha_func) {
        gs.alpha_func = test;
        glAlphaFunc(test == 3 ? GL_LESS : GL_GEQUAL, test == 1 ? 128.0f / 255.0f : tl_cut / 255.0f);
    }
    if ((test != 0) != (gs.alpha_test > 0) || gs.alpha_test < 0) {
        (test != 0 ? glEnable : glDisable)(GL_ALPHA_TEST);
    }
    gs.alpha_test = test;
}

/* ---- textures ---- */

typedef struct {
    const RD_TEXTURE* t;
    uint32_t serial, pal_hash;      /* its texels' and, for the palette formats, its palette's */
    int key;                        /* its palette + 1 (0 not a palette format) and its sampling (sampler()) */
    uint32_t used;
    GLuint name;
    int w, h, levels, format;       /* as made */
    int form;                       /* a palette format's 16-bit form (rd_gl1_tex.h), -1 RGBA8 */
    GLint min, mag, wrap_s, wrap_t; /* as last set, 0 none yet */
    float lodb;                     /* the level-of-detail bias as last set (a texture's own parameter) */
    int own;                        /* name holds the contents serial and pal_hash say, not the pool */
    int pool;                       /* its contents' pool slot, -1 none */
    uint32_t pool_gen;              /* the slot's, when found there */
} GTEX;

#define EVICT_FRAMES 600

static GTEX* gtex;
static int ngtex, maxgtex;
static int* hash;                   /* gtex's indices, -1 empty; 2 * maxgtex */
static uint32_t* conv;              /* a level made RGBA8 */
static size_t conv_room;

static int is_pal(const RD_TEXTURE* t) {
    return t->format == RD_PAL4 || t->format == RD_PAL8;
}

static uint32_t argb_to_rgba(uint32_t c) {
    return (c & 0xFF00FF00u) | (c >> 16 & 255) | (c & 255) << 16;
}

/* a palette's hash, made once a frame for each start and size: the frame's palette (rd_gl1_pal) is set as its drawing
   begins and not changed in it, and texture() asked it at every batch with a paletted texture (~225 a frame in stage
   4's late ones, 256 colours each) */
static uint32_t pal_hash(const RD_TEXTURE* t, int palette) {
    static uint32_t memo[1024][2];
    static uint32_t memo_frame[1024][2];
    int n = t->format == RD_PAL4 ? 16 : 256, i, big = n == 256;
    uint32_t h = 2166136261u;
    palette &= 1023;
    if (memo_frame[palette][big] == frame_no && frame_no != 0) {
        return memo[palette][big];
    }
    for (i = 0; i < n; i++) {
        h = (h ^ rd_gl1_pal[(palette + i) & 1023]) * 16777619u;
    }
    memo[palette][big] = h, memo_frame[palette][big] = frame_no;
    return h;
}

static uint32_t hash_of(const RD_TEXTURE* t, int key) {
    return ((uint32_t)((uintptr_t)t >> 4) + (uint32_t)key * 40503u) * 2654435761u & (uint32_t)(2 * maxgtex - 1);
}

static void rehash(void) {
    int i;
    for (i = 0; i < 2 * maxgtex; i++) {
        hash[i] = -1;
    }
    for (i = 0; i < ngtex; i++) {
        uint32_t h = hash_of(gtex[i].t, gtex[i].key);
        while (hash[h] >= 0) {
            h = (h + 1) & (uint32_t)(2 * maxgtex - 1);
        }
        hash[h] = i;
    }
}

static GTEX* entry(const RD_TEXTURE* t, int key) {
    uint32_t h;
    GTEX* e;
    if (maxgtex > 0) {
        for (h = hash_of(t, key); hash[h] >= 0; h = (h + 1) & (uint32_t)(2 * maxgtex - 1)) {
            e = &gtex[hash[h]];
            if (e->t == t && e->key == key) {
                return e;
            }
        }
    }
    if (ngtex == maxgtex) {
        int n = maxgtex ? maxgtex * 2 : 512;
        GTEX* p = realloc(gtex, (size_t)n * sizeof *p);
        int* q = realloc(hash, (size_t)n * 2 * sizeof *q);
        if (p != NULL) {
            gtex = p;
        }
        if (q != NULL) {
            hash = q;
        }
        if (p == NULL || q == NULL) {
            return NULL;
        }
        maxgtex = n;
        rehash();
    }
    e = &gtex[ngtex];
    memset(e, 0, sizeof *e);
    e->pool = -1;
    e->t = t;
    e->key = key;
    for (h = hash_of(t, key); hash[h] >= 0; h = (h + 1) & (uint32_t)(2 * maxgtex - 1)) {
    }
    hash[h] = ngtex++;
    return e;
}

/* texture names from a stock made at the start, a let-go texture's name given back to it: Pinedra's glGenTextures
   waits for the GPU, a frame or more in play */
#define NAMES (RD_POOL + 512)
static GLuint names[NAMES];
static int n_names;

static GLuint new_name(void) {
    if (n_names == 0) {
        glGenTextures(NAMES / 4, names);
        n_names = NAMES / 4;
    }
    return names[--n_names];
}

/* its storage let go, the name kept */
static void free_name(GLuint name) {
    static const uint32_t texel;
    if (name == 0) {
        return;
    }
    if (n_names == NAMES) {
        glDeleteTextures(1, &name);
        return;
    }
    bind(0, name);
    active(0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &texel);
    names[n_names++] = name;
}

static void evict(void) {
    int i, n = 0;
    for (i = 0; i < ngtex; i++) {
        if (frame_no - gtex[i].used > EVICT_FRAMES) {
            free_name(gtex[i].name);
        } else {
            gtex[n++] = gtex[i];
        }
    }
    if (n != ngtex) {
        ngtex = n;
        rehash();
        forget_binds();
    }
}

static const void* level_texels(const RD_TEXTURE* t, int k) {
    return k == 0 ? t->texels : t->mip[k];
}

static const GLenum form_format[3] = { GL_RGBA, GL_RGB, GL_RGBA };
static GLenum form_type[3] = { GL_UNSIGNED_SHORT_1_5_5_5_REV, GL_UNSIGNED_SHORT_5_6_5,
                                     GL_UNSIGNED_SHORT_4_4_4_4_REV };
static const GLenum form_kept[3] = { GL_RGB5_A1, GL_RGB565, GL_RGBA4 };

/* the internal format for texels sent as format and type: their own 16 bits where they are kept so (keep16) */
static GLint stored_as(GLenum format, GLenum type) {
    if (keep16 && type != GL_UNSIGNED_BYTE) {
        int form = type == form_type[0] ? 0 : type == GL_UNSIGNED_SHORT_5_6_5 ? 1 : 2;
        if ((int)keep16_mask >> form & 1) {
            return (GLint)form_kept[form];
        }
    }
    return format == GL_RGB ? GL_RGB : GL_RGBA;
}

/* ARGB1555's texels in GL_RGBA's 1_5_5_5_REV order (red lowest, alpha on top) to 5_5_5_1's ("k1555") */
static void rev_to_5551(uint16_t* p, int n) {
    int i;
    for (i = 0; i < n; i++) {
        uint32_t x = p[i];
        p[i] = (uint16_t)((x & 31) << 11 | (x >> 5 & 31) << 6 | (x >> 10 & 31) << 1 | x >> 15);
    }
}

/* level k's texels as GL takes them: format and type; a palette format's in form, -1 RGBA8 */
static const void* level_data(const RD_TEXTURE* t, int k, int palette, int form, int w, int h, GLenum* format,
                              GLenum* type) {
    size_t n = (size_t)w * h;
    const void* src = level_texels(t, k);
    if (n > conv_room) {
        uint32_t* p = realloc(conv, n * sizeof *p);
        if (p == NULL) {
            return NULL;
        }
        conv = p;
        conv_room = n;
    }
    if (tex16 && !is_pal(t)) {
        if (t->format == RD_RGB565) {
            *format = GL_RGB;
            *type = GL_UNSIGNED_SHORT_5_6_5;
            return src;
        }
        rd_gl1_swap16(src, (int)n, t->format, (uint16_t*)conv);
        if (t->format == 0 && form_type[0] == GL_UNSIGNED_SHORT_5_5_5_1) {
            rev_to_5551((uint16_t*)conv, (int)n);
        }
        *format = form_format[t->format];
        *type = form_type[t->format];
        return conv;
    }
    if (is_pal(t) && form >= 0) {
        rd_gl1_expand16(src, (int)n, t, palette, form, (uint16_t*)conv);
        if (form == 0 && form_type[0] == GL_UNSIGNED_SHORT_5_5_5_1) {
            rev_to_5551((uint16_t*)conv, (int)n);
        }
        *format = form_format[form];
        *type = form_type[form];
        return conv;
    }
    if (is_pal(t)) {
        rd_gl1_expand32(src, (int)n, t, palette, conv);
    } else {
        rd_gl1_rgba16(src, (int)n, t->format, conv);
    }
    *format = GL_RGBA;
    *type = GL_UNSIGNED_BYTE;
    return conv;
}

static uint32_t us_since(uint64_t t0) {
    return (uint32_t)((SDL_GetPerformanceCounter() - t0) * 1000000u / SDL_GetPerformanceFrequency());
}

/* t's GL texture for this palette, made or sent again as need be; 0 when it can't be had */
static GTEX pooled[RD_POOL];       /* the pool's slots' textures */

/* the texture of the pool's slot with the contents of t (in form), sent if they're new to it; NULL when the pool has
   no slot free */
static GTEX* pool_texture(GTEX* e, const RD_TEXTURE* t, int palette, int form, uint32_t ph) {
    int slot, r = rd_gl1_pool(t, palette, frame_no, &slot);
    GTEX* p;
    if (r < 0) {
        return NULL;
    }
    p = &pooled[slot];
    if (r == 1) {
        GLenum format, type;
        const void* d = level_data(t, 0, palette, form, t->width, t->height, &format, &type);
        if (d == NULL) {
            return NULL;
        }
        if (p->name == 0) {
            p->name = new_name();
        }
        bind(0, p->name);
        active(0);
        if (p->form != form || p->w == 0) {
            p->min = p->mag = p->wrap_s = p->wrap_t = 0, p->lodb = 0.0f;
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
            glTexImage2D(GL_TEXTURE_2D, 0, stored_as(format, type), t->width, t->height, 0, format, type, d);
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, t->width, t->height, format, type, d);
        }
        p->w = t->width, p->h = t->height, p->levels = 0, p->format = t->format, p->form = form;
        rd_gl1_stats.upload_bytes += (uint32_t)(t->width * t->height * (form < 0 ? 4 : 2));
        rd_gl1_stats.uploads++;
    }
    e->pool = slot;
    e->pool_gen = rd_gl1_pool_gen(slot);
    e->serial = t->serial;
    e->pal_hash = ph;
    return p;
}

/* a texture is kept once for each way it is sampled: Pinedra's driver redoes one whose filter or wrap changes, at
   several ms a time */
static int sampler(const RD_STATE* s) {
    return s->bilinear | (s->uv_mode & 15) << 1;
}

static int entries_of(const RD_TEXTURE* t) {
    return t->format == RD_PAL4 ? 16 : 256;
}

/* clut: e as its own paletted texture, its colours sent at every use and its indices when they change */
static GTEX* clut_texture(GTEX* e, const RD_TEXTURE* t, int palette, uint32_t ph) {
    int n = entries_of(t), k, remake = e->name == 0 || e->form != -2 || e->w != t->width || e->h != t->height ||
                                    e->levels != t->levels;
    int same = !remake && e->own && e->serial == t->serial, pform;
    uint32_t pt[256];
    for (k = 0; k < n; k++) {
        uint32_t c = rd_gl1_pal[(palette + k) & 1023];
        pt[k] = (c & 0xFF00FF00u) | (c >> 16 & 255) | (c & 255) << 16;
    }
    e->pool = -1;
    if (e->name == 0) {
        e->name = new_name();
    }
    bind(0, e->name);
    active(0);
    if (remake) {
        e->min = e->mag = e->wrap_s = e->wrap_t = 0, e->lodb = 0.0f;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, t->levels);
    }
    /* (the driver keeps the texels it makes at the palette's internal format's size) */
    pform = keep16 && ((int)keep16_mask & 8) ? rd_gl1_pal_form(t, palette) : -1;
    glColorTableEXT(GL_TEXTURE_2D, pform >= 0 ? form_kept[pform] : GL_RGBA8, n, GL_RGBA, GL_UNSIGNED_BYTE, pt);
    for (k = 0; !same && k <= t->levels; k++) {
        int w = t->width >> k, h = t->height >> k;
        w = w < 1 ? 1 : w;
        h = h < 1 ? 1 : h;
        if (remake) {
            glTexImage2D(GL_TEXTURE_2D, k, n == 16 ? GL_COLOR_INDEX4_EXT : GL_COLOR_INDEX8_EXT, w, h, 0, GL_COLOR_INDEX,
                         GL_UNSIGNED_BYTE, level_texels(t, k));
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, k, 0, 0, w, h, GL_COLOR_INDEX, GL_UNSIGNED_BYTE, level_texels(t, k));
        }
        rd_gl1_stats.upload_bytes += (uint32_t)(w * h);
    }
    rd_gl1_stats.uploads += !same;
    e->serial = t->serial;
    e->pal_hash = ph;
    e->w = t->width, e->h = t->height, e->levels = t->levels, e->format = t->format, e->form = -2;
    e->own = 1;
    return e;
}

static GTEX* texture(const RD_TEXTURE* t, int palette, int sampling) {
    int pal = is_pal(t), k, remake, form;
    uint32_t ph;
    GTEX* e;
    if (t->texels == NULL || t->width < 1 || t->height < 1) {
        return NULL;
    }
    palette = pal ? palette & 1023 : -1;
    e = entry(t, (palette + 1) | sampling << 11);
    if (e == NULL) {
        return NULL;
    }
    e->used = frame_no;
    ph = pal ? pal_hash(t, palette) : 0;
    if (e->pool >= 0 && e->serial == t->serial && e->pal_hash == ph && rd_gl1_pool_gen(e->pool) == e->pool_gen) {
        rd_gl1_pool_use(e->pool, frame_no);
        return &pooled[e->pool];
    }
    if (e->name != 0 && e->own && e->serial == t->serial && e->pal_hash == ph) {
        return e;
    }
    form = pal && tex16 ? rd_gl1_pal_form(t, palette) : -1;
    if (clut_on && pal) {
        return clut_texture(e, t, palette, ph);
    }
    e->pool = -1;
    e->own = 0;
    if (pool_on && rd_gl1_pool_texture(t)) {
        GTEX* p = pool_texture(e, t, palette, form, ph);
        if (p != NULL) {
            return p;
        }
    }
    remake = e->name == 0 || e->w != t->width || e->h != t->height || e->levels != t->levels || e->format != t->format ||
             e->form != form;
    if (e->name == 0) {
        e->name = new_name();
    }
    bind(0, e->name);
    active(0);
    if (remake) {
        e->min = e->mag = e->wrap_s = e->wrap_t = 0, e->lodb = 0.0f;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, t->levels);
    }
    for (k = 0; k <= t->levels; k++) {
        int w = t->width >> k, h = t->height >> k;
        GLenum format, type;
        const void* d;
        w = w < 1 ? 1 : w;
        h = h < 1 ? 1 : h;
        d = level_data(t, k, palette, form, w, h, &format, &type);
        if (d == NULL) {
            return NULL;
        }
        if (remake) {
            glTexImage2D(GL_TEXTURE_2D, k, stored_as(format, type), w, h, 0, format, type, d);
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, k, 0, 0, w, h, format, type, d);
        }
        rd_gl1_stats.upload_bytes += (uint32_t)(w * h * (type == GL_UNSIGNED_BYTE ? 4 : 2));
    }
    rd_gl1_stats.uploads++;
    e->serial = t->serial;
    e->pal_hash = ph;
    e->w = t->width, e->h = t->height, e->levels = t->levels, e->format = t->format, e->form = form;
    e->own = 1;
    return e;
}

static int meas_skip(void);
static void tex_params(GTEX* e, const RD_STATE* s) {
    int bil = s->bilinear && !(meas_skip() & 16);
    GLint mag, min;
    /* a picture drawn in fewer lines or columns than the game's (240 lines: Pinedra's 240p): the text and the HUD,
       which the game draws texel for pixel and unfiltered, would lose every other row of their texels, and a letter's
       strokes one row thick with them. Filtered, a pixel's centre falls on the edge between two such rows and takes
       the half of each (along the other way it still falls on a texel's centre: nothing is blurred there).
       IKA_GL1's "sharp" leaves them as the game asks */
    if (!sharp_small && (win_sy < 1.0f || win_sx < 1.0f)) {
        bil = 1;
    }
    mag = bil ? GL_LINEAR : GL_NEAREST;
    GLint ws = s->uv_mode & 2 ? GL_CLAMP_TO_EDGE : s->uv_mode & 8 ? GL_MIRRORED_REPEAT : GL_REPEAT;
    GLint wt = s->uv_mode & 1 ? GL_CLAMP_TO_EDGE : s->uv_mode & 4 ? GL_MIRRORED_REPEAT : GL_REPEAT;
    min = e->levels > 0 ? (bil ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST) : mag;
    if (e->mag != mag) {
        e->mag = mag;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag);
    }
    if (e->min != min) {
        e->min = min;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min);
    }
    if (e->wrap_s != ws) {
        e->wrap_s = ws;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, ws);
    }
    if (e->wrap_t != wt) {
        e->wrap_t = wt;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wt);
    }
    {   /* a smaller picture's level-of-detail bias (lod_small; lod_text for what the game draws unfiltered, its text
           and HUD): the texture's own parameter, which Pinedra's driver takes (its texture environment's it does not) */
        float want = s->bilinear ? lod_small : lod_text;
        if (e->lodb != want) {
            e->lodb = want;
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, want);
        }
    }
}

/* ---- the sprites' tiles ---- */

static GTEX pages[RD_FORMS];        /* a form's atlas page, name 0 not made */
static int* st_at;                  /* each state's tile in its page (x + y * RD_ATLAS), -1 none */
static int* st_key;                 /* the first state drawn as it is: its batch's */
static uint8_t* st_form;
static int room_at, room_key, room_form;
static uint16_t tile_texels[RD_SLOT * RD_SLOT];

static int grow(void** p, int* room, int want, size_t size);

static GTEX* page(int form) {
    GTEX* e = &pages[form];
    if (e->name == 0) {
        glGenTextures(1, &e->name);
        bind(0, e->name);
        active(0);
        glTexImage2D(GL_TEXTURE_2D, 0, stored_as(form_format[form], form_type[form]), RD_ATLAS, RD_ATLAS, 0, form_format[form],
                     form_type[form], NULL);
        e->w = e->h = RD_ATLAS;
        e->levels = 0;
        e->min = e->mag = e->wrap_s = e->wrap_t = 0, e->lodb = 0.0f;
    }
    return e;
}

/* the 15 bytes before origin: what a batch draws with but the texture */
static unsigned state_hash(const RD_STATE* s, int form) {
    const uint8_t* b = (const uint8_t*)s;
    unsigned h = 2166136261u ^ (unsigned)form;
    int i;
    for (i = 0; i < 15; i++) {
        h = (h ^ b[i]) * 16777619u;
    }
    return h;
}

/* each state's tile, sent if need be; the states that differ only by their tile drawn as one */
static void tiles(void) {
    static int first[512];          /* state + 1 */
    int n = fr->nstates, i;
    if (!grow((void**)&st_at, &room_at, n + 1, sizeof *st_at) || !grow((void**)&st_key, &room_key, n + 1, sizeof *st_key) ||
        !grow((void**)&st_form, &room_form, n + 1, 1)) {
        atlas = 0;
        return;
    }
    memset(first, 0, sizeof first);
    for (i = 0; i < n; i++) {
        const RD_STATE* s = &fr->states[i];
        int form, at, r;
        st_at[i] = -1;
        st_key[i] = i;
        if (!atlas || !rd_gl1_tile_state(s) || s->fog == RD_FOG_TABLE2 ||
            (form = rd_gl1_pal_form(s->tex, s->palette & 1023)) < 0) {
            continue;
        }
        r = rd_gl1_tile(s->tex, s->palette & 1023, form, frame_no, &at, tile_texels);
        if (r < 0) {
            continue;
        }
        if (r > 0) {
            GTEX* e = page(form);
            bind(0, e->name);
            active(0);
            glTexSubImage2D(GL_TEXTURE_2D, 0, at % RD_ATLAS - 1, at / RD_ATLAS - 1, RD_SLOT, RD_SLOT, form_format[form],
                            form_type[form], tile_texels);
            rd_gl1_stats.uploads++;
            rd_gl1_stats.upload_bytes += RD_SLOT * RD_SLOT * 2;
        }
        st_at[i] = at;
        st_form[i] = (uint8_t)form;
        {
            unsigned h = state_hash(s, form) & 511;
            for (; first[h] != 0; h = (h + 1) & 511) {
                const RD_STATE* o = &fr->states[first[h] - 1];
                if (st_form[first[h] - 1] == form && memcmp(o, s, 15) == 0) {
                    st_key[i] = first[h] - 1;
                    break;
                }
            }
            if (first[h] == 0) {
                first[h] = i + 1;
            }
        }
    }
}

/* ---- "sheets" (Ikaruga's, 2026-12-02): the small opaque textures drawn from shared pages ----
   A frame of stage 4's pinwheel section draws ~165 opaque batches for ~150 textures, most of them 16 to 64 texels a
   side, clamped both ways, without mip levels of their own: a batch, a set_state and a glDrawElements, each. Here such
   a texture is a tile in a 512 by 512 RGBA page, and the states that differ only by their tile are one GL state (one
   batch, "merge" sorting the runs by it). A tile is drawn in an aligned square slot twice its size, the rest its edge
   texels carried out (half the tile's size each way): the filter at its edge reads its own edge, as the clamp did, and
   the mip levels Pinedra's driver makes of a page (PND_MIPMAPS) take each slot apart from the others, as a level's
   texel lies in one aligned slot. A state is one only when every corner of it this frame has its u and v within
   -0.25 to 1.25 (rd.c's uvwide); the filtered and the unfiltered have pages of their own (the driver makes a texture
   again when its filter changes). A page's slots come from 128-texel blocks, each block of one slot size. */
#define SH_PAGE 512
#define SH_BLK 128
#define SH_NB (SH_PAGE / SH_BLK)
#define SH_PAGES 8
#define SH_TILES 2048
#define SH_HASH 4096
typedef struct {
    GTEX g;
    int bil;
    uint8_t cls[SH_NB * SH_NB];         /* a block's slot size, 0 free */
    uint64_t used[SH_NB * SH_NB];       /* its slots given */
} SHPAGE;
typedef struct {
    const RD_TEXTURE* t;                /* NULL: free */
    int palette, bil, w, h;
    uint32_t serial, ph, used;
    int page, x, y, slot;
} SHTILE;
static SHPAGE sh_pages[SH_PAGES];
static int sh_npages;
static SHTILE sh_tiles[SH_TILES];
static int16_t sh_hash[SH_HASH];        /* tile + 1, 0 empty: open addressing, made again when a tile is let go */
static int* sh_page;                    /* each state's page this frame, -1 none */
static float* sh_uv;                    /* and its u0, du, v0, dv */
static int room_shp, room_shuv, sh_states;
static uint32_t* sh_buf;
static int sh_buf_room;

static int sheet_state(const RD_STATE* s) {
    const RD_TEXTURE* t = s->tex;
    return s->list == RD_OPAQUE && t != NULL && t->texels != NULL && t->levels == 0 && t->width <= 64 && t->height <= 64 &&
           t->width >= 4 && t->height >= 4 && (s->uv_mode & 15) == 3 && s->fog != RD_FOG_TABLE2;
}

static unsigned sh_hash_of(const RD_TEXTURE* t, int palette, int bil) {
    return ((((unsigned)((uintptr_t)t >> 4) ^ (unsigned)palette * 40503u) + (unsigned)bil * 0x9E3779B1u) * 2654435761u) >> 20 &
           (SH_HASH - 1);
}

static SHTILE* sh_find(const RD_TEXTURE* t, int palette, int bil) {
    unsigned h = sh_hash_of(t, palette, bil);
    for (; sh_hash[h]; h = (h + 1) & (SH_HASH - 1)) {
        SHTILE* e = &sh_tiles[sh_hash[h] - 1];
        if (e->t == t && e->palette == palette && e->bil == bil) {
            return e;
        }
    }
    return NULL;
}

static void sh_insert(int i) {
    unsigned h = sh_hash_of(sh_tiles[i].t, sh_tiles[i].palette, sh_tiles[i].bil);
    while (sh_hash[h]) {
        h = (h + 1) & (SH_HASH - 1);
    }
    sh_hash[h] = (int16_t)(i + 1);
}

static void sh_rehash(void) {
    int i;
    memset(sh_hash, 0, sizeof sh_hash);
    for (i = 0; i < SH_TILES; i++) {
        if (sh_tiles[i].t != NULL) {
            sh_insert(i);
        }
    }
}

static int sh_new_page(int bil) {
    SHPAGE* p;
    if (sh_npages == SH_PAGES) {
        return -1;
    }
    p = &sh_pages[sh_npages];
    memset(p, 0, sizeof *p);
    p->bil = bil;
    glGenTextures(1, &p->g.name);
    bind(0, p->g.name);
    active(0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, stored_as(GL_RGBA, GL_UNSIGNED_BYTE), SH_PAGE, SH_PAGE, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    p->g.w = p->g.h = SH_PAGE;
    p->g.form = -1;
    p->g.own = 1;
    p->g.pool = -1;
    return sh_npages++;
}

/* a slot of this size in a page of this filter: 0 none (every page full) */
static int sh_alloc(int bil, int slot, int* page, int* x, int* y) {
    int c = SH_BLK / slot, n = c * c, pass, pi, b;
    uint64_t full = n == 64 ? ~(uint64_t)0 : ((uint64_t)1 << n) - 1;
    for (pass = 0; pass < 3; pass++) {
        for (pi = 0; pi < sh_npages; pi++) {
            SHPAGE* p = &sh_pages[pi];
            if (p->bil != bil) {
                continue;
            }
            for (b = 0; b < SH_NB * SH_NB; b++) {
                int k;
                if (pass == 0 ? p->cls[b] != slot || p->used[b] == full : p->cls[b] != 0) {
                    continue;
                }
                p->cls[b] = (uint8_t)slot;
                for (k = 0; k < n && (p->used[b] >> k & 1); k++) {
                }
                p->used[b] |= (uint64_t)1 << k;
                *page = pi;
                *x = (b % SH_NB) * SH_BLK + (k % c) * slot;
                *y = (b / SH_NB) * SH_BLK + (k / c) * slot;
                return 1;
            }
        }
        if (pass == 1 && sh_new_page(bil) < 0) {
            return 0;
        }
    }
    return 0;
}

static void sh_free(SHTILE* e) {
    SHPAGE* p = &sh_pages[e->page];
    int b = e->x / SH_BLK + e->y / SH_BLK * SH_NB, c = SH_BLK / e->slot;
    int k = (e->x % SH_BLK) / e->slot + (e->y % SH_BLK) / e->slot * c;
    p->used[b] &= ~((uint64_t)1 << k);
    if (p->used[b] == 0) {
        p->cls[b] = 0;
    }
    e->t = NULL;
}

/* the tiles not drawn for a second let go; how many */
static int sh_evict(void) {
    int i, n = 0;
    for (i = 0; i < SH_TILES; i++) {
        if (sh_tiles[i].t != NULL && frame_no - sh_tiles[i].used > 60) {
            sh_free(&sh_tiles[i]);
            n++;
        }
    }
    if (n) {
        sh_rehash();
    }
    return n;
}

/* its texels into its slot, the edges carried out to the slot's sides; 0 when they could not be made */
static int sh_send(SHTILE* e, const RD_TEXTURE* t, int palette) {
    GLenum format, type;
    const uint32_t* src = (const uint32_t*)level_data(t, 0, palette, -1, t->width, t->height, &format, &type);
    int bx = (e->slot - t->width) / 2, by = (e->slot - t->height) / 2, sx, sy;
    if (src == NULL || format != GL_RGBA || type != GL_UNSIGNED_BYTE ||
        !grow((void**)&sh_buf, &sh_buf_room, e->slot * e->slot, sizeof *sh_buf)) {
        return 0;
    }
    for (sy = 0; sy < e->slot; sy++) {
        int ty = sy - by < 0 ? 0 : sy - by >= t->height ? t->height - 1 : sy - by;
        const uint32_t* row = &src[ty * t->width];
        uint32_t* out = &sh_buf[sy * e->slot];
        for (sx = 0; sx < e->slot; sx++) {
            int tx = sx - bx < 0 ? 0 : sx - bx >= t->width ? t->width - 1 : sx - bx;
            out[sx] = row[tx];
        }
    }
    bind(0, sh_pages[e->page].g.name);
    active(0);
    glTexSubImage2D(GL_TEXTURE_2D, 0, e->x, e->y, e->slot, e->slot, GL_RGBA, GL_UNSIGNED_BYTE, sh_buf);
    rd_gl1_stats.uploads++;
    rd_gl1_stats.upload_bytes += (uint32_t)(e->slot * e->slot * 4);
    return 1;
}

/* each state's sheet this frame (after tiles(): the frame's states made, none of its batches yet) */
static void sheets_states(void) {
    int n = fr->nstates, i;
    sh_states = 0;
    if (!grow((void**)&sh_page, &room_shp, n + 1, sizeof *sh_page) || !grow((void**)&sh_uv, &room_shuv, 4 * (n + 1), sizeof *sh_uv)) {
        sheets_on = 0;
        return;
    }
    for (i = 0; i < n; i++) {
        const RD_STATE* s = &fr->states[i];
        const RD_TEXTURE* t = s->tex;
        int bil = s->bilinear != 0, palette, slot;
        uint32_t ph;
        SHTILE* e;
        sh_page[i] = -1;
        if (!sheet_state(s) || fr->uvwide[i]) {
            continue;
        }
        palette = is_pal(t) ? s->palette & 1023 : 0;
        slot = 2 * (t->width > t->height ? t->width : t->height);
        ph = is_pal(t) ? pal_hash(t, palette) : 0;
        e = sh_find(t, palette, bil);
        if (e != NULL && (e->w != t->width || e->h != t->height)) {     /* (its RD_TEXTURE a texture of another size now) */
            sh_free(e);
            sh_rehash();
            e = NULL;
        }
        if (e == NULL) {
            int k, page, x, y;
            for (k = 0; k < SH_TILES && sh_tiles[k].t != NULL; k++) {
            }
            if (k == SH_TILES || (!sh_alloc(bil, slot, &page, &x, &y) && !(sh_evict() && sh_alloc(bil, slot, &page, &x, &y)))) {
                continue;
            }
            for (k = 0; k < SH_TILES && sh_tiles[k].t != NULL; k++) {    /* (sh_evict may have freed one before) */
            }
            e = &sh_tiles[k];
            e->t = t, e->palette = palette, e->bil = bil, e->w = t->width, e->h = t->height;
            e->page = page, e->x = x, e->y = y, e->slot = slot;
            e->serial = t->serial + 1;              /* (not sent yet) */
            sh_insert(k);
        }
        if (e->serial != t->serial || e->ph != ph) {
            if (!sh_send(e, t, palette)) {
                continue;
            }
            e->serial = t->serial, e->ph = ph;
        }
        e->used = frame_no;
        sh_page[i] = e->page;
        sh_uv[4 * i] = (float)(e->x + (slot - t->width) / 2) / SH_PAGE;
        sh_uv[4 * i + 1] = (float)t->width / SH_PAGE;
        sh_uv[4 * i + 2] = (float)(e->y + (slot - t->height) / 2) / SH_PAGE;
        sh_uv[4 * i + 3] = (float)t->height / SH_PAGE;
        sh_states++;
    }
}

/* a state's sheet tile's u, v map, NULL when it has none */
static const float* sh_map(int st) {
    return sheets_on && sh_page[st] >= 0 ? &sh_uv[4 * st] : NULL;
}

/* ---- the frame's depth layout ---- */

#define SLOT_STEP 4                 /* depth units a flat 1/w outside the 3D range */

/* 1/w values are compared as their bits, which rise with them where they are positive: on the MiSTer's
   Cortex-A9 a float comparison stalls the pipeline */
#define USABLE_END 0x7149F2CAu      /* 1e30f's bits */

static float lo3, hi3;              /* the 3D triangles' 1/w */
static uint32_t lo3b, hi3b;         /* and their bits */
static double d_lo3, d_scale3;
static int scaled3;                 /* d_scale3 > 0 */      /* their depths: d_lo3 + (z - lo3) * d_scale3 */
static double z3_a, z3_b;          /* and the GPU's, depth_of(z) * 2 - 1, as z3_a + z * z3_b */
static uint32_t* flats;             /* the flat 1/w values outside it, sorted, each once (bits) */
static int nflats, maxflats, nbelow;
static double unit_d;               /* a depth unit */

static uint32_t zbits(float z) {
    uint32_t u;
    memcpy(&u, &z, sizeof u);
    return u;
}

static float zfloat(uint32_t u) {
    float z;
    memcpy(&z, &u, sizeof z);
    return z;
}

/* above 0 and below 1e30 */
static int usable_b(uint32_t u) {
    return u - 1u < USABLE_END - 1u;
}

static int usable(float z) {
    return usable_b(zbits(z));
}

static int bits_cmp(const void* a, const void* b) {
    uint32_t x = *(const uint32_t*)a, y = *(const uint32_t*)b;
    return x < y ? -1 : x > y;
}

static void add_flat(uint32_t z) {
    if (nflats == maxflats) {
        int n = maxflats ? maxflats * 2 : 1024;
        uint32_t* p = realloc(flats, (size_t)n * sizeof *p);
        if (p == NULL) {
            return;
        }
        flats = p, maxflats = n;
    }
    flats[nflats++] = z;
}

static int flat_tri(const RD_TRI* t) {
    uint32_t a = zbits(t->v[0].z);
    return a == zbits(t->v[1].z) && a == zbits(t->v[2].z);
}

/* the 3D triangles' range, the flat ones' 1/w (scan's) laid out in slots outside it */
static void layout_depth(uint32_t lo, uint32_t hi) {
    int i, n, has3d = hi != 0;
    double units_all = ldexp(1.0, depth_bits > 24 ? 24 : depth_bits) - 1.0, room;
    unit_d = 1.0 / units_all;
    lo3b = lo, hi3b = hi;
    lo3 = has3d ? zfloat(lo) : 1e30f, hi3 = zfloat(hi);
    for (i = 0; i < 3; i++) {
        uint32_t z = zbits(fr->background[i].z);
        if (usable_b(z)) {
            add_flat(z);
        }
    }
    for (i = n = 0; i < nflats && has3d; i++) {
        if (flats[i] < lo || flats[i] > hi) {
            flats[n++] = flats[i];
        }
    }
    nflats = has3d ? n : nflats;
    qsort(flats, (size_t)nflats, sizeof *flats, bits_cmp);
    for (i = n = 0; i < nflats; i++) {
        if (n == 0 || flats[i] != flats[n - 1]) {
            flats[n++] = flats[i];
        }
    }
    nflats = n;
    for (nbelow = 0; nbelow < nflats && has3d && flats[nbelow] < lo; nbelow++) {
    }
    if (!has3d) {
        nbelow = nflats;
    }
    /* below: slots 1 to nbelow; the 3D range; above: the rest, the last a step under 1 */
    room = units_all - (double)(nflats + 2) * SLOT_STEP;
    d_lo3 = (double)(nbelow + 1) * SLOT_STEP * unit_d;
    d_scale3 = has3d && hi > lo ? room * unit_d / ((double)hi3 - lo3) : 0.0;
    scaled3 = has3d && hi > lo;
    z3_b = (less ? -2.0 : 2.0) * d_scale3;
    z3_a = (less ? 1.0 - d_lo3 : d_lo3) * 2.0 - 1.0 - lo3 * z3_b;
}

/* a 1/w's depth, 0 to 1 */
static double depth_up(float z) {
    uint32_t u = zbits(z);
    int lo, hi;
    if (!usable_b(u)) {
        return z > 0.0f ? 1.0 : 0.0;
    }
    if (scaled3 && u >= lo3b && u <= hi3b) {
        return d_lo3 + ((double)z - lo3) * d_scale3;
    }
    lo = 0, hi = nflats - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (flats[m] == u) {
            return (m < nbelow ? (double)((m + 1) * SLOT_STEP) : 1.0 / unit_d + (double)((m - nflats) * SLOT_STEP)) * unit_d;
        }
        if (flats[m] < u) {
            lo = m + 1;
        } else {
            hi = m - 1;
        }
    }
    /* not laid out (a 3D triangle's 1/w past the range): its nearest slot's side */
    return u < lo3b ? d_lo3 : d_lo3 + ((double)hi3 - lo3) * d_scale3;
}

/* less: nearer is less, the way Pinedra's core rejects hidden pixels early */
static double depth_of(float z) {
    return less ? 1.0 - depth_up(z) : depth_up(z);
}

/* ---- fog ---- */

#define RAMP 512

static int fog_on;
static float ramp_w0, ramp_k;       /* s = (w - w0) * k */
static uint8_t ramp[RAMP * 4], ramp_sent[RAMP * 4];
static uint16_t ramp_nz[RAMP + 1];  /* the ramp's non-zero entries before each */

/* rd_soft.c's: the fog table at 1/w z */
static float fog_value(float z) {
    float q = frame_fog->density * z, m, pos;
    uint32_t bits;
    int e, i;
    if (!(q >= 1.0f)) {
        q = 1.0f;
    } else if (q > 255.9999f) {
        q = 255.9999f;
    }
    memcpy(&bits, &q, 4);
    e = (int)(bits >> 23) - 126;
    bits = (bits & 0x007FFFFFu) | 0x3F000000u;
    memcpy(&m, &bits, 4);
    pos = (m * 2.0f - 1.0f) * 16.0f + (float)((e - 1) * 16);
    i = (int)pos;
    if (i >= 127) {
        return frame_fog->table[127];
    }
    return frame_fog->table[i] + (frame_fog->table[i + 1] - frame_fog->table[i]) * (pos - (float)i);
}

static uint8_t* st_fogged;
static int any_fogged;              /* a state fogged this frame */         /* each state's fogged(), this frame */
static int maxst;

static int grow(void** p, int* room, int want, size_t size);

/* IKA_SKIP=bits (a measurement of what the core's time goes to): 1 the opaque strips not drawn, 2 the punch-through
   ones, 4 the cut-outs, 8 the translucent ones; 16 no texture filtered; 32 no table fog; 64 the opaque runs farthest
   first; 128 a background that is a clear clears the depth only; 256 a background plane is not drawn */
static int meas_skip(void) {
    static int skip = -1;
    if (skip < 0) {
        skip = getenv("IKA_SKIP") != NULL ? atoi(getenv("IKA_SKIP")) : 0;
    }
    return skip;
}

static int fogged(const RD_STATE* s) {
    if (meas_skip() & 32) {
        return 0;
    }
    return (s->fog == RD_FOG_TABLE && fog_on && !rd_q.nofog) || s->fog == RD_FOG_TABLE2;
}

/* the ramp over the fogged triangles' w where the table's value changes with it */
/* the fogged triangles' 1/w range (scan's) */
static void fog_ramp(uint32_t lo, uint32_t hi) {
    float wlo, whi, d = frame_fog->density, w0, w1;
    int i;
    if (hi == 0) {
        return;
    }
    wlo = 1.0f / zfloat(hi), whi = 1.0f / zfloat(lo);
    w0 = d > 0.0f && wlo < d / 256.0f ? d / 256.0f : wlo;
    w1 = d > 0.0f && whi > d ? d : whi;
    if (!(w1 > w0)) {
        w1 = w0 * 1.0001f + 1e-6f;
    }
    ramp_w0 = w0;
    ramp_k = 1.0f / (w1 - w0);
    {
        static float made[2 + 128 + 1];
        float now[2 + 128 + 1];
        now[0] = w0, now[1] = w1, now[2] = frame_fog->density;
        memcpy(&now[3], frame_fog->table, sizeof frame_fog->table);
        if (memcmp(now, made, sizeof now) == 0) {
            return;
        }
        memcpy(made, now, sizeof now);
    }
    for (i = 0; i < RAMP; i++) {
        float w = w0 + ((float)i + 0.5f) * (w1 - w0) / RAMP;
        int f = (int)(fog_value(1.0f / w) * 255.0f + 0.5f);
        ramp[4 * i] = ramp[4 * i + 1] = ramp[4 * i + 2] = ramp[4 * i + 3] = (uint8_t)f;
    }
    for (i = 0; i < RAMP; i++) {
        ramp_nz[i + 1] = (uint16_t)(ramp_nz[i] + (ramp[4 * i] != 0));
    }
    if (memcmp(ramp, ramp_sent, sizeof ramp) != 0) {
        memcpy(ramp_sent, ramp, sizeof ramp);
        active(0);
        bind(0, fog_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, RAMP, 1, GL_RGBA, GL_UNSIGNED_BYTE, ramp);
    }
}

/* the fog the ramp's linear filter gives from s0 to s1 is all 0: the fog unit would change nothing */
static int fog_none(float s0, float s1) {
    float a = s0 * RAMP - 0.5f, b = s1 * RAMP - 0.5f;
    int i, j;
    if (!(a > -2.0f && b < RAMP + 1.0f)) {
        return 0;
    }
    i = a < 0.0f ? 0 : (int)a;
    j = (b < 0.0f ? 0 : (int)b) + 1;
    j = j > RAMP - 1 ? RAMP - 1 : j;
    i = i > RAMP - 1 ? RAMP - 1 : i;
    return ramp_nz[j + 1] == ramp_nz[i];
}

/* ---- the frame's scan ---- */

/* all of a triangle's cache lines, as a pass reaches the triangles some way before it: the A9 fetches none ahead of
   its own */
static void prefetch_tri(const RD_TRI* t) {
    const char* p = (const char*)t;
    __builtin_prefetch(p);
    __builtin_prefetch(p + 32);
    __builtin_prefetch(p + 64);
}

#define ZCUT 64.0f      /* game pixels past the screen a corner may be with its 1/w taken as it is */

static int far_off(const RD_TRI* t) {
    int k;
    for (k = 0; k < 3; k++) {
        const RD_VTX* v = &t->v[k];
        if (!(v->x >= -ZCUT && v->x <= RD_WIDTH + ZCUT && v->y >= -ZCUT && v->y <= RD_HEIGHT + ZCUT)) {
            return 1;
        }
    }
    return 0;
}

/* the 1/w range of a triangle's part on the screen (and ZCUT about it): 1/w is a plane over the screen, so it is
   within both the corners' range and the plane's at the screen's corners. 0: none of it there */
static int screen_z(const RD_TRI* t, float* lo, float* hi) {
    const RD_VTX *a = &t->v[0], *b = &t->v[1], *c = &t->v[2];
    float bx = b->x - a->x, by = b->y - a->y, cx = c->x - a->x, cy = c->y - a->y, bz = b->z - a->z, cz = c->z - a->z;
    float d = bx * cy - cx * by, kx, ky, z0, x0, x1, y0, y1, z;
    *lo = a->z < b->z ? a->z : b->z;
    *lo = c->z < *lo ? c->z : *lo;
    *hi = a->z > b->z ? a->z : b->z;
    *hi = c->z > *hi ? c->z : *hi;
    if (fabsf(d) > 1e-3f) {
        kx = (bz * cy - cz * by) / d;
        ky = (cz * bx - bz * cx) / d;
        z0 = a->z - kx * a->x - ky * a->y;
        x0 = kx * -ZCUT, x1 = kx * (RD_WIDTH + ZCUT);
        y0 = ky * -ZCUT, y1 = ky * (RD_HEIGHT + ZCUT);
        z = z0 + (kx < 0.0f ? x1 : x0) + (ky < 0.0f ? y1 : y0);
        *lo = z > *lo ? z : *lo;
        z = z0 + (kx < 0.0f ? x0 : x1) + (ky < 0.0f ? y0 : y1);
        *hi = z < *hi ? z : *hi;
        return *lo <= *hi;
    }
    return 1;
}

/* one pass over the lists (on the MiSTer each costs its memory's time): the 3D triangles' 1/w range, the flat
   ones' values, the fogged ones' range */
/* the lists' pass: the 3D range, the fogged range, the flat values added (add_flat) */
static void scan_lists(uint32_t* plo, uint32_t* phi, uint32_t* pflo, uint32_t* pfhi) {
    uint32_t lo = 0xFFFFFFFFu, hi = 0, flo = 0xFFFFFFFFu, fhi = 0, last = 0;
    int l, i;
    for (l = 0; l < RD_LISTS; l++) {
        const RD_TRI* t = fr->tris[l];
        int n = fr->ntris[l];
        for (i = 0; i < n; i++, t++) {
            uint32_t a = zbits(t->v[0].z), b = zbits(t->v[1].z), c = zbits(t->v[2].z);
            uint32_t ua = usable_b(a), ub = usable_b(b), uc = usable_b(c);
            prefetch_tri(t + 8);
            if ((a != b || b != c) && far_off(t)) {
                /* a corner far past the screen (one the near plane cut, its 1/w 10): only the 1/w its part on the
                   screen can have, so that the range isn't stretched past what is drawn */
                float zl, zh;
                if (screen_z(t, &zl, &zh)) {
                    uint32_t bl = zbits(zl), bh = zbits(zh);
                    if (usable_b(bl)) {
                        lo = bl < lo ? bl : lo, hi = bl > hi ? bl : hi;
                    }
                    if (usable_b(bh)) {
                        lo = bh < lo ? bh : lo, hi = bh > hi ? bh : hi;
                    }
                }
            } else if (a != b || b != c) {
                if (ua) {
                    lo = a < lo ? a : lo, hi = a > hi ? a : hi;
                }
                if (ub) {
                    lo = b < lo ? b : lo, hi = b > hi ? b : hi;
                }
                if (uc) {
                    lo = c < lo ? c : lo, hi = c > hi ? c : hi;
                }
            } else if (ua && a != last) {
                add_flat(a);
                last = a;
            }
            if (st_fogged[t->state]) {
                if (ua) {
                    flo = a < flo ? a : flo, fhi = a > fhi ? a : fhi;
                }
                if (ub) {
                    flo = b < flo ? b : flo, fhi = b > fhi ? b : fhi;
                }
                if (uc) {
                    flo = c < flo ? c : flo, fhi = c > fhi ? c : fhi;
                }
            }
        }
    }
    *plo = lo, *phi = hi, *pflo = flo, *pfhi = fhi;
}

/* a sorted copy of the flat values so far, each once */
static uint32_t* flats_set(int* n) {
    uint32_t* p = malloc((size_t)(nflats + 1) * sizeof *p);
    int i, k = 0;
    if (p == NULL) {
        *n = -1;
        return NULL;
    }
    memcpy(p, flats, (size_t)nflats * sizeof *p);
    qsort(p, (size_t)nflats, sizeof *p, bits_cmp);
    for (i = 0; i < nflats; i++) {
        if (k == 0 || p[i] != p[k - 1]) {
            p[k++] = p[i];
        }
    }
    *n = k;
    return p;
}

static void feed_bad(const char* what, uint32_t got, uint32_t want) {
    static int said;
    rd_gl1_stats.feed_bad++;
    if (said < 12) {
        said++;
        fprintf(stderr, "rd_gl1: feed check, frame %u: %s %08X, the pass's %08X\n", (unsigned)frame_no, what, (unsigned)got,
                (unsigned)want);
    }
}

static void scan(void) {
    uint32_t lo = 0xFFFFFFFFu, hi = 0, flo = 0xFFFFFFFFu, fhi = 0;
    int i;
    fog_on = 0;
    for (i = 0; i < 128; i++) {
        fog_on |= frame_fog->table[i] != 0.0f;
    }
    if (!grow((void**)&st_fogged, &maxst, fr->nstates + 1, 1)) {
        return;
    }
    any_fogged = 0;
    for (i = 0; i < fr->nstates; i++) {
        st_fogged[i] = (uint8_t)fogged(&fr->states[i]);
        any_fogged |= st_fogged[i];
    }
    nflats = 0;
    if (fr->feed.on) {
        /* as the triangles came (rd.c's feed_tri): no pass */
        const RD_FEED* f = &fr->feed;
        uint32_t* was = NULL;
        int nwas = 0;
        if (feed_check && fr->by_strips) {
            feed_check = 0;         /* (no triangles to pass over) */
        }
        if (feed_check) {
            uint32_t l2, h2, fl2, fh2;
            scan_lists(&l2, &h2, &fl2, &fh2);
            was = flats_set(&nwas);
            nflats = 0;
            lo = l2, hi = h2, flo = fl2, fhi = fh2;     /* (compared below) */
        }
        {
            uint32_t l1 = f->lo, h1 = f->hi, fl1 = f->fog_lo[1], fh1 = f->fog_hi[1];
            if (fog_on && !rd_q.nofog) {
                fl1 = f->fog_lo[0] < fl1 ? f->fog_lo[0] : fl1;
                fh1 = f->fog_hi[0] > fh1 ? f->fog_hi[0] : fh1;
            }
            for (i = 0; i < f->nflats; i++) {
                add_flat(f->flats[i]);
            }
            if (feed_check) {
                uint32_t* now;
                int nnow;
                if (l1 != lo) feed_bad("the 3D range's low", l1, lo);
                if (h1 != hi) feed_bad("the 3D range's high", h1, hi);
                if (fl1 != flo) feed_bad("the fogged range's low", fl1, flo);
                if (fh1 != fhi) feed_bad("the fogged range's high", fh1, fhi);
                now = flats_set(&nnow);
                if (nnow != nwas || (nnow > 0 && memcmp(now, was, (size_t)nnow * sizeof *now) != 0)) {
                    feed_bad("the flat values' count", (uint32_t)nnow, (uint32_t)nwas);
                }
                free(now);
                free(was);
            }
            lo = l1, hi = h1, flo = fl1, fhi = fh1;
        }
    } else {
        scan_lists(&lo, &hi, &flo, &fhi);
    }
    layout_depth(lo, hi);
    fog_ramp(flo, fhi);
}

/* ---- the vertices and batches ---- */

/* (rd_list.h's RD_GV: x, y, z, w; u, v; rgba; off, "glow"'s offset colour for the second draw; s, t, the fog ramp's,
   sent only in a frame with fog) */
typedef RD_GV GV;

typedef struct {
    int first, count, state, list;  /* indices */
    uint32_t offset;
    int fog;                        /* fogged(), and the fog not 0 on it */
    int gfirst, gcount;             /* "glow": its triangles with an offset colour, in gix */
    int direct;                     /* "direct": first and gfirst are in the frame's dix and dgix, its vertices the
                                       frame's gv; vend: the corner after its last strip's */
    int vend;
} BATCH;

static GV* verts;
static int nverts, maxverts;
static int vstride = sizeof(GV);    /* a vertex's bytes in verts this frame: without fog, none for s and t */
#define VERT(i) ((GV*)((char*)verts + (size_t)(i) * (size_t)vstride))

/* a copy of one of the two sizes, not a call */
static void put_vertex(GV* d, const GV* g) {
    if (vstride == (int)sizeof(GV)) {
        memcpy(d, g, sizeof(GV));
    } else {
        memcpy(d, g, offsetof(GV, s));
    }
}
static GLuint* ix;
static int nix, maxix;
/* "glow" (Ikaruga's): the PVR adds a triangle's offset colour, each corner's own, after its texture (a lit model's
   highlights). The GL here has one colour a corner, so the offset was one a triangle (its first corner's) by a texture
   unit's constant: a lit hull came out in flat bright triangles, and each was a draw of its own. With "glow" the
   solid lists' triangles are drawn without it, then those with an offset once more over themselves, their offset
   colours added (blend ONE, ONE) where their own depth is in the buffer (EQUAL): the PVR's sum, corner by corner,
   and under table fog too (the second draw fogged towards black). */
static GLuint* gix;
static int ngix, maxgix;
static BATCH* batches;
static int nbatches, maxbatches;
static int drawn, solid, late, sent_verts;      /* the batches drawn; the first after the opaque ones; the background drawn late */

static int grow(void** p, int* room, int want, size_t size) {
    if (want > *room) {
        int n = *room ? *room : 4096;
        void* q;
        while (n < want) {
            n *= 2;
        }
        q = realloc(*p, (size_t)n * size);
        if (q == NULL) {
            return 0;
        }
        *p = q, *room = n;
    }
    return 1;
}

static uint32_t tri_offset(const RD_STATE* s, const RD_TRI* t) {
    return s->offset ? t->v[s->flat ? 2 : 0].offset & 0xFFFFFFu : 0;
}

/* every corner past one side of the screen, by more than a pixel (on the bits: on the MiSTer's A9 a float comparison
   stalls) */
static int below_m1(uint32_t b) {
    return b - 0xBF800001u <= 0xFF800000u - 0xBF800001u;
}

static int above(uint32_t b, uint32_t c) {
    return b - (c + 1) <= 0x7F800000u - (c + 1);
}

static int unseen(const RD_TRI* t) {
    uint32_t x0 = zbits(t->v[0].x), x1 = zbits(t->v[1].x), x2 = zbits(t->v[2].x);
    uint32_t y0 = zbits(t->v[0].y), y1 = zbits(t->v[1].y), y2 = zbits(t->v[2].y);
    return (below_m1(x0) & below_m1(x1) & below_m1(x2)) | (below_m1(y0) & below_m1(y1) & below_m1(y2)) |
           (above(x0, 0x44204000u) & above(x1, 0x44204000u) & above(x2, 0x44204000u)) |
           (above(y0, 0x43F08000u) & above(y1, 0x43F08000u) & above(y2, 0x43F08000u));
}

/* unseen and far_tri as rd.c's feed found them when the triangle came, where it did */
static int tri_unseen(const RD_TRI* t) {
    return t->share & RD_F_SET ? (t->share & RD_F_UNSEEN) != 0 : unseen(t);
}

static int tri_far(const RD_TRI* t) {
    return t->share & RD_F_SET ? (t->share & RD_F_FAR) != 0 : far_tri(t);
}

/* rd.c's area test kept it, the same sum (its stays: at least the cull value across, facing the drawn way) and no
   corner so far out that the sum could be a NaN, which dropped() drops: dropped() would keep it */
static int kept(const RD_STATE* s, const RD_TRI* t) {
    uint32_t m = 0;
    int k;
    if (s->cull == 0 || !(t->stays & 1)) {
        return 0;
    }
    if (t->share & RD_F_SET && !feed_check) {
        return !(t->share & RD_F_HUGE);
    }
    for (k = 0; k < 3; k++) {
        uint32_t x = zbits(t->v[k].x) & 0x7FFFFFFFu, y = zbits(t->v[k].y) & 0x7FFFFFFFu;
        m = x > m ? x : m;
        m = y > m ? y : m;
    }
    if (t->share & RD_F_SET && (m < 0x5E800000u) != !(t->share & RD_F_HUGE)) {
        feed_bad("a triangle's huge flag", t->share, m);
    }
    return m < 0x5E800000u;     /* 2^62: the products stay finite */
}

/* rd_soft's setup_tri's: no pixel, or culled by its state */
static int dropped(const RD_STATE* s, const RD_TRI* t) {
    const RD_VTX *a = &t->v[0], *b = &t->v[1], *c = &t->v[2];
    double area = ((double)b->x - a->x) * ((double)c->y - a->y) - ((double)b->y - a->y) * ((double)c->x - a->x);
    double mag = fabs(area);
    /* zero, NaN (which fails the comparison) or under the cull value; or facing the culled way. In the float
       registers: on the A9 a move to the core's waits for the sum */
    if (s->cull != 0 ? !(mag >= RD_CULL_VAL) : !(mag > 0.0)) {
        return 1;
    }
    return (s->cull == 2 && area < 0.0) || (s->cull == 3 && area > 0.0);
}

/* floor(x * snap + 0.5), without libm's call where it fits an int */
static double grid(float x) {
    double v = x * (double)snap + 0.5;
    int i;
    if (!(v > -1e9 && v < 1e9)) {
        return floor(v);
    }
    i = (int)v;
    return (double)(i - ((double)i > v));
}

/* A flat triangle's corners on the GPU's grid, its texture coordinates where its plane has them there: the
   GPU's own snap would move its corners and leave the coordinates, and a texel a point-sampled sprite shows
   at a pixel would change where its coordinate there is near a texel's edge */
/* x * snap a whole number, on x's bits (snap a power of two from 1 to 2^16) */
static int on_grid(float x, int snap_log2) {
    uint32_t u;
    int e;
    memcpy(&u, &x, sizeof u);
    e = (int)(u >> 23 & 255) - 127 + snap_log2;     /* x * snap's exponent */
    if ((u & 0x7FFFFFFFu) == 0 || e >= 23) {
        return (u & 0x7F800000u) != 0x7F800000u;
    }
    return e >= 0 && (u & ((1u << (23 - e)) - 1)) == 0;
}

static int snap_log2(void) {
    int k;
    for (k = 0; k <= 16; k++) {
        if (snap == (float)(1 << k)) {
            return k;
        }
    }
    return -1;
}

static void snapped(const RD_TRI* t, GV* g) {
    const RD_VTX *a = &t->v[0], *b = &t->v[1], *c = &t->v[2];
    static int sl = -2;
    if (sl == -2) {
        sl = snap_log2();
    }
    if (sl >= 0 && on_grid(a->x, sl) && on_grid(a->y, sl) && on_grid(b->x, sl) && on_grid(b->y, sl) &&
        on_grid(c->x, sl) && on_grid(c->y, sl)) {
        int k;
        for (k = 0; k < 3; k++) {
            g[k].x = t->v[k].x, g[k].y = t->v[k].y, g[k].u = t->v[k].u, g[k].v = t->v[k].v;
        }
        return;
    }
    double area = ((double)b->x - a->x) * ((double)c->y - a->y) - ((double)b->y - a->y) * ((double)c->x - a->x);
    double inv = 1.0 / area, step = 1.0 / snap;
    int k;
    for (k = 0; k < 3; k++) {
        double x = grid(t->v[k].x) * step, y = grid(t->v[k].y) * step;
        double w0 = (((double)c->x - b->x) * (y - b->y) - ((double)c->y - b->y) * (x - b->x)) * inv;
        double w1 = (((double)a->x - c->x) * (y - c->y) - ((double)a->y - c->y) * (x - c->x)) * inv;
        double w2 = 1.0 - w0 - w1;
        g[k].x = (float)x, g[k].y = (float)y;
        g[k].u = (float)(w0 * a->u + w1 * b->u + w2 * c->u);
        g[k].v = (float)(w0 * a->v + w1 * b->v + w2 * c->v);
    }
}

static const RD_TRI* last_tri;     /* the triangle put last, and its corners' indices */
static GLuint last_ix[3];

static int same_vertex(const GV* a, const GV* b) {
    const uint32_t *x = (const uint32_t*)a, *y = (const uint32_t*)b;
    uint32_t d = (x[0] ^ y[0]) | (x[1] ^ y[1]) | (x[2] ^ y[2]) | (x[3] ^ y[3]) | (x[4] ^ y[4]) | (x[5] ^ y[5]) |
                 (x[6] ^ y[6]) | (x[7] ^ y[7]);
    if (vstride == (int)sizeof(GV)) {
        d |= (x[8] ^ y[8]) | (x[9] ^ y[9]);
    }
    return d == 0;
}

/* g's index; a corner the list's triangle before has (its share) and that came out the same is sent once */
/* the vertices already sent in this batch, by their words: a corner the same as one of them (strips of a model meet
   at shared corners) sent once. Only within the batch: Pinedra copies a draw's whole index range, so an index into an
   earlier batch's vertices would have it copy all those between. */
#define VHASH 4096
static GLuint vhash[VHASH];
static int batch_vbase;                 /* the batch's first vertex (put_tri) */
static unsigned vertex_hash(const GV* g) {
    const uint32_t* x = (const uint32_t*)g;
    uint32_t h = x[0] * 0x9E3779B1u ^ x[1] * 0x85EBCA77u ^ x[2] * 0xC2B2AE3Du ^ x[3] * 0x27D4EB2Fu ^ x[4] * 0x165667B1u ^
                 x[6] ^ x[7] * 0x9E3779B1u;
    return (h ^ h >> 15) & (VHASH - 1);
}
static GLuint vertex(const RD_TRI* t, int k, const GV* g) {
    int c = k < 2 && last_tri == t - 1 ? (t->share >> 2 * k & 3) - 1 : -1;
    unsigned h;
    GLuint at;
    if (c >= 0 && same_vertex(VERT(last_ix[c]), g)) {
        return last_ix[c];
    }
    h = vertex_hash(g);
    at = vhash[h];
    if ((int)at >= batch_vbase && (int)at < nverts && same_vertex(VERT(at), g)) {
        rd_gl1_stats.reused++;
        return at;
    }
    put_vertex(VERT(nverts), g);
    vhash[h] = (GLuint)nverts;
    return (GLuint)nverts++;
}

/* two states the GL draws alike: culling, flat colours and what drew them are the triangles' own, done here */
static int same_gl_state(const RD_STATE* a, const RD_STATE* b) {
    /* rd_same_state with flat (byte 10), cull (14) and origin (15) left out: on the words, no copies made (it is asked
       for every strip that changes state: 1,500 a frame of stage 4) */
    uint32_t x[4], y[4];
    _Static_assert(offsetof(RD_STATE, flat) == 10 && offsetof(RD_STATE, cull) == 14 && offsetof(RD_STATE, origin) == 15 &&
                   offsetof(RD_STATE, tex) == 16, "RD_STATE's layout");
    memcpy(x, a, 16);
    memcpy(y, b, 16);
    return x[0] == y[0] && x[1] == y[1] && ((x[2] ^ y[2]) & 0xFF00FFFFu) == 0 && ((x[3] ^ y[3]) & 0x0000FFFFu) == 0 &&
           a->tex == b->tex && a->palette == b->palette;
}

/* two of the frame's states the GL draws alike: as same_gl_state, and with "sheets" two drawn from one page alike
   whatever their tiles (the texture and palette aside) */
static int same_gl_st(int a, int b) {
    const RD_STATE *x = &fr->states[a], *y = &fr->states[b];
    int pa, pb;
    if (a == b) {
        return 1;
    }
    pa = sheets_on ? sh_page[a] : -1, pb = sheets_on ? sh_page[b] : -1;
    if (pa != pb) {
        return 0;
    }
    if (pa < 0) {
        return same_gl_state(x, y);
    } else {
        uint32_t w[4], v[4];
        memcpy(w, x, 16);
        memcpy(v, y, 16);
        return w[0] == v[0] && w[1] == v[1] && ((w[2] ^ v[2]) & 0xFF00FFFFu) == 0 && ((w[3] ^ v[3]) & 0x0000FFFFu) == 0;
    }
}

/* a 1/w in the 3D triangles' range, on its bits */
static int in_3d(uint32_t u) {
    return u - lo3b <= hi3b - lo3b;
}

/* a 3D corner's w, and its depth times w: out of line, where a corner is outside the 3D range */
static __attribute__((noinline, cold)) float depth_w(uint32_t u, float* z) {
    float w = 1.0f / zfloat(u);
    if (scaled3 && usable_b(u)) {
        /* past the range only off the screen: the plane carried on, the GL clipping what passes its ends */
        *z = (float)((z3_a + zfloat(u) * z3_b) * w);
    } else {
        *z = (float)((depth_of(zfloat(u)) * 2.0 - 1.0) * w);
    }
    return w;
}

/* a 3D corner's all but its depth */
static void corner(GV* g, const RD_VTX* v, float w, uint32_t argb) {
    g->x = v->x * w, g->y = v->y * w, g->w = w;
    g->u = v->u, g->v = v->v;
    g->s = (w - ramp_w0) * ramp_k, g->t = 0.5f;
    g->rgba = argb_to_rgba(argb);
}

static void draw_batches(int upto);

/* order: a translucent triangle's corners in window space, x and y as they are, the window depth and 1/w for the
   driver's rhw (its order key); the depth and fog as put_tri makes them */
static void win_tri(const RD_STATE* s, const RD_TRI* t, int flat, GV* g) {
    int k;
    if (flat) {
        static uint32_t last_z = 0xFFFFFFFFu, last_frame;
        static float last_d, last_f;
        uint32_t zb = zbits(t->v[0].z);
        if (zb != last_z || last_frame != frame_no) {
            last_z = zb, last_frame = frame_no;
            last_d = (float)depth_of(t->v[0].z);
            last_f = (1.0f / t->v[0].z - ramp_w0) * ramp_k;
        }
        if (snap > 0.0f) {
            snapped(t, g);
        }
        for (k = 0; k < 3; k++, g++) {
            const RD_VTX* v = &t->v[k];
            uint32_t c = s->flat ? t->v[2].base : v->base;
            if (snap <= 0.0f) {
                g->x = v->x, g->y = v->y, g->u = v->u, g->v = v->v;
            }
            WIN_XY(g->x, g->y, g->x, g->y);
            g->z = last_d, g->w = v->z;
            g->s = last_f, g->t = 0.5f;
            g->rgba = argb_to_rgba(s->use_alpha ? c : c | 0xFF000000u);
        }
        return;
    }
    for (k = 0; k < 3; k++, g++) {
        const RD_VTX* v = &t->v[k];
        uint32_t c = s->flat ? t->v[2].base : v->base;
        WIN_XY(g->x, g->y, v->x, v->y);
        g->u = v->u, g->v = v->v, g->w = v->z;
        g->z = scaled3 && usable(v->z) ? (float)((z3_a + v->z * z3_b) * 0.5 + 0.5) : (float)depth_of(v->z);
        if (any_fogged) {
            g->s = (1.0f / v->z - ramp_w0) * ramp_k, g->t = 0.5f;
        }
        g->rgba = argb_to_rgba(s->use_alpha ? c : c | 0xFF000000u);
    }
}

#define BATCH_TRIS ((int)batch_tris)

/* check: dropped as rd_soft drops it (not a part of one cut, which was) */
static void put_tri(int list, const RD_TRI* t, int check) {
    const RD_STATE* s = &fr->states[t->state];
    int flat = flat_tri(t), k, fog, glow;
    uint32_t off;
    GV tri[3], *g = tri;
    BATCH* b;
    if (feed_check && t->share & RD_F_SET) {
        if (((t->share & RD_F_UNSEEN) != 0) != (unseen(t) != 0)) feed_bad("a triangle's unseen flag", t->share, (uint32_t)unseen(t));
        if (((t->share & RD_F_FAR) != 0) != (far_tri(t) != 0)) feed_bad("a triangle's far flag", t->share, (uint32_t)far_tri(t));
    }
    if ((check && !kept(s, t) && dropped(s, t)) || tri_unseen(t)) {
        return;
    }
    if (!usable(t->v[0].z) || !usable(t->v[1].z) || !usable(t->v[2].z)) {
        rd_gl1_stats.skipped++;
        return;
    }
    if (!grow((void**)&verts, &maxverts, nverts + 3, sizeof *verts) ||
        !grow((void**)&ix, &maxix, nix + 3, sizeof *ix)) {
        return;
    }
    if ((ord_frame && list == RD_TRANS) || win_frame) {     /* ("winall": the solid lists' corners in window space too) */
        win_tri(s, t, flat, tri);
    } else if (flat) {
        /* one 1/w: one depth and one fog coordinate */
        static uint32_t last_z = 0xFFFFFFFFu, last_frame;
        static float last_d, last_f;
        uint32_t zb = zbits(t->v[0].z);
        float d, f;
        if (zb != last_z || last_frame != frame_no) {
            last_z = zb, last_frame = frame_no;
            last_d = (float)(depth_of(t->v[0].z) * 2.0 - 1.0);
            last_f = (1.0f / t->v[0].z - ramp_w0) * ramp_k;
        }
        d = last_d, f = last_f;
        if (snap > 0.0f) {
            snapped(t, g);
        }
        for (k = 0; k < 3; k++, g++) {
            const RD_VTX* v = &t->v[k];
            uint32_t c = s->flat ? t->v[2].base : v->base;
            if (snap <= 0.0f) {
                g->x = v->x, g->y = v->y, g->u = v->u, g->v = v->v;
            }
            g->z = d, g->w = 1.0f;
            g->s = f, g->t = 0.5f;
            g->rgba = argb_to_rgba(s->use_alpha ? c : c | 0xFF000000u);
        }
    } else {
        /* 1/w's bits tested before its divisions, the corners a step at a time so that their divisions and
           multiplies overlap: on the A9 a move from a float register waits for those before it */
        const RD_VTX* v = t->v;
        uint32_t u0 = zbits(v[0].z), u1 = zbits(v[1].z), u2 = zbits(v[2].z);
        uint32_t c0 = s->flat ? v[2].base : v[0].base, c1 = s->flat ? v[2].base : v[1].base, c2 = v[2].base;
        float w0, w1, w2;
        if (scaled3 && in_3d(u0) & in_3d(u1) & in_3d(u2)) {
            float z0 = zfloat(u0), z1 = zfloat(u1), z2 = zfloat(u2);
            w0 = 1.0f / z0, w1 = 1.0f / z1, w2 = 1.0f / z2;
            tri[0].z = (float)((z3_a + z0 * z3_b) * w0);
            tri[1].z = (float)((z3_a + z1 * z3_b) * w1);
            tri[2].z = (float)((z3_a + z2 * z3_b) * w2);
        } else {
            w0 = depth_w(u0, &tri[0].z), w1 = depth_w(u1, &tri[1].z), w2 = depth_w(u2, &tri[2].z);
        }
        corner(&tri[0], &v[0], w0, s->use_alpha ? c0 : c0 | 0xFF000000u);
        corner(&tri[1], &v[1], w1, s->use_alpha ? c1 : c1 | 0xFF000000u);
        corner(&tri[2], &v[2], w2, s->use_alpha ? c2 : c2 | 0xFF000000u);
    }
    {
        const float* q = sh_map(t->state);
        if (q != NULL) {
            for (k = 0; k < 3; k++) {
                tri[k].u = q[0] + tri[k].u * q[1], tri[k].v = q[2] + tri[k].v * q[3];
            }
        }
    }
    if (atlas && st_at[t->state] >= 0) {
        float ax = (float)(st_at[t->state] % RD_ATLAS), ay = (float)(st_at[t->state] / RD_ATLAS);
        for (k = 0; k < 3; k++) {
            tri[k].u = (ax + tri[k].u * RD_TILE) * (1.0f / RD_ATLAS);
            tri[k].v = (ay + tri[k].v * RD_TILE) * (1.0f / RD_ATLAS);
        }
    }
    fog = st_fogged[t->state];
    if (fog && s->fog == RD_FOG_TABLE) {
        float s0 = tri[0].s, s1 = tri[0].s;
        for (k = 1; k < 3; k++) {
            s0 = tri[k].s < s0 ? tri[k].s : s0;
            s1 = tri[k].s > s1 ? tri[k].s : s1;
        }
        fog = !fog_none(s0, s1);
    }
    off = tri_offset(s, t);
    glow = 0;
    tri[0].off = tri[1].off = tri[2].off = 0;
    if (glow_on && s->offset && s->fog != RD_FOG_TABLE2 &&
        (list == RD_OPAQUE || list == RD_PUNCH || (glow_trans && list == RD_TRANS && ord_frame && s->dst != RD_OTHER &&
                                                   s->dst != RD_INV_OTHER && s->src != RD_OTHER && s->src != RD_INV_OTHER))) {
        /* each corner's own (a flat one's: the last's), drawn by the batch's second draw: no constant, no new batch.
           A translucent one's with its base colour's alpha, which the second draw blends by as the first did */
        uint32_t o0 = t->v[s->flat ? 2 : 0].offset & 0xFFFFFFu, o1 = t->v[s->flat ? 2 : 1].offset & 0xFFFFFFu,
                 o2 = t->v[2].offset & 0xFFFFFFu;
        off = 0;
        if (o0 | o1 | o2) {
            uint32_t a0 = 0xFF000000u, a1 = 0xFF000000u, a2 = 0xFF000000u;
            if (list == RD_TRANS && s->use_alpha) {
                a0 = t->v[s->flat ? 2 : 0].base & 0xFF000000u, a1 = t->v[s->flat ? 2 : 1].base & 0xFF000000u;
                a2 = t->v[2].base & 0xFF000000u;
            }
            glow = 1;
            tri[0].off = argb_to_rgba(a0 | o0);
            tri[1].off = argb_to_rgba(a1 | o1);
            tri[2].off = argb_to_rgba(a2 | o2);
        }
    }
    b = nbatches > 0 ? &batches[nbatches - 1] : NULL;
    /* (b->direct: a batch of the frame's own corners and indices, drawn from rd.c's arrays, is never one put_tri's
       triangles continue: theirs are in verts and ix. It was not asked, and with "direct" a sky triangle after a direct
       strip of its state went into that batch's count, drawn from the direct arrays: the black band of stage 1's sky) */
    if (b == NULL || b->direct || b->count >= 3 * BATCH_TRIS || b->list != list || b->offset != off || b->fog != fog ||
        (atlas ? st_key[b->state] != st_key[t->state]
               : !same_gl_st(b->state, t->state))) {
        if (b != NULL) {        /* (the frame-time log's count of what began it) */
            if (b->direct) rd_gl1_stats.brk_off++;
            else if (b->count >= 3 * BATCH_TRIS) rd_gl1_stats.brk_full++;
            else if (b->list != list) rd_gl1_stats.brk_list++;
            else if (b->offset != off) rd_gl1_stats.brk_off++;
            else if (b->fog != fog) rd_gl1_stats.brk_fog++;
            else rd_gl1_stats.brk_state++;
        }
        if (!grow((void**)&batches, &maxbatches, nbatches + 1, sizeof *batches)) {
            return;
        }
        b = &batches[nbatches++];
        b->first = nix;
        batch_vbase = nverts;
        b->count = 0;
        b->state = t->state;
        b->list = list;
        b->offset = off;
        b->fog = fog;
        b->gfirst = ngix;
        b->gcount = 0;
        b->direct = 0;
        draw_batches(nbatches - 1);
    }
    for (k = 0; k < 3; k++) {
        ix[nix + k] = vertex(t, k, &tri[k]);
    }
    if (glow && grow((void**)&gix, &maxgix, ngix + 3, sizeof *gix)) {
        memcpy(&gix[ngix], &ix[nix], 3 * sizeof *gix);
        ngix += 3;
        b->gcount += 3;
        rd_gl1_stats.glow_tris++;
    }
    memcpy(last_ix, &ix[nix], sizeof last_ix);
    last_tri = t;
    nix += 3;
    b->count += 3;
    rd_gl1_stats.tris++;
}

/* The translucent list far to near, a triangle at a time by the middle of its 1/w, in order where level. A deep
   triangle is cut at the shallow ones' (sprites') depths, so that each part sorts right against them; one left whole
   (past MAX_CUTS, or the parts all made) goes by its far end, before those in front of any of it: the PVR sorts a
   pixel at a time, and a model's big triangle behind a small one in part (the desert's jeep, its door behind its
   crate) is drawn under it. */
#define MAX_CUTS 32         /* a triangle's; and parts past half the list's count and 256 aren't cut */

typedef struct {
    float key;
    int order;              /* the triangle's, times 256, and its part's */
    const RD_TRI* t;        /* NULL: parts[part], or nothing when part is -1 */
    int part;
} ITEM;

static ITEM* items;
static int nitems, maxitems;
static RD_TRI* parts;
static int nparts, maxparts;
static float* cuts;
static int maxcuts;

typedef struct {
    uint32_t key;           /* key_bits */
    uint32_t ref;           /* the triangle's place in the list, or PART and its part's */
} SORTED;

#define PART 0x80000000u

static uint8_t* twice;      /* each of the list's triangles drawn in both passes (tl) */
static int maxtwice;

/* blended by its alpha, so that where that is solid it hides what is behind it */
static int by_alpha(const RD_TRI* t) {
    const RD_STATE* s = &fr->states[t->state];
    return s->src == RD_SRC_ALPHA && s->dst == RD_INV_SRC_ALPHA;
}

static SORTED *sorted, *sorted_tmp;
static int maxsorted, maxsorted_tmp;

static uint32_t key_bits(float key) {
    uint32_t u;
    memcpy(&u, &key, sizeof u);
    return u;               /* keys are 0 or more: their bits rise with them */
}

/* a radix sort's digits: 9 bits, 9, 9 and 5 */
static void count_digits(int (*count)[512], uint32_t u) {
    count[0][u & 511]++, count[1][u >> 9 & 511]++, count[2][u >> 18 & 511]++, count[3][u >> 27]++;
}

static void put_sorted(SORTED* a, int* n, int (*count)[512], float key, uint32_t ref) {
    uint32_t u = key_bits(key);
    a[*n].key = u, a[(*n)++].ref = ref;
    count_digits(count, u);
}

/* items[0, k) the triangles in order, the parts of the cut ones after them in their order: all in order, then by key
   (a stable radix sort, a digit a pass: few enough places to write to for the cache; a digit all share left out) */
static const SORTED* sort_items(int k, int* count_out) {
    static int count[4][512];
    const RD_TRI* tris = fr->tris[RD_TRANS];
    SORTED *a, *b, *t;
    int i, j = k, n = 0, p;
    if (!grow((void**)&sorted, &maxsorted, nitems, sizeof *sorted) ||
        !grow((void**)&sorted_tmp, &maxsorted_tmp, nitems, sizeof *sorted_tmp)) {
        return NULL;
    }
    a = sorted, b = sorted_tmp;
    memset(count, 0, sizeof count);
    for (i = 0; i < k; i++) {
        if (items[i].t != NULL) {
            put_sorted(a, &n, count, items[i].key, (uint32_t)(items[i].t - tris));
        } else {
            for (; j < nitems && items[j].order >> 8 == items[i].order >> 8; j++) {
                if (items[j].part >= 0) {
                    put_sorted(a, &n, count, items[j].key, PART | (uint32_t)items[j].part);
                }
            }
        }
    }
    for (p = 0; p < 4 && n > 0; p++) {
        int* c = count[p];
        int sum = 0, sh = 9 * p;
        uint32_t mask = p < 3 ? 511 : 31;
        if (c[a[0].key >> sh & mask] == n) {
            continue;
        }
        for (i = 0; i < 512; i++) {
            int x = c[i];
            c[i] = sum;
            sum += x;
        }
        for (i = 0; i < n; i++) {
            b[c[a[i].key >> sh & mask]++] = a[i];
        }
        t = a, a = b, b = t;
    }
    *count_out = n;
    return a;
}

static void add_item(float key, int order, const RD_TRI* t, int part) {
    if (grow((void**)&items, &maxitems, nitems + 1, sizeof *items)) {
        ITEM* e = &items[nitems++];
        e->key = key, e->order = order, e->t = t, e->part = part;
    }
}

/* x, y and 1/w are linear on the screen, the rest divided by w */
static RD_VTX cut_edge(const RD_VTX* a, const RD_VTX* b, double at) {
    RD_VTX r;
    double t, wa, wb;
    int sh;
    if (a->z > b->z || (a->z == b->z && (a->x > b->x || (a->x == b->x && a->y > b->y)))) {
        const RD_VTX* c = a;    /* the same point from either side of an edge */
        a = b;
        b = c;
    }
    t = (at - a->z) / ((double)b->z - a->z);
    r.x = (float)(a->x + t * ((double)b->x - a->x));
    r.y = (float)(a->y + t * ((double)b->y - a->y));
    r.z = (float)at;
    wb = b->z * t / at;
    wa = 1.0 - wb;
    r.u = (float)(a->u * wa + b->u * wb);
    r.v = (float)(a->v * wa + b->v * wb);
    r.base = r.offset = 0;
    for (sh = 0; sh < 32; sh += 8) {
        double c = (a->base >> sh & 255) * wa + (b->base >> sh & 255) * wb + 0.5;
        double o = (a->offset >> sh & 255) * wa + (b->offset >> sh & 255) * wb + 0.5;
        r.base |= (uint32_t)(c < 0 ? 0 : c > 255 ? 255 : c) << sh;
        r.offset |= (uint32_t)(o < 0 ? 0 : o > 255 ? 255 : o) << sh;
    }
    return r;
}

/* p cut at 1/w at into the parts below and above */
static void split_poly(const RD_VTX* p, int n, RD_VTX* lo, int* nlo, RD_VTX* hi, int* nhi, double at) {
    int i, nl = 0, nh = 0;
    for (i = 0; i < n; i++) {
        const RD_VTX* a = &p[i];
        const RD_VTX* b = &p[i + 1 < n ? i + 1 : 0];
        double ka = a->z - at, kb = b->z - at;
        int la = ka <= 0, lb = kb <= 0, ha = ka >= 0, hb = kb >= 0;
        RD_VTX c;
        if (la != lb || ha != hb) {
            c = cut_edge(a, b, at);
        }
        if (la) {
            lo[nl++] = *a;
        }
        if (la != lb) {
            lo[nl++] = c;
        }
        if (ha) {
            hi[nh++] = *a;
        }
        if (ha != hb) {
            hi[nh++] = c;
        }
    }
    *nlo = nl;
    *nhi = nh;
}

/* a polygon of triangle t's, a fan sorted as one at its middle depth */
static void add_poly(const RD_TRI* t, const RD_VTX* p, int n, int order) {
    float lo = p[0].z, hi = p[0].z;
    int i;
    for (i = 1; i < n; i++) {
        lo = p[i].z < lo ? p[i].z : lo;
        hi = p[i].z > hi ? p[i].z : hi;
    }
    for (i = 2; i < n; i++) {
        RD_TRI* r;
        if (!grow((void**)&parts, &maxparts, nparts + 1, sizeof *parts)) {
            return;
        }
        r = &parts[nparts];
        r->state = t->state;
        r->share = 0;
        r->stays = 1;
        r->v[0] = p[0], r->v[1] = p[i - 1], r->v[2] = p[i];
        add_item((lo + hi) * 0.5f, order + (i - 2), NULL, nparts++);
    }
}

/* its nearest and farthest 1/w; 0 when one isn't usable */
static int z_range(const RD_TRI* t, float* lo, float* hi) {
    uint32_t a = zbits(t->v[0].z), b = zbits(t->v[1].z), c = zbits(t->v[2].z), l, h;
    if (!usable_b(a) || !usable_b(b) || !usable_b(c)) {
        return 0;
    }
    l = a < b ? a : b, h = a > b ? a : b;
    l = c < l ? c : l, h = c > h ? c : h;
    *lo = zfloat(l), *hi = zfloat(h);
    return 1;
}

/* item i's triangle cut at cuts[a, b) */
static void cut_item(int i, int a, int b) {
    const RD_TRI* t = items[i].t;
    RD_VTX buf[2][12], part[12], *rest = buf[0];
    int j, nr = 3, np;
    memcpy(rest, t->v, sizeof t->v);
    if (fr->states[t->state].flat) {
        rest[0].base = rest[1].base = rest[2].base;     /* a flat one's colours on every corner */
        rest[0].offset = rest[1].offset = rest[2].offset;
    }
    for (j = a; j < b && nr >= 3; j++) {
        RD_VTX* next = rest == buf[0] ? buf[1] : buf[0];
        split_poly(rest, nr, part, &np, next, &nr, cuts[j]);
        rest = next;
        if (np >= 3) {
            add_poly(t, part, np, items[i].order + (j - a) * 2);
        }
    }
    if (nr >= 3) {
        add_poly(t, rest, nr, items[i].order + (b - a) * 2);
    }
    items[i].t = NULL;
    items[i].part = -1;
}

typedef struct {
    float x0, y0, x1, y1, lo, hi;
} SHAL;

static SHAL* shal;
static int maxshal;

static float min_f(float a, float b) {
    return b < a ? b : a;
}

static float max_f(float a, float b) {
    return b > a ? b : a;
}

static void bounds(const RD_TRI* t, SHAL* b) {
    const RD_VTX* v = t->v;
    b->x0 = min_f(v[0].x, min_f(v[1].x, v[2].x));
    b->x1 = max_f(v[0].x, max_f(v[1].x, v[2].x));
    b->y0 = min_f(v[0].y, min_f(v[1].y, v[2].y));
    b->y1 = max_f(v[0].y, max_f(v[1].y, v[2].y));
}

static SHAL* shal_tmp;
static int maxshal_tmp;

typedef struct {
    uint32_t k, i;          /* a key and where its record is */
} RKEY;

static RKEY *rkey, *rkey_tmp;
static int maxrkey, maxrkey_tmp;

static int rkeys(int n) {
    return grow((void**)&rkey, &maxrkey, n, sizeof *rkey) && grow((void**)&rkey_tmp, &maxrkey_tmp, n, sizeof *rkey_tmp);
}

/* rkey[0, n) by k, its least base: a stable radix sort, a digit a pass (few enough places to write to for the cache),
   as many as k's range needs, a digit all share left out */
static RKEY* sort_keys(int n, uint32_t base, uint32_t range) {
    static int count[4][512];
    RKEY *a = rkey, *b = rkey_tmp, *t;
    int i, p, np = 1;
    while (np < 4 && range >> 9 * np != 0) {
        np++;
    }
    memset(count, 0, sizeof count);
    for (i = 0; i < n; i++) {
        count_digits(count, a[i].k - base);
    }
    for (p = 0; p < np && n > 0; p++) {
        int* c = count[p];
        int sum = 0, sh = 9 * p;
        uint32_t mask = p < 3 ? 511 : 31;
        if (c[(a[0].k - base) >> sh & mask] == n) {
            continue;
        }
        for (i = 0; i < 512; i++) {
            int x = c[i];
            c[i] = sum;
            sum += x;
        }
        for (i = 0; i < n; i++) {
            b[c[(a[i].k - base) >> sh & mask]++] = a[i];
        }
        t = a, a = b, b = t;
    }
    return a;
}

/* shal[0, n)'s order by nearest, then farthest: by the nearest's bits, then those level there by the farthest's */
static const RKEY* sort_shal(int n) {
    const RKEY* r;
    RKEY* a = rkey;
    uint32_t lo = ~0u, hi = 0;
    int i, j, m;
    for (i = 0; i < n; i++) {
        uint32_t u = zbits(shal[i].lo);
        a[i].k = u, a[i].i = (uint32_t)i;
        lo = u < lo ? u : lo, hi = u > hi ? u : hi;
    }
    r = a = sort_keys(n, lo, hi - lo);
    /* those at one nearest by their farthest */
    for (i = 0; i < n; i = j) {
        for (j = i + 1; j < n && a[j].k == a[i].k; j++) {
        }
        for (m = i + 1; m < j; m++) {
            RKEY e = a[m];
            uint32_t h = zbits(shal[e.i].hi);
            int x;
            for (x = m; x > i && zbits(shal[a[x - 1].i].hi) > h; x--) {
                a[x] = a[x - 1];
            }
            a[x] = e;
        }
    }
    return r;
}

/* the shallow ones at one depth as one box (a character's sprites) */
static int merge_shallow(int n) {
    const RKEY* r;
    SHAL* t;
    int i, m = 0, room;
    if (!grow((void**)&shal_tmp, &maxshal_tmp, n, sizeof *shal_tmp) || !rkeys(n)) {
        return n;
    }
    r = sort_shal(n);
    for (i = 0; i < n; i++) {
        const SHAL* s = &shal[r[i].i];
        SHAL* g = &shal_tmp[m - 1];
        if (i + 8 < n) {
            __builtin_prefetch(&shal[r[i + 8].i]);
        }
        if (m > 0 && s->lo <= g->lo * 1.001f && fabsf(s->hi - g->hi) <= g->hi * 0.001f) {
            g->x0 = min_f(g->x0, s->x0), g->x1 = max_f(g->x1, s->x1);
            g->y0 = min_f(g->y0, s->y0), g->y1 = max_f(g->y1, s->y1);
            g->hi = max_f(g->hi, s->hi);
        } else {
            shal_tmp[m++] = *s;
        }
    }
    t = shal, shal = shal_tmp, shal_tmp = t;
    room = maxshal, maxshal = maxshal_tmp, maxshal_tmp = room;
    return m;
}

/* b joined to a when they are at the very same depths and no corner is a NaN: they would meet in merge_shallow
   anyway, side by side, and their box is the same either way */
static int same_shallow(SHAL* a, const SHAL* b) {
    if (zbits(a->lo) != zbits(b->lo) || zbits(a->hi) != zbits(b->hi) || a->x0 != a->x0 || a->x1 != a->x1 ||
        a->y0 != a->y0 || a->y1 != a->y1 || b->x0 != b->x0 || b->x1 != b->x1 || b->y0 != b->y0 || b->y1 != b->y1) {
        return 0;
    }
    a->x0 = min_f(a->x0, b->x0), a->x1 = max_f(a->x1, b->x1);
    a->y0 = min_f(a->y0, b->y0), a->y1 = max_f(a->y1, b->y1);
    return 1;
}

/* the first of the shallow ones (by their nearest) past z */
static int first_shal(int n, float z) {
    int lo = 0, hi = n;
    while (lo < hi) {
        int m = (lo + hi) / 2;
        if (shal[m].lo <= z) {
            lo = m + 1;
        } else {
            hi = m;
        }
    }
    return lo;
}

/* f's order as an unsigned number, -0 as 0; a NaN as end, which then fails the comparison it is in */
static uint32_t order_key(float f, uint32_t end) {
    uint32_t u;
    if (f != f) {
        return end;
    }
    f += 0.0f;
    memcpy(&u, &f, sizeof u);
    return u >> 31 ? ~u : u | 0x80000000u;
}

typedef struct {
    uint32_t x0, x1, y0, y1, lo;    /* a SHAL's, as order_key and zbits have them: no float compares */
} SHALK;

typedef struct {
    int item;
    float lo, hi;
    int live;                       /* not dropped */
    SHAL b;                         /* its box */
    uint32_t x0, x1, y0, y1;        /* b's, as order_key has them */
    int st, en;                     /* the shallow ones its depths reach */
    int at, nc;                     /* its cuts in swept[at, at + nc) */
} DEEP;

static SHALK* shalk;
static DEEP* deep;
static int maxshalk, maxdeep;

typedef struct {
    int deep;
    float cut;
} HIT;

static float* swept;
static HIT* hits;
static int* sweep_ord;
static uint32_t* sweep_box;
static int maxswept, maxhits, maxsweep_ord, maxsweep_box;

#define SWEEP_DEEP 512          /* deep ones past which the grid is quicker */
#define SWEEP_MAX (1 << 17)     /* cuts' room past which it is */

static int by_st(const void* a, const void* b) {
    return deep[*(const int*)a].st - deep[*(const int*)b].st;
}

/* Every live deep one's cuts at once, a shallow one at a time against the boxes of those whose depths reach it
   (side by side, for NEON), then each one's together: in the order deep_cuts's walk has them, to the same limit */
static int sweep_cuts(int ndeep, int n) {
    int i, j, a, nlive = 0, na = 0, next = 0, total = 0, end = 0, nhits = 0, *ord, *id;
    uint32_t *x0, *x1, *y0, *y1, *hit, ux0 = ~0u, ux1 = 0, uy0 = ~0u, uy1 = 0;
    for (i = 0; i < ndeep; i++) {
        DEEP* e = &deep[i];
        e->nc = 0;
        if (e->live && e->en > e->st) {
            int most = 2 * (e->en - e->st);
            total += most < 2 * n ? most : 2 * n;
            if (total > SWEEP_MAX) {
                return 0;
            }
        }
    }
    if (!grow((void**)&hits, &maxhits, total + 1, sizeof *hits) ||
        !grow((void**)&sweep_ord, &maxsweep_ord, 2 * ndeep + 1, sizeof *sweep_ord) ||
        !grow((void**)&sweep_box, &maxsweep_box, 5 * ndeep + 4, sizeof *sweep_box)) {
        return 0;
    }
    ord = sweep_ord, id = sweep_ord + ndeep;
    x0 = sweep_box, x1 = x0 + ndeep, y0 = x1 + ndeep, y1 = y0 + ndeep, hit = y1 + ndeep;
    for (i = 0; i < ndeep; i++) {
        if (deep[i].live && deep[i].en > deep[i].st) {
            ord[nlive++] = i;
        }
    }
    qsort(ord, (size_t)nlive, sizeof *ord, by_st);
    for (j = 0; next < nlive || na > 0; j++) {
        const SHALK* q;
        const SHAL* s;
        uint32_t qx0, qx1, qy0, qy1, any = 0;
        if (na == 0 && deep[ord[next]].st > j) {
            j = deep[ord[next]].st;
        }
        if (j >= end) {
            end = INT_MAX;
            ux0 = uy0 = ~0u, ux1 = uy1 = 0;
            for (a = na - 1; a >= 0; a--) {
                if (deep[id[a]].en <= j) {
                    na--;
                    id[a] = id[na], x0[a] = x0[na], x1[a] = x1[na], y0[a] = y0[na], y1[a] = y1[na];
                    continue;
                }
                if (deep[id[a]].en < end) {
                    end = deep[id[a]].en;
                }
                ux0 = x0[a] < ux0 ? x0[a] : ux0, ux1 = x1[a] > ux1 ? x1[a] : ux1;
                uy0 = y0[a] < uy0 ? y0[a] : uy0, uy1 = y1[a] > uy1 ? y1[a] : uy1;
            }
        }
        for (; next < nlive && deep[ord[next]].st <= j; next++) {
            const DEEP* e = &deep[ord[next]];
            id[na] = ord[next], x0[na] = e->x0, x1[na] = e->x1, y0[na] = e->y0, y1[na] = e->y1;
            na++;
            end = e->en < end ? e->en : end;
            ux0 = e->x0 < ux0 ? e->x0 : ux0, ux1 = e->x1 > ux1 ? e->x1 : ux1;
            uy0 = e->y0 < uy0 ? e->y0 : uy0, uy1 = e->y1 > uy1 ? e->y1 : uy1;
        }
        if (na == 0) {
            continue;
        }
        q = &shalk[j], s = &shal[j];
        qx0 = q->x0, qx1 = q->x1, qy0 = q->y0, qy1 = q->y1;
        if (qx1 < ux0 || qx0 > ux1 || qy1 < uy0 || qy0 > uy1) {
            continue;       /* it misses them all */
        }
        for (a = 0; a < na; a++) {
            uint32_t h = (qx1 >= x0[a]) & (qx0 <= x1[a]) & (qy1 >= y0[a]) & (qy0 <= y1[a]);
            hit[a] = h;
            any |= h;
        }
        if (!any) {
            continue;
        }
        for (a = na - 1; a >= 0; a--) {
            DEEP* e;
            if (!hit[a]) {
                continue;
            }
            e = &deep[id[a]];
            if (s->lo > e->lo && s->lo < e->hi) {
                hits[nhits].deep = id[a], hits[nhits++].cut = s->lo;
                e->nc++;
            }
            if (s->hi != s->lo && s->hi > e->lo && s->hi < e->hi) {
                hits[nhits].deep = id[a], hits[nhits++].cut = s->hi;
                e->nc++;
            }
            if (e->nc >= 2 * n - 1) {
                na--;
                id[a] = id[na], x0[a] = x0[na], x1[a] = x1[na], y0[a] = y0[na], y1[a] = y1[na];
            }
        }
    }
    if (!grow((void**)&swept, &maxswept, nhits + 1, sizeof *swept)) {
        return 0;
    }
    for (i = total = 0; i < ndeep; i++) {
        deep[i].at = total;
        total += deep[i].nc;
        deep[i].nc = 0;
    }
    for (i = 0; i < nhits; i++) {
        DEEP* e = &deep[hits[i].deep];
        swept[e->at + e->nc++] = hits[i].cut;
    }
    return 1;
}

/* The shallow ones by the cells of a grid on the screen their boxes reach, each cell's in their order: a deep one
   looks only in its own cells. A cell from a coordinate only rises with it, so two boxes that meet share a cell; a
   NaN, which fails every comparison, reaches the grid's end. */
#define GRID 16

static int* cell_list;
static int cell_start[GRID * GRID + 1], maxcell_list;
static uint32_t* stamp;
static uint32_t stamp_now;
static int maxstamp;

static int cell_of(float v, float scale, int nan) {
    float c;
    if (v != v) {
        return nan;
    }
    c = v * scale;
    return c < 1.0f ? 0 : c >= (float)(GRID - 1) ? GRID - 1 : (int)c;
}

static void cells(const SHAL* b, int* c) {
    const float sx = (float)GRID / RD_WIDTH, sy = (float)GRID / RD_HEIGHT;
    c[0] = cell_of(b->x0, sx, 0), c[1] = cell_of(b->x1, sx, GRID - 1);
    c[2] = cell_of(b->y0, sy, 0), c[3] = cell_of(b->y1, sy, GRID - 1);
}

static int grid_shallow(int nshal) {
    int j, x, y, c[4], total = 0;
    memset(cell_start, 0, sizeof cell_start);
    for (j = 0; j < nshal; j++) {
        cells(&shal[j], c);
        for (y = c[2]; y <= c[3]; y++) {
            for (x = c[0]; x <= c[1]; x++) {
                cell_start[y * GRID + x + 1]++;
            }
        }
    }
    for (j = 0; j < GRID * GRID; j++) {
        total += cell_start[j + 1];
        cell_start[j + 1] = total;
    }
    if (!grow((void**)&cell_list, &maxcell_list, total + 1, sizeof *cell_list) ||
        !grow((void**)&stamp, &maxstamp, nshal + 1, sizeof *stamp)) {
        return 0;
    }
    for (j = 0; j < nshal; j++) {
        cells(&shal[j], c);
        for (y = c[2]; y <= c[3]; y++) {
            for (x = c[0]; x <= c[1]; x++) {
                cell_list[cell_start[y * GRID + x]++] = j;
            }
        }
    }
    for (j = GRID * GRID; j > 0; j--) {
        cell_start[j] = cell_start[j - 1];
    }
    cell_start[0] = 0;
    memset(stamp, 0, (size_t)nshal * sizeof *stamp);
    stamp_now = 0;
    return 1;
}

/* the depths a deep one is cut at: those of the shallow ones in [st, en) its box meets, in no order; -1 when they
   reach the limit, where only their order says which are kept */
static int deep_cuts(const SHAL* b, float lo, float hi, int st, int en, int n, int grid) {
    uint32_t bx0 = order_key(b->x0, 0), bx1 = order_key(b->x1, ~0u), by0 = order_key(b->y0, 0), by1 = order_key(b->y1, ~0u);
    int nc = 0, x, y, c[4];
    if (!grid) {
        c[0] = c[2] = 0, c[1] = c[3] = 0;
    } else {
        cells(b, c);
        stamp_now++;
    }
    for (y = c[2]; y <= c[3]; y++) {
        for (x = c[0]; x <= c[1]; x++) {
            const int *p = grid ? &cell_list[cell_start[y * GRID + x]] : NULL, *e = grid ? &cell_list[cell_start[y * GRID + x + 1]] : NULL;
            int j = st;
            if (grid) {
                int l = 0, h = (int)(e - p);
                while (l < h) {
                    int m = (l + h) / 2;
                    if (p[m] < st) {
                        l = m + 1;
                    } else {
                        h = m;
                    }
                }
                p += l;
            }
            for (;;) {
                const SHALK* q;
                const SHAL* s;
                if (grid) {
                    if (p >= e || *p >= en) {
                        break;
                    }
                    j = *p++;
                    if (stamp[j] == stamp_now) {
                        continue;
                    }
                    stamp[j] = stamp_now;
                } else if (j >= en) {
                    break;
                }
                q = &shalk[j], s = &shal[j];
                if (!grid) {
                    j++;
                }
                if ((q->x1 < bx0) | (q->x0 > bx1) | (q->y1 < by0) | (q->y0 > by1)) {
                    continue;
                }
                if (s->lo > lo && s->lo < hi) {
                    cuts[nc++] = s->lo;
                }
                if (s->hi != s->lo && s->hi > lo && s->hi < hi) {
                    cuts[nc++] = s->hi;
                }
                if (nc >= 2 * n - 1) {
                    return grid ? -1 : nc;
                }
            }
        }
    }
    return nc;
}

/* e's box, and the shallow ones its depths reach */
static void deep_box(DEEP* e, int nshal) {
    const RD_TRI* t = items[e->item].t;
    uint32_t hb = zbits(e->hi);
    int h;
    e->live = !dropped(&fr->states[t->state], t);
    if (!e->live) {
        return;
    }
    bounds(t, &e->b);
    e->x0 = order_key(e->b.x0, 0), e->x1 = order_key(e->b.x1, ~0u);
    e->y0 = order_key(e->b.y0, 0), e->y1 = order_key(e->b.y1, ~0u);
    e->st = first_shal(nshal, e->lo / shallow_k);
    for (e->en = e->st, h = nshal; e->en < h;) {
        int mid = (e->en + h) / 2;
        if (shalk[mid].lo < hb) {
            e->en = mid + 1;
        } else {
            h = mid;
        }
    }
}

/* the driver's window vertices don't take a corner far past the screen (the attract's sky, millions of pixels off):
   a frame with a model's corner there is ordered here */
/* a corner past 4096 (the driver's window coordinates' reach) */
static int far_tri(const RD_TRI* t) {
    int k;
    for (k = 0; k < 3; k++) {
        if ((zbits(t->v[k].x) & 0x7FFFFFFFu) > 0x45800000u || (zbits(t->v[k].y) & 0x7FFFFFFFu) > 0x45800000u) {
            return 1;
        }
    }
    return 0;
}

/* whether the driver can order the translucent list: its scene triangles inside its reach, those past it cut down to
   the guard band (put_far) and those wholly off the screen never drawn (unseen), so they no longer stop it */
static int order_fits(void) {
    const RD_TRI* t = fr->tris[RD_TRANS];
    int n = fr->ntris[RD_TRANS], i;
    if (fr->feed.on) {
        return 1;           /* (the log's count of the far ones is put_ordered's) */
    }
    for (i = 0; i < n; i++) {
        prefetch_tri(&t[i + 8]);
        if (fr->states[t[i].state].origin != RD_SCENE || !far_tri(&t[i])) {
            continue;
        }
        rd_gl1_stats.order_far_off += unseen(&t[i]);    /* (the frame-time log; the far ones counted by put_ordered) */
    }
    return 1;
}

/* a translucent scene triangle reaching past 4096 cut to the guard band (2048 past each edge of the screen) and drawn
   as the fan of its part inside: x, y and 1/w go straight in the screen, the other values as value/w (perspective);
   a flat triangle's colours and the offset colour (the triangle's own) are kept as they were */
#define GUARD 2048.0f
typedef struct {
    float x, y, z, a[10];   /* u, v, then base and offset ARGB, each times z */
} CVX;
static RD_TRI* far_parts;
static int nfar_parts, max_far_parts;
static float clip_d(const CVX* p, int plane) {
    switch (plane) {
    case 0: return p->x + GUARD;
    case 1: return RD_WIDTH + GUARD - p->x;
    case 2: return p->y + GUARD;
    default: return RD_HEIGHT + GUARD - p->y;
    }
}
static uint32_t pack_argb(const float* c, float iz) {
    uint32_t r = 0;
    int k;
    for (k = 0; k < 4; k++) {
        float x = c[k] * iz + 0.5f;
        int b = x < 0.0f ? 0 : x > 255.0f ? 255 : (int)x;
        r |= (uint32_t)b << (24 - 8 * k);
    }
    return r;
}
static void put_far(const RD_TRI* t, int list) {
    const RD_STATE* s = &fr->states[t->state];
    CVX buf[2][12], *in = buf[0], *out = buf[1];
    int n = 3, plane, i, k;
    uint32_t off = t->v[s->flat ? 2 : 0].offset, flat_base = t->v[2].base;
    for (i = 0; i < 3; i++) {
        const RD_VTX* v = &t->v[i];
        float z = v->z;
        in[i].x = v->x, in[i].y = v->y, in[i].z = z;
        in[i].a[0] = v->u * z, in[i].a[1] = v->v * z;
        for (k = 0; k < 4; k++) {
            in[i].a[2 + k] = (float)(v->base >> (24 - 8 * k) & 255) * z;
            in[i].a[6 + k] = (float)(v->offset >> (24 - 8 * k) & 255) * z;
        }
    }
    for (plane = 0; plane < 4 && n >= 3; plane++) {
        int m = 0;
        for (i = 0; i < n; i++) {
            const CVX *p = &in[i], *q = &in[(i + 1) % n];
            float dp = clip_d(p, plane), dq = clip_d(q, plane);
            if (dp >= 0.0f) {
                out[m++] = *p;
            }
            if ((dp >= 0.0f) != (dq >= 0.0f) && m < 12) {
                float f = dp / (dp - dq);
                CVX* r = &out[m++];
                r->x = p->x + (q->x - p->x) * f, r->y = p->y + (q->y - p->y) * f, r->z = p->z + (q->z - p->z) * f;
                for (k = 0; k < 10; k++) {
                    r->a[k] = p->a[k] + (q->a[k] - p->a[k]) * f;
                }
            }
        }
        n = m;
        {
            CVX* x = in;
            in = out, out = x;
        }
    }
    if (n < 3 || !grow((void**)&far_parts, &max_far_parts, nfar_parts + n - 2, sizeof *far_parts)) {
        return;
    }
    for (i = 1; i + 1 < n; i++) {
        RD_TRI* r = &far_parts[nfar_parts++];
        const CVX* c[3] = { &in[0], &in[i], &in[i + 1] };
        memset(r, 0, sizeof *r);
        r->state = t->state;
        r->stays = t->stays;
        for (k = 0; k < 3; k++) {
            float iz = c[k]->z != 0.0f ? 1.0f / c[k]->z : 0.0f;
            RD_VTX* v = &r->v[k];
            v->x = c[k]->x, v->y = c[k]->y, v->z = c[k]->z;
            v->u = c[k]->a[0] * iz, v->v = c[k]->a[1] * iz;
            v->base = s->flat ? flat_base : pack_argb(&c[k]->a[2], iz);
            v->offset = off;
        }
        put_tri(list, r, 1);
    }
}

/* one translucent triangle, in the driver-ordered path */
static void put_ordered(const RD_TRI* t) {
    if (fr->states[t->state].origin == RD_SCENE && tri_far(t) && !tri_unseen(t)) {
        rd_gl1_stats.order_far++;
        put_far(t, RD_TRANS);
    } else {
        put_tri(RD_TRANS, t, 1);
    }
}

/* an opaque or punch-through triangle: with every list in window coordinates, one reaching past them cut first */
static void put_solid(int list, const RD_TRI* t) {
    if (win_frame && tri_far(t) && !tri_unseen(t)) {
        put_far(t, list);
    } else {
        put_tri(list, t, 1);
    }
}

static void put_trans(void) {
    const RD_TRI* tris = fr->tris[RD_TRANS];
    int n = fr->ntris[RD_TRANS], i, j, nshal = 0, ndeep = 0, k, grid, sweep, ahead;
    const SORTED* r;
    nitems = nparts = 0;
    if (ord_frame) {
        /* the driver orders and cuts them, a pixel at a time, so the order they are sent in is not the picture's:
           with "merge" those of a GL state go together (the game's order kept within each), as the opaque runs do (a
           frame of stage 1 sent its 2,860 translucent triangles in ~1,800 draws) */
        static int *idx, *cls, *sorted;
        static int room;
        if (group_on && fr->feed.on && fr->feed.nruns[RD_TRANS] > 1) {
            /* by the list's runs (rd.c's feed): a run's triangles are of one state, so the runs stably by class are
               the triangles stably by class, with no read of each triangle's state */
            const RD_RUN* rr = fr->feed.runs[RD_TRANS];
            int nr = fr->feed.nruns[RD_TRANS], k;
            if (nr > room) {
                int* a = realloc(idx, (size_t)nr * sizeof *idx);
                int* b = a != NULL ? realloc(cls, (size_t)nr * sizeof *cls) : NULL;
                int* c = b != NULL ? realloc(sorted, (size_t)nr * sizeof *sorted) : NULL;
                if (a != NULL) idx = a;
                if (b != NULL) cls = b;
                if (c != NULL) sorted = c, room = nr;
            }
            if (nr <= room) {
                for (k = 0; k < nr; k++) {
                    idx[k] = k;
                    cls[k] = group_of_state(tris[rr[k].first].state);
                }
                if (by_class(idx, cls, sorted, nr)) {
                    for (k = 0; k < nr; k++) {
                        int end = sorted[k] + 1 < nr ? rr[sorted[k] + 1].first : n;
                        for (i = rr[sorted[k]].first; i < end; i++) {
                            prefetch_tri(&tris[i + 8]);
                            put_ordered(&tris[i]);
                        }
                    }
                    return;
                }
            }
        }
        if (group_on && n > 1) {
            if (n > room) {
                int* a = realloc(idx, (size_t)n * sizeof *idx);
                int* b = a != NULL ? realloc(cls, (size_t)n * sizeof *cls) : NULL;
                int* c = b != NULL ? realloc(sorted, (size_t)n * sizeof *sorted) : NULL;
                if (a != NULL) idx = a;
                if (b != NULL) cls = b;
                if (c != NULL) sorted = c, room = n;
            }
            if (n <= room) {
                for (i = 0; i < n; i++) {
                    idx[i] = i;
                    cls[i] = group_of_state(tris[i].state);
                }
                if (by_class(idx, cls, sorted, n)) {
                    for (i = 0; i < n; i++) {
                        prefetch_tri(&tris[sorted[i + 8 < n ? i + 8 : i]]);
                        put_ordered(&tris[sorted[i]]);
                    }
                    return;
                }
            }
        }
        for (i = 0; i < n; i++) {
            prefetch_tri(&tris[i + 8]);
            put_ordered(&tris[i]);
        }
        return;
    }
    if (!grow((void**)&cuts, &maxcuts, 2 * n + 1, sizeof *cuts) || !grow((void**)&shal, &maxshal, n + 1, sizeof *shal) ||
        !grow((void**)&deep, &maxdeep, n + 1, sizeof *deep) || !grow((void**)&twice, &maxtwice, n + 1, sizeof *twice)) {
        return;
    }
    for (i = 0; i < n; i++) {
        float lo, hi;
        prefetch_tri(&tris[i + 8]);
        twice[i] = 0;
        if (!z_range(&tris[i], &lo, &hi)) {
            add_item(0.0f, i << 8, &tris[i], 0);
            continue;
        }
        if (hi > lo && (tl_mode >= 2.0f || (tl_mode >= 1.0f && hi > lo * deep_k)) && by_alpha(&tris[i])) {
            twice[i] = 1;
            put_tri(TL_SOLID, &tris[i], 1);
        }
        if (hi <= lo * shallow_k) {
            bounds(&tris[i], &shal[nshal]);
            shal[nshal].lo = lo;
            shal[nshal].hi = hi;
            nshal += nshal == 0 || !same_shallow(&shal[nshal - 1], &shal[nshal]);
        }
        add_item((lo + hi) * 0.5f, i << 8, &tris[i], 0);
        if (hi > lo * deep_k && items[nitems - 1].t == &tris[i]) {
            deep[ndeep].item = nitems - 1, deep[ndeep].lo = lo, deep[ndeep++].hi = hi;
        }
    }
    k = nitems;
    nshal = ndeep == 0 ? 0 : nshal > 1 ? merge_shallow(nshal) : nshal;
    if (!grow((void**)&shalk, &maxshalk, nshal + 1, sizeof *shalk)) {
        nshal = 0;
    }
    for (j = 0; j < nshal; j++) {
        shalk[j].x0 = order_key(shal[j].x0, 0), shalk[j].x1 = order_key(shal[j].x1, ~0u);
        shalk[j].y0 = order_key(shal[j].y0, 0), shalk[j].y1 = order_key(shal[j].y1, ~0u);
        shalk[j].lo = zbits(shal[j].lo);
    }
    ahead = nshal > 0 && ndeep <= SWEEP_DEEP;
    for (i = 0; i < ndeep && ahead; i++) {
        deep_box(&deep[i], nshal);
    }
    sweep = ahead && sweep_cuts(ndeep, n);
    grid = nshal > 0 && !sweep && grid_shallow(nshal);
    /* each deep one cut at the depths of the shallow ones its box meets, while the parts last */
    for (i = 0; i < ndeep && nshal > 0; i++) {
        DEEP* e = &deep[i];
        int nc, m;
        if (!ahead) {
            deep_box(e, nshal);
        }
        if (!e->live) {
            continue;
        }
        if (sweep) {
            nc = e->nc;
            memcpy(cuts, &swept[e->at], (size_t)nc * sizeof *cuts);
        } else {
            nc = deep_cuts(&e->b, e->lo, e->hi, e->st, e->en, n, grid);
            if (nc < 0) {
                nc = deep_cuts(&e->b, e->lo, e->hi, e->st, e->en, n, 0);
            }
        }
        if (nc == 0) {
            continue;
        }
        for (j = 1; j < nc; j++) {
            float c = cuts[j];
            for (m = j; m > 0 && cuts[m - 1] > c; m--) {
                cuts[m] = cuts[m - 1];
            }
            cuts[m] = c;
        }
        for (j = m = 0; j < nc; j++) {
            if (m == 0 || cuts[j] > cuts[m - 1] * 1.001f) {
                cuts[m++] = cuts[j];
            }
        }
        if (m <= MAX_CUTS && nparts + 2 * m + 1 <= n / 2 + 256) {
            cut_item(e->item, 0, m);
        } else {
            items[e->item].key = e->lo;
        }
    }
    r = sort_items(k, &k);
    for (i = 0; r != NULL && i < k; i++) {
        uint32_t ref = r[i].ref;
        if (i + 6 < k && !(r[i + 6].ref & PART)) {
            prefetch_tri(&tris[r[i + 6].ref]);
        }
        if (i + 3 < k && !(r[i + 3].ref & PART)) {
            __builtin_prefetch(&fr->states[tris[r[i + 3].ref].state]);
        }
        if (ref & PART) {
            const RD_TRI* t = &parts[ref & ~PART];
            put_tri(tl_mode >= 1.0f && by_alpha(t) ? TL_REST : RD_TRANS, t, 0);    /* a deep one's */
        } else {
            put_tri(twice[ref] ? TL_REST : RD_TRANS, &tris[ref], 1);
        }
    }
}

/* ---- drawing ---- */

static void set_state(const BATCH* b) {
    const RD_STATE* s = &fr->states[b->state];
    int list = b->list, fog = b->fog, table2 = s->fog == RD_FOG_TABLE2, offset = b->offset != 0;
    GTEX* e = NULL;
    if (s->tex != NULL && !table2) {
        e = atlas && st_at[b->state] >= 0 ? &pages[st_form[b->state]]
            : sheets_on && sh_page[b->state] >= 0 ? &sh_pages[sh_page[b->state]].g
            : texture(s->tex, s->palette, sampler(s));
    }
    if (e != NULL) {
        unit_on(0, 1);
        bind(0, e->name);
        active(0);
        tex_params(e, s);
        shading_env(s);
        if (lod_bias_ok && e->levels > 0) {
            static const float bias[16] = { 0, -4, -2, -1 };
            float k = bias[s->mip_d & 15];
            if (gs.u[0].bias != k) {
                gs.u[0].bias = k;
                glTexEnvf(GL_TEXTURE_FILTER_CONTROL, GL_TEXTURE_LOD_BIAS, k);
            }
        }
    } else {
        unit_on(0, 0);
    }
    if (offset && fog && offset_unit == fog_unit) {
        offset = 0;
        rd_gl1_stats.offset_lost++;
    }
    if (offset_unit != fog_unit) {
        unit_on(offset_unit, offset);
    }
    unit_on(fog_unit, fog || (offset && offset_unit == fog_unit));
    if (offset) {
        bind(offset_unit, dummy_tex);
        offset_env(offset_unit);
        env_color(offset_unit, 0xFF000000u | b->offset);
    }
    if (fog) {
        bind(fog_unit, fog_tex);
        fog_env(fog_unit, table2);
        env_color(fog_unit, frame_fog->color | 0xFF000000u);
    }
    set_blend(list != RD_OPAQUE && !(s->src == RD_ONE && s->dst == RD_ZERO), s->src, s->dst);
    set_alpha_test(list == RD_PUNCH ? 1 : list == TL_SOLID ? 2 : list == TL_REST ? 3 : 0);
    if (list == RD_OPAQUE) {
        set_depth(s->depth & 7, s->zwrite);
    } else {
        set_depth(RD_GEQUAL, list == RD_PUNCH || list == TL_SOLID);
    }
}

/* the projection's x and y: the game's picture (x to the right, y down) to the frame's two units each way; turned, the
   game's x up the frame (to the left: its right side up) or down it (to the right), its y across; half way round, its
   x to the left and its y up */
static void proj_xy(float* m) {
    float kx = 2.0f / RD_WIDTH, ky = 2.0f / RD_HEIGHT, up = upward ? -1.0f : 1.0f;
    if (turn == 0) {
        m[0] = kx;
        m[5] = -ky * up;
        m[12] = -1.0f + kx * win_bx;
        m[13] = (1.0f - ky * win_by) * up;
    } else if (turn == 2) {                 /* frame x = its width less x, frame y (down) = its height less y */
        m[0] = -kx;
        m[5] = ky * up;
        m[12] = 1.0f - kx * win_bx;
        m[13] = (-1.0f + ky * win_by) * up;
    } else if (turn == 1) {                 /* frame x = y, frame y (down) = its height less x */
        m[4] = ky;
        m[1] = kx * up;
        m[12] = -1.0f + ky * win_by;
        m[13] = (-1.0f + kx * win_bx) * up;
    } else {                                /* frame x = its width less y, frame y (down) = x */
        m[4] = -ky;
        m[1] = -kx * up;
        m[12] = 1.0f - ky * win_by;
        m[13] = (1.0f - kx * win_bx) * up;
    }
}

static void projection(void) {
    float m[16];
    memset(m, 0, sizeof m);
    m[10] = 1.0f;
    m[15] = 1.0f;
    proj_xy(m);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(m);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

/* the background plane: a clear where it is level and of one colour */
static const float bg_cx[4] = { 0, RD_WIDTH, RD_WIDTH, 0 }, bg_cy[4] = { 0, 0, RD_HEIGHT, RD_HEIGHT };

/* the background drawn by a clear: one colour and depth */
static int bg_cleared(void) {
    const RD_VTX *a = &fr->background[0], *b = &fr->background[1], *c = &fr->background[2];
    double area = ((double)b->x - a->x) * ((double)c->y - a->y) - ((double)b->y - a->y) * ((double)c->x - a->x);
    return (a->base == b->base && a->base == c->base && a->z == b->z && a->z == c->z) || area == 0.0 || !(area == area);
}

/* the plane's 1/w at the screen's corner i */
static float bg_z(int i) {
    const RD_VTX *a = &fr->background[0], *b = &fr->background[1], *c = &fr->background[2];
    double area = ((double)b->x - a->x) * ((double)c->y - a->y) - ((double)b->y - a->y) * ((double)c->x - a->x);
    double px = bg_cx[i], py = bg_cy[i];
    double w0 = (((double)c->x - b->x) * (py - b->y) - ((double)c->y - b->y) * (px - b->x)) / area;
    double w1 = (((double)a->x - c->x) * (py - c->y) - ((double)a->y - c->y) * (px - c->x)) / area;
    return (float)(w0 * a->z + w1 * b->z + (1 - w0 - w1) * c->z);
}

/* late: drawn after the opaque lists, where it shows (late_ok's frames) */
static const GV* pointed;          /* verts, as the GL's arrays have it */
static void pointers(void);
static void pointers_direct(void);
static void projection_depth(int direct);

static void background(int late) {
    const RD_VTX *a = &fr->background[0], *b = &fr->background[1], *c = &fr->background[2];
    double area = ((double)b->x - a->x) * ((double)c->y - a->y) - ((double)b->y - a->y) * ((double)c->x - a->x);
    const float *cx = bg_cx, *cy = bg_cy;
    static const int order[6] = { 0, 1, 2, 0, 2, 3 };
    uint32_t col[4];
    float z[4];
    int i, k;
    set_depth(late ? RD_GREATER : RD_ALWAYS, 1);
    if (bg_cleared()) {
        uint32_t k0 = a->base;
        glClearColor((float)(k0 >> 16 & 255) / 255.0f, (float)(k0 >> 8 & 255) / 255.0f, (float)(k0 & 255) / 255.0f,
                     (float)(k0 >> 24) / 255.0f);
        glClearDepth(depth_of(a->z));
        /* (IKA_SKIP 128, a measurement: the depth only, the colours left as the frame before had them) */
        glClear(meas_skip() & 128 ? GL_DEPTH_BUFFER_BIT : GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        rd_gl1_stats.bg_mode = 1;
        return;
    }
    rd_gl1_stats.bg_mode = late ? 3 : 2;
    if (meas_skip() & 256) {                /* (a measurement: the plane not drawn) */
        if (!late) {
            glClear(GL_DEPTH_BUFFER_BIT);
        }
        return;
    }
    /* the plane's values at the screen's corners, from its three */
    for (i = 0; i < 4; i++) {
        double px = cx[i], py = cy[i];
        double w0 = (((double)c->x - b->x) * (py - b->y) - ((double)c->y - b->y) * (px - b->x)) / area;
        double w1 = (((double)a->x - c->x) * (py - c->y) - ((double)a->y - c->y) * (px - c->x)) / area;
        double w2 = 1 - w0 - w1;
        uint32_t out = 0;
        for (k = 24; k >= 0; k -= 8) {
            double v = w0 * (a->base >> k & 255) + w1 * (b->base >> k & 255) + w2 * (c->base >> k & 255) + 0.5;
            out |= (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : (int)v) << k;
        }
        col[i] = out;
        z[i] = bg_z(i);
    }
    if (!grow((void**)&verts, &maxverts, nverts + 6, sizeof *verts)) {
        return;
    }
    for (i = 0; i < 6; i++) {
        GV g;
        k = order[i];
        memset(&g, 0, sizeof g);
        g.x = cx[k], g.y = cy[k], g.z = (float)(depth_of(z[k]) * 2.0 - 1.0), g.w = 1.0f;
        g.rgba = argb_to_rgba(col[k]);
        put_vertex(VERT(nverts + i), &g);
    }
    unit_on(0, 0);
    unit_on(offset_unit, 0);
    unit_on(fog_unit, 0);
    set_blend(0, 0, 0);
    set_alpha_test(0);
    if (!late) {
        glClear(GL_DEPTH_BUFFER_BIT);
    }
    if (pointed != verts) {
        pointers();
    }
    glDrawArrays(GL_TRIANGLES, nverts, 6);
    nverts += 6;
}

/* the arrays at the frame's own corners (rd.c's gv: whole vertices, the fog's coordinates with them) */
static void pointers_direct(void) {
    int u;
    pointed = fr->gv;
    glVertexPointer(4, GL_FLOAT, (GLsizei)sizeof(GV), &fr->gv[0].x);
    glColorPointer(4, GL_UNSIGNED_BYTE, (GLsizei)sizeof(GV), &fr->gv[0].rgba);
    for (u = 0; u < units && u < 3; u++) {
        glClientActiveTexture(GL_TEXTURE0 + (GLenum)u);
        glTexCoordPointer(2, GL_FLOAT, (GLsizei)sizeof(GV), u == fog_unit && u != 0 ? &fr->gv[0].s : &fr->gv[0].u);
    }
}

/* the projection with the depth's row for the frame's own corners (z 1: z' = z3_b + z3_a * w, the depth put_tri makes
   corner by corner), or as it is for the others (z' = z) */
static void projection_depth(int direct) {
    float m[16];
    memset(m, 0, sizeof m);
    m[10] = direct ? (float)z3_b : 1.0f;
    proj_xy(m);
    m[14] = direct ? (float)z3_a : 0.0f;
    m[15] = 1.0f;
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(m);
    glMatrixMode(GL_MODELVIEW);
    proj_direct = direct;
}

static void pointers(void) {
    int u;
    pointed = verts;
    glVertexPointer(4, GL_FLOAT, vstride, &verts[0].x);
    glColorPointer(4, GL_UNSIGNED_BYTE, vstride, &verts[0].rgba);
    for (u = 0; u < units && u < 3; u++) {
        glClientActiveTexture(GL_TEXTURE0 + (GLenum)u);
        /* without fog the fog's unit draws only the offset, from a texel of its own: any coordinates do */
        glTexCoordPointer(2, GL_FLOAT, vstride,
                          u == fog_unit && u != 0 && vstride == (int)sizeof(GV) ? &verts[0].s : &verts[0].u);
    }
}

/* less: the opaque list's runs of one state nearest first, each in order, where its depth test makes the order
   matter only between equal depths. 0 when it can't be (a triangle without such a test). */
/* "merge" (Ikaruga's): the opaque runs that share a GL state drawn together, nearest first within each. near_first
   already puts the runs in a new order (by depth); on Pinedra every draw is a system call, and a frame of stage 1 put
   ~2,600 runs, a draw for nearly each (models whose strips change texture from one to the next). The states'
   classes: a hash of the state with what same_gl_state leaves out (cull, flat, origin) cleared, so two in a class
   are the same to the GL; the runs then stably sorted by class, keeping their depth order inside it. */
#define GROUP_SLOTS 16384
static int group_of_state(int st) {
    static int slot_state[GROUP_SLOTS], slot_group[GROUP_SLOTS], gid[RD_MAX_STATES];
    static uint32_t slot_frame[GROUP_SLOTS], gid_frame[RD_MAX_STATES];
    static int ngroups;                             /* this frame's classes so far (their numbers 0 up) */
    static uint32_t groups_frame;
    if (groups_frame != frame_no) {
        groups_frame = frame_no, ngroups = 0;
    }
    uint32_t w[4], h;
    size_t i;
    if (gid_frame[st] == frame_no) {
        return gid[st];
    }
    /* (a hash of what same_gl_state compares, on the words) */
    memcpy(w, &fr->states[st], 16);
    h = w[0] * 0x9E3779B1u;
    h = (h ^ w[1]) * 0x85EBCA6Bu;
    h = (h ^ (w[2] & 0xFF00FFFFu)) * 0xC2B2AE35u;
    h = (h ^ (w[3] & 0x0000FFFFu)) * 0x27D4EB2Fu;
    if (sheets_on && sh_page[st] >= 0) {     /* ("sheets": the page, not the tile) */
        h = (h ^ (uint32_t)(uintptr_t)&sh_pages[sh_page[st]]) * 0x165667B1u;
        h = (h ^ 0xFFFFu) * 0x9E3779B1u;
    } else {
        h = (h ^ (uint32_t)(uintptr_t)fr->states[st].tex) * 0x165667B1u;
        h = (h ^ fr->states[st].palette) * 0x9E3779B1u;
    }
    h ^= h >> 15;
    for (i = h & (GROUP_SLOTS - 1);; i = (i + 1) & (GROUP_SLOTS - 1)) {
        if (slot_frame[i] != frame_no) {            /* a class not seen this frame */
            slot_frame[i] = frame_no;
            slot_state[i] = st;
            slot_group[i] = ngroups++;
            break;
        }
        if (same_gl_st(slot_state[i], st)) {
            break;
        }
    }
    gid_frame[st] = frame_no;
    return gid[st] = slot_group[i];
}

/* out = in stably sorted by cls (each 0 up, from group_of_state): a counting sort; 0 when there was no room */
static int by_class(const int* in, const int* cls, int* out, int n) {
    static int* count;
    static int room;
    int i, top = 0, sum = 0;
    for (i = 0; i < n; i++) {
        top = cls[i] > top ? cls[i] : top;
    }
    if (top + 1 > room) {
        int* c = realloc(count, (size_t)(top + 1) * sizeof *count);
        if (c == NULL) {
            return 0;
        }
        count = c, room = top + 1;
    }
    memset(count, 0, (size_t)(top + 1) * sizeof *count);
    for (i = 0; i < n; i++) {
        count[cls[i]]++;
    }
    for (i = 0; i <= top; i++) {
        int c = count[i];
        count[i] = sum;
        sum += c;
    }
    for (i = 0; i < n; i++) {
        out[count[cls[i]]++] = in[i];
    }
    return 1;
}

/* the runs [0, nruns) of run[0]/key[0] put nearest first (and, with "merge", by their state's class); the order put
   in run[p], p returned */
static int order_runs_of(const RD_TRI* t, const int* state_of, uint32_t** key, int** run, int nruns);
static int order_runs(const RD_TRI* t, uint32_t** key, int** run, int nruns) {
    return order_runs_of(t, NULL, key, run, nruns);
}

/* state_of: each run's state by the run's number (the strips' runs), where t's triangles don't give it */
static int order_runs_of(const RD_TRI* t, const int* state_of, uint32_t** key, int** run, int nruns) {
    static int count[2048];
    int i, sh, p = 0;
    for (sh = 0; sh < 32; sh += 11) {
        int sum = 0;
        memset(count, 0, sizeof count);
        for (i = 0; i < nruns; i++) {
            count[key[p][i] >> sh & 2047]++;
        }
        for (i = 0; i < 2048; i++) {
            int c = count[i];
            count[i] = sum;
            sum += c;
        }
        for (i = 0; i < nruns; i++) {
            int at = count[key[p][i] >> sh & 2047]++;
            key[!p][at] = key[p][i];
            run[!p][at] = run[p][i];
        }
        p = !p;
    }
    if (group_on && nruns > 1) {
        /* the runs (in depth order now) stably by their state's class */
        int* g = (int*)key[!p];                     /* the other key buffer holds each run's class */
        for (i = 0; i < nruns; i++) {
            g[i] = group_of_state(state_of != NULL ? state_of[run[p][i]] : t[run[p][i]].state);
        }
        if (by_class(run[p], g, run[!p], nruns)) {
            p = !p;
        }
    }
    return p;
}

/* The opaque list nearest first, a run of one state at a time. A run whose order matters (no depth write, or a depth
   test other than nearer-wins) stays where it is, and the runs between such ones are put in order among themselves:
   a single one of them anywhere once left the whole list in the game's order (stage 1's frames: ~1,300 draws). */
static int near_first(const RD_TRI* t, int n) {
    static uint32_t* key[2];
    static int* run[2];
    static int room;
    int i, j, nruns = 0;
    const RD_RUN* fruns = fr->feed.on ? fr->feed.runs[RD_OPAQUE] : NULL;    /* the runs as rd.c's feed kept them */
    int nfr = fr->feed.on ? fr->feed.nruns[RD_OPAQUE] : 0, fk = 0;
    if (n > room) {
        for (i = 0; i < 2; i++) {
            uint32_t* k = realloc(key[i], (size_t)n * sizeof **key);
            int* x = k != NULL ? realloc(run[i], (size_t)n * sizeof **run) : NULL;
            if (k != NULL) {
                key[i] = k;
            }
            if (x == NULL) {
                return 0;
            }
            run[i] = x;
        }
        room = n;
    }
    for (i = 0; i <= n; i = j) {
        const RD_STATE* s = i < n ? &fr->states[t[i].state] : NULL;
        uint32_t m = 0;
        int fixed = s == NULL || !s->zwrite || ((s->depth & 7) != RD_GREATER && (s->depth & 7) != RD_GEQUAL);
        if (fruns != NULL && s != NULL && (fk >= nfr || fruns[fk].first != i)) {
            feed_bad("a run's first triangle", fk < nfr ? (uint32_t)fruns[fk].first : 0xFFFFFFFFu, (uint32_t)i);
            fruns = NULL;       /* not this frame's: the pass below */
        }
        if (s != NULL) {
            rd_gl1_stats.runs++;
            rd_gl1_stats.fixed_runs += fixed;
        }
        if (fixed) {
            /* the runs gathered so far put in order and drawn, then this one where it is */
            if (nruns > 0) {
                uint32_t* k2[2] = { key[0], key[1] };
                int* r2[2] = { run[0], run[1] };
                int p = order_runs(t, k2, r2, nruns), r, q;
                for (r = 0; r < nruns; r++) {
                    for (q = r2[p][r]; q < n && t[q].state == t[r2[p][r]].state; q++) {
                        prefetch_tri(&t[q + 8]);
                        put_solid(RD_OPAQUE, &t[q]);
                    }
                }
                nruns = 0;
            }
            if (s == NULL) {
                break;
            }
            for (j = i; j < n && t[j].state == t[i].state; j++) {
                prefetch_tri(&t[j + 8]);
                put_solid(RD_OPAQUE, &t[j]);
            }
            if (fruns != NULL) {
                fk++;
            }
            continue;
        }
        if (fruns != NULL && !feed_check) {
            /* the run's end and its largest 1/w as they were kept: its triangles not read */
            m = fruns[fk].zmax;
            j = fk + 1 < nfr ? fruns[fk + 1].first : n;
            fk++;
        } else {
            for (j = i; j < n && t[j].state == t[i].state; j++) {
                uint32_t a = zbits(t[j].v[0].z), b = zbits(t[j].v[1].z), c = zbits(t[j].v[2].z);
                prefetch_tri(&t[j + 8]);
                a = a > b ? a : b;
                a = a > c ? a : c;
                m = a > m ? a : m;
            }
            if (fruns != NULL) {
                if (fruns[fk].zmax != m) feed_bad("a run's largest 1/w", fruns[fk].zmax, m);
                if ((fk + 1 < nfr ? fruns[fk + 1].first : n) != j) feed_bad("a run's end", fk + 1 < nfr ? (uint32_t)fruns[fk + 1].first : (uint32_t)n, (uint32_t)j);
                fk++;
            }
        }
        key[0][nruns] = ~m;     /* the largest 1/w first */
        run[0][nruns++] = i;
    }
    return 1;
}

/* ---- a frame of strips (rd_list.h's RD_STRIP; rd.c's strip_store) ----
   A strip's corners are made once each and its triangles are three indices: the lists' triangles held three whole
   corners each, made again one by one (put_tri) and found to be the same by a table. The batch's tests (state, fog,
   list) are a strip's, not each triangle's. A strip that needs a triangle's own care (a corner past the driver's
   reach or with no usable 1/w, a state that is flat shaded or has an offset the second draw can't make, the grid's
   snap, the atlas) goes a triangle at a time through put_tri, as before. */

static GLuint strip_vertex(const GV* g) {
    unsigned h = vertex_hash(g);
    GLuint at = vhash[h];
    if ((int)at >= batch_vbase && (int)at < nverts && same_vertex(VERT(at), g)) {
        rd_gl1_stats.reused++;
        return at;
    }
    put_vertex(VERT(nverts), g);
    vhash[h] = (GLuint)nverts;
    return (GLuint)nverts++;
}

/* rd.c's rd_strip and put_tri's tests of a triangle's area, as one: 1 when it is not drawn. In single precision and
   on the area's bits (on the A9 a float comparison stalls the pipeline, and this is asked of every triangle): a
   sliver at the cull value's edge may fall the other way than the lists' triangles did (their sums are doubles) */
static int strip_culled(const RD_STATE* s, const RD_VTX* a, const RD_VTX* b, const RD_VTX* c) {
    float d = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    uint32_t u = zbits(d), mag = u & 0x7FFFFFFFu;
    if (mag < tiny2_bits) {
        rd_gl1_stats.tiny++;
        return 1;                                       /* "tiny=A": under A pixels of area */
    }
    if (s->cull == 0) {
        return mag == 0 || mag > 0x7F800000u;           /* nothing, or not a number */
    }
    if (s->cull >= 2 && mag != 0 && mag <= 0x7F800000u && (s->cull == 2) == (u >> 31 != 0)) {
        return 1;                                       /* facing the culled way */
    }
    return !(mag >= 0x3CA3D70Au && mag <= 0x7F800000u); /* under RD_CULL_VAL (0.02), or not a number */
}

static int corners_unseen(const RD_VTX* a, const RD_VTX* b, const RD_VTX* c) {
    uint32_t x0 = zbits(a->x), x1 = zbits(b->x), x2 = zbits(c->x);
    uint32_t y0 = zbits(a->y), y1 = zbits(b->y), y2 = zbits(c->y);
    return (below_m1(x0) & below_m1(x1) & below_m1(x2)) | (below_m1(y0) & below_m1(y1) & below_m1(y2)) |
           (above(x0, 0x44204000u) & above(x1, 0x44204000u) & above(x2, 0x44204000u)) |
           (above(y0, 0x43F08000u) & above(y1, 0x43F08000u) & above(y2, 0x43F08000u));
}

static void put_ordered(const RD_TRI* t);

/* rd.c's question of a state (rd_state_kind): are its strips' corners made for the GL as they come? The solid lists'
   and the translucent list's cut-outs, drawn in clip space with no constant of the triangle's own */
static int state_kind(const RD_STATE* s) {
    int solid = s->list == RD_OPAQUE || s->list == RD_PUNCH, cut = s->list == RD_TRANS && cutout_state(s), k = RD_K_DIRECT;
    if (!direct_on || !(solid || cut) || s->flat || atlas || s->fog == RD_FOG_TABLE2) {
        return 0;
    }
    if (s->offset) {
        if (!glow_on) {
            return 0;
        }
        k |= RD_K_GLOW;
    }
    return cut ? k | RD_K_ALPHA1 : k;
}

/* a strip whose corners and indices rd.c made: into the batch before it when it follows that one's in the frame's
   arrays, else a batch of its own; nothing of it is read but its record (and its corners' w, once, in a frame with
   fog, for the ramp's coordinate) */
/* a direct batch's indices, gathered (its strips' own, copied from rd.c's dix and dgix): its strips need not lie next
   to each other in the frame's arrays, so the opaque list's runs of one GL state ("merge") are one draw as on the
   lists' own path. It was the arrays' order: with "direct" stage 4's pinwheel frame went from 230 draws to 544, the
   corners made once and the draws more than doubled (2026-12-02, the PC's GL). Emptied with verts and ix. */
static GLuint *xdix, *xdgix;
static int nxdix, maxxdix, nxdgix, maxxdgix;

static void put_direct(int list, RD_STRIP* r) {
    const RD_STATE* s = &fr->states[r->state];
    int fog = st_fogged[r->state];
    BATCH* b;
    if (!direct_matrix && !(r->flags & RD_S_FOGGED)) {
        /* the depth written into the corners here, as put_tri makes it (z3_a + z3_b / w, times w), where the
           projection matrix is left as it is ("dmat": by the matrix instead) */
        GV* g = &fr->gv[r->first];
        int k;
        for (k = 0; k < r->n; k++) {
            g[k].z = (float)(z3_b + z3_a * (double)g[k].w);
        }
    }
    {   /* ("sheets": its corners' u and v into its tile, once) */
        const float* q = sh_map(r->state);
        if (q != NULL && !(r->flags & RD_S_UVMAP)) {
            GV* g = &fr->gv[r->first];
            int k;
            for (k = 0; k < r->n; k++) {
                g[k].u = q[0] + g[k].u * q[1], g[k].v = q[2] + g[k].v * q[3];
            }
            r->flags |= RD_S_UVMAP;
        }
    }
    if (fog) {
        GV* g = &fr->gv[r->first];
        float lo, hi;
        int k;
        if (!(r->flags & RD_S_FOGGED)) {
            for (k = 0; k < r->n; k++) {
                g[k].s = (g[k].w - ramp_w0) * ramp_k;
            }
        }
        if (s->fog == RD_FOG_TABLE) {
            lo = hi = g[0].s;
            for (k = 1; k < r->n; k++) {
                lo = g[k].s < lo ? g[k].s : lo, hi = g[k].s > hi ? g[k].s : hi;
            }
            fog = !fog_none(lo, hi);
        }
    }
    r->flags |= RD_S_FOGGED;        /* (its corners are this frame's now) */
    b = nbatches > 0 ? &batches[nbatches - 1] : NULL;
    if (b == NULL || !b->direct || (b->count > 0 && b->count + r->icount > 3 * BATCH_TRIS) || b->list != list ||
        b->fog != fog || !same_gl_st(b->state, r->state)) {
        if (b != NULL) {        /* (the frame-time log's count of what began it) */
            if (b->list != list) rd_gl1_stats.brk_list++;
            else if (b->fog != fog) rd_gl1_stats.brk_fog++;
            else if (!same_gl_st(b->state, r->state)) rd_gl1_stats.brk_state++;
            else if (b->direct && b->count + r->icount > 3 * BATCH_TRIS) rd_gl1_stats.brk_full++;
            else rd_gl1_stats.brk_off++;        /* (not next to it in the arrays) */
        }
        if (!grow((void**)&batches, &maxbatches, nbatches + 1, sizeof *batches)) {
            return;
        }
        b = &batches[nbatches++];
        b->count = 0;
        b->state = r->state;
        b->list = list;
        b->offset = 0;
        b->fog = fog;
        b->gcount = 0;
        b->direct = 1;
        draw_batches(nbatches - 1);
        b = &batches[nbatches - 1];
        b->first = nxdix;           /* (after draw_batches, which empties the gathered arrays when all before are drawn) */
        b->gfirst = nxdgix;
    }
    if (!grow((void**)&xdix, &maxxdix, nxdix + r->icount, sizeof *xdix) ||
        !grow((void**)&xdgix, &maxxdgix, nxdgix + r->gcount, sizeof *xdgix)) {
        return;
    }
    memcpy(&xdix[nxdix], &fr->dix[r->ifirst], (size_t)r->icount * sizeof *xdix);
    memcpy(&xdgix[nxdgix], &fr->dgix[r->gfirst], (size_t)r->gcount * sizeof *xdgix);
    nxdix += r->icount, nxdgix += r->gcount;
    b->count += r->icount;
    b->gcount += r->gcount;
    b->vend = r->first + r->n;
    rd_gl1_stats.tris += r->icount / 3;
    rd_gl1_stats.glow_tris += r->gcount / 3;
    rd_gl1_stats.direct_strips++;
}

/* a triangle at a time, as the lists' triangles were put */
static void put_strip_slow(int list, const RD_STRIP* r) {
    const RD_STATE* s = &fr->states[r->state];
    const RD_VTX* v = &fr->corners[r->first];
    int i;
    for (i = 2; i < r->n; i++) {
        const RD_VTX *a = i & 1 ? &v[i - 1] : &v[i - 2], *b = i & 1 ? &v[i - 2] : &v[i - 1];
        RD_TRI t;
        int stays = 1;
        if (s->cull != 0) {
            double d = ((double)b->x - a->x) * ((double)v[i].y - a->y) - ((double)b->y - a->y) * ((double)v[i].x - a->x);
            if (s->cull >= 2 && (s->cull == 2 ? d < 0 : d > 0)) {
                continue;
            }
            stays = !(fabs(d) < RD_CULL_VAL);
        }
        t.state = r->state;
        t.share = 0;
        t.stays = (uint8_t)stays;
        t.v[0] = *a, t.v[1] = *b, t.v[2] = v[i];
        if (list == RD_TRANS) {
            put_ordered(&t);
        } else {
            put_solid(list, &t);
        }
        last_tri = NULL;        /* (t is this call's own) */
    }
    rd_gl1_stats.slow_strips++;
}

/* A strip whose triangles are all drawn (RD_S_TESTED: the port's Easy strip writers'), in 3D and not in window
   coordinates: put_strip's work without its marks of which triangles and corners are used. Every corner is made, in
   its order, straight into the batch's vertices, and a triangle's indices follow from its corner's number. The sums
   are put_strip's, corner by corner (a corner two strips share comes out the same from both). Stage 4 has 1,500
   strips a frame of five corners each: what a strip costs before its first corner is most of put_strip's time. */
static void put_strip_all(int list, const RD_STRIP* r, const RD_STATE* s, const RD_VTX* v, int n, int glow) {
    int kept_n = n - 2, fog = st_fogged[r->state], i, k, other, wide = vstride == (int)sizeof(GV);
    int gl = glow && (r->flags & RD_S_OFFSET);
    const float* q = sh_map(r->state);
    uint32_t opaque = s->use_alpha ? 0 : 0xFF000000u;
    uint32_t off_and = list == RD_TRANS && s->use_alpha ? 0xFF000000u : 0, off_or = ~off_and & 0xFF000000u;
    BATCH* b;
    GLuint base;
    if (fog && s->fog == RD_FOG_TABLE) {
        uint32_t lo = zbits(v[0].z), hi = lo;
        for (k = 1; k < n; k++) {
            uint32_t u = zbits(v[k].z);
            lo = u < lo ? u : lo, hi = u > hi ? u : hi;
        }
        fog = !fog_none((1.0f / zfloat(hi) - ramp_w0) * ramp_k, (1.0f / zfloat(lo) - ramp_w0) * ramp_k);
    }
    b = nbatches > 0 ? &batches[nbatches - 1] : NULL;
    other = b != NULL && b->state != r->state && group_of_state(b->state) != group_of_state(r->state);
    if (b == NULL || b->direct || (b->count > 0 && b->count + 3 * kept_n > 3 * BATCH_TRIS) || b->list != list ||
        b->offset != 0 || b->fog != fog || other) {   /* (b->direct: as put_tri's) */
        if (b != NULL) {        /* (the frame-time log's count of what began it) */
            if (b->list != list) rd_gl1_stats.brk_list++;
            else if (b->offset != 0 || b->direct) rd_gl1_stats.brk_off++;
            else if (b->fog != fog) rd_gl1_stats.brk_fog++;
            else if (other) rd_gl1_stats.brk_state++;
            else rd_gl1_stats.brk_full++;
        }
        if (!grow((void**)&batches, &maxbatches, nbatches + 1, sizeof *batches)) {
            return;
        }
        b = &batches[nbatches++];
        b->first = nix;
        batch_vbase = nverts;
        b->count = 0;
        b->state = r->state;
        b->list = list;
        b->offset = 0;
        b->fog = fog;
        b->gfirst = ngix;
        b->gcount = 0;
        b->direct = 0;
        draw_batches(nbatches - 1);
    }
    if (!grow((void**)&verts, &maxverts, nverts + n, sizeof *verts) ||
        !grow((void**)&ix, &maxix, nix + 3 * kept_n, sizeof *ix) ||
        (gl && !grow((void**)&gix, &maxgix, ngix + 3 * kept_n, sizeof *gix))) {
        return;
    }
    base = (GLuint)nverts;
    for (k = 0; k < n; k++) {
        const RD_VTX* c = &v[k];
        GV* o = VERT(base + (GLuint)k);
        uint32_t u = zbits(c->z);
        float w, z;
        if (scaled3 && in_3d(u)) {
            w = 1.0f / c->z;
            z = (float)((z3_a + c->z * z3_b) * w);
        } else {
            w = depth_w(u, &z);
        }
        o->x = c->x * w, o->y = c->y * w, o->z = z, o->w = w;
        o->u = c->u, o->v = c->v;
        if (q != NULL) {
            o->u = q[0] + o->u * q[1], o->v = q[2] + o->v * q[3];
        }
        o->rgba = argb_to_rgba(c->base | opaque);
        o->off = gl ? argb_to_rgba((c->base & off_and) | off_or | (c->offset & 0xFFFFFFu)) : 0;
        if (wide) {
            o->s = (w - ramp_w0) * ramp_k, o->t = 0.5f;
        }
    }
    nverts += n;
    {
        GLuint* x = &ix[nix];
        for (i = 2; i < n; i++, x += 3) {
            x[0] = base + (GLuint)(i & 1 ? i - 1 : i - 2), x[1] = base + (GLuint)(i & 1 ? i - 2 : i - 1), x[2] = base + (GLuint)i;
            if (gl && ((v[i - 2].offset | v[i - 1].offset | v[i].offset) & 0xFFFFFFu) != 0) {
                memcpy(&gix[ngix], x, 3 * sizeof *gix);
                ngix += 3;
                b->gcount += 3;
                rd_gl1_stats.glow_tris++;
            }
        }
    }
    nix += 3 * kept_n;
    b->count += 3 * kept_n;
    rd_gl1_stats.tris += kept_n;
    last_tri = NULL;
}



static void put_strip(int list, const RD_STRIP* r) {
    static uint8_t* keep;
    static GLuint* at;
    static int room;
    const RD_STATE* s = &fr->states[r->state];
    const RD_VTX* v = &fr->corners[r->first];
    int n = r->n, i, k, kept_n = 0, fog, glow, win, zsame = r->flags & RD_S_ZSAME, other;
    float d_same = 0.0f, f_same = 0.0f;
    BATCH* b;
    if (r->flags & RD_S_UNSEEN) {
        return;
    }
    if (r->flags & RD_S_GV) {
        put_direct(list, (RD_STRIP*)r);
        return;
    }
    glow = glow_on && s->offset && s->fog != RD_FOG_TABLE2 &&
           (list == RD_OPAQUE || list == RD_PUNCH || (glow_trans && list == RD_TRANS && ord_frame && s->dst != RD_OTHER &&
                                                      s->dst != RD_INV_OTHER && s->src != RD_OTHER && s->src != RD_INV_OTHER));
    /* (the grid's snap is a level triangle's: a strip of one 1/w, a sprite, goes the triangles' way for it) */
    if ((r->flags & (RD_S_FAR | RD_S_HUGE | RD_S_BADZ)) || s->flat || (snap > 0.0f && zsame) || atlas || (s->offset && !glow)) {
        rd_gl1_stats.slow_why[r->flags & (RD_S_FAR | RD_S_HUGE) ? 0 : r->flags & RD_S_BADZ ? 1 : s->flat ? 2 :
                              s->offset && !glow ? 3 : 4]++;
        put_strip_slow(list, r);
        return;
    }
    if ((r->flags & RD_S_TESTED) && s->cull < 2 && !zsame && !strip_share && !win_frame && !(ord_frame && list == RD_TRANS)) {
        put_strip_all(list, r, s, v, n, glow);
        return;
    }
    if (n > room) {
        uint8_t* p = realloc(keep, (size_t)n);
        GLuint* q = p != NULL ? realloc(at, (size_t)n * sizeof *at) : NULL;
        if (p != NULL) {
            keep = p;
        }
        if (q == NULL) {
            return;
        }
        at = q, room = n;
    }
    /* its triangles that are drawn: none, and nothing of it is made */
    if ((r->flags & RD_S_TESTED) && s->cull < 2) {
        /* its maker left out the triangles that face away, are too small or lie off the screen (the port's Easy
           strip writers, rd_gl1_cull_bits): every one of it is drawn */
        memset(keep + 2, 1, (size_t)(n - 2));
        kept_n = n - 2;
    } else {
        for (i = 2; i < n; i++) {
            const RD_VTX *a = i & 1 ? &v[i - 1] : &v[i - 2], *c = i & 1 ? &v[i - 2] : &v[i - 1];
            keep[i] = !strip_culled(s, a, c, &v[i]) && !((r->flags & RD_S_EDGE) && corners_unseen(a, c, &v[i]));
            kept_n += keep[i];
        }
    }
    if (kept_n == 0) {
        return;
    }
    win = (ord_frame && list == RD_TRANS) || win_frame;
    /* the fog over it: by its nearest and farthest corners (the ramp's value only rises with w) */
    fog = st_fogged[r->state];
    if (zsame) {
        d_same = win ? (float)depth_of(v[0].z) : (float)(depth_of(v[0].z) * 2.0 - 1.0);
        f_same = (1.0f / v[0].z - ramp_w0) * ramp_k;
        if (fog && s->fog == RD_FOG_TABLE) {
            fog = !fog_none(f_same, f_same);
        }
    } else if (fog && s->fog == RD_FOG_TABLE) {
        uint32_t lo = zbits(v[0].z), hi = lo;
        for (k = 1; k < n; k++) {
            uint32_t u = zbits(v[k].z);
            lo = u < lo ? u : lo, hi = u > hi ? u : hi;
        }
        fog = !fog_none((1.0f / zfloat(hi) - ramp_w0) * ramp_k, (1.0f / zfloat(lo) - ramp_w0) * ramp_k);
    }
    b = nbatches > 0 ? &batches[nbatches - 1] : NULL;
    other = b != NULL && b->state != r->state && group_of_state(b->state) != group_of_state(r->state);
    if (b == NULL || b->direct || (b->count > 0 && b->count + 3 * kept_n > 3 * BATCH_TRIS) || b->list != list ||
        b->offset != 0 || b->fog != fog || other) {   /* (b->direct: as put_tri's) */
        if (b != NULL) {        /* (the frame-time log's count of what began it) */
            if (b->list != list) rd_gl1_stats.brk_list++;
            else if (b->offset != 0 || b->direct) rd_gl1_stats.brk_off++;
            else if (b->fog != fog) rd_gl1_stats.brk_fog++;
            else if (other) rd_gl1_stats.brk_state++;
            else rd_gl1_stats.brk_full++;
        }
        if (!grow((void**)&batches, &maxbatches, nbatches + 1, sizeof *batches)) {
            return;
        }
        b = &batches[nbatches++];
        b->first = nix;
        batch_vbase = nverts;
        b->count = 0;
        b->state = r->state;
        b->list = list;
        b->offset = 0;
        b->fog = fog;
        b->gfirst = ngix;
        b->gcount = 0;
        b->direct = 0;
        draw_batches(nbatches - 1);
    }
    if (!grow((void**)&verts, &maxverts, nverts + n, sizeof *verts) ||
        !grow((void**)&ix, &maxix, nix + 3 * kept_n, sizeof *ix) ||
        (glow && !grow((void**)&gix, &maxgix, ngix + 3 * kept_n, sizeof *gix))) {
        return;
    }
    const float* qs = sh_map(r->state);      /* ("sheets": its tile's u, v map) */
    for (k = 0; k < n; k++) {
        at[k] = 0xFFFFFFFFu;
    }
    for (i = 2; i < n; i++) {
        int c3[3];
        if (!keep[i]) {
            continue;
        }
        c3[0] = i & 1 ? i - 1 : i - 2, c3[1] = i & 1 ? i - 2 : i - 1, c3[2] = i;
        for (k = 0; k < 3; k++) {
            int j = c3[k];
            if (at[j] == 0xFFFFFFFFu) {
                /* the corner, made once for all the strip's triangles that have it */
                const RD_VTX* c = &v[j];
                uint32_t col = s->use_alpha ? c->base : c->base | 0xFF000000u;
                GV g;
                if (zsame) {
                    g.x = c->x, g.y = c->y, g.u = c->u, g.v = c->v;
                    g.z = d_same, g.w = win ? c->z : 1.0f;
                    if (win) {
                        WIN_XY(g.x, g.y, g.x, g.y);
                    }
                    g.s = f_same, g.t = 0.5f;
                    g.rgba = argb_to_rgba(col);
                } else if (win) {
                    uint32_t u = zbits(c->z);
                    WIN_XY(g.x, g.y, c->x, c->y);
                    g.u = c->u, g.v = c->v, g.w = c->z;
                    (void)u;
                    g.z = scaled3 ? (float)((z3_a + c->z * z3_b) * 0.5 + 0.5) : (float)depth_of(c->z);     /* (as win_tri) */
                    g.s = any_fogged ? (1.0f / c->z - ramp_w0) * ramp_k : 0.0f, g.t = 0.5f;
                    g.rgba = argb_to_rgba(col);
                } else {
                    uint32_t u = zbits(c->z);
                    float w;
                    if (scaled3 && in_3d(u)) {
                        w = 1.0f / c->z;
                        g.z = (float)((z3_a + c->z * z3_b) * w);
                    } else {
                        w = depth_w(u, &g.z);
                    }
                    corner(&g, c, w, col);
                }
                if (qs != NULL) {
                    g.u = qs[0] + g.u * qs[1], g.v = qs[2] + g.v * qs[3];
                }
                g.off = 0;
                if (glow && (r->flags & RD_S_OFFSET)) {
                    g.off = argb_to_rgba((list == RD_TRANS && s->use_alpha ? c->base & 0xFF000000u : 0xFF000000u) |
                                         (c->offset & 0xFFFFFFu));
                }
                if (strip_share) {
                    at[j] = strip_vertex(&g);
                } else {
                    put_vertex(VERT(nverts), &g);
                    at[j] = (GLuint)nverts++;
                }
            }
            ix[nix + k] = at[j];
        }
        if (glow && (r->flags & RD_S_OFFSET) &&
            ((v[c3[0]].offset | v[c3[1]].offset | v[c3[2]].offset) & 0xFFFFFFu) != 0) {
            memcpy(&gix[ngix], &ix[nix], 3 * sizeof *gix);
            ngix += 3;
            b->gcount += 3;
            rd_gl1_stats.glow_tris++;
        }
        nix += 3;
        b->count += 3;
        rd_gl1_stats.tris++;
    }
    last_tri = NULL;
}

/* a translucent state whose strips with opaque corners are cut-outs */
static int cutout_state(const RD_STATE* s) {
    return cutout_on && s->tex != NULL && s->tex->format == RD_ARGB1555 && s->tex_alpha && s->src == RD_SRC_ALPHA &&
           s->dst == RD_INV_SRC_ALPHA && s->fog != RD_FOG_TABLE2;
}

/* run k's strips of list l, in their order. cut (the translucent list's): 1 only its cut-outs, as punch-through; 0
   the others (those not drawn as cut-outs) */
static void put_run_cut(int l, int k, int cut) {
    const RD_RUN* rr = fr->feed.runs[l];
    RD_STRIP* st = fr->strips[l];
    int i, end = k + 1 < fr->feed.nruns[l] ? rr[k + 1].first : fr->nstrips[l];
    if (cut) {
        const RD_STATE* s = &fr->states[st[rr[k].first].state];
        if (!cutout_state(s)) {
            return;
        }
        for (i = rr[k].first; i < end; i++) {
            if (!s->use_alpha || (st[i].flags & RD_S_SOLIDA)) {
                __builtin_prefetch(&fr->corners[st[i + 1 < end ? i + 1 : i].first]);
                put_strip(RD_PUNCH, &st[i]);
                st[i].flags |= RD_S_PUT;
                rd_gl1_stats.cutouts++;
            }
        }
        return;
    }
    for (i = rr[k].first; i < end; i++) {
        if (st[i].flags & RD_S_PUT) {
            continue;
        }
        __builtin_prefetch(&fr->corners[st[i + 1 < end ? i + 1 : i].first]);
        put_strip(l, &st[i]);
    }
}

static void put_run(int l, int k) {
    put_run_cut(l, k, 0);
}

/* the opaque list: its runs nearest first between those that must stay where they are, as near_first has the
   triangles' */
static void strips_opaque(void) {
    static uint32_t* key[2];
    static int *run[2], *state_of;
    static int room;
    const RD_RUN* rr = fr->feed.runs[RD_OPAQUE];
    const RD_STRIP* st = fr->strips[RD_OPAQUE];
    int nr = fr->feed.nruns[RD_OPAQUE], k, i, nruns = 0;
    if (nr > room) {
        int* so = realloc(state_of, (size_t)nr * sizeof *state_of);
        if (so != NULL) {
            state_of = so;
        }
        for (i = 0; i < 2; i++) {
            uint32_t* kk = realloc(key[i], (size_t)nr * sizeof **key);
            int* x = kk != NULL ? realloc(run[i], (size_t)nr * sizeof **run) : NULL;
            if (kk != NULL) {
                key[i] = kk;
            }
            if (x != NULL) {
                run[i] = x;
            }
            if (kk == NULL || x == NULL || so == NULL) {
                for (k = 0; k < nr; k++) {      /* no room to order them: as they came */
                    put_run(RD_OPAQUE, k);
                }
                return;
            }
        }
        room = nr;
    }
    for (k = 0; k <= nr; k++) {
        const RD_STATE* s = k < nr ? &fr->states[st[rr[k].first].state] : NULL;
        int fixed = s == NULL || !less || !s->zwrite || ((s->depth & 7) != RD_GREATER && (s->depth & 7) != RD_GEQUAL);
        if (s != NULL) {
            state_of[k] = st[rr[k].first].state;
            rd_gl1_stats.runs++;
            rd_gl1_stats.fixed_runs += fixed;
        }
        if (fixed) {
            if (nruns > 0) {
                uint32_t* k2[2] = { key[0], key[1] };
                int* r2[2] = { run[0], run[1] };
                int p = order_runs_of(NULL, state_of, k2, r2, nruns);
                for (i = 0; i < nruns; i++) {
                    put_run(RD_OPAQUE, r2[p][i]);
                }
                nruns = 0;
            }
            if (s == NULL) {
                break;
            }
            put_run(RD_OPAQUE, k);
            continue;
        }
        key[0][nruns] = meas_skip() & 64 ? rr[k].zmax : ~rr[k].zmax;        /* the largest 1/w first */
        run[0][nruns++] = k;
    }
}

/* the translucent list for the driver's order: its runs of one GL state together ("merge"), else as they came.
   cut: 1 its cut-outs (before the others, as punch-through), 0 the rest */
static void strips_trans(int cut) {
    static int *idx, *cls, *sorted;
    static int room;
    const RD_RUN* rr = fr->feed.runs[RD_TRANS];
    const RD_STRIP* st = fr->strips[RD_TRANS];
    int nr = fr->feed.nruns[RD_TRANS], k;
    if (group_on && nr > 1) {
        if (nr > room) {
            int* a = realloc(idx, (size_t)nr * sizeof *idx);
            int* b = a != NULL ? realloc(cls, (size_t)nr * sizeof *cls) : NULL;
            int* c = b != NULL ? realloc(sorted, (size_t)nr * sizeof *sorted) : NULL;
            if (a != NULL) idx = a;
            if (b != NULL) cls = b;
            if (c != NULL) sorted = c, room = nr;
        }
        if (nr <= room) {
            for (k = 0; k < nr; k++) {
                idx[k] = k;
                cls[k] = group_of_state(st[rr[k].first].state);
            }
            if (by_class(idx, cls, sorted, nr)) {
                for (k = 0; k < nr; k++) {
                    put_run_cut(RD_TRANS, sorted[k], cut);
                }
                return;
            }
        }
    }
    for (k = 0; k < nr; k++) {
        put_run_cut(RD_TRANS, k, cut);
    }
}

/* late_ok for a frame of strips: every opaque run writes its depth and passes in front, and nothing in the frame is
   as far as the plane (the feed's lowest 1/w, the whole frame's: more than the test needs) */
static int late_ok_strips(void) {
    const RD_FEED* f = &fr->feed;
    const RD_RUN* rr = f->runs[RD_OPAQUE];
    double front = 0;
    uint32_t lowest = f->hi != 0 ? f->lo : 0xFFFFFFFFu;
    int i;
    if (!less || bg_cleared()) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        double d = depth_up(bg_z(i));
        front = d > front ? d : front;
    }
    for (i = 0; i < f->nruns[RD_OPAQUE]; i++) {
        const RD_STATE* s = &fr->states[fr->strips[RD_OPAQUE][rr[i].first].state];
        if (!s->zwrite || ((s->depth & 7) != RD_GREATER && (s->depth & 7) != RD_GEQUAL)) {
            return 0;
        }
    }
    for (i = 0; i < f->nflats; i++) {
        lowest = f->flats[i] < lowest ? f->flats[i] : lowest;
    }
    return lowest != 0xFFFFFFFFu && depth_up(zfloat(lowest)) > front;
}

void rd_gl1_memory(RD_GL1_MEMORY* m) {
    int i;
    memset(m, 0, sizeof *m);
    for (i = 0; i < ngtex; i++) {
        const GTEX* e = &gtex[i];
        int pal = e->format == RD_PAL4 || e->format == RD_PAL8;
        size_t n = (size_t)e->w * e->h * (e->form >= 0 || (tex16 && !pal) ? 2 : 4);
        if (e->name != 0 && e->own) {
            m->textures++;
            m->texels += e->levels > 1 ? n * 4 / 3 : n;
        }
    }
    m->arrays = (size_t)maxgtex * (sizeof *gtex + 2 * sizeof *hash) + conv_room * sizeof *conv +
                (size_t)maxverts * sizeof *verts + (size_t)maxix * sizeof *ix + (size_t)maxbatches * sizeof *batches;
}

/* less: a background plane drawn after the opaque lists, so the GPU skips the hidden part of it, where that changes
   nothing: each of their triangles writes depth, passes in front, and is wholly in front of the plane */
static int late_ok(void) {
    double front = 0;
    int l, i, k;
    if (!less || bg_cleared()) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        double d = depth_up(bg_z(i));
        front = d > front ? d : front;
    }
    for (l = RD_OPAQUE; l < RD_TRANS; l++) {
        for (i = 0; i < fr->ntris[l]; i++) {
            const RD_TRI* t = &fr->tris[l][i];
            const RD_STATE* s = &fr->states[t->state];
            uint32_t m = zbits(t->v[0].z);
            prefetch_tri(t + 8);
            if (l == RD_OPAQUE && (!s->zwrite || ((s->depth & 7) != RD_GREATER && (s->depth & 7) != RD_GEQUAL))) {
                return 0;
            }
            for (k = 1; k < 3; k++) {
                uint32_t b = zbits(t->v[k].z);
                m = b < m ? b : m;
            }
            if (depth_up(zfloat(m)) <= front) {
                return 0;
            }
        }
    }
    return 1;
}

/* "glow": the batch's triangles with an offset colour drawn again, their offset colours (the vertices' off) added
   where they are the ones seen; the batch's own fog ramp, towards black, so the sum is fogged as one */
/* the batch's glow triangles, the colour array their offset colours for the draw */
static void glow_elements(const BATCH* b) {
    if (b->direct) {
        glColorPointer(4, GL_UNSIGNED_BYTE, (GLsizei)sizeof(GV), &fr->gv[0].off);
        glDrawElements(GL_TRIANGLES, b->gcount, GL_UNSIGNED_INT, &xdgix[b->gfirst]);
        glColorPointer(4, GL_UNSIGNED_BYTE, (GLsizei)sizeof(GV), &fr->gv[0].rgba);
    } else {
        glColorPointer(4, GL_UNSIGNED_BYTE, vstride, &verts[0].off);
        glDrawElements(GL_TRIANGLES, b->gcount, GL_UNSIGNED_INT, &gix[b->gfirst]);
        glColorPointer(4, GL_UNSIGNED_BYTE, vstride, &verts[0].rgba);
    }
}

static void draw_glow(const BATCH* b) {
    const RD_STATE* s = &fr->states[b->state];
    int fog = b->fog && s->fog != RD_FOG_TABLE2;
    if (b->list == RD_TRANS) {
        /* blended as the triangle was: (texture * base + offset) * src + dst * dstf is the first draw's
           texture * base * src + dst * dstf, then offset * src added: the same src factor, the alpha made as the
           first draw's (the texture's and the base's, by the state's shading), ONE for what is there. After its own
           triangles in the list, which the driver's order keeps for equal depths. */
        if (gs.u[0].on) {
            COMBINE c;
            GLenum ta = s->tex_alpha ? GL_TEXTURE : GL_CONSTANT;
            int i;
            for (i = 0; i < 3; i++) {
                c.rs[i] = GL_PRIMARY_COLOR, c.as[i] = GL_TEXTURE;
                c.ro[i] = GL_SRC_COLOR;
                c.ao[i] = GL_SRC_ALPHA;
            }
            c.rgb = GL_REPLACE;
            switch (s->shading) {
            case RD_DECAL:
            case RD_MODULATE:
                c.alpha = GL_REPLACE, c.as[0] = ta;
                break;
            case RD_DECAL_ALPHA:
                c.alpha = GL_REPLACE, c.as[0] = GL_PRIMARY_COLOR;
                break;
            default:
                c.alpha = GL_MODULATE, c.as[0] = ta, c.as[1] = GL_PRIMARY_COLOR;
                break;
            }
            active(0);
            set_combine(0, 50 + s->shading + 4 * s->tex_alpha, &c);
        }
        if (fog_unit != 0) {
            unit_on(fog_unit, fog);
            if (fog) {
                bind(fog_unit, fog_tex);
                fog_env(fog_unit, 0);
                env_color(fog_unit, 0xFF000000u);
            }
        }
        set_blend(1, s->src, RD_ONE);
        glow_elements(b);
        rd_gl1_stats.glow_draws++;
        return;
    }
    unit_on(0, 0);
    if (fog_unit != 0) {
        unit_on(fog_unit, fog);
        if (fog) {
            bind(fog_unit, fog_tex);
            fog_env(fog_unit, 0);
            env_color(fog_unit, 0xFF000000u);
        }
    }
    set_blend(1, RD_ONE, RD_ONE);
    set_alpha_test(0);
    set_depth(RD_EQUAL, 0);
    glow_elements(b);
    rd_gl1_stats.glow_draws++;
}

/* batches [drawn, upto), each drawn as the next is begun, while its corners are in the cache (Pinedra copies a draw's
   vertices as it is called); the background's late part before the first after the opaque ones */
static void draw_batches(int upto) {
    for (; drawn < upto; drawn++) {
        if (late && drawn == solid) {
            if (win_live) {             /* the background's quad as it always was drawn */
                glDisable(GL_WINDOW_VERTICES_PND);
            }
            if (proj_direct) {
                projection_depth(0);
            }
            background(1);
            if (win_live) {
                glEnable(GL_WINDOW_VERTICES_PND);
            }
        }
        if (win_frame && !win_live) {   /* "winall": every list in window coordinates (the driver's cheaper path) */
            glEnable(GL_WINDOW_VERTICES_PND);
            win_live = 1;
        }
        if (ord_frame && drawn >= solid && !ord_live) {
            glEnable(GL_WINDOW_VERTICES_PND);
            glEnable(GL_ORDERED_TRANSLUCENCY_PND);
            ord_live = 1;
        }
        if (batches[drawn].direct) {
            if (pointed != fr->gv) {
                pointers_direct();
            }
            if (proj_direct != direct_matrix) {
                projection_depth(direct_matrix);
            }
        } else {
            if (pointed != verts) {
                pointers();
            }
            if (proj_direct) {
                projection_depth(0);
            }
        }
        set_state(&batches[drawn]);
        glDrawElements(GL_TRIANGLES, batches[drawn].count, GL_UNSIGNED_INT,
                       batches[drawn].direct ? &xdix[batches[drawn].first] : &ix[batches[drawn].first]);
        if (batches[drawn].gcount > 0) {
            draw_glow(&batches[drawn]);
        }
    }
    /* all but a new batch drawn: the GL has read their vertices and indices, so the next ones take their place, and
       the arrays stay in the cache */
    if (drawn == nbatches - 1 && batches[drawn].count == 0) {
        sent_verts += nverts;
        nverts = nix = 0;
        ngix = 0;
        nxdix = nxdgix = 0;
        batches[drawn].gfirst = 0;
        batch_vbase = 0;
        batches[drawn].first = 0;
        last_tri = NULL;
    }
}

static uint64_t thread_cpu_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

void rd_gl1_draw_frame(RD_FRAME* f, const uint32_t* palette, const RD_FOG* fog_of) {
    uint64_t t0 = SDL_GetPerformanceCounter(), c0 = thread_cpu_us();
    int l, i;
    fr = f;
    rd_gl1_pal = palette;
    frame_fog = fog_of;
    frame_no++;
    memset(&rd_gl1_stats, 0, sizeof rd_gl1_stats);
    nfar_parts = 0;
    if (frame_no % 64 == 0) {
        evict();
    }
    glViewport(0, 0, out_w, out_h);
    projection();
    proj_direct = 0;
    if (ord_on) {
        glWindowOriginPND(upward ? GL_LOWER_LEFT : GL_UPPER_LEFT);
    }
    any_fogged = 1;
    scan();
    vstride = any_fogged ? (int)sizeof(GV) : (int)offsetof(GV, s);
    tiles();
    sheets_on = sheets_want && !atlas && !tex16;
    {
        extern int rd_uvwide_on;     /* (rd.c: its corners' u and v looked at only for the sheets) */
        rd_uvwide_on = sheets_on;
    }
    if (sheets_on) {
        sheets_states();
    }
    nverts = nix = nbatches = drawn = sent_verts = 0;
    ngix = 0;
    batch_vbase = 0;
    win_frame = ord_on && winall_want;
    solid = INT_MAX;
    last_tri = NULL;
    if (!grow((void**)&verts, &maxverts, 6, sizeof *verts)) {
        return;
    }
    pointers();
    late = fr->by_strips ? late_ok_strips() : late_ok();
    if (late) {
        set_depth(RD_ALWAYS, 1);
        glClearDepth(depth_of(0.0f));
        glClear(GL_DEPTH_BUFFER_BIT);
    } else {
        background(0);
    }
    if (fr->by_strips && ord_on) {
        /* a frame of strips: the translucent ones are the driver's to order (no order of ours is made for strips) */
        int skip = meas_skip();
        ord_frame = 1;
        rd_gl1_stats.ordered = 1;
        if (!(skip & 1)) {
            strips_opaque();
        }
        for (i = 0; i < fr->feed.nruns[RD_PUNCH] && !(skip & 2); i++) {
            put_run(RD_PUNCH, i);
        }
        if (cutout_on && !(skip & 4)) {
            strips_trans(1);
        }
        solid = nbatches;
        if (!(skip & 8)) {
            strips_trans(0);
        }
        rd_gl1_stats.strips = fr->nstrips[0] + fr->nstrips[1] + fr->nstrips[2];
        rd_gl1_stats.corners = fr->ncorners;
    } else {
    for (l = 0; l < RD_TRANS; l++) {
        if (less && l == RD_OPAQUE && near_first(fr->tris[l], fr->ntris[l])) {
            continue;
        }
        for (i = 0; i < fr->ntris[l]; i++) {
            prefetch_tri(&fr->tris[l][i + 8]);
            put_solid(l, &fr->tris[l][i]);
        }
    }
    solid = nbatches;
    ord_frame = ord_on && order_fits();
    rd_gl1_stats.ordered = ord_frame;
    put_trans();
    }
    rd_gl1_stats.us_build = us_since(t0);
    t0 = SDL_GetPerformanceCounter();
    draw_batches(nbatches);
    if (ord_live) {
        glDisable(GL_ORDERED_TRANSLUCENCY_PND);
        glDisable(GL_WINDOW_VERTICES_PND);
        ord_live = 0;
    }
    if (win_live) {
        glDisable(GL_WINDOW_VERTICES_PND);
        win_live = 0;
    }
    if (proj_direct) {
        projection_depth(0);
    }
    if (late && solid == nbatches) {
        background(1);
    }
    rd_gl1_stats.us_draw = us_since(t0);
    rd_gl1_stats.us_cpu = (uint32_t)(thread_cpu_us() - c0);
    rd_gl1_stats.list_tris[0] = fr->ntris[0], rd_gl1_stats.list_tris[1] = fr->ntris[1], rd_gl1_stats.list_tris[2] = fr->ntris[2];
    rd_gl1_stats.batches = nbatches;
    rd_gl1_stats.solid = solid < nbatches ? solid : nbatches;
    rd_gl1_stats.verts = sent_verts + nverts;
    rd_gl1_stats.textures = ngtex;
}

void rd_gl1_end_frame(void) {
    rd_gl1_draw_frame(rd_frame, rd_palette, &rd_fog);
}

/* drawn larger than the game's size: each of its pixels the average of those drawn whose centres are in it */
static void read_scaled(uint32_t* argb) {
    uint8_t* big = malloc((size_t)out_w * out_h * 4);
    int y, x, i, j, c;
    if (big == NULL) {
        memset(argb, 0, RD_WIDTH * RD_HEIGHT * sizeof *argb);
        return;
    }
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, out_w, out_h, GL_RGBA, GL_UNSIGNED_BYTE, big);
    for (y = 0; y < RD_HEIGHT; y++) {
        /* the rows from the top, the GL's from the bottom unless drawn upward */
        int y0 = y * out_h / RD_HEIGHT, y1 = (y + 1) * out_h / RD_HEIGHT;
        if (!upward) {
            int t = out_h - y1;
            y1 = out_h - y0, y0 = t;
        }
        for (x = 0; x < RD_WIDTH; x++) {
            int x0 = x * out_w / RD_WIDTH, x1 = (x + 1) * out_w / RD_WIDTH;
            uint32_t sum[4] = { 0, 0, 0, 0 }, n = (uint32_t)((x1 - x0) * (y1 - y0));
            for (j = y0; j < y1; j++) {
                const uint8_t* p = big + ((size_t)j * out_w + (size_t)x0) * 4;
                for (i = x0; i < x1; i++, p += 4) {
                    for (c = 0; c < 4; c++) {
                        sum[c] += p[c];
                    }
                }
            }
            /* R, G, B, A in memory, as the read below takes them */
            argb[y * RD_WIDTH + x] = argb_to_rgba((sum[0] + n / 2) / n | (sum[1] + n / 2) / n << 8 |
                                                  (sum[2] + n / 2) / n << 16 | (sum[3] + n / 2) / n << 24);
        }
    }
    free(big);
}

void rd_gl1_read(uint32_t* argb) {
    int y, x;
    if ((out_w < RD_WIDTH || out_h < RD_HEIGHT) && out_w <= RD_WIDTH && out_h <= RD_HEIGHT && fbo == 0) {
        /* a smaller picture (the MiSTer's IKA_RES: 240 lines, or narrower): each of its pixels as many times as
           makes the game's size */
        static uint32_t small[RD_WIDTH * RD_HEIGHT];
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadPixels(0, 0, out_w, out_h, GL_RGBA, GL_UNSIGNED_BYTE, small);
        for (y = 0; y < RD_HEIGHT; y++) {
            int sy = y * out_h / RD_HEIGHT;
            const uint32_t* from = &small[(upward ? sy : out_h - 1 - sy) * out_w];
            for (x = 0; x < RD_WIDTH; x++) {
                argb[y * RD_WIDTH + x] = argb_to_rgba(from[x * out_w / RD_WIDTH]);
            }
        }
        return;
    }
    if (out_w < RD_WIDTH || out_h < RD_HEIGHT) {
        memset(argb, 0, RD_WIDTH * RD_HEIGHT * sizeof *argb);
        return;
    }
    if (fbo != 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    }
    if (out_w != RD_WIDTH || out_h != RD_HEIGHT) {
        read_scaled(argb);
        if (fbo != 0) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
        }
        return;
    }
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, RD_WIDTH, RD_HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, argb);
    if (fbo != 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    for (y = 0; y < RD_HEIGHT / 2 && !upward; y++) {
        uint32_t* a = &argb[y * RD_WIDTH];
        uint32_t* b = &argb[(RD_HEIGHT - 1 - y) * RD_WIDTH];
        for (x = 0; x < RD_WIDTH; x++) {
            uint32_t t = a[x];
            a[x] = b[x];
            b[x] = t;
        }
    }
    for (x = 0; x < RD_WIDTH * RD_HEIGHT; x++) {
        argb[x] = argb_to_rgba(argb[x]);    /* the same swap back */
    }
}

/* a picture made on the CPU (a front end's own screen), RD_WIDTH by RD_HEIGHT ARGB rows from the top, over the frame */
void rd_gl1_show(const uint32_t* argb) {
    static const COMBINE c = { GL_REPLACE, { GL_TEXTURE, GL_TEXTURE, GL_TEXTURE },
                               { GL_SRC_COLOR, GL_SRC_COLOR, GL_SRC_COLOR }, GL_REPLACE,
                               { GL_TEXTURE, GL_TEXTURE, GL_TEXTURE }, { GL_SRC_ALPHA, GL_SRC_ALPHA, GL_SRC_ALPHA } };
    static const int corner[6] = { 0, 1, 2, 0, 2, 3 };
    static GLuint name;
    static uint32_t* rgba;
    int i, u;
    if (rgba == NULL && (rgba = malloc(RD_WIDTH * RD_HEIGHT * sizeof *rgba)) == NULL) {
        return;
    }
    if (!grow((void**)&verts, &maxverts, 6, sizeof *verts)) {
        return;
    }
    for (i = 0; i < RD_WIDTH * RD_HEIGHT; i++) {
        rgba[i] = argb_to_rgba(argb[i]);
    }
    if (name == 0) {
        glGenTextures(1, &name);
        bind(0, name);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1024, 512, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    }
    bind(0, name);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, RD_WIDTH, RD_HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glViewport(0, 0, out_w, out_h);
    projection();
    for (u = 1; u < units && u < 3; u++) {
        unit_on(u, 0);
    }
    unit_on(0, 1);
    set_combine(0, 300, &c);
    set_blend(0, 0, 0);
    set_alpha_test(0);
    set_depth(RD_ALWAYS, 0);
    vstride = (int)sizeof(GV);
    for (i = 0; i < 6; i++) {
        GV g;
        int k = corner[i];
        memset(&g, 0, sizeof g);
        g.x = (float)bg_cx[k], g.y = (float)bg_cy[k], g.w = 1.0f;
        g.u = g.x / 1024.0f, g.v = g.y / 512.0f;
        g.rgba = 0xFFFFFFFFu;
        put_vertex(VERT(i), &g);
    }
    pointers();
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

static GLuint small_texture(int w, const uint8_t* rgba) {
    GLuint name;
    glGenTextures(1, &name);
    glBindTexture(GL_TEXTURE_2D, name);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return name;
}

int rd_gl1_ordered(void) {
    return ord_on;
}

/* the GL's state as the drawing takes it, set again whatever another user of the context left (rd_gl1_offscreen) */
static void base_state(void) {
    static const float opaque[4] = { 0, 0, 0, 1 };
    int u;
    if (glUseProgram != NULL) {
        glUseProgram(0);
    }
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_DITHER);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glShadeModel(GL_SMOOTH);
    glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_NICEST);
    glAlphaFunc(GL_GEQUAL, 128.0f / 255.0f);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    for (u = 0; u < units && u < 3; u++) {
        glClientActiveTexture(GL_TEXTURE0 + (GLenum)u);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    memset(&gs, 0, sizeof gs);
    gs.active = -1;
    gs.blend = gs.alpha_test = -1;
    gs.alpha_func = 1;
    gs.depth_func = gs.depth_mask = -1;
    for (u = 0; u < 4; u++) {
        gs.u[u].on = -1;
        gs.u[u].tex = ~0u;
        gs.u[u].color = 1;
    }
    active(0);
    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, opaque);
    gs.u[0].color = 0xFF000000u;
    pointed = NULL;
}

/* ---- drawn into a framebuffer object, in a context shared with another user (the PC's SDL renderer) ---- */

/* the framebuffer object's calls, 0 when the GL has none */
static int fbo_calls(void) {
    int missing = 0;
    if (fbo_had == 0) {
#define FBO_GET(ret, name, args)                                                                                    \
    gl##name = (ret(GLCALL*) args)gl_proc("gl" #name);                                                             \
    gl##name = gl##name != NULL ? gl##name : (ret(GLCALL*) args)gl_proc("gl" #name "EXT");                         \
    missing += gl##name == NULL;
        FBO_FUNCS(FBO_GET)
        glUseProgram = (void(GLCALL*)(GLuint))gl_proc("glUseProgram");
        glUseProgram = glUseProgram != NULL ? glUseProgram : (void(GLCALL*)(GLuint))gl_proc("glUseProgramObjectARB");
        fbo_had = missing == 0 ? 1 : -1;
        if (missing > 0) {
            fprintf(stderr, "rd_gl1: no framebuffer objects\n");
        }
    }
    return fbo_had > 0;
}

static void offscreen_free(void) {
    if (fbo != 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &fbo);
        glDeleteRenderbuffers(1, &fbo_depth);
        glDeleteTextures(1, &fbo_tex);
        fbo = fbo_depth = fbo_tex = 0;
        fbo_w = fbo_h = 0;
    }
}

/* a framebuffer object of width by height, RGBA8 with a depth buffer of 24 bits (or 16) */
static int offscreen_make(int width, int height) {
    static const GLenum depths[2] = { GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT16 };
    int i;
    for (i = 0; i < 2; i++) {
        glGenTextures(1, &fbo_tex);
        glBindTexture(GL_TEXTURE_2D, fbo_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glGenRenderbuffers(1, &fbo_depth);
        glBindRenderbuffer(GL_RENDERBUFFER, fbo_depth);
        glRenderbufferStorage(GL_RENDERBUFFER, depths[i], width, height);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fbo_tex, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, fbo_depth);
        fbo_w = width, fbo_h = height;
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
            glGetIntegerv(GL_DEPTH_BITS, &depth_bits);
            depth_bits = depth_bits < 16 ? 16 : depth_bits;
            return 1;
        }
        offscreen_free();
    }
    fprintf(stderr, "rd_gl1: no framebuffer object of %d by %d\n", width, height);
    return 0;
}

unsigned rd_gl1_offscreen(int width, int height) {
    if (!fbo_calls()) {
        return 0;
    }
    if (fbo == 0 || width != fbo_w || height != fbo_h) {
        offscreen_free();
        if (!offscreen_make(width, height)) {
            return 0;
        }
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    }
    glGetError();
    glDisable(GL_TEXTURE_RECTANGLE);  /* the other user's, which outranks a 2D texture (an error where there is none) */
    glGetError();
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);     /* SDL leaves its last texture's */
    base_state();
    out_w = width, out_h = height;
    return fbo_tex;
}

void rd_gl1_release(void) {
    int u;
    for (u = (units < 4 ? units : 4) - 1; u >= 0; u--) {
        glActiveTexture(GL_TEXTURE0 + (GLenum)u);
        glDisable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glBindTexture(GL_TEXTURE_2D, 0);
        glClientActiveTexture(GL_TEXTURE0 + (GLenum)u);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    if (lod_bias_ok) {
        glTexEnvf(GL_TEXTURE_FILTER_CONTROL, GL_TEXTURE_LOD_BIAS, 0.0f);
    }
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glDepthMask(1);
    if (fbo != 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    gs.active = -1;
}

int rd_gl1_init(RD_GL_PROC proc) {
    static const uint8_t white[4] = { 255, 255, 255, 255 };
    int missing = 0, max_tex = 0, alpha_bits = 0;
    gl_proc = proc;
#define GL_GET(ret, name, args)                                                                                    \
    gl##name = (ret(GLCALL*) args)proc("gl" #name);                                                                \
    if (gl##name == NULL) {                                                                                         \
        fprintf(stderr, "rd_gl1: no gl%s\n", #name);                                                               \
        missing++;                                                                                                  \
    }
    GL_FUNCS(GL_GET)
    if (glActiveTexture == NULL) {
        glActiveTexture = (void(GLCALL*)(GLenum))proc("glActiveTextureARB");
        glClientActiveTexture = (void(GLCALL*)(GLenum))proc("glClientActiveTextureARB");
        missing -= (glActiveTexture != NULL) + (glClientActiveTexture != NULL);
    }
    if (missing > 0) {
        return 0;
    }
    glGetIntegerv(GL_MAX_TEXTURE_UNITS, &units);
    glGetIntegerv(GL_DEPTH_BITS, &depth_bits);
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_tex);
    glGetIntegerv(GL_ALPHA_BITS, &alpha_bits);
    if (depth_bits < 16) {
        depth_bits = 16;
    }
    fprintf(stderr, "rd_gl1: %s, %s, %s; %d units, depth %d bits, alpha %d, textures to %d\n",
            (const char*)glGetString(GL_VENDOR), (const char*)glGetString(GL_RENDERER),
            (const char*)glGetString(GL_VERSION), units, depth_bits, alpha_bits, max_tex);
    if (units < 2) {
        return 0;
    }
    {
        const char* e = (const char*)glGetString(GL_EXTENSIONS);
        glWindowOriginPND = (void(GLCALL*)(GLenum))proc("glWindowOriginPND");
        glColorTableEXT = (void(GLCALL*)(GLenum, GLenum, GLsizei, GLenum, GLenum, const void*))proc("glColorTableEXT");
        ord_on = order_want && e != NULL && strstr(e, "GL_PND_ordered_translucency") != NULL &&
                 strstr(e, "GL_PND_window_vertices") != NULL && glWindowOriginPND != NULL;
        clut_on = clut_want && e != NULL && strstr(e, "GL_EXT_paletted_texture") != NULL && glColorTableEXT != NULL;
        {   /* (GL_RGB565 is no internal format of OpenGL 1.x: Pinedra's driver takes it) */
            const char* v = (const char*)glGetString(GL_VERSION);
            /* (IKA_KEEP16_ANY=1, a test's: on another driver too, the PC's GL to check the 16-bit forms by) */
            keep16 = keep16_want && v != NULL && (strstr(v, "Pinedra") != NULL ||
                                                   (getenv("IKA_KEEP16_ANY") != NULL && atoi(getenv("IKA_KEEP16_ANY")) != 0));
            if (keep16) {
                tex16 = 1;
            }
            if (keep16_want) {
                fprintf(stderr, "rd_gl1: textures kept at their 16 bits: %s\n", keep16 ? "on" : "off (not Pinedra's driver)");
            }
        }
        {
            extern int rd_uvwide_on;     /* (from the first frame; rd_gl1_draw_frame keeps it to sheets_on after) */
            rd_uvwide_on = sheets_want;
        }
        rd_strips_on = strips_want && ord_on && rd_feed_on;
        direct_on = direct_want && rd_strips_on && !winall_want;
        rd_state_kind = direct_on ? state_kind : NULL;
        if (direct_want) {
            fprintf(stderr, "rd_gl1: the strips' corners made as they come: %s\n", direct_on ? "on" : "off");
        }
        if (strips_want) {
            fprintf(stderr, "rd_gl1: the lists kept as strips: %s\n", rd_strips_on ? "on" : "off (needs feed and the driver's order)");
        }
        if (order_want || clut_want) {
            fprintf(stderr, "rd_gl1: translucent order by the driver %s, palettes by the driver %s\n",
                    ord_on ? "on" : order_want ? "not there" : "off", clut_on ? "on" : clut_want ? "not there" : "off");
        }
    }
    offset_unit = 1;
    fog_unit = units >= 3 ? 2 : 1;
    while (glGetError() != 0) {
    }
    glTexEnvf(GL_TEXTURE_FILTER_CONTROL, GL_TEXTURE_LOD_BIAS, 0.0f);
    lod_bias_ok = glGetError() == 0;
    base_state();
    dummy_tex = small_texture(1, white);
    memset(ramp, 0, sizeof ramp);
    memset(ramp_sent, 0, sizeof ramp_sent);
    fog_tex = small_texture(RAMP, ramp);
    gs.u[0].tex = fog_tex;
    glGenTextures(NAMES, names);
    n_names = NAMES;
    return 1;
}

void rd_gl1_quit(void) {
    int i;
    for (i = 0; i < ngtex; i++) {
        glDeleteTextures(1, &gtex[i].name);
    }
    ngtex = 0;
    if (maxgtex > 0) {
        rehash();
    }
    glDeleteTextures(1, &dummy_tex);
    glDeleteTextures(1, &fog_tex);
    for (i = 0; i < RD_FORMS; i++) {
        if (pages[i].name != 0) {
            glDeleteTextures(1, &pages[i].name);
        }
    }
    memset(pages, 0, sizeof pages);
    rd_gl1_tiles_forget();
    for (i = 0; i < RD_POOL; i++) {
        if (pooled[i].name != 0) {
            glDeleteTextures(1, &pooled[i].name);
        }
    }
    memset(pooled, 0, sizeof pooled);
    rd_gl1_pool_forget();
    glDeleteTextures(n_names, names);
    n_names = 0;
    offscreen_free();
    fbo_had = 0;            /* a new context's calls may be others */
    glUseProgram = NULL;
}

/* A CRT's visible area (the MiSTer's, mister_pinedra.c's area_place): the picture (rd_gl1_size's) at x, y in a frame
   larger than it, centred (as far from the bottom as from the top, whichever origin the window vertices take). The
   corners sent in window coordinates are moved here (win_shift: win_ox and win_oy, in the game's pixels; not the
   projection's, win_bx and win_by); the viewport, the scissor to the picture, the black around it and the reads are
   the caller's (its GL's calls). Not for a picture turned a quarter. At the file's end, and the functions drawing
   each frame not touched: the profile-guided build's counts are kept by their lines and their control flow */
void rd_gl1_place(int x, int y) {
    out_x = x > 0 ? x : 0, out_y = y > 0 ? y : 0;
    win_shift();
}
