/* ikaruga_music.c: the game's music for a music player (ikaruga-music). One piece of the default sound bank played as
   the game plays it: the disc's own driver (MANATEE.DRV) on the emulated AICA (snd/: the chip, its ARM7 and its DSP),
   the default bank file's sound memory (SD/SFX_DEFAULT.MLT) and the setup of the game's sound start (match/src/sound.c
   snd_init, sndstereo.c snd_set_stereo), the piece on MIDI port 0 with the volume of its sound in SFX_DEFAULT.BIN and,
   for chapter 1's, the speed the game sets (s1_intro.c). The driver's side of it as port/own/own_snd.c has it: its
   addresses at 0xC0, the commands of 16 bytes handed over at each vertical blank, the banks' rooms in its map.
   Nothing of the game runs: no picture, no input, no saves.

     ikaruga-music ROMFS NUM [MS [FADE_MS]]   the piece's samples to stdout: 16-bit stereo, 44100 Hz, little-endian
     ikaruga-music ROMFS -l                   the pieces (LIST below): number, length and fade (ms), name
     ikaruga-music ROMFS -m                   their lengths measured by playing them (a minute on a PC)

   ROMFS: the unpacked disc's folder (games/ikaruga/data/romfs: MANATEE.DRV and SD/). NUM: the piece's number in the
   bank (1-11). MS: how long (default, or 0: the list's length and fade); FADE_MS: a fade over its last milliseconds
   (default 0). The piece stops sooner if it ends. The pieces loop as the game's sequences do, for ever: the list
   plays a looped piece to its first loop's end, its loop once more and 8 seconds of it fading out. */
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aica.h"
#include "arm7.h"

#define RATE 44100
#define SOUND_BYTES 0x800000u
#define REG 0xA0700000u
#define ARM7_RESET (REG + 0x2C00)
#define TAG(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)
#define MAX_MS (10 * 60 * 1000)

/* ---- what snd/ asks of its host (naomi_host.h) ---- */

void host_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "ikaruga-music: ");
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

void *host_keep_block(size_t size)
{
    static void *block;
    if (block == NULL) block = calloc(1, size);
    return block;
}

#if defined(__arm__) && defined(ARM7_JIT)
#include <sys/mman.h>
/* the translators' code (snd/arm7_jit*.c, linked in the MiSTer's build), as host/snd_host.c gives it. They are not
   turned on: the ARM7 interpreted makes a second of music in half a second of the DE10's ARM */
void *host_code(uint32_t *size)
{
    static void *code;
    if (code == NULL) {
        void *p = mmap(NULL, 1u << 20, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) return NULL;
        code = p;
    }
    *size = 1u << 20;
    return code;
}
void host_code_flush(void *p, uint32_t size) { __builtin___clear_cache((char *)p, (char *)p + size); }
#endif

/* ---- sound memory ---- */

static uint8_t *mem;                /* the chip's RAM (aica.c's) */

/* the ARM7 runs a little at each read, as the port's bus has it, so that a wait for the driver ends; a few samples
   are made (and dropped) for each 64 of its cycles, so that its timers count */
static void pump(int cycles)
{
    static int acc;
    int16_t junk[64 * 2];
    acc += cycles;
    if (acc >= 64) {
        int n = acc / 64;
        acc -= n * 64;
        aica_render(junk, n > 64 ? 64 : n);
    } else aica_run_cpu(cycles);
}

static uint32_t peek32(uint32_t at)
{
    uint32_t w;
    pump(128);
    memcpy(&w, mem + (at & (SOUND_BYTES - 4)), 4);
    return w;
}
static uint32_t peek8(uint32_t at) { return peek32(at) >> (at & 3) * 8 & 0xFF; }

static void written(uint32_t at, uint32_t n)
{
    if (at < arm7_code_limit()) arm7_code_written(at, n);
}

static void poke32(uint32_t at, uint32_t v)
{
    memcpy(mem + (at & (SOUND_BYTES - 4)), &v, 4);
    written(at & ~3u, 4);
}

static void poke8(uint32_t at, uint32_t v)
{
    uint32_t shift = (at & 3) * 8;
    poke32(at, (peek32(at) & ~(0xFFu << shift)) | (v & 0xFF) << shift);
}

static int copy_in(uint32_t at, const uint8_t *from, uint32_t n)
{
    if (at >= SOUND_BYTES || n > SOUND_BYTES - at) return -1;
    memcpy(mem + at, from, n);
    written(at, n);
    return 0;
}

