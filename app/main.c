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

#define OWN_DIR "ux0:data/VitaColours" /* where someone can put pictures of their own; the report goes there too */
#define REPORT_COPY OWN_DIR "/log.txt" /* in a folder, as VitaShell lists those before files */
#define REPORT_SPARE VC_DIR "/report.txt"
#define REPORT_OLD "ux0:data/VitaColours_report.txt" /* until 0.5 */

unsigned int _newlib_heap_size_user = 192 * 1024 * 1024; /* a big photo, opened, takes 64 and as much again while opening */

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

/* Whether the plugin on the card is the one that came with this app. */
static int plugin_same(void) {
	int len = 0, there_len = 0;
	char *ours = read_all("app0:vitacolours.suprx", &len), *there = read_all(VC_PLUGIN, &there_len);
	int same = ours && there && there_len == len && !memcmp(there, ours, (size_t)len);
	free(ours);
	free(there);
	return same;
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

/* The picture chosen for the guide, side by side pixels; NULL if it can't be used. */
static unsigned char *chosen(int *w, int *h) {
	int len = 0, c = ui.choice;
	if (c >= CHOICE_FILE + ui.files)
		return NULL;
	char *file = read_upto(c == CHOICE_OURS ? "app0:kitty.png" : ui.file[c - CHOICE_FILE], &len, 24 * 1024 * 1024);
	unsigned char *px = file ? picture_open((unsigned char *)file, len, w, h) : NULL;
	free(file);
	return px;
}

static void show_picture(void) {
	int w, h;
	ui.bad = 0;
	memset(ui.thumb, 0, sizeof(ui.thumb));
	if (ui.choice == CHOICE_SONY)
		return;
	unsigned char *px = chosen(&w, &h);
	if (px)
		picture_fit(ui.thumb, THUMB, 0, 0, THUMB, THUMB, px, w, h);
	else
		ui.bad = 1;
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
	/* The home screen doesn't load files of more than 420 KB on a page. */
	int ok = png && len < 420 * 1024 && write_all(path, (char *)png, len);
	note("%s: %s, %d bytes\n", name, ok ? "made" : "NOT made", png ? len : 0);
	free(png);
	return ok;
}

/* Copies Sony's pictures. 1 if they are there. If the app isn't allowed to read them, the
 * home screen's half does it after the next start. */
static int copy_sony(void) {
	static const char *const FROM[] = {"ur0:appmeta/NPXS10015/livearea/contents", "vs0:app/NPXS10015/sce_sys/livearea/contents"};
	int copied = 0, failed = 0;
	if (exists(VC_SONY_DONE))
		return 1;
	sceIoMkdir(VC_SONY, 0777);
	for (int i = 0; i < 2; i++) {
		SceIoDirent e;
		SceUID d = sceIoDopen(FROM[i]);
		for (int n = 0; n < 60 && d >= 0; n++) {
			char path[400];
			int len = 0;
			memset(&e, 0, sizeof(e));
			if (sceIoDread(d, &e) <= 0)
				break;
			if (!ends_with(e.d_name, ".png"))
				continue;
			snprintf(path, sizeof(path), "%s/%s", FROM[i], e.d_name);
			char *png = read_upto(path, &len, 4 * 1024 * 1024);
			snprintf(path, sizeof(path), "%s/%s", VC_SONY, e.d_name);
			if (png && write_all(path, png, len))
				copied++;
			else
				failed++;
			free(png);
		}
		if (d >= 0)
			sceIoDclose(d);
	}
	note("Sony's pictures: %d copied, %d not\n", copied, failed);
	return copied && !failed && write_all(VC_SONY_DONE, "1", 1);
}

static int page_wanted(void) { return ui.on[VC_SETTINGS] || ui.choice != CHOICE_SONY; }

/* From the home screen's copies of Sony's pictures, ours. 1 if all went well. */
static int make_page(void) {
	int colour = ui.on[VC_SETTINGS], swap = ui.choice != CHOICE_SONY, ok = 1, found = 0, gw = 0, gh = 0, len;
	uint32_t rgb = ui.colour[VC_SETTINGS];
	SceIoDirent e;
	empty_folder(VC_LIVE);
	unsigned char *guide = swap ? chosen(&gw, &gh) : NULL;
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

/* The battery, as plain pixels for the plugin. */
static int make_battery(void) {
	const int cell = VC_CELL_W * VC_CELL_H * 4;
	int len = 0;
	if (!ui.on[VC_BATTERY]) {
		sceIoRemove(VC_CELLS);
		return 1;
	}
	unsigned char *px = malloc((size_t)(cell * VC_CELL_N));
	if (!px)
		return 0;
	for (int i = 0; i < VC_CELL_N; i++)
		picture_battery(px + i * cell, ui.colour[VC_BATTERY], i);
	/* Left alone if it's the same, as the home screen makes new ones from a new file. */
	char *old = read_all(VC_CELLS, &len);
	int ok = (old && len == cell * VC_CELL_N && !memcmp(old, px, (size_t)len)) || write_all(VC_CELLS, (char *)px, cell * VC_CELL_N);
	free(old);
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

/* Before a save an older version's files may be the only ones. */
static const char *const OLD_FILES[2][HP_COUNT] = VC_OLD_FILES;
static char part_state(int p) {
	char c = get_state(VC_HOME_FILES[p]);
	c = c ? c : get_state(OLD_FILES[0][p]);
	return c ? c : get_state(OLD_FILES[1][p]);
}

/* Takes away what older versions left. 1 if all of it is gone. */
static int remove_old(void) {
	static const char *const FILES[] = {VC_OLD_STATE, VC_OLD_CORNER, VC_OLD_CORNER_PICTURE,
	                                    VC_DIR "/guard_home", VC_DIR "/guard_page"};
	int left = 0;
	for (unsigned i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++)
		left |= !set_state(FILES[i], 0);
	for (int p = 0; p < HP_COUNT; p++)
		left |= !set_state(OLD_FILES[0][p], 0) | !set_state(OLD_FILES[1][p], 0);
	return !left;
}

/* What to show for a part; copying is nobody's business. */
static const char *const HOME_NAMES[HP_COUNT] = {"Clock & icons", "Top bar", "Battery", NULL, "Settings' page"};

static int part_wanted(int p) {
	return p == HP_ICONS ? ui.on[VC_ICONS] : p == HP_BAR ? ui.on[VC_BAR] : p == HP_BATTERY ? ui.on[VC_BATTERY] : page_wanted();
}

/* Which wanted parts are in one of these states: "Battery, Top bar". The number of them. */
static int list_parts(char *to, size_t size, const char *states) {
	int n = 0;
	to[0] = 0;
	for (int p = 0; p < HP_COUNT; p++) {
		char c = get_state(VC_HOME_FILES[p]);
		if (!c || !strchr(states, c) || !HOME_NAMES[p] || !part_wanted(p))
			continue;
		size_t at = strlen(to);
		snprintf(to + at, size - at, "%s%s", n++ ? ", " : "", HOME_NAMES[p]);
	}
	return n;
}

/* The state each part goes on with. retry: this version of the plugin is new here. */
static int set_parts(int retry) {
	int copied = exists(VC_SONY_DONE), ok = 1;
	for (int p = 0; p < HP_COUNT; p++) {
		char c = part_state(p), next = VC_TRY;
		if (p == HP_ICONS && !c && (c = get_state(VC_OLD_STATE)) != VC_KEEP)
			c = 0;
		if (!part_wanted(p) || (p == HP_PAGE && !copied)) /* off and on again is no reason to try once more */
			next = c == VC_FROZE && !retry ? c : 0;
		else if (c == VC_KEEP || c == VC_WORKED || ((c == VC_FROZE || c == VC_OFF) && !retry)) /* OFF: being tried right now */
			next = c;
		if (p == HP_COPY && next)
			next = copied ? VC_KEEP : next == VC_KEEP ? VC_TRY : next;
		ok &= set_state(VC_HOME_FILES[p], next);
	}
	if (ok)
		remove_old();
	sceIoRemove(VC_BOOT);
	return ok;
}

/* ---- the buttons ---- */

#define OPEN_PAGE "Now Settings' page: go to the home screen. If that page is open there, peel it away. Tap the Settings bubble, " \
                  "leave its page open for 20 seconds, then come back here."

static int write_choices(void) {
	char b[700] = "";
	size_t at = 0;
	for (int i = 0; i < VC_PARTS; i++)
		if (ui.on[i])
			at += (size_t)snprintf(b + at, sizeof(b) - at, "%s=%06X\n", VC_NAMES[i], (unsigned)ui.colour[i]);
	if (ui.choice != CHOICE_SONY)
		at += (size_t)snprintf(b + at, sizeof(b) - at, "guide=%s\n", ui.choice == CHOICE_OURS ? "ours" : ui.file[ui.choice - CHOICE_FILE]);
	/* never the same twice, so the plugin sees that something was saved */
	at += (size_t)snprintf(b + at, sizeof(b) - at, "saved=%llu\n", (unsigned long long)sceKernelGetProcessTimeWide());
	return write_all(VC_CONFIG, b, (int)at);
}

static void save(void) {
	int len = 0;
	if (ui.bad) {
		say(0, "The guide icon picture you chose can't be used: it is damaged, or more than 4096 pixels wide or high. Pick another one first. "
		       "Nothing was changed.");
		return;
	}
	sceIoMkdir("ur0:data", 0777);
	sceIoMkdir(VC_DIR, 0777);
	notes[0] = 0;
	int same = plugin_same();
	char *ours = read_all("app0:vitacolours.suprx", &len);
	int ok = same || (ours && write_all(VC_PLUGIN, ours, len));
	free(ours);
	if (!ok) {
		say(0, "Couldn't copy the plugin. Check there is free space, and that \"Enable Unsafe Homebrew\" is on in HENkaku Settings.");
		return;
	}
	int bar = make_battery(), page = 1;
	if (!page_wanted())
		empty_folder(VC_LIVE);
	else if (copy_sony())
		page = make_page();
	/* settings.cfg last: that is what the plugin watches. */
	if (!set_parts(!same) || !write_choices()) {
		say(0, "Couldn't save your choices. Check there is free space.");
		return;
	}
	sceIoRemove(VC_GUARD); /* a fresh try */
	int home = ui.on[VC_ICONS] || ui.on[VC_BAR] || ui.on[VC_BATTERY] || page_wanted();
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
	else if (get_state(VC_HOME_FILES[HP_PAGE]) == VC_TRY)
		say(1, "Saved. " OPEN_PAGE);
	else
		say(1, "Saved. The top bar changes in a few seconds, and new parts are tried within a minute: stay on the home screen. For Settings, close it and its page (peel it away) "
		       "and open it again. If something stays the same, restart the Vita and run your hack.");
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
	left |= !remove_old();
	/* Folders of the app's own: only copies in them. */
	empty_folder(VC_LIVE);
	sceIoRmdir(VC_LIVE);
	empty_folder(VC_SONY);
	sceIoRmdir(VC_SONY);
	static const char *const FILES[] = {VC_CONFIG, VC_PLUGIN, VC_CELLS, VC_GUARD, VC_BOOT};
	for (unsigned i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++) {
		sceIoRemove(FILES[i]);
		left |= exists(FILES[i]);
	}
	for (int i = 0; i < VC_PARTS; i++)
		ui.on[i] = 0;
	ui.choice = CHOICE_SONY;
	ui.installed = plugin_on();
	taiReloadConfig();
	if (left)
		say(0, "The plugin is off the list, but a file couldn't be deleted. That is harmless. Restart the Vita to finish.");
	else
		say(1, "Everything is back to normal. Restart the Vita to finish. You can then delete this app.");
}

/* The newest crash file the Vita itself has left, if any: that says most about a crash. */
static void find_crash(char *to, size_t size) {
	SceUID d = sceIoDopen("ux0:data");
	SceIoDirent e;
	char newest[64] = "";
	int n = 0;
	SceDateTime t, best;
	memset(&best, 0, sizeof(best));
	for (int i = 0; d >= 0 && i < 2000; i++) {
		memset(&e, 0, sizeof(e));
		if (sceIoDread(d, &e) <= 0)
			break;
		if (strncmp(e.d_name, "psp2core-", 9))
			continue;
		n++;
		t = e.d_stat.st_mtime;
#define WHEN(t) (((((uint64_t)(t).year * 13 + (t).month) * 32 + (t).day) * 24 + (t).hour) * 3600 + (t).minute * 60u + (t).second)
		if (!newest[0] || WHEN(t) > WHEN(best)) {
			best = t;
			snprintf(newest, sizeof(newest), "%.63s", e.d_name);
		}
	}
	if (d >= 0)
		sceIoDclose(d);
	if (n)
		snprintf(to, size, "crash files in ux0:data: %d, last %04d-%02d-%02d %02d:%02d %.30s\n", n, best.year, best.month, best.day, best.hour, best.minute, newest);
	else
		snprintf(to, size, "crash files in ux0:data: none\n");
}

/* The other plugins in the home screen, by file name: they share its memory. */
static void list_plugins(char *to, size_t size) {
	int len = 0, in = 0;
	char *t = read_all(config_path(), &len);
	size_t at = (size_t)snprintf(to, size, "main:");
	for (char *s = t ? strtok(t, "\r\n") : NULL; s; s = strtok(NULL, "\r\n")) {
		s += strspn(s, " \t");
		if (*s == '*')
			in = !strncmp(s + 1, "main", 4) || !strncmp(s + 1, "ALL", 3) || !strncmp(s + 1, "NPXS19999", 9);
		else if (in && *s && *s != '#' && at < size) {
			char *name = strrchr(s, '/'), *dot = strrchr(s, '.');
			if (dot)
				*dot = 0;
			at += (size_t)snprintf(to + at, size - at, " %.30s", name ? name + 1 : s);
		}
	}
	free(t);
	size_t n = strlen(to);
	if (n + 1 < size)
		strcpy(to + n, "\n");
	else
		to[size - 2] = '\n';
}

/* The last whole lines of s that fit in most letters. */
static const char *tail(const char *s, size_t most) {
	size_t n = strlen(s);
	if (n <= most)
		return s;
	const char *t = s + n - most, *line = strchr(t, '\n');
	return line && line[1] ? line + 1 : t;
}

/* Everything, as a file and to read, and the ends of the logs as a code for one photo. */
static void report(void) {
	static const char *const LOGS[] = {VC_LOG_HOME, VC_LOG_BEFORE, VC_LOG};
	static const char *const TITLES[] = {"home screen", "home screen, the start before", "Settings"};
	static const size_t SHARE[] = {270, 190, 80};
	static char brief[CODE_TEXT + 1];
	char states[HP_COUNT + 1] = "", boot = get_state(VC_BOOT), crash[180], plugins[220];
	for (int p = 0; p < HP_COUNT; p++) {
		char c = part_state(p);
		states[p] = c ? c : '-';
	}
	find_crash(crash, sizeof(crash));
	list_plugins(plugins, sizeof(plugins));
	size_t short_at = (size_t)snprintf(brief, sizeof(brief), "VC " VC_VERSION " %s boot %c plugin %s\n%s%.150s\n", states, boot ? boot : '-',
	                                   plugin_same() ? "same" : ui.installed ? "OLD" : "off", crash, plugins);
	size_t at = (size_t)snprintf(ui.report, sizeof(ui.report), "Vita Colours " VC_VERSION ", parts %s, start %c\n%s%s%s", states, boot ? boot : '-', crash, plugins, notes);
	for (int i = 0; i < 3; i++) {
		int len = 0;
		char *t = read_all(LOGS[i], &len);
		/* A power cut can leave zero bytes: they would end the text early. */
		for (int k = 0; t && k < len; k++)
			if (t[k] != '\n' && (t[k] < 32 || t[k] > 126))
				t[k] = '?';
		if (short_at < sizeof(brief))
			short_at += (size_t)snprintf(brief + short_at, sizeof(brief) - short_at, "== %s\n%s", i == 0 ? "home" : i == 1 ? "before" : "settings",
			                             t ? tail(t, SHARE[i]) : "-\n");
		if (at < sizeof(ui.report))
			at += (size_t)snprintf(ui.report + at, sizeof(ui.report) - at, "== %s\n%s", TITLES[i],
			                       t ? t : "nothing yet\n");
		free(t);
	}
	ui_code(&ui, brief);
	sceIoMkdir("ux0:data", 0777);
	sceIoMkdir(OWN_DIR, 0777);
	sceIoMkdir("ur0:data", 0777);
	sceIoMkdir(VC_DIR, 0777);
	const char *path = REPORT_COPY;
	int ok = write_all(path, ui.report, (int)strlen(ui.report));
	if (!ok)
		ok = write_all(path = REPORT_SPARE, ui.report, (int)strlen(ui.report));
	sceIoSync(ok && path[1] == 'r' ? "ur0:" : "ux0:", 0); /* before a crash can lose it */
	if (ok)
		sceIoRemove(REPORT_OLD);
	snprintf(ui.saved_to, sizeof(ui.saved_to), "%s", ok ? path : "It couldn't be saved. Is the card full?");
}

/* The home screen has copied Sony's pictures since the last save: make ours and have them tried. */
static int next_page(void) {
	if (!ui.installed || !plugin_same() || !page_wanted() || !exists(VC_SONY_DONE) || get_state(VC_HOME_FILES[HP_PAGE]) || ui.bad)
		return 0;
	notes[0] = 0;
	if (!make_page())
		note("not every picture could be made\n");
	return set_state(VC_HOME_FILES[HP_PAGE], VC_TRY) && set_state(VC_HOME_FILES[HP_COPY], VC_KEEP) && write_choices();
}

/* Whether this version has started in the home screen: after an update only since the restart. */
static int running(void) {
	int len = 0;
	char *t = read_all(VC_LOG_HOME, &len);
	int is = t && strstr(t, "Vita Colours " VC_VERSION " in the home");
	free(t);
	return is;
}

static void act(Action a) {
	if (a == DO_SAVE) {
		save();
	} else if (a == DO_RESTORE) {
		restore();
	} else if (a == DO_REPORT) {
		report();
	} else if (a == DO_PICTURE || a == DO_LOOK) {
		show_picture();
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
			else
				dropped_page = 1;
		}
		if (a == DO_DROP) {
			save();
			/* Settings itself keeps its colour; its page stays off, as after a freeze. */
			if (dropped_page && !(set_state(VC_HOME_FILES[HP_PAGE], VC_FROZE) && write_choices()))
				say(0, "Couldn't save that. Restart the Vita and try again.");
			if (ui.good)
				say(1, "Turned off. They are Sony's again after a restart.");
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
			say(1, next_page() || get_state(VC_HOME_FILES[HP_PAGE]) == VC_TRY ? "Kept. " OPEN_PAGE : "Kept. They come back each time you run your hack. If one ever freezes the home screen, just restart.");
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
		ui.choice = choice_from(cfg, "guide");
		show_picture();
	}
	free(cfg);
	char *g = read_all(VC_GUARD, &len), boot = get_state(VC_BOOT);
	if (!ui.installed) {
		;
	} else if (!plugin_same()) {
		say(0, "This is another version than the one that is running. Press X to save once. Then turn the Vita fully off, turn it on and run your hack.");
	} else if (list_parts(ui.asked, sizeof(ui.asked), "W")) {
		ui.mode = ASK;
		if (list_parts(names, sizeof(names), "F")) {
			snprintf(text, sizeof(text), "%s didn't come through and is off. Press START later and send Claude a photo of the log.", names);
			say(0, text);
		} else
			say(1, "The home screen came through.");
	} else if (list_parts(names, sizeof(names), "F")) {
		snprintf(text, sizeof(text), "Off: %s. The Vita froze, or was turned off, while that was being tried. Press START and send Claude a photo of the log. "
		         "To try it once more, use Undo all and set it up again.", names);
		say(0, text);
	} else if (boot >= '0' + VC_BOOT_LIMIT) {
		say(0, "The home screen didn't get through its first half minute twice, so everything on it is off. Press START for the log. Saving tries again.");
	} else if (running() && (next_page() || (get_state(VC_HOME_FILES[HP_PAGE]) == VC_TRY && !list_parts(names, sizeof(names), "0")))) {
		say(1, OPEN_PAGE);
	} else if (list_parts(names, sizeof(names), "T0P") || get_state(VC_HOME_FILES[HP_COPY]) == VC_TRY || get_state(VC_HOME_FILES[HP_COPY]) == VC_OFF) {
		say(0, "Some parts are still being tried. Go back to the home screen for a minute, then open this app again. If you haven't "
		       "restarted the Vita and run your hack since saving, do that first.");
	} else if (g && g[0] >= '0' + VC_GUARD_LIMIT) {
		say(0, "Settings closed early several times, so the colour switched itself off. Press START for the log. Saving tries again.");
	}
	free(g);
	report(); /* so the file is there without asking for it */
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
