// MiSTer_IKARUGA: Main_MiSTer with a loop that runs the ARM build of Ikaruga (port/mister)
// under the user's Pinedra core loaded as
// "Ikaruga Pinedra" (an .mgl's setname). It keeps the OSD and the pads (passed to
// the game through shared memory), turns the Ikaruga core's frame reader on, and
// goes back to the menu core when the game ends.

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/kd.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "cfg.h"
#include "file_io.h"
#include "fpga_io.h"
#include "frame_timer.h"
#include "input.h"
#include "menu.h"
#include "offload.h"
#include "osd.h"
#include "user_io.h"
#include "video.h"
#include "support.h"
#include "ikaruga_joy_shm.h"

const char *version = "$VER:" VDATE;

volatile sig_atomic_t g_child_pid = -1;

namespace {

constexpr const char *kCoreName  = "IKARUGA";
constexpr const char *kGLName    = "Ikaruga Pinedra";
constexpr const char *kHome      = "/media/fat/games/ikaruga";
constexpr const char *kGame      = "/media/fat/games/ikaruga/ikaruga";
constexpr const char *kGameGL    = "/media/fat/games/ikaruga/ikaruga-pinedra";
constexpr const char *kTestRun   = "/tmp/ikaruga-run";
constexpr const char *kLogDir    = "/media/fat/games/ikaruga/logs";
constexpr const char *kLog       = "/media/fat/games/ikaruga/logs/wrapper.log";
constexpr const char *kRunLog    = "/media/fat/games/ikaruga/logs/last-run.log";
constexpr off_t       kCtrlPhys  = 0x3A000000;

constexpr int kBitEnable  = 9;
constexpr int kBitRestart = 20;
constexpr int kBitExit    = 22;

FILE *g_log;
const char *g_mode;     // --arcade or --dc, from the .mgl's <file path="arcade"> or "dc"; else ikaruga.cfg's mode
const char *g_version;  // the arcade disc, from path="arcade-0008" (the US disc's entry); else ikaruga.cfg's version
volatile uint32_t *g_ctrl;
MisterJoyShm *g_joy;
volatile sig_atomic_t g_signal;
bool g_gl;
int g_vt_fd = -1;

void logf(const char *fmt, ...)
{
	if (!g_log) return;
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	fprintf(g_log, "[%ld.%03ld] ", (long)ts.tv_sec, ts.tv_nsec / 1000000);
	va_list ap;
	va_start(ap, fmt);
	vfprintf(g_log, fmt, ap);
	va_end(ap);
	fputc('\n', g_log);
	fflush(g_log);
}

void on_signal(int sig)
{
	g_signal = sig;
	pid_t child = (pid_t)g_child_pid;
	if (child > 0) kill(child, SIGTERM);
}

void ctrl_open()
{
	int fd = open("/dev/mem", O_RDWR | O_SYNC | O_CLOEXEC);
	if (fd < 0) return;
	void *p = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, kCtrlPhys);
	close(fd);
	if (p != MAP_FAILED) g_ctrl = (volatile uint32_t *)p;
}

// no frame: the core shows black until the game posts one
void ctrl_clear()
{
	if (g_ctrl) g_ctrl[0] = 0;
}

// keep fbcon from drawing into fb0, where the game puts its frames
void console_graphics(bool on)
{
	if (g_vt_fd < 0) g_vt_fd = open("/dev/tty0", O_RDWR | O_CLOEXEC);
	if (g_vt_fd >= 0 && ioctl(g_vt_fd, KDSETMODE, on ? KD_GRAPHICS : KD_TEXT))
		logf("KDSETMODE %d failed: %s", on, strerror(errno));
}