static void arm7_hold(int hold)
{
    uint32_t v = aica_sh4_read32(ARM7_RESET);
    aica_sh4_write32(ARM7_RESET, hold ? v | 1 : v & ~1u);
}

/* ---- the driver: its addresses, the commands ---- */

static uint32_t records, hand_over, bank_map, buffer;
static uint8_t queue[64][16];
static int queued;

static void command(uint32_t number, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3)
{
    uint8_t *c;
    if (queued == 64) return;
    c = queue[queued++];
    memset(c, 0, 16);
    c[0] = (uint8_t)number, c[1] = 0xFF;
    c[2] = (uint8_t)a0, c[3] = (uint8_t)a1, c[4] = (uint8_t)a2, c[5] = (uint8_t)a3;
}

/* the commands waiting, if the driver has taken the last lot: 32 at most, an even number of records (the odd one out
   no command), then the hand-over byte set */
static void hand(void)
{
    static uint8_t lot[32][16];
    int n, i;
    if (queued == 0 || peek8(hand_over) != 0) return;
    for (n = 0; n < 32 && n < queued; n++) memcpy(lot[n], queue[n], 16);
    memmove(queue, queue + n, (size_t)(queued - n) * 16);
    queued -= n;
    if (n & 1) memset(lot[n], 0, 16), lot[n][1] = 0xFF, n++;
    copy_in(buffer, &lot[0][0], (uint32_t)n * 16);
    poke8(hand_over, 1);
    for (i = 0; i < n; i++) lot[i][0] = 0;
}

