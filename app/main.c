/*
 * Vita Colours: the app. Picks the colours, puts the plugin in ur0:tai and its
 * lines in taiHEN's config.txt, and takes it all out again.
 */
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/touch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <taihen.h>

#include "../shared.h"
#include "taiconfig.h"
#include "ui.h"

int taiReloadConfig(void); /* in the library, but not in its header */

#define FIRST_BACKUP VC_DIR "/config_backup.txt"
#define REPORT_COPY "ux0:data/VitaColours_report.txt"

static Ui ui;

static void say(int good, const char *s) {
	ui.good = good;
	snprintf(ui.message, sizeof(ui.message), "%s", s);
}

/* ---- files ---- */

static int exists(const char *path) {
	SceIoStat st;
	return sceIoGetstat(path, &st) >= 0;
}

static char *read_all(const char *path, int *len) {
	SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
	if (fd < 0)
		return NULL;
	int size = (int)sceIoLseek32(fd, 0, SCE_SEEK_END), got = 0;
	sceIoLseek32(fd, 0, SCE_SEEK_SET);
	char *b = size >= 0 && size < 1024 * 1024 ? malloc((size_t)size + 1) : NULL;
	while (b && got < size) {
		int n = sceIoRead(fd, b + got, (SceSize)(size - got));
		if (n <= 0)
			break;
		got += n;
	}
	sceIoClose(fd);
	if (b && got != size) {
		free(b);
		return NULL;
	}
	if (b)
		b[size] = 0;
	*len = size;
	return b;
}

/* Writes and reads back. */
static int write_all(const char *path, const char *b, int len) {
	SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
	if (fd < 0)
		return 0;
	int put = 0;
	while (put < len) {
		int n = sceIoWrite(fd, b + put, (SceSize)(len - put));
		if (n <= 0)
			break;
		put += n;
	}
	if (sceIoClose(fd) < 0 || put != len)
		return 0;
	int back_len = 0;
	char *back = read_all(path, &back_len);
	int ok = back && back_len == len && !memcmp(back, b, (size_t)len);
	free(back);
	return ok;
}

/* ---- taiHEN's plugin list ---- */

/* taiHEN reads the first of these that is there. */
static const char *config_path(void) {
	return exists("ux0:tai/config.txt") ? "ux0:tai/config.txt" : "ur0:tai/config.txt";
}

static int plugin_on(void) {
	int len = 0;
	char *t = read_all(config_path(), &len);
	int on = t && taiconfig_has(t) && exists(VC_PLUGIN);
	free(t);
	return on;
}

/* 1 changed, 0 nothing to change, -1 failed and left as it was. */
static int change_config(char *(*edit)(const char *)) {
	const char *path = config_path();
	int len = 0, rc = -1;
	char *old = read_all(path, &len), fresh[64];
	/* A text file: with a zero byte in it, it isn't one to touch. */
	char *new = old && strlen(old) == (size_t)len ? edit(old) : NULL;
	if (!new) {
		free(old);
		return -1;
	}
	int new_len = (int)strlen(new);
	if (!strcmp(old, new)) {
		rc = 0;
	} else if ((exists(FIRST_BACKUP) || write_all(FIRST_BACKUP, old, len))) {
		snprintf(fresh, sizeof(fresh), "%s.new", path);
		/* Written in full beside it first, so a full card can't leave half a list. */
		if (write_all(fresh, new, new_len)) {
			if (sceIoRename(fresh, path) >= 0 || (sceIoRemove(path) >= 0 && sceIoRename(fresh, path) >= 0) ||
			    write_all(path, new, new_len))
				rc = 1;
			else
				write_all(path, old, len);
		}
		sceIoRemove(fresh);
	}
	free(old);
	free(new);
	return rc;
}

/* ---- the home screen's half ---- */

static char home_state(void) {
	int len = 0;
	char *t = read_all(VC_HOME_STATE, &len), c = t && len ? t[0] : 0;
	free(t);
	return c;
}

static int set_home(char c) {
	if (c)
		return write_all(VC_HOME_STATE, &c, 1);
	sceIoRemove(VC_HOME_STATE);
	return !exists(VC_HOME_STATE);
}

/* ---- the buttons ---- */

static int write_choices(void) {
	char b[200] = "";
	size_t at = 0;
	for (int i = 0; i < VC_PARTS; i++)
		if (ui.on[i])
			at += (size_t)snprintf(b + at, sizeof(b) - at, "%s=%06X\n", VC_NAMES[i], (unsigned)ui.colour[i]);
	/* never the same twice, so the plugin sees that something was saved */
	at += (size_t)snprintf(b + at, sizeof(b) - at, "saved=%llu\n", (unsigned long long)sceKernelGetProcessTimeWide());
	return write_all(VC_CONFIG, b, (int)at);
}

