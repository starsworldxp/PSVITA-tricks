/*
 * Vita Colours: the app. Picks the colours, puts the plugin in ur0:tai and its
 * lines in taiHEN's config.txt, and takes it all out again.
 */
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/touch.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <taihen.h>

#include "../shared.h"
#include "picture.h"
#include "taiconfig.h"
#include "ui.h"

int taiReloadConfig(void); /* in the library, but not in its header */

#define FIRST_BACKUP VC_DIR "/config_backup.txt"
#define REPORT_COPY "ux0:data/VitaColours_report.txt"

#define OWN_DIR "ux0:data/VitaColours" /* where someone can put pictures of their own */

unsigned int _newlib_heap_size_user = 96 * 1024 * 1024; /* a photo, opened, is big */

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

static char *read_upto(const char *path, int *len, int most) {
	SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
	if (fd < 0)
		return NULL;
	int size = (int)sceIoLseek32(fd, 0, SCE_SEEK_END), got = 0;
	sceIoLseek32(fd, 0, SCE_SEEK_SET);
	char *b = size >= 0 && size < most ? malloc((size_t)size + 1) : NULL;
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

static char *read_all(const char *path, int *len) { return read_upto(path, len, 1024 * 1024); }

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

/* ---- pictures ---- */

static int ends_with(const char *s, const char *end) {
	size_t a = strlen(s), b = strlen(end);
	return a > b && !strcasecmp(s + a - b, end);
}

static void find_pictures(const char *dir, int depth) {
	SceUID d = sceIoDopen(dir);
	SceIoDirent e;
	if (d < 0)
		return;
	for (int n = 0; n < 2000 && ui.files < PICTURES; n++) {
		char path[320];
		memset(&e, 0, sizeof(e));
		if (sceIoDread(d, &e) <= 0)
			break;
		if (e.d_name[0] == '.')
			continue;
		if (snprintf(path, sizeof(path), "%s/%s", dir, e.d_name) >= (int)sizeof(ui.file[0]))
			continue;
		if (SCE_S_ISDIR(e.d_stat.st_mode)) {
			if (depth < 3)
				find_pictures(path, depth + 1);
		} else if (ends_with(path, ".png") || ends_with(path, ".jpg") || ends_with(path, ".jpeg")) {
			strcpy(ui.file[ui.files++], path);
		}
	}
	sceIoDclose(d);
}

/* The picture chosen for the corner (0) or the guide (1), side by side pixels; NULL if it can't be used. */
static unsigned char *chosen(int k, int *w, int *h) {
	int len = 0, c = ui.choice[k];
	if (c == CHOICE_OURS && k == 0) {
		unsigned char *px = malloc(THUMB * THUMB * 4);
		if (px)
			picture_heart(px, THUMB, ui_heart(&ui));
		*w = *h = THUMB;
		return px;
	}
	if (c >= CHOICE_FILE + ui.files)
		return NULL;
	char *file = read_upto(c == CHOICE_OURS ? "app0:kitty.png" : ui.file[c - CHOICE_FILE], &len, 24 * 1024 * 1024);
	unsigned char *px = file ? picture_open((unsigned char *)file, len, w, h) : NULL;
	free(file);
	return px;
}

static void show_picture(int k) {
	int w, h;
	ui.bad[k] = 0;
	memset(ui.thumb[k], 0, sizeof(ui.thumb[k]));
	if (ui.choice[k] == CHOICE_SONY)
		return;
	unsigned char *px = chosen(k, &w, &h);
	if (px)
		picture_fit(ui.thumb[k], THUMB, 0, 0, THUMB, THUMB, px, w, h);
	else
		ui.bad[k] = 1;
	free(px);
}

static int empty_folder(const char *dir) {
	SceUID d = sceIoDopen(dir);
	SceIoDirent e;
	int left = 0;
	if (d < 0)
		return 1;
	for (;;) {
		char path[320];
		memset(&e, 0, sizeof(e));
		if (sceIoDread(d, &e) <= 0)
			break;
		snprintf(path, sizeof(path), "%s/%s", dir, e.d_name);
		if (!SCE_S_ISDIR(e.d_stat.st_mode) && sceIoRemove(path) < 0)
			left++;
	}
	sceIoDclose(d);
	return !left;
}

static char notes[2048]; /* what save() did, for the report */
static void note(const char *fmt, ...) {
	size_t at = strlen(notes);
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(notes + at, sizeof(notes) - at, fmt, ap);
	va_end(ap);
}

static int put_png(const char *name, unsigned char *png, int len) {
	char path[320];
	snprintf(path, sizeof(path), "%s/%s", VC_LIVE, name);
	int ok = png && write_all(path, (char *)png, len);
	note("%s: %s, %d bytes\n", name, ok ? "made" : "NOT made", png ? len : 0);
	free(png);
	return ok;
}

static int page_wanted(void) { return ui.on[VC_SETTINGS] || ui.choice[1] != CHOICE_SONY; }

/* From the home screen's copies of Sony's pictures, ours. 1 if all went well. */
static int make_page(void) {
	int colour = ui.on[VC_SETTINGS], swap = ui.choice[1] != CHOICE_SONY, ok = 1, found = 0, gw = 0, gh = 0, len;
	uint32_t rgb = ui.colour[VC_SETTINGS];
	SceIoDirent e;
	empty_folder(VC_LIVE);
	unsigned char *guide = swap ? chosen(1, &gw, &gh) : NULL;
	ok = !swap || guide;
	sceIoMkdir(VC_LIVE, 0777);
	SceUID d = sceIoDopen(VC_SONY);
	for (int n = 0; n < 60 && d >= 0; n++) {
		char path[400];
		int w, h, out_len = 0;
		memset(&e, 0, sizeof(e));
		if (sceIoDread(d, &e) <= 0)
			break;
		if (!ends_with(e.d_name, ".png"))
			continue;
		snprintf(path, sizeof(path), "%s/%s", VC_SONY, e.d_name);
		unsigned char *in = (unsigned char *)read_upto(path, &len, 4 * 1024 * 1024);
		if (!in || !picture_size(in, len, &w, &h) || w > 960 || h > 544) {
			note("%s: can't be read\n", e.d_name);
			free(in);
			ok = 0;
			continue;
		}
		note("%s %dx%d kind %d\n", e.d_name, w, h, in[25]);
		if (strstr(e.d_name, "guide")) {
			unsigned char *px = guide ? calloc((size_t)(w * h), 4) : NULL;
			if (px) {
				/* Wide, if it has room for words too: the picture goes on the left. */
				picture_fit(px, w, 0, 0, w > h * 3 / 2 ? h : w, h, guide, gw, gh);
				ok &= put_png(e.d_name, picture_png(px, w, h, &out_len), out_len);
			}
			free(px);
		} else if (colour) {
			unsigned char *out = picture_recolour(in, len, rgb, &out_len);
			ok &= put_png(e.d_name, out, out_len);
			found = 1;
		}
		free(in);
	}
	if (d >= 0)
		sceIoDclose(d);
	if (colour && !found) { /* not even the home screen could read them: plain ones under the names they had */
		unsigned char *p = picture_plain(rgb, 840, 500, &len);
		ok &= put_png("bg0.png", p, len);
		p = picture_plain(rgb, 280, 158, &len);
		ok &= put_png("default_gate.png", p, len);
	}
	free(guide);
	return ok;
}

/* The battery and the corner icon, as plain pixels for the plugin. */
static int make_bar(void) {
	int ok = 1, w, h;
	const int cell = VC_CELL_W * VC_CELL_H * 4, size = VC_CORNER_W * VC_CORNER_H * 4;
	sceIoRemove(VC_CELLS);
	sceIoRemove(VC_CORNER);
	unsigned char *px = calloc(1, (size_t)(cell * VC_CELL_N > size ? cell * VC_CELL_N : size));
	if (!px)
		return 0;
	if (ui.on[VC_BATTERY]) {
		for (int i = 0; i < VC_CELL_N; i++)
			picture_battery(px + i * cell, ui.colour[VC_BATTERY], i);
		ok &= write_all(VC_CELLS, (char *)px, cell * VC_CELL_N);
	}
	if (ui.choice[0] != CHOICE_SONY) {
		unsigned char *own = chosen(0, &w, &h);
		memset(px, 0, (size_t)size);
		if (own) /* the part of Sony's icon that is on the screen */
			picture_fit(px, VC_CORNER_W, 34, 26, 76, 76, own, w, h);
		ok &= own && write_all(VC_CORNER, (char *)px, size);
		free(own);
	}
	free(px);
	return ok;
}

/* ---- the home screen's half ---- */

static char get_state(const char *path) {
	int len = 0;
	char *t = read_all(path, &len), c = t && len ? t[0] : 0;
	free(t);
	return c;
}

static int set_state(const char *path, char c) {
	if (c)
		return write_all(path, &c, 1);
	sceIoRemove(path);
	return !exists(path);
}

/* What to show for a part; copying is nobody's business. */
static const char *const HOME_NAMES[HP_COUNT] = {"Clock & icons", "Top bar", "Battery", NULL, "Corner icon", "Settings' page"};

/* Which parts are in one of these states: "Battery, Corner icon". The number of them. */
static int list_parts(char *to, size_t size, const char *states) {
	int n = 0;
	to[0] = 0;
	for (int p = 0; p < HP_COUNT; p++) {
		char c = get_state(VC_HOME_FILES[p]);
		if (!c || !strchr(states, c) || !HOME_NAMES[p])
			continue;
		size_t at = strlen(to);
		snprintf(to + at, size - at, "%s%s", n++ ? ", " : "", HOME_NAMES[p]);
	}
	return n;
}

/* The state each part goes on with. retry: this version of the plugin is new here. */
static int set_parts(int retry) {
	int copied = exists(VC_SONY_DONE), ok = 1;
	const int wanted[HP_COUNT] = {ui.on[VC_ICONS], ui.on[VC_BAR], ui.on[VC_BATTERY], page_wanted(), ui.choice[0] != CHOICE_SONY,
	                              page_wanted() && copied};
	for (int p = 0; p < HP_COUNT; p++) {
		char c = get_state(VC_HOME_FILES[p]), next = VC_TRY;
		if (p == HP_ICONS && !c && (c = get_state(VC_OLD_STATE)) != VC_KEEP)
			c = 0;
		if (!wanted[p])
			next = 0;
		else if (c == VC_KEEP || c == VC_WORKED || ((c == VC_FROZE || c == VC_OFF) && !retry)) /* OFF: being tried right now */
			next = c;
		if (p == HP_COPY && next)
			next = copied ? VC_KEEP : next == VC_KEEP ? VC_TRY : next;
		ok &= set_state(VC_HOME_FILES[p], next);
	}
	sceIoRemove(VC_OLD_STATE);
	sceIoRemove(VC_BOOT);
	return ok;
}

/* ---- the buttons ---- */

static int write_choices(void) {
	char b[700] = "";
	static const char *const KEYS[2] = {"corner", "guide"};
	size_t at = 0;
	for (int i = 0; i < VC_PARTS; i++)
		if (ui.on[i])
			at += (size_t)snprintf(b + at, sizeof(b) - at, "%s=%06X\n", VC_NAMES[i], (unsigned)ui.colour[i]);
	for (int k = 0; k < 2; k++)
		if (ui.choice[k] != CHOICE_SONY)
			at += (size_t)snprintf(b + at, sizeof(b) - at, "%s=%s\n", KEYS[k],
			                       ui.choice[k] == CHOICE_OURS ? "ours" : ui.file[ui.choice[k] - CHOICE_FILE]);
	/* never the same twice, so the plugin sees that something was saved */
	at += (size_t)snprintf(b + at, sizeof(b) - at, "saved=%llu\n", (unsigned long long)sceKernelGetProcessTimeWide());
	return write_all(VC_CONFIG, b, (int)at);
}

static void save(void) {
	int len = 0, there_len = 0;
	if (ui.bad[0] || ui.bad[1]) {
		say(0, "One of the pictures you chose can't be used (too big, or damaged). Pick another one first. Nothing was changed.");
		return;
	}
	sceIoMkdir("ur0:data", 0777);
	sceIoMkdir(VC_DIR, 0777);
	notes[0] = 0;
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
	int bar = make_bar(), page = 1, copied = exists(VC_SONY_DONE);
	if (!page_wanted())
		empty_folder(VC_LIVE);
	else if (copied)
		page = make_page();
	/* settings.cfg last: that is what the plugin watches. */
	if (!set_parts(!same) || !write_choices()) {
		say(0, "Couldn't save your choices. Check there is free space.");
		return;
	}
	sceIoRemove(VC_GUARD); /* a fresh try */
	int home = ui.on[VC_ICONS] || ui.on[VC_BAR] || ui.on[VC_BATTERY] || ui.choice[0] != CHOICE_SONY || page_wanted();
	int rc = change_config(home ? taiconfig_add : taiconfig_settings);
	if (rc < 0) {
		say(0, "Couldn't change the plugin list, so it was left as it was.");
		return;
	}
	ui.installed = 1;
	/* Every time: the list may have been changed but not read again last time. */
	int reloaded = taiReloadConfig() >= 0;
	if (!page || !bar)
		say(0, "Saved, but not every picture could be made. Press START and send Claude a photo of the log. The rest works.");
	else if (!same || rc > 0 || !reloaded)
		say(1, "Saved. Now turn the Vita fully off, turn it on and run your hack. New parts are tried one after the other: wait two minutes "
		       "on the home screen, then open this app. If it freezes, hold power for 30 seconds and run the hack again: that part is off then.");
	else
		say(1, "Saved. The top bar changes in a few seconds, and new parts are tried within a minute. For Settings, close it and its page "
		       "(peel it away) and open it again. If something stays the same, restart the Vita and run your hack.");
}

static void restore(void) {
	/* The list first: a plugin that is listed but gone would be worse. */
	if (change_config(taiconfig_remove) < 0) {
		say(0, "Couldn't change the plugin list. Restart the Vita: your colours stay off until you run the hack again.");
		return;
	}
	int left = 0;
	for (int p = 0; p < HP_COUNT; p++)
		left |= !set_state(VC_HOME_FILES[p], 0);
	/* Folders of the app's own: only copies in them. */
	empty_folder(VC_LIVE);
	sceIoRmdir(VC_LIVE);
	empty_folder(VC_SONY);
	sceIoRmdir(VC_SONY);
	static const char *const FILES[] = {VC_CONFIG, VC_PLUGIN, VC_CORNER, VC_CELLS, VC_GUARD, VC_BOOT, VC_OLD_STATE,
	                                    VC_DIR "/guard_home", VC_DIR "/guard_page"};
	for (unsigned i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++) {
		sceIoRemove(FILES[i]);
		left |= exists(FILES[i]);
	}
	for (int i = 0; i < VC_PARTS; i++)
		ui.on[i] = 0;
	ui.choice[0] = ui.choice[1] = CHOICE_SONY;
	ui.installed = plugin_on();
	taiReloadConfig();
	if (left)
		say(0, "The plugin is off the list, but a file couldn't be deleted. That is harmless. Restart the Vita to finish.");
	else
		say(1, "Everything is back to normal. Restart the Vita to finish. You can then delete this app.");
}

static void report(void) {
	static const char *const LOGS[] = {VC_LOG_HOME, VC_LOG};
	char states[HP_COUNT + 1] = "", boot = get_state(VC_BOOT);
	for (int p = 0; p < HP_COUNT; p++) {
		char c = get_state(VC_HOME_FILES[p]);
		states[p] = c ? c : '-';
	}
	size_t at = (size_t)snprintf(ui.report, sizeof(ui.report), "Vita Colours " VC_VERSION ", parts %s, start %c\n%s", states, boot ? boot : '-', notes);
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

/* The home screen has copied Sony's pictures since the last save: make ours and have them tried. */
static int next_page(void) {
	if (!ui.installed || !page_wanted() || !exists(VC_SONY_DONE) || get_state(VC_HOME_FILES[HP_PAGE]) || ui.bad[1])
		return 0;
	notes[0] = 0;
	if (!make_page())
		note("not every picture could be made\n");
	return set_state(VC_HOME_FILES[HP_PAGE], VC_TRY) && write_choices();
}

#define OPEN_PAGE "Now Settings' page: wait half a minute, then tap the Settings bubble on the home screen. If its page is still green, " \
                  "restart the Vita, run your hack, wait a minute and look again. Leave it open for 15 seconds, then come back here."

static void act(Action a) {
	if (a == DO_SAVE) {
		save();
	} else if (a == DO_RESTORE) {
		restore();
	} else if (a == DO_REPORT) {
		report();
	} else if (a == DO_PICTURE) {
		show_picture(ui.part - P_CORNER);
	} else if (a == DO_LOOK) {
		show_picture(0);
		show_picture(1);
	} else if (a == DO_KEEP || a == DO_DROP) {
		int ok = 1, dropped_page = 0;
		for (int p = 0; p < HP_COUNT; p++) {
			if (get_state(VC_HOME_FILES[p]) != VC_WORKED)
				continue;
			if (a == DO_KEEP) {
				ok &= set_state(VC_HOME_FILES[p], VC_KEEP);
				continue;
			}
			if (p == HP_ICONS)
				ui.on[VC_ICONS] = 0;
			else if (p == HP_BAR)
				ui.on[VC_BAR] = 0;
			else if (p == HP_BATTERY)
				ui.on[VC_BATTERY] = 0;
			else if (p == HP_CORNER)
				ui.choice[0] = CHOICE_SONY;
			else
				dropped_page = 1;
		}
		if (a == DO_DROP) {
			save();
			/* Settings itself keeps its colour; its page stays off, as after a freeze. */
			if (dropped_page)
				ok &= set_state(VC_HOME_FILES[HP_PAGE], VC_FROZE) && write_choices();
			say(ok, ok ? "Turned off. They are Sony's again after a restart." : "Couldn't save that. Restart the Vita and try again.");
		} else if (!ok) {
			say(0, "Couldn't save that. Check there is free space, then close this app and open it again.");
		} else if (!write_choices()) { /* so that the plugin looks again */
			say(0, "Couldn't save that. Check there is free space, then close this app and open it again.");
		} else if (list_parts(ui.asked, sizeof(ui.asked), "T0")) {
			char text[260];
			snprintf(text, sizeof(text), "Kept. Still being tried: %s. Go back to the home screen for a minute, then open this app again.", ui.asked);
			next_page();
			say(1, text);
		} else {
			say(1, next_page() || get_state(VC_HOME_FILES[HP_PAGE]) == VC_TRY
			           ? "Kept. " OPEN_PAGE
			           : "Kept. They come back each time you run your hack. If one ever freezes the home screen, just restart.");
		}
	}
}

/* "key=value" on a line of its own */
static int choice_from(const char *cfg, const char *key) {
	size_t n = strlen(key);
	for (const char *s = cfg; s; s = strchr(s, '\n')) {
		s += *s == '\n';
		if (strncmp(s, key, n) || s[n] != '=')
			continue;
		const char *v = s + n + 1;
		size_t len = strcspn(v, "\r\n");
		if (len == 4 && !strncmp(v, "ours", 4))
			return CHOICE_OURS;
		for (int i = 0; i < ui.files; i++)
			if (strlen(ui.file[i]) == len && !strncmp(ui.file[i], v, len))
				return CHOICE_FILE + i;
		return CHOICE_SONY;
	}
	return CHOICE_SONY;
}

static void hello(void) {
	int len = 0;
	char names[120], text[300];
	ui.installed = plugin_on();
	say(0, "Choose what to change with L and R, then a colour or picture, then press X to save. SELECT picks a whole pink set. "
	       "Pictures of your own: save them in the Vita's browser, or copy them to ux0:data/VitaColours.");
	sceIoMkdir("ux0:data", 0777);
	sceIoMkdir(OWN_DIR, 0777);
	find_pictures(OWN_DIR, 0);
	find_pictures("ux0:picture", 0);
	char *cfg = read_all(VC_CONFIG, &len);
	if (cfg) {
		for (int i = 0; i < VC_PARTS; i++)
			ui.on[i] = vc_colour(cfg, i, &ui.colour[i]);
		ui.choice[0] = choice_from(cfg, "corner");
		ui.choice[1] = choice_from(cfg, "guide");
		show_picture(0);
		show_picture(1);
	}
	free(cfg);
	char *g = read_all(VC_GUARD, &len), boot = get_state(VC_BOOT);
	if (!ui.installed) {
		;
	} else if (list_parts(ui.asked, sizeof(ui.asked), "W")) {
		ui.mode = ASK;
		if (list_parts(names, sizeof(names), "F")) {
			snprintf(text, sizeof(text), "%s didn't come through and is off. Press START later and send Claude a photo of the log.", names);
			say(0, text);
		} else
			say(1, "The home screen came through.");
	} else if (list_parts(names, sizeof(names), "F")) {
		snprintf(text, sizeof(text), "Off, because it didn't work out: %s. Press START and send Claude a photo of the log. X saves, and tries "
		         "anything else that is still new.", names);
		say(0, text);
	} else if (boot >= '0' + VC_BOOT_LIMIT) {
		say(0, "The home screen didn't get through its first half minute twice, so everything on it is off. Press START for the log. Saving tries again.");
	} else if (next_page() || (get_state(VC_HOME_FILES[HP_PAGE]) == VC_TRY && get_state(VC_HOME_FILES[HP_COPY]) == VC_KEEP)) {
		say(1, OPEN_PAGE);
	} else if (list_parts(names, sizeof(names), "T0P") || get_state(VC_HOME_FILES[HP_COPY]) == VC_TRY || get_state(VC_HOME_FILES[HP_COPY]) == VC_OFF) {
		say(0, "Some parts are still being tried. Go back to the home screen for a minute, then open this app again. If you haven't "
		       "restarted the Vita and run your hack since saving, do that first.");
	} else if (g && g[0] >= '0' + VC_GUARD_LIMIT) {
		say(0, "Settings closed early several times, so the colour switched itself off. Press START for the log. Saving tries again.");
	}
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