static uint8_t *read_file(const char *dir, const char *name, long *size)
{
    char path[4096];
    FILE *f;
    uint8_t *p = NULL;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    f = fopen(path, "rb");
    if (f && fseek(f, 0, SEEK_END) == 0 && (*size = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 &&
        (p = malloc((size_t)*size + 32)) != NULL && fread(p, 1, (size_t)*size, f) != (size_t)*size) {
        free(p);
        p = NULL;
    }
    if (f) fclose(f);
    if (!p) fprintf(stderr, "ikaruga-music: %s: cannot read it\n", path);
    return p;
}

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* the driver to the start of sound memory (filled first with the word its turn counter starts at), the ARM7 let go,
   and the driver waited for: its turns counted to 10, then 'EXEC' in its word (own_snd.c's sdDrvInit) */
static int driver_start(const uint8_t *image, long size)
{
    uint32_t i, n, turns;
    if (size < 64 || le32(image) != TAG('S', 'D', 'R', 'V') || (n = le32(image + 8)) <= 32 || n > (uint32_t)size) return -1;
    arm7_hold(1);
    for (i = 0; i < SOUND_BYTES; i += 4) memcpy(mem + i, "DMPD", 4);
    written(0, SOUND_BYTES);
    copy_in(0, image + 32, n - 32);
    peek32(0xC0);
    records = peek32(0xC4), hand_over = peek32(0xC8), bank_map = peek32(0xCC), buffer = peek32(0xD0);
    if (records >= SOUND_BYTES || hand_over >= SOUND_BYTES || bank_map >= SOUND_BYTES || buffer >= SOUND_BYTES) return -1;
    arm7_hold(0);
    for (i = 0; i < 2000000 && ((turns = peek32(hand_over + 0x18)) == TAG('D', 'M', 'P', 'D') || turns < 10); i++) ;
    for (; i < 2000000 && peek32(0xF8) != TAG('E', 'X', 'E', 'C'); i++) ;
    return i < 2000000 ? 0 : -1;
}

/* the bank map's entry of a kind of bank (own_snd.c's map_of): the four letters of its kind */
static int map_entry(uint32_t type, uint32_t num, uint32_t *in_map)
{
    uint32_t at, most;
    if (type == TAG('S', 'M', 'S', 'B')) at = 0x000, most = 16;
    else if (type == TAG('S', 'M', 'P', 'B')) at = 0x080, most = 16;
    else if (type == TAG('S', 'M', 'D', 'B')) at = 0x290, most = 2;
    else if (type == TAG('S', 'O', 'S', 'B')) at = 0x100, most = 16;
    else if (type == TAG('S', 'P', 'S', 'R')) at = 0x180, most = 16;
    else if (type == TAG('S', 'F', 'P', 'B')) at = 0x200, most = 1;
    else if (type == TAG('S', 'F', 'O', 'B')) at = 0x280, most = 1;
    else if (type == TAG('S', 'F', 'P', 'W')) at = 0x288, most = 1;
    else return -1;
    if (num >= most) return -1;
    *in_map = at + num * 8;
    return 0;
}

/* an MLT (own_snd.c's sdMltDownload): its table of segments of 32 bytes (kind, number, room's address and size, bytes
   that follow), each room told to the driver, then the bytes, a bank to its room at a time, in units of 32 bytes */
static int mlt_load(const uint8_t *p, long size)
{
    uint32_t count, i, in_map;
    const uint8_t *data;
    long left;
    if (size < 32 || le32(p) != TAG('S', 'M', 'L', 'T') || (count = le32(p + 8)) > 64 || 32 + (long)count * 32 > size) return -1;
    for (i = 0; i < count; i++) {
        const uint8_t *s = p + 32 + i * 32;
        if ((int32_t)le32(s + 12) < 0) continue;
        if (map_entry(le32(s), le32(s + 4), &in_map) != 0) return -1;
        poke32(bank_map + in_map, le32(s + 8));
        poke32(bank_map + in_map + 4, le32(s + 12));
    }
    data = p + 32 + count * 32, left = size - 32 - (long)count * 32;
    for (i = 0; i < count && left > 0; i++) {
        const uint8_t *s = p + 32 + i * 32;
        int32_t sent = (int32_t)le32(s + 16), room = (int32_t)le32(s + 12), n = (int32_t)le32(s + 20), bank;
        if (sent <= 0) continue;
        if (n > left) n = (int32_t)left;
        bank = (int32_t)le32(data + 8);
        if (bank > room || bank > n) return -1;
        if (copy_in(le32(s + 8), data, ((uint32_t)bank + 31) & ~31u) != 0) return -1;
        data += n, left -= n;
    }
    return 0;
}

/* ---- the pieces ---- */

typedef struct { int vol, speed; } piece;

/* the default bank file's MIDI sounds of the music's bank (0) on port 0: their volumes; chapter 1's speed */
static int pieces(const uint8_t *bin, long size, piece *p, int most)
{
    uint32_t midi = le32(bin + 8), shot = le32(bin + 12), i;
    int n = 0;
    if (size < 16 || midi > shot || shot > (uint32_t)size) return 0;
    for (i = midi; i + 7 <= shot; i += 7) {
        int bank = (int8_t)bin[i + 1], num = (int8_t)bin[i + 2];
        if (bank == 0 && bin[i + 3] == 0 && bin[i + 4] == 0 && num > 0 && num < most) p[num].vol = (int8_t)bin[i + 6], n++;
    }
    p[2].speed = -136;      /* s1_intro.c: snd_midi_speed(snd_midi_play_wait(0, 1), -136, 0): the sound 1, number 2 */
    return n;
}

static int16_t frame[1024 * 2];
static uint64_t frac;

/* a frame of the game (59.94 a second): the commands handed over, its samples made (735.735, the fraction carried) */
static int make_frame(void)
{
    int n;
    hand();
    frac += (uint64_t)RATE * 1001;
    n = (int)(frac / 60000);
    frac -= (uint64_t)n * 60000;
    aica_render(frame, n);
    return n;
}

static void play(int num, const piece *p)
{
    uint32_t v = (uint32_t)(p->speed * 4 + 0x8000);
    if (p->speed) command(7, 0, 0, v & 0xFF, v >> 8 & 0xFF);
    command(2, 0, 0, 0, 0);                        /* snd_frame: stop, play, volume, pan */
    command(1, 0, 0, (uint32_t)num, 0);
    command(5, 0, (uint32_t)(p->vol + 0x80) & 0xFF, 0, 0);
    command(6, 0, 0x80, 0, 0);
}

/* the port's record: bit 0 of its first byte while it plays; the sequence's loops so far at 0x18 */
static uint32_t port_flags(void) { return mem[records]; }
static uint32_t port_loops(void) { uint32_t w; memcpy(&w, mem + records + 0x18, 4); return w; }

/* the default bank file's music: 0 when it names none */
static int read_pieces(const char *dir, piece *p, int most)
{
    long size;
    uint8_t *bin = read_file(dir, "SD/SFX_DEFAULT.BIN", &size);
    int n;
    memset(p, 0, sizeof *p * (size_t)most);
    if (!bin) return 0;
    n = pieces(bin, size, p, most);
    free(bin);
    if (n == 0) fprintf(stderr, "ikaruga-music: SFX_DEFAULT.BIN names no music\n");
    return n;
}

/* the chip, the driver and the default bank's sound memory, as the game's start leaves them */
static int setup(const char *dir)
{
    long size;
    uint8_t *drv, *mlt;
    int i;
    if (!aica_init(1)) return -1;
    mem = aica_sh4_ptr(0x00800000);
    aica_sh4_write32(REG + 0x2800, 0x200);         /* the NAOMI's 8 MB mode, as its boot ROM leaves it */
    arm7_track(1);
    arm7_fiq_fast(1);
    queued = 0, frac = 0;
    if (!(drv = read_file(dir, "MANATEE.DRV", &size))) return -1;
    if (driver_start(drv, size) != 0) { fprintf(stderr, "ikaruga-music: the driver did not start\n"); return -1; }
    free(drv);
    command(0x8D, 44, 20, 0, 0);                   /* snd_init: sdSysSetSlotNum(44, 20, 0) */
    if (!(mlt = read_file(dir, "SD/SFX_DEFAULT.MLT", &size))) return -1;
    if (mlt_load(mlt, size) != 0) { fprintf(stderr, "ikaruga-music: SFX_DEFAULT.MLT is not as expected\n"); return -1; }
    free(mlt);
    command(0x84, 0, 0, 0, 0);                     /* sdSndSetFxPrg(0, 0) */
    command(0x82, 0, 0, 0, 0);
    command(0x8A, 0, 0, 0, 0);                     /* snd_set_stereo: the pan mode, the master volume 15, */
    command(0x81, 15 << 4, 0, 0, 0);
    for (i = 0; i < 8; i++) command(10, (uint32_t)i, 0x80, 0, 0);   /* the ports' effect level 0 */
    for (i = 0; i < 30; i++) make_frame();         /* half a second for the commands to go over */
    return 0;
}

/* the piece played without its samples kept, to its end (*end, ms) or to its second loop: the driver counts the
   sequence's loops in the port's record (the word at 0x18), so the first loop's end and a loop's length (*start,
   *loop, ms) are where that count goes up. The count is looked at every 64 samples */
#define MEASURE_S 900
static void measure(int num, const piece *p, int *start, int *loop, int *end)
{
    int16_t junk[64 * 2];
    uint64_t n = 0, at[3] = { 0, 0, 0 };
    int started = 0, step = 0, loops = 0;
    play(num, p);
    *start = *loop = *end = 0;
    while (n < (uint64_t)MEASURE_S * RATE && loops < 2) {
        int left;
        hand();
        frac += (uint64_t)RATE * 1001;
        left = (int)(frac / 60000);
        frac -= (uint64_t)left * 60000;
        while (left > 0) {
            int k = 64 - step < left ? 64 - step : left;
            aica_render(junk, k);
            left -= k, step += k;
            if (started) n += (uint64_t)k;
            if (step < 64) break;
            step = 0;
            if (!(port_flags() & 1)) {
                if (started) { *end = (int)(n * 1000 / RATE); goto done; }
                continue;
            }
            started = 1;
            if (port_loops() > (uint32_t)loops && loops < 2) at[++loops] = n;
        }
    }
    if (loops == 2) {
        *start = (int)(at[1] * 1000 / RATE);
        *loop = (int)((at[2] - at[1]) * 1000 / RATE);
    }
done:
    command(2, 0, 0, 0, 0);
    command(15, 0, 0, 0, 0);
}

/* the pieces as the arcade's disc (GDL-0010) has them, in the game's order, by where the game plays them (match/src:
   mode_sel.c, s1_intro.c, boss1.c, stage2.c, boss2_main.c, stage3.c, stage4.c, stage5.c, fig8_update.c,
   fig8_core_update.c; the first piece's place is not found yet). Their lengths as -m measures them (ms): a looped
   piece's first loop ends at start, then each loop takes loop; a piece that ends, at end */
static const struct { int num; const char *name; int start, loop, end; } LIST[] = {
    { 7, "Mode select", 20674, 20564, 0 },
    { 1, "Music 1", 0, 0, 54098 },
    { 2, "Chapter 1", 0, 0, 134476 },
    { 3, "Boss", 56928, 56872, 0 },
    { 4, "Chapter 2", 136642, 85327, 0 },
    { 5, "Chapter 2 boss", 60585, 45357, 0 },
    { 6, "Chapter 3", 129190, 48600, 0 },
    { 11, "Chapter 4", 212223, 59131, 0 },
    { 8, "Chapter 5", 159415, 74312, 0 },
    { 9, "Last boss", 121055, 50523, 0 },
    { 10, "Ending", 121887, 22146, 0 },
};
#define FADE_MS 8000
#define TAIL_MS 2000

int main(int argc, char **argv)
{
    piece p[16];
    int num, ms, fade, start, loop, end;
    unsigned k;
    uint64_t total, done = 0, fade_from;
    if (argc < 3) {
        fprintf(stderr, "usage: ikaruga-music ROMFS NUM [MS [FADE_MS]]   the piece: 16-bit stereo, 44100 Hz, to stdout\n"
                        "       ikaruga-music ROMFS -l                   the pieces: number, length and fade (ms), name\n"
                        "       ikaruga-music ROMFS -m                   their lengths measured: number, volume, speed,\n"
                        "                                                first loop's end, loop, end (ms)\n");
        return 2;
    }
    if (!read_pieces(argv[1], p, 16)) return 1;
    /* the list: a looped piece to its first loop's end, its loop once more and 8 seconds of it fading out (as music
       players play game music); one that ends, to its end and 2 seconds after */
    if (!strcmp(argv[2], "-l")) {
        for (k = 0; k < sizeof LIST / sizeof LIST[0]; k++) {
            if (!p[LIST[k].num].vol) continue;
            if (LIST[k].end) printf("%d %d 0 %s\n", LIST[k].num, LIST[k].end + TAIL_MS, LIST[k].name);
            else printf("%d %d %d %s\n", LIST[k].num, LIST[k].start + LIST[k].loop + FADE_MS, FADE_MS, LIST[k].name);
        }
        return 0;
    }
    if (!strcmp(argv[2], "-m")) {
        for (num = 1; num < 16; num++) {
            if (!p[num].vol) continue;
            if (setup(argv[1]) != 0) return 1;
            measure(num, &p[num], &start, &loop, &end);
            printf("%d %d %d %d %d %d\n", num, p[num].vol, p[num].speed, start, loop, end);
            fflush(stdout);
        }
        return 0;
    }
    num = atoi(argv[2]);
    if (num < 1 || num > 15 || !p[num].vol) { fprintf(stderr, "ikaruga-music: no piece %s\n", argv[2]); return 1; }
    ms = argc > 3 ? atoi(argv[3]) : 0;
    fade = argc > 4 ? atoi(argv[4]) : 0;
    for (k = 0; ms <= 0 && k < sizeof LIST / sizeof LIST[0]; k++)      /* no length: the list's */
        if (LIST[k].num == num) {
            ms = LIST[k].end ? LIST[k].end + TAIL_MS : LIST[k].start + LIST[k].loop + FADE_MS;
            fade = LIST[k].end ? 0 : FADE_MS;
        }
    if (ms <= 0 || ms > MAX_MS) ms = MAX_MS;
    if (fade < 0 || fade > ms) fade = 0;
    if (setup(argv[1]) != 0) return 1;
    total = (uint64_t)ms * RATE / 1000;
    fade_from = total - (uint64_t)fade * RATE / 1000;
    play(num, &p[num]);
    {
        int started = 0, quiet = 0, waited = 0;
        while (done < total) {
            int n = make_frame(), i;
            if (port_flags() & 1) started = 1;
            else if (!started && ++waited < 60) continue;  /* the frames before the driver starts it: not sent */
            else if (started && ++quiet > 120) break;      /* its end, and two seconds for its last notes */
            for (i = 0; i < n && done < total; i++, done++)
                if (done >= fade_from) {
                    int64_t g = (int64_t)(total - done) * 65536 / (int64_t)(total - fade_from);
                    frame[i * 2] = (int16_t)(frame[i * 2] * g >> 16);
                    frame[i * 2 + 1] = (int16_t)(frame[i * 2 + 1] * g >> 16);
                }
            if (fwrite(frame, 4, (size_t)i, stdout) != (size_t)i) return 0;
        }
    }
    fflush(stdout);
    return 0;
}