void joy_open()
{
	int fd = open(IKA_JOY_SHM_PATH, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (fd < 0) return;
	if (ftruncate(fd, sizeof(MisterJoyShm)) == 0)
	{
		void *p = mmap(nullptr, sizeof(MisterJoyShm), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		if (p != MAP_FAILED) g_joy = (MisterJoyShm *)p;
	}
	close(fd);
	if (!g_joy) return;
	memset(g_joy, 0, sizeof(*g_joy));
	g_joy->magic = IKA_JOY_SHM_MAGIC;
	g_joy->version = IKA_JOY_SHM_VERSION;
}

// Under Pinedra's core the OSD asks for the game's own buttons, the seven Ikaruga has (bits 4-10), in place of the
// core's names (A B X Y L R Select Start L2 R2 L3 R3): Main_MiSTer's override, as an MRA's <buttons names>. A pad not
// defined yet takes them from its menu map: Y the shot, X the polarity, L the release, Select the coin. Their maps
// have their own name, as a map by Pinedra's names gives its bits other buttons. (The list was CvS2's twelve at first,
// with B4 to B8 that this game has no use for: kMap12's maps.)
char g_buttons[]  = "Shot,Polarity,Release,Coin,Start,Test,Service";
char g_defaults[] = "Y,X,L,Select,Start,,";
constexpr const char *kMapName = "Ikaruga Controls";
constexpr const char *kOldMap  = "Ikaruga Pinedra_input_";
constexpr const char *kMap12   = "Ikaruga Buttons";

// the OSD's seven to the game's page (ikaruga_joy_shm.h: the shot, polarity and release at bits 4 to 6, Start 10, the
// coin 11, Test 12, Service 13)
uint32_t pinedra_to_ikaruga(uint32_t m)
{
	return (m & 0x7Fu) | (m >> 8 & 1) << 10 | (m >> 7 & 1) << 11 | (m >> 9 & 1) << 12 | (m >> 10 & 1) << 13;
}

// a pad's maps of the lists before, moved once to the list of now (the old map only read): n buttons, the new list's
// button i the old map's from[i]
static void maps_move_one(const char *old_prefix, const char *new_name, const uint8_t *from, int n)
{
	DIR *d = opendir(getFullPath(CONFIG_DIR "/inputs"));
	if (!d) return;
	size_t len = strlen(old_prefix);
	while (struct dirent *e = readdir(d))
	{
		size_t l = strlen(e->d_name);
		if (strncmp(e->d_name, old_prefix, len) || l < len + 7 || strcmp(e->d_name + l - 7, "_v3.map")) continue;
		char was[300], now[300];
		uint32_t map[NUMBUTTONS], out[NUMBUTTONS];
		snprintf(was, sizeof(was), "inputs/%s", e->d_name);
		snprintf(now, sizeof(now), "inputs/%s_input_%s", new_name, e->d_name + len);
		if (FileLoadConfig(now, nullptr, 0) > 0 || FileLoadConfig(was, nullptr, 0) != (int)sizeof(map) ||
		    FileLoadConfig(was, map, sizeof(map)) != (int)sizeof(map))
			continue;
		memcpy(out, map, sizeof(out));
		for (int i = 0; i < 12; i++) out[4 + i] = i < n ? map[from[i]] : 0;
		if (FileSaveConfig(now, out, sizeof(out))) logf("buttons: %s moved to the game's buttons as %s", was, now);
	}
	closedir(d);
}

// a map by Pinedra's names (Ikaruga Pinedra's before, or another Pinedra entry's copied as it, MISTER.md: Y X L B A R
// Select Start L3 R3 L2 R2) to the twelve of the first list (Shot Polarity Release B4 B5 B6 Coin Start Test Service B7
// B8), and a map of those twelve to the seven of now (Shot Polarity Release Coin Start Test Service)
void maps_move()
{
	static const uint8_t from12[] = { 7, 6, 8, 5, 4, 9, 10, 11, 14, 15, 12, 13 };
	static const uint8_t from7[] = { 4, 5, 6, 10, 11, 12, 13 };
	char prefix[64];
	maps_move_one(kOldMap, kMap12, from12, 12);
	snprintf(prefix, sizeof(prefix), "%s_input_", kMap12);
	maps_move_one(prefix, kMapName, from7, 7);
}

// The game's own options in the OSD, among the core's (user_io_confstr_extra: the core is not sent their bits, 40 to
// 47). They are for the game's start: it reads them once, from the pads' page, and nothing is looked at while it runs
// (by choice). A change is kept as the OSD closes, in games/ikaruga/options.txt (the OSD's "Save settings" is
// not needed), and is in force from the game's next start, which "Reset game" is.
constexpr const char *kOptions = "/media/fat/games/ikaruga/options.txt";
constexpr int kOptFirst = 40, kOptLast = 52, kOptReset = 47, kOptTest = 51, kOptMenu = 52;   // (41 to 43 are not used)
// Resolution's two entries name the picture as the game draws it: with Rotate it is turned, 640x240's becoming 360x480
// and 640x480's 480x640 (mister_pinedra.c). 360x480 is the picture every screen takes: Pinedra's driver (0.5.77)
// draws it in the middle of a 640x480 frame, which an analog screen shows in its shape (480p at 31 kHz, 480i at 15
// kHz). 480x640 is for HDMI alone: no analog mode has its 640 lines. The names follow Rotate as it changes in the OSD
// (items_set); bit 40 and options.txt's lines= are the same whatever they say.
static char g_items[1024];
static int g_items_turned = -1;

void items_set(int turned)
{
	if (turned == g_items_turned) return;
	g_items_turned = turned;
	snprintf(g_items, sizeof(g_items),
		"-,Used from the next start:;"
		"O[40],Resolution,%s;"
		"O[44],3D textures,Sharp,Soft;"
		"O[45],Chain box,Large,Original;"
		"O[46],Mipmaps,On,Off;"
		"O[48],Rotate,Off,On;"
		"O[49],Flip,Off,On;"
		"O[50],HDMI integer scale,Off,On;"
		"R[47],Reset game;"
		"R[51],Test menu;"
		"R[52],Game menu (at the title)", turned ? "360x480,480x640 (HDMI)" : "640x240,640x480");
	user_io_confstr_extra(g_items, kOptFirst, kOptLast);
}
const int kWidths[] = { 640, 512, 480, 400, 320 };

int g_test_pulse;   // the pads' polls still to show the Test switch down (the OSD's "Test menu")
int g_menu_pulse;   // ... and the game's own menu's bit (the OSD's "Game menu")
bool g_run_test;    // the test program is what runs (the game ended with 20: its Test switch), not the game

struct Options
{
	// rotate: the picture's turn in quarters, the OSD's Rotate (1: a quarter to the left, in a frame on end) and Flip (2:
	// half way round): 0, 1 left, 2 upside down, 3 right
	int lines = 240, width = 640, soft = 0, chain = 1, mipmaps = 1, rotate = 0;
	int scale = 0;   // the HDMI picture's size: 0 as MiSTer.ini's vscale_mode says, 1 whole multiples of its lines
	bool operator==(const Options &o) const
	{
		return lines == o.lines && width == o.width && soft == o.soft && chain == o.chain && mipmaps == o.mipmaps &&
			rotate == o.rotate && scale == o.scale;
	}
} g_opt;

int width_index(int w)
{
	for (int i = 0; i < (int)(sizeof(kWidths) / sizeof(kWidths[0])); i++)
		if (kWidths[i] == w) return i;
	return 0;
}

// options.txt; without it, the files the game wrote before the OSD had the options (res.txt "WxH", look.txt "soft")
void options_load()
{
	char line[64];
	int w, h, v;
	FILE *f = fopen(kOptions, "re");
	if (f)
	{
		while (fgets(line, sizeof(line), f))
		{
			if (sscanf(line, "lines=%d", &v) == 1) g_opt.lines = v == 480 ? 480 : 240;
			else if (sscanf(line, "width=%d", &v) == 1) g_opt.width = kWidths[width_index(v)];
			else if (!strncmp(line, "textures=", 9)) g_opt.soft = !strncmp(line + 9, "soft", 4);
			else if (!strncmp(line, "chain=", 6)) g_opt.chain = strncmp(line + 6, "original", 8) != 0;
			else if (sscanf(line, "mipmaps=%d", &v) == 1) g_opt.mipmaps = v != 0;
			else if (sscanf(line, "hdmi_scale=%d", &v) == 1) g_opt.scale = v == 1;
			// (rotate=left and rotate=right are the OSD's of before, with Left and Right: right is Rotate and Flip)
			else if (!strncmp(line, "rotate=", 7))
			{
				const char *v = line + 7;
				if (!strncmp(v, "right", 5)) g_opt.rotate = 3;
				else g_opt.rotate = (g_opt.rotate & 2) | (!strncmp(v, "on", 2) || !strncmp(v, "left", 4) ? 1 : 0);
			}
			else if (!strncmp(line, "flip=", 5)) g_opt.rotate = (g_opt.rotate & 1) | (!strncmp(line + 5, "on", 2) ? 2 : 0);
		}
		fclose(f);
		return;
	}
	if ((f = fopen("/media/fat/games/ikaruga/res.txt", "re")))
	{
		if (fgets(line, sizeof(line), f) && sscanf(line, "%dx%d", &w, &h) == 2)
			g_opt.width = kWidths[width_index(w)], g_opt.lines = h == 480 ? 480 : 240;
		fclose(f);
	}
	if ((f = fopen("/media/fat/games/ikaruga/look.txt", "re")))
	{
		if (fgets(line, sizeof(line), f)) g_opt.soft = !strncmp(line, "soft", 4);
		fclose(f);
	}
}

void options_save()
{
	char tmp[128];
	snprintf(tmp, sizeof(tmp), "%s.new", kOptions);
	FILE *f = fopen(tmp, "we");
	if (!f) return;
	fprintf(f, "lines=%d\nwidth=%d\ntextures=%s\nchain=%s\nmipmaps=%d\nrotate=%s\nflip=%s\nhdmi_scale=%d\n", g_opt.lines,
		g_opt.width, g_opt.soft ? "soft" : "sharp", g_opt.chain ? "large" : "original", g_opt.mipmaps,
		g_opt.rotate & 1 ? "on" : "off", g_opt.rotate & 2 ? "on" : "off", g_opt.scale);
	fclose(f);
	rename(tmp, kOptions);
}

void options_to_page()
{
	if (!g_joy) return;
	g_joy->opt_width = g_opt.width;
	g_joy->opt_lines = g_opt.lines;
	g_joy->opt_soft = g_opt.soft;
	g_joy->opt_chain = g_opt.chain;
	g_joy->opt_rotate = g_opt.rotate;
	g_joy->opt_seq++;
}

// "HDMI integer scale": the picture in the HDMI frame a whole multiple of its lines, by MiSTer's scaler, as MiSTer.ini's
// vscale_mode=1 (the main program's own code, which this build has); off, what the ini says. The analog output is not
// the scaler's. In force at once (it is nothing of the game's). (The steps of a half and a quarter, modes 2 and 3,
// were entries for an hour: at 1080 lines they are the fit, or the whole multiple, for both of the game's pictures.)
uint8_t g_ini_vscale;

void scale_apply()
{
	cfg.vscale_mode = g_opt.scale ? (uint8_t)g_opt.scale : g_ini_vscale;
	video_scaling_reapply();
}

void options_start()
{
	g_ini_vscale = cfg.vscale_mode;
	options_load();
	items_set(g_opt.rotate & 1);
	user_io_status_set("[40]", g_opt.lines == 480);
	user_io_status_set("[44]", g_opt.soft);
	user_io_status_set("[45]", !g_opt.chain);
	user_io_status_set("[46]", !g_opt.mipmaps);
	user_io_status_set("[48]", g_opt.rotate & 1);
	user_io_status_set("[49]", g_opt.rotate >> 1 & 1);
	user_io_status_set("[50]", g_opt.scale);
	if (g_opt.scale) cfg.vscale_mode = (uint8_t)g_opt.scale;   // (put on the mode as the game opens its picture: the mode changes)
	for (int b = kOptFirst; b <= kOptLast; b++) user_io_status_trigger_bit(b);
	options_to_page();
	logf("options: %dx%d, textures %s, chain %s, mipmaps %d, rotate %d, HDMI scale %d (MiSTer.ini's %d)", g_opt.width,
		g_opt.lines, g_opt.soft ? "soft" : "sharp", g_opt.chain ? "large" : "original", g_opt.mipmaps, g_opt.rotate,
		g_opt.scale, g_ini_vscale);
}

// the OSD's bits read, as it closes: a change goes to the file and to the page the game reads at its next start. True
// when Reset game was chosen
bool options_poll()
{
	Options o;
	o.lines = user_io_status_get("[40]") ? 480 : 240;
	o.width = g_opt.width;
	o.soft = user_io_status_get("[44]") != 0;
	o.chain = !user_io_status_get("[45]");
	o.mipmaps = !user_io_status_get("[46]");
	o.rotate = (user_io_status_get("[48]") ? 1 : 0) | (user_io_status_get("[49]") ? 2 : 0);
	o.scale = user_io_status_get("[50]") != 0;
	if (!(o == g_opt))
	{
		bool scaled = o.scale != g_opt.scale;
		g_opt = o;
		if (scaled) scale_apply();
		options_to_page();
		options_save();
		logf("options: %dx%d, textures %s, chain %s, mipmaps %d, rotate %d, HDMI scale %d", g_opt.width, g_opt.lines,
			g_opt.soft ? "soft" : "sharp", g_opt.chain ? "large" : "original", g_opt.mipmaps, g_opt.rotate, g_opt.scale);
	}
	// "Test menu": the Test switch held for a moment: the game ends with 20 and the test program runs (below).
	// "Game menu": the game's own menu opened while its title shows (practice, its own config)
	if (user_io_status_trigger_bit(kOptTest)) g_test_pulse = 30;
	if (user_io_status_trigger_bit(kOptMenu)) g_menu_pulse = 30;
	return user_io_status_trigger_bit(kOptReset) != 0;
}

// The user's Pinedra Config settings (pinedra/settings/all.cfg) that Pinedra's
// settings.sh gives its games: the CRT visible area and the logo, to the driver
// through its environment, and the size the game opens at for that area.
void pinedra_settings()
{
	int area = 0;
	bool splash = true;
	FILE *f = fopen("/media/fat/pinedra/settings/all.cfg", "re");
	if (f)
	{
		char line[128];
		while (fgets(line, sizeof(line), f))
		{
			int v;
			if (sscanf(line, "crt_area=%d", &v) == 1 && v >= 50 && v <= 99) area = v;
			else if (!strncmp(line, "splash=0", 8)) splash = false;
		}
		fclose(f);
	}
	if (area)
	{
		char v[16];
		snprintf(v, sizeof(v), "%d", area);
		setenv("PND_SAFE", v, 1);
		snprintf(v, sizeof(v), "%dx%d", ((640 * area + 50) / 100) & ~1, ((480 * area + 50) / 100) & ~1);
		setenv("IKA_PND_SIZE", v, 1);
	}
	if (!splash) setenv("PND_SPLASH", "0", 1);
	logf("pinedra: area %d, logo %d", area, splash);
}

void joy_close()
{
	if (g_joy) munmap(g_joy, sizeof(MisterJoyShm));
	g_joy = nullptr;
	unlink(IKA_JOY_SHM_PATH);
}

void game_stop()
{
	ctrl_clear();
	if (!g_gl) user_io_status_set("[9]", 0);
	console_graphics(false);
}

[[noreturn]] void back_to_menu()
{
	logf("back to menu");
	game_stop();
	joy_close();
	input_switch(0);
	sync();
	if (fpga_load_rbf_no_restart("menu.rbf"))
	{
		logf("menu.rbf failed to load");
		reboot(1);
	}
	const char *menu = getFullPath("MiSTer");
	if (g_log) fclose(g_log);
	execl(menu, menu, "menu.rbf", "", nullptr);
	reboot(1);
	for (;;) pause();
}

// msg: up to four lines
[[noreturn]] void fail(const char *msg, unsigned seconds = 5)
{
	logf("error: %s", msg);
	OsdSetTitle(kCoreName, 0);
	OsdSetSize(8);
	OsdEnable(0);
	for (int i = 0; i < 8; i++) OsdWrite(i, "", 0, 0);
	OsdWrite(1, " Ikaruga", 0, 0);
	char line[64];
	for (int row = 3; *msg && row < 7; row++)
	{
		size_t n = strcspn(msg, "\n");
		snprintf(line, sizeof(line), "%.*s", (int)n, msg);
		OsdWrite(row, line, 0, 0);
		msg += n + (msg[n] == '\n');
	}
	OsdUpdate();
	sleep(seconds);
	OsdDisable();
	back_to_menu();
}

// The game's first start unpacking its data (the arcade's CHD, a disc image),
// shown as Main's ProgressMessage shows a load: the name and a bar, here with
// the size. Drawn again each second, or the message's own timeout hides it.
int g_unpack_step = -1;
uint64_t g_unpack_drawn;

uint64_t now_ms()
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void unpack_show()
{
	static const char glyph[] = { '\x8C', '\x8E', '\x8F', '\x90', '\x91', '\x7F' };
	const int cells = 27, n = (int)sizeof(glyph), steps = cells * n - 1;
	if (!g_joy || !g_joy->unpack_kb_total) return;
	uint32_t total = g_joy->unpack_kb_total, done = g_joy->unpack_kb;
	if (done > total) done = total;
	int step = (int)((uint64_t)done * steps / total);
	uint64_t now = now_ms();
	if (g_unpack_step == steps || (step == g_unpack_step && now - g_unpack_drawn < 1000)) return;
	bool first = g_unpack_step < 0;
	g_unpack_step = step;
	g_unpack_drawn = now;

	char name[28], bar[cells + 1] = {};
	snprintf(name, sizeof(name), "%s", (const char *)g_joy->unpack_name);
	for (int i = 0; i <= step / n; i++) bar[i] = i < step / n ? '\x7F' : glyph[step % n];
	char text[160];
	snprintf(text, sizeof(text), "\n\n %s\n %s\n\n %u of %u MB\n Only at the first start", name, bar,
		(unsigned)(done >> 10), (unsigned)(total >> 10));
	InfoMessage(text, step < steps ? 2000 : 500, "Unpacking");
	if (first || step == steps) logf("unpacking %s: %u of %u KB", name, (unsigned)done, (unsigned)total);
}

// Main's video poll, every 500 ms as user_io_poll runs it: the core's mode read
// and acted on (vsync_adjust, vscale_mode, the filters), and the S-Video and
// composite encoder set for it (vga_mode=svideo or cvbs)
void video_poll()
{
	static uint64_t next;
	static uint32_t width, height;
	uint64_t now = now_ms();
	if (now < next) return;
	next = now + 500;
	video_mode_adjust();
	const VideoInfo &vi = current_video_info;
	if (vi.width == width && vi.height == height) return;
	width = vi.width;
	height = vi.height;
	logf("video %ux%u%s, %.2f Hz, %.3f MHz, vga_mode %s", vi.width, vi.height, vi.interlaced ? "i" : "",
		vi.vtime ? 100000000.0 / vi.vtime : 0.0, vi.ptime ? vi.ctime * 100.0 / vi.ptime : 0.0,
		cfg.vga_mode[0] ? cfg.vga_mode : "rgb");
}

pid_t game_start()
{
	if (g_joy) g_joy->unpack_kb_total = 0;
	g_unpack_step = -1;
	int log = open(kRunLog, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	// the CRT visible area of the core's Video page (bits 24:20: 100% less their value, 1 to 20), as Pinedra's driver
	// reads it: the driver reduces a 640x480 window, the game its picture of fewer lines (mister_pinedra.c, area_place).
	// Read at each start, as the driver's is
	int osd_area = 0;
	if (g_gl)
	{
		uint32_t v = user_io_status_get("[24:20]");
		osd_area = v >= 1 && v <= 20 ? 100 - (int)v : 0;
		logf("the OSD's CRT visible area %d%%", osd_area ? osd_area : 100);
	}
	pid_t pid = fork();
	if (pid == 0)
	{
		prctl(PR_SET_PDEATHSIG, SIGTERM);
		cpu_set_t all;
		CPU_ZERO(&all);
		CPU_SET(0, &all);
		CPU_SET(1, &all);
		sched_setaffinity(0, sizeof(all), &all);
		signal(SIGINT, SIG_DFL);
		signal(SIGTERM, SIG_DFL);
		signal(SIGHUP, SIG_DFL);

		int null = open("/dev/null", O_RDONLY);
		if (null >= 0) dup2(null, 0);
		if (log >= 0)
		{
			dup2(log, 1);
			dup2(log, 2);
		}
		if (chdir(kHome)) _exit(126);
		setenv("IKA_JOY_SHM", IKA_JOY_SHM_PATH, 1);
		setenv("IKA_MISTER", "1", 1);
		if (g_gl) setenv("IKA_VIDEO", "pinedra", 1);
		if (g_gl) setenv("PND_MIPMAPS", g_opt.mipmaps ? "1" : "0", 1);   // (env.txt beside the game can say otherwise)
		if (osd_area)
		{
			char a[8];
			snprintf(a, sizeof(a), "%d", osd_area);
			setenv("IKA_OSD_AREA", a, 1);
		}
		if (g_version) setenv("IKA_ARC_VERSION", g_version, 1);
		// a test binary can stand in for the game until the next boot
		char alt[256] = {};
		FILE *f = fopen(kTestRun, "r");
		if (f)
		{
			if (fgets(alt, sizeof(alt), f)) alt[strcspn(alt, "\r\n")] = 0;
			fclose(f);
		}
		const char *exe = alt[0] ? alt : g_gl ? kGameGL : kGame;
		execl(exe, exe, alt[0] ? nullptr : g_run_test ? "--test" : g_mode, nullptr);
		_exit(127);
	}
	if (log >= 0) close(log);
	return pid;
}

// the pads read about twice a frame (the game reads them once a frame); more often only costs the game's CPU
const useconds_t kPollUs = 8000;

// runs the OSD and the pads until the game exits; returns its wait status
int game_wait(pid_t pid, bool *restart, bool *quit)
{
	int status = 0;
	for (;;)
	{
		pid_t rc = waitpid(pid, &status, WNOHANG);
		if (rc == pid) return status;
		if (rc < 0 && errno != EINTR) return -1;

		if (is_fpga_ready(1))
		{
			video_poll();
			frame_timer();
			input_poll(0);
			if (g_joy)
			{
				uint32_t mask[IKA_JOY_PLAYERS];
				input_get_joy_mask(mask, IKA_JOY_PLAYERS);
				for (int i = 0; i < IKA_JOY_PLAYERS; i++)
					g_joy->joy_mask[i] = g_gl ? pinedra_to_ikaruga(mask[i]) : mask[i];
				if (g_test_pulse > 0)
				{
					g_test_pulse--;
					g_joy->joy_mask[0] |= 1u << 12;
				}
				if (g_menu_pulse > 0)
				{
					g_menu_pulse--;
					g_joy->joy_mask[0] |= 1u << 14;
				}
				// (in the test program a pad with no Test and Service buttons works the menu by down and the shot: the
				// test program's own doing, host/jvs.c)
			}
		}
		unpack_show();
		HandleUI();
		OsdUpdate();
		if (g_joy)
		{	// the OSD's opens, for the game's saves (written when it opens, as a core's NVRAM)
			uint32_t v = user_io_osd_is_visible() ? 1 : 0;
			if (v && !g_joy->osd_visible) g_joy->osd_opens++;
			g_joy->osd_visible = v;
		}

		// the Pinedra core's OSD and status bits are its own, but for the game's options: looked at as the OSD closes
		static bool osd_was;
		bool osd_is = user_io_osd_is_visible();
		if (g_gl && osd_is) items_set(user_io_status_get("[48]") != 0);   // (the page drawn again with them at its next turn)
		if (g_gl && osd_was && !osd_is && options_poll())
		{
			*restart = true;
			logf("reset requested");
			kill(pid, SIGTERM);
		}
		osd_was = osd_is;
		uint32_t t = g_gl ? 0 : user_io_status_trigger_take();
		if (t & ((1u << kBitRestart) | (1u << kBitExit)))
		{
			if (t & (1u << kBitRestart)) *restart = true;
			if (t & (1u << kBitExit)) *quit = true;
			logf("%s requested", *quit ? "exit" : "restart");
			kill(pid, SIGTERM);
		}
		usleep(kPollUs);
	}
}

}  // namespace

int main(int argc, char *argv[])
{
	cpu_set_t set;
	CPU_ZERO(&set);
	CPU_SET(1, &set);
	sched_setaffinity(0, sizeof(set), &set);

	offload_start();
	fpga_io_init();

	mkdir(kLogDir, 0755);
	g_log = fopen(kLog, "we");
	logf("MiSTer_IKARUGA %s, core %s, %s", version + 5, argc > 1 ? argv[1] : "?", argc > 2 ? argv[2] : "no mgl");

	if (!is_fpga_ready(1))
	{
		logf("FPGA not ready");
		return 1;
	}

	FindStorage();
	user_io_init(argc > 1 ? argv[1] : "", argc > 2 ? argv[2] : nullptr);
	g_gl = !strcasecmp(user_io_get_core_name(), kGLName);
	if (!g_gl && strcasecmp(user_io_get_core_name(), kCoreName))
	{
		logf("core is %s, not %s", user_io_get_core_name(), kCoreName);
		back_to_menu();
	}
	for (int i = 0; i < mgl_get()->count; i++)
	{
		const char *p = mgl_get()->item[i].path;
		if (!strcasecmp(p, "arcade")) g_mode = "--arcade";
		else if (!strcasecmp(p, "arcade-0008")) g_mode = "--arcade", g_version = "0008";
		else if (!strcasecmp(p, "dc")) g_mode = "--dc";
	}
	mgl_get()->done = 1;

	struct sigaction sa = {};
	sa.sa_handler = on_signal;
	sigaction(SIGINT, &sa, nullptr);
	sigaction(SIGTERM, &sa, nullptr);
	sigaction(SIGHUP, &sa, nullptr);

	if (g_gl && !FileExists(kTestRun, 0) && !FileExists(kGameGL, 0))
		fail(" Pinedra version: coming soon");
	if (!g_gl && !FileExists(kGame, 0)) fail(" Missing games/ikaruga/ikaruga");
	if (g_gl)
		for (int i = 0; i < 256; i++)
			if (user_io_get_confstr(i)) logf("confstr %d: %s", i, user_io_get_confstr(i));

	if (!g_gl)
	{
		ctrl_open();
		if (!g_ctrl) fail(" Cannot map the frame control");
		ctrl_clear();
	}
	joy_open();
	if (g_gl)
	{
		set_ovr_buttons(g_buttons, 0);
		set_ovr_buttons(g_defaults, 1);
		input_set_map_name(kMapName);
		maps_move();
		pinedra_settings();
		options_start();
		menu_core_entry = 1;  // the OSD's way out: Pinedra's core has no Exit
	}
	console_graphics(true);
	if (!g_gl) user_io_status_set("[9]", 1);
	input_set_joy_passthrough(1);

	// the OSD and pad loop stays on CPU 1, set above (as gibletto's MiSTer_CVS2 since 0.3): the game's thread runs
	// SCHED_FIFO on CPU 0, where the loop would wait for the game to wait (in a heavy stretch it never does)

	for (;;)
	{
		pid_t pid = game_start();
		if (pid < 0) fail(" Cannot start the game");
		g_child_pid = pid;
		logf("game pid %d", pid);

		bool restart = false, quit = false;
		int status = game_wait(pid, &restart, &quit);
		g_child_pid = -1;

		if (WIFEXITED(status)) logf("game exit %d", WEXITSTATUS(status));
		else if (WIFSIGNALED(status)) logf("game signal %d", WTERMSIG(status));
		ctrl_clear();

		if (g_signal)
		{
			logf("wrapper signal %d", (int)g_signal);
			back_to_menu();
		}
		// the game ended by its Test switch (20): the test program, then the game again
		if (g_run_test)
		{
			g_run_test = false;
			logf("the test program ended: the game again");
			continue;
		}
		if (WIFEXITED(status) && WEXITSTATUS(status) == 20 && !quit)
		{
			g_run_test = true;
			logf("the Test switch: the test program");
			continue;
		}
		if (WIFEXITED(status) && WEXITSTATUS(status) == 127) fail(" Cannot start the game");
		// the game's data could not be made from the GD-ROM at the first start (host/unpack.h's codes; the whole of it
		// is in logs/last-run.log)
		if (WIFEXITED(status) && (WEXITSTATUS(status) == 11 || WEXITSTATUS(status) == 12))
			fail(" No GD-ROM found. Put\n gdl-0010.chd and\n ikaruga.zip in games/\n ikaruga/roms/ikaruga", 12);
		if (WIFEXITED(status) && WEXITSTATUS(status) == 13)
			fail(" The GD-ROM could not\n be read: is it MAME's\n gdl-0010.chd, whole,\n with ikaruga.zip?", 12);
		if (WIFEXITED(status) && WEXITSTATUS(status) == 14)
			fail(" The game's data could\n not be written to\n games/ikaruga/data\n (is the card full?)", 12);
		if (!restart || quit) back_to_menu();
	}
}