/* What versions 0.1 and 0.2 left. The folder only ever held 0.2's own copies. */
static void clear_old(void) {
	static const char *const OLD[] = {
		VC_DIR "/livearea/bg0.png", VC_DIR "/livearea/default_gate.png", VC_DIR "/livearea/item_usersguide.png",
		VC_DIR "/corner.raw", VC_DIR "/battery.raw", VC_DIR "/guard_home", VC_DIR "/guard_page"};
	for (unsigned i = 0; i < sizeof(OLD) / sizeof(OLD[0]); i++)
		sceIoRemove(OLD[i]);
	sceIoRmdir(VC_DIR "/livearea");
}

static void save(void) {
	int len = 0, there_len = 0, icons = ui.on[VC_ICONS];
	char was = home_state();
	sceIoMkdir("ur0:data", 0777);
	sceIoMkdir(VC_DIR, 0777);
	/* Off until everything else is in place. */
	if (!set_home(0) || !write_choices()) {
		say(0, "Couldn't save your choices. Check there is free space.");
		return;
	}
	clear_old();
	sceIoRemove(VC_GUARD); /* a fresh try */
	char *ours = read_all("app0:vitacolours.suprx", &len);
	char *there = read_all(VC_PLUGIN, &there_len);
	int same = ours && there && there_len == len && !memcmp(there, ours, (size_t)len);
	int ok = same || (ours && write_all(VC_PLUGIN, ours, len));
	free(ours);
	free(there);
	if (!ok) {
		say(0, "Couldn't copy the plugin. Check there is free space, and that \"Enable Unsafe Homebrew\" is on in HENkaku Settings.");
		return;
	}
	int rc = change_config(icons ? taiconfig_add : taiconfig_settings);
	if (rc < 0) {
		say(0, "Couldn't change the plugin list, so it was left as it was.");
		return;
	}
	ui.installed = 1;
	/* Every time: the list may have been changed but not read again last time. */
	int reloaded = taiReloadConfig() >= 0;
	int kept = same && (was == VC_HOME_KEEP || was == VC_HOME_WORKED);
	if (icons && !set_home(kept ? was : VC_HOME_TRY)) {
		set_home(0);
		say(0, "Saved, but the clock's test couldn't be set up, so the home screen stays Sony's.");
	} else if (icons && !kept) {
		say(1, "Saved. To test the clock colour: turn the Vita fully off, turn it on and run your hack. Wait a minute, then open this app. "
		       "If it freezes, hold power for 30 seconds and run the hack again: it is already switched off.");
	} else if (!reloaded) {
		say(1, "Saved. Turn the Vita fully off, turn it on, and run your hack to see it.");
	} else {
		say(1, "Saved. Close Settings fully (peel its page away) and open it again. The clock changes by itself.");
	}
}

static void restore(void) {
	int home = set_home(0);
	/* The list first: a plugin that is listed but gone would be worse. */
	if (change_config(taiconfig_remove) < 0) {
		say(0, "Couldn't change the plugin list. Restart the Vita: your colours stay off until you run the hack again.");
		return;
	}
	clear_old();
	static const char *const FILES[] = {VC_PLUGIN, VC_CONFIG, VC_GUARD};
	int left = !home;
	for (unsigned i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++) {
		sceIoRemove(FILES[i]);
		left |= exists(FILES[i]);
	}
	for (int i = 0; i < VC_PARTS; i++)
		ui.on[i] = 0;
	ui.installed = plugin_on();
	taiReloadConfig();
	if (left)
		say(0, "The plugin is off the list, but a file couldn't be deleted. That is harmless. Restart the Vita to finish.");
	else
		say(1, "Everything is back to normal. Restart the Vita to finish. You can then delete this app.");
}

static void report(void) {
	static const char *const LOGS[] = {VC_LOG_HOME, VC_LOG};
	char state = home_state();
	size_t at = (size_t)snprintf(ui.report, sizeof(ui.report), "Vita Colours " VC_VERSION ", home screen state %c\n", state ? state : '-');
	for (int i = 0; i < 2; i++) {
		int len = 0;
		char *t = read_all(LOGS[i], &len);
		if (at < sizeof(ui.report))
			at += (size_t)snprintf(ui.report + at, sizeof(ui.report) - at, "== %s\n%s", i ? "Settings" : "home screen",
			                       t ? t : "nothing yet\n");
		free(t);
	}
	sceIoMkdir("ux0:data", 0777);
	write_all(REPORT_COPY, ui.report, (int)strlen(ui.report));
}

static void act(Action a) {
	if (a == DO_SAVE) {
		save();
	} else if (a == DO_RESTORE) {
		restore();
	} else if (a == DO_REPORT) {
		report();
	} else if (a == DO_KEEP) {
		if (set_home(VC_HOME_KEEP))
			say(1, "Kept. The clock colour comes back each time you run your hack. If it ever freezes, it switches itself off again.");
		else
			say(0, "Couldn't save that. The clock colour stays off after the next restart.");
	} else if (a == DO_DROP) {
		ui.on[VC_ICONS] = 0;
		save();
	}
}

static void hello(void) {
	int len = 0;
	ui.installed = plugin_on();
	say(0, "Choose Settings or Clock & icons with L and R, then a colour, then press X to save. "
	       "Corner icon, battery and pictures are out for now: they come back one at a time.");
	char *cfg = read_all(VC_CONFIG, &len);
	for (int i = 0; cfg && i < VC_PARTS; i++)
		ui.on[i] = vc_colour(cfg, i, &ui.colour[i]);
	free(cfg);
	char state = home_state(), *g = read_all(VC_GUARD, &len);
	if (state == VC_HOME_WORKED && ui.installed && ui.on[VC_ICONS])
		ui.mode = ASK;
	else if (state == VC_HOME_OFF)
		say(0, "The clock's test isn't finished. If you only just started the Vita, wait a minute and open this app again. If the "
		       "home screen froze, it is switched off now: press START and send Claude a photo of the log.");
	else if (g && g[0] >= '0' + VC_GUARD_LIMIT)
		say(0, "Settings closed early several times, so the colour switched itself off. Press START for the log. Saving tries again.");
	free(g);
}

int main(void) {
	static const struct { unsigned pad; Key key; } KEYS[] = {
		{SCE_CTRL_UP, K_UP}, {SCE_CTRL_DOWN, K_DOWN}, {SCE_CTRL_LEFT, K_LEFT}, {SCE_CTRL_RIGHT, K_RIGHT},
		{SCE_CTRL_CROSS, K_CROSS}, {SCE_CTRL_CIRCLE, K_CIRCLE}, {SCE_CTRL_SQUARE, K_SQUARE},
		{SCE_CTRL_TRIANGLE, K_TRIANGLE}, {SCE_CTRL_LTRIGGER, K_L}, {SCE_CTRL_RTRIGGER, K_R},
		{SCE_CTRL_SELECT, K_SELECT}, {SCE_CTRL_START, K_START}};
	void *fb[2] = {0};
	const SceSize fb_size = (SCREEN_W * SCREEN_H * 4 + 0x3FFFF) & ~0x3FFFFu;
	for (int i = 0; i < 2; i++) {
		SceUID m = sceKernelAllocMemBlock("fb", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, fb_size, NULL);
		if (m < 0 || sceKernelGetMemBlockBase(m, &fb[i]) < 0)
			sceKernelExitProcess(1);
	}
	uint32_t *canvas = malloc(SCREEN_W * SCREEN_H * 4); /* graphics memory is slow to read back */
	if (!canvas)
		sceKernelExitProcess(1);
	sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);

	ui_init(&ui);
	hello();
	unsigned last = ~0u;
	int touching = 1, held = 0, redraw = 1, back = 0;
	for (;;) {
		SceCtrlData pad;
		SceTouchData touch;
		memset(&pad, 0, sizeof(pad));
		memset(&touch, 0, sizeof(touch));
		sceCtrlPeekBufferPositive(0, &pad, 1);
		sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);

		unsigned fresh = pad.buttons & ~last;
		/* Held directions repeat. */
		held = pad.buttons && pad.buttons == last ? held + 1 : 0;
		if (held > 20 && held % 3 == 0)
			fresh |= pad.buttons & (SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_LEFT | SCE_CTRL_RIGHT);
		last = pad.buttons;
		for (unsigned i = 0; i < sizeof(KEYS) / sizeof(KEYS[0]); i++)
			if (fresh & KEYS[i].pad) {
				act(ui_key(&ui, KEYS[i].key));
				redraw = 1;
			}
		if (touch.reportNum && !touching) {
			act(ui_touch(&ui, touch.report[0].x / 2, touch.report[0].y / 2));
			redraw = 1;
		}
		touching = touch.reportNum > 0;

		if (redraw) {
			ui_draw(&ui, canvas, SCREEN_W);
			memcpy(fb[back], canvas, SCREEN_W * SCREEN_H * 4);
			SceDisplayFrameBuf f = {sizeof(f), fb[back], SCREEN_W, SCE_DISPLAY_PIXELFORMAT_A8B8G8R8, SCREEN_W, SCREEN_H};
			sceDisplaySetFrameBuf(&f, SCE_DISPLAY_SETBUF_NEXTFRAME);
			back ^= 1;
			redraw = 0;
		}
		sceDisplayWaitVblankStart();
	}
}
