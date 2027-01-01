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
#include <psp2/power.h>
#include <psp2/touch.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <taihen.h>

#include "../shared.h"
#include "draw.h"
#include "picture.h"
#include "taiconfig.h"
#include "gpu.h"
#include "ui.h"

int taiReloadConfig(void); /* in the library, but not in its header */

#define FIRST_BACKUP VC_DIR "/config_backup.txt"

#define OWN_DIR "ux0:data/VitaColours" /* where someone can put pictures of their own; the report goes there too */
#define REPORT_COPY OWN_DIR "/log.txt" /* in a folder, as VitaShell lists those before files */
#define THUMBS OWN_DIR "/thumbs" /* the pictures, small, so that they needn't be opened again: some 10 KB each */
#define LISTS VC_DIR "/pictures.cfg" /* favourites and the last ones used */
#define FOUND_MOST (PICTURES - 60) /* leaves room for the saved, kept, favourite and last used ones that are no longer among them */
#define KEPT VC_DIR "/kept" /* a copy of each picture that was saved, in case the photo goes */
#define REPORT_SPARE VC_DIR "/report.txt"

unsigned int _newlib_heap_size_user = 192 * 1024 * 1024; /* a big photo, opened, takes 64 and as much again while opening */

static Ui ui;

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
	char *back = read_upto(path, &back_len, len + 1);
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

static struct Found { char path[160]; uint64_t when; uint32_t size; } found[PICTURES];

static uint64_t when_of(const SceDateTime *t) {
	return (((((uint64_t)t->year * 13 + t->month) * 32 + t->day) * 24 + t->hour) * 3600 + t->minute * 60u + t->second);
}

/* If there are too many, the newest ones are kept. */
static void find_pictures(const char *dir, int depth) {
	static int oldest;
	SceUID d = sceIoDopen(dir);
	SceIoDirent e;
	if (d < 0)
		return;
	for (int n = 0; n < 10000; n++) {
		char path[320];
		memset(&e, 0, sizeof(e));
		if (sceIoDread(d, &e) <= 0)
			break;
		if (e.d_name[0] == '.')
			continue;
		if (snprintf(path, sizeof(path), "%s/%s", dir, e.d_name) >= (int)sizeof(found[0].path))
			continue;
		if (SCE_S_ISDIR(e.d_stat.st_mode)) {
			if (depth < 3)
				find_pictures(path, depth + 1);
		} else if (ends_with(path, ".png") || ends_with(path, ".jpg") || ends_with(path, ".jpeg")) {
			uint64_t when = when_of(&e.d_stat.st_mtime);
			struct Found *f = &found[ui.files];
			if (ui.files == FOUND_MOST) {
				for (int i = 0; i < FOUND_MOST; i++)
					oldest = found[i].when < found[oldest].when ? i : oldest;
				f = &found[oldest];
				if (f->when >= when)
					continue;
			} else
				ui.files++;
			strcpy(f->path, path);
			f->when = when;
			f->size = (uint32_t)e.d_stat.st_size;
		}
	}
	sceIoDclose(d);
}

static int newer(const void *a, const void *b) {
	const struct Found *x = a, *y = b;
	return x->when != y->when ? (x->when < y->when ? 1 : -1) : strcmp(y->path, x->path);
}

static void list_pictures(void) {
	find_pictures(OWN_DIR, 0);
	find_pictures("ux0:picture", 0);
	qsort(found, (size_t)ui.files, sizeof(found[0]), newer);
	for (int i = 0; i < ui.files; i++)
		strcpy(ui.file[i], found[i].path);
}

/* Where our copy of a picture is, by the name of the original. */
static void kept_path(const char *file, char *to, size_t size) {
	uint64_t h = 14695981039346656037ull;
	for (const char *s = file; *s; s++)
		h = (h ^ (unsigned char)*s) * 1099511628211ull;
	snprintf(to, size, KEPT "/%08x%08x.png", (unsigned)(h >> 32), (unsigned)h);
}

/* A picture for the guide, side by side pixels; NULL if it can't be used. */
static unsigned char *open_choice(int c, int *w, int *h) {
	int len = 0;
	if (c < CHOICE_OURS || c >= CHOICE_FILE + ui.files)
		return NULL;
	char ours[32] = "";
	if (c < CHOICE_FILE)
		snprintf(ours, sizeof(ours), "app0:%s.png", OUR_NAMES[c - CHOICE_OURS]);
	char *file = read_upto(c < CHOICE_FILE ? ours : ui.file[c - CHOICE_FILE], &len, 24 * 1024 * 1024);
	unsigned char *px = file ? picture_open((unsigned char *)file, len, w, h) : NULL;
	free(file);
	if (!px && c >= CHOICE_FILE) { /* moved, deleted or damaged: our copy of it */
		char path[80];
		kept_path(ui.file[c - CHOICE_FILE], path, sizeof(path));
		file = read_upto(path, &len, 4 * 1024 * 1024);
		px = file ? picture_read((unsigned char *)file, len, w, h) : NULL;
		free(file);
	}
	return px;
}

/* Puts a copy by, small enough to take little room and large enough for the page. */
static void keep_copy(int c, const unsigned char *px, int w, int h) {
	if (c < CHOICE_FILE || !px)
		return;
	int most = w > h ? w : h, nw = w, nh = h, len = 0;
	if (most > 512) {
		nw = w * 512 / most > 0 ? w * 512 / most : 1;
		nh = h * 512 / most > 0 ? h * 512 / most : 1;
	}
	unsigned char *small = calloc((size_t)(nw * nh), 4);
	if (!small)
		return;
	picture_fit(small, nw, 0, 0, nw, nh, px, w, h);
	unsigned char *png = picture_png(small, nw, nh, &len);
	char path[80];
	kept_path(ui.file[c - CHOICE_FILE], path, sizeof(path));
	sceIoMkdir("ur0:data", 0777);
	sceIoMkdir(VC_DIR, 0777);
	sceIoMkdir(KEPT, 0777);
	if (png && !write_all(path, (char *)png, len))
		sceIoRemove(path);
	free(png);
	free(small);
}

/* Another name if the picture is changed. */
static void thumb_path(int c, char *to, size_t size) {
	uint64_t h = 14695981039346656037ull;
	const struct Found *f = &found[c - CHOICE_FILE];
	for (const char *s = f->path; *s; s++)
		h = (h ^ (unsigned char)*s) * 1099511628211ull;
	h = (h ^ f->when) * 1099511628211ull;
	h = (h ^ f->size) * 1099511628211ull;
	snprintf(to, size, THUMBS "/%08x%08x.thumb", (unsigned)(h >> 32), (unsigned)h); /* not .png: it is no picture to choose */
}

/* Only so many are kept in memory. */
static void forget_one(int added) {
	static int held[160], n;
	if (n < (int)(sizeof(held) / sizeof(held[0]))) {
		held[n++] = added;
		return;
	}
	for (int i = 0; i < n; i++)
		if (!ui_shows(&ui, held[i])) {
			free(ui.thumb[held[i]]);
			ui.thumb[held[i]] = NULL;
			memmove(held + i, held + i + 1, (size_t)(n - i - 1) * sizeof(held[0]));
			held[n - 1] = added;
			return;
		}
}

/* Reads a picture's small copy, or makes one. In a thread of its own, as a large picture takes a second. */
static uint32_t *small_picture(int c) {
	char path[80];
	int w, h, len = 0;
	if (c >= CHOICE_FILE) {
		thumb_path(c, path, sizeof(path));
		char *kept = read_all(path, &len);
		unsigned char *px = kept ? picture_read((unsigned char *)kept, len, &w, &h) : NULL;
		free(kept);
		if (px && w == THUMB && h == THUMB)
			return (uint32_t *)(void *)px;
		free(px);
	}
	unsigned char *px = open_choice(c, &w, &h);
	uint32_t *small = px ? calloc(THUMB * THUMB, 4) : NULL;
	if (small)
		picture_fit((unsigned char *)small, THUMB, 0, 0, THUMB, THUMB, px, w, h);
	free(px);
	if (!small || c < CHOICE_FILE)
		return small;
	unsigned char *png = picture_png((unsigned char *)small, THUMB, THUMB, &len);
	if (png && !write_all(path, (char *)png, len))
		sceIoRemove(path);
	free(png);
	return small;
}

static struct { SceUID go, done; int choice, busy; uint32_t *px; } maker;

static int make_small(SceSize n, void *p) {
	(void)n, (void)p;
	for (;;) {
		sceKernelWaitSema(maker.go, 1, NULL);
		maker.px = small_picture(maker.choice);
		sceKernelSignalSema(maker.done, 1);
	}
	return 0;
}

static void start_maker(void) {
	maker.go = sceKernelCreateSema("go", 0, 0, 1, NULL);
	maker.done = sceKernelCreateSema("done", 0, 0, 1, NULL);
	SceUID t = sceKernelCreateThread("pictures", make_small, 0x10000110, 256 * 1024, 0, 0, NULL);
	if (maker.go < 0 || maker.done < 0 || t < 0 || sceKernelStartThread(t, 0, NULL) < 0)
		maker.busy = -1;
}

static void got_thumb(int c, uint32_t *px) {
	ui.thumb[c] = px;
	ui.broken[c] = !px;
	if (px && c >= CHOICE_FILE)
		forget_one(c);
}

/* Takes what is finished and asks for what is wanted next; whether there is something new. */
static int fetch_thumbs(void) {
	int c, news = 0;
	if (maker.busy > 0 && sceKernelPollSema(maker.done, 1) >= 0) {
		maker.busy = 0;
		got_thumb(maker.choice, maker.px);
		news = 1;
	}
	if (maker.busy > 0 || (c = ui_wants(&ui)) < 0)
		return news;
	if (maker.busy < 0) { /* no thread: here, then */
		got_thumb(c, small_picture(c));
		return 1;
	}
	maker.choice = c;
	maker.busy = 1;
	sceKernelSignalSema(maker.go, 1);
	return news;
}

/* Nothing else may be at the pictures while they are saved. */
static void rest_maker(void) {
	if (maker.busy <= 0)
		return;
	sceKernelWaitSema(maker.done, 1, NULL);
	maker.busy = 0;
	got_thumb(maker.choice, maker.px);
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
static int make_page(const unsigned char *guide, int gw, int gh) {
	int colour = ui.on[VC_SETTINGS], ok = 1, found = 0, len;
	uint32_t rgb = ui.colour[VC_SETTINGS];
	SceIoDirent e;
	empty_folder(VC_LIVE);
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
				int bw = w > h * 3 / 2 ? h : w, bh = h;
				/* Ours have no empty edge of their own: at full size they are too big here. Theirs are as they made them. */
				int ix = ui.choice < CHOICE_FILE ? bw * 15 / 100 : 0, iy = ui.choice < CHOICE_FILE ? bh * 15 / 100 : 0;
				picture_fit(px, w, ix, iy, bw - 2 * ix, bh - 2 * iy, guide, gw, gh);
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

/* What to show for a part; copying is nobody's business. */
static const char *const HOME_NAMES[HP_COUNT] = {"Clock", "Top bar", "Battery", NULL, "Settings page"};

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
		char c = get_state(VC_HOME_FILES[p]), next = VC_TRY;
		if (!part_wanted(p) || (p == HP_PAGE && !copied)) /* off and on again is no reason to try once more */
			next = c == VC_FROZE && !retry ? c : 0;
		else if (c == VC_KEEP || c == VC_WORKED || ((c == VC_FROZE || c == VC_OFF) && !retry)) /* OFF: being tried right now */
			next = c;
		if (p == HP_COPY && next)
			next = copied ? VC_KEEP : next == VC_KEEP ? VC_TRY : next;
		ok &= set_state(VC_HOME_FILES[p], next);
	}
	sceIoRemove(VC_BOOT);
	return ok;
}

/* ---- the buttons ---- */

static int named(const char *v, size_t len);
/* How a picture is written down: one of ours by its name, one of theirs by its file. */
static const char *picture_name(int c) { return c < CHOICE_FILE ? OUR_NAMES[c - CHOICE_OURS] : ui.file[c - CHOICE_FILE]; }
static int find_file(const char *v, size_t len);
static void keep_copies(void);

static int write_lists(void) {
	static char b[PICTURES * 170 + MINE * 220];
	size_t at = (size_t)snprintf(b, sizeof(b), "order=%s\n", ui.oldest_first ? "oldest" : "newest");
	for (int i = ui.recents - 1; i >= 0; i--)
		at += (size_t)snprintf(b + at, sizeof(b) - at, "used=%s\n", ui.file[ui.recent[i] - CHOICE_FILE]);
	for (int i = 0; i < ui.files; i++)
		if (ui.favourite[i])
			at += (size_t)snprintf(b + at, sizeof(b) - at, "favourite=%s\n", ui.file[i]);
	for (int i = 0; i < ui.mines; i++) {
		const Look *l = &ui.mine[i].look;
		int on = 0, c = ui.mine[i].choice;
		for (int p = 0; p < VC_PARTS; p++)
			on |= l->on[p] << p;
		at += (size_t)snprintf(b + at, sizeof(b) - at, "theme=%X %06X %06X %06X %06X %s\n", on, (unsigned)l->colour[0],
			(unsigned)l->colour[1], (unsigned)l->colour[2], (unsigned)l->colour[3],
			c == CHOICE_SONY ? "none" : picture_name(c));
	}
	sceIoMkdir("ur0:data", 0777);
	sceIoMkdir(VC_DIR, 0777);
	return write_all(LISTS, b, (int)at);
}

static void read_lists(void) {
	int len = 0;
	char *t = read_all(LISTS, &len);
	for (char *s = t ? strtok(t, "\n") : NULL; s; s = strtok(NULL, "\n")) {
		char *v = strchr(s, '=');
		if (!v)
			continue;
		*v++ = 0;
		if (!strcmp(s, "order"))
			ui.oldest_first = !strcmp(v, "oldest");
		if (!strcmp(s, "used") || !strcmp(s, "favourite")) {
			int c = find_file(v, strlen(v));
			if (c >= CHOICE_FILE && s[0] == 'u')
				ui_used(&ui, c);
			else if (c >= CHOICE_FILE)
				ui.favourite[c - CHOICE_FILE] = 1;
		}
		unsigned on, rgb[VC_PARTS];
		int from = 0;
		if (!strcmp(s, "theme") && ui.mines < MINE && sscanf(v, "%x %x %x %x %x %n", &on, &rgb[0], &rgb[1], &rgb[2], &rgb[3], &from) == 5 && from) {
			const char *pic = v + from;
			for (int p = 0; p < VC_PARTS; p++) {
				ui.mine[ui.mines].look.on[p] = on >> p & 1;
				ui.mine[ui.mines].look.colour[p] = rgb[p] & 0xFFFFFF;
			}
			ui.mine[ui.mines++].choice = !strcmp(pic, "none") ? CHOICE_SONY : named(pic, strlen(pic));
		}
	}
	free(t);
}

static int write_choices(void) {
	char b[700] = "";
	size_t at = 0;
	for (int i = 0; i < VC_PARTS; i++)
		if (ui.on[i])
			at += (size_t)snprintf(b + at, sizeof(b) - at, "%s=%06X\n", VC_NAMES[i], (unsigned)ui.colour[i]);
	if (ui.choice != CHOICE_SONY)
		at += (size_t)snprintf(b + at, sizeof(b) - at, "guide=%s\n", picture_name(ui.choice));
	/* never the same twice, so the plugin sees that something was saved */
	at += (size_t)snprintf(b + at, sizeof(b) - at, "saved=%llu\n", (unsigned long long)sceKernelGetProcessTimeWide());
	return write_all(VC_CONFIG, b, (int)at);
}

static void save(int retry) {
	int len = 0;
	int home = ui.on[VC_ICONS] || ui.on[VC_BAR] || ui.on[VC_BATTERY] || page_wanted();
	if (!home && !ui.installed) {
		ui_say(&ui, &ALREADY_ORIGINAL, "");
		return;
	}
	/* Their picture first: if it can't be opened, nothing is changed. */
	int gw = 0, gh = 0;
	unsigned char *guide = ui.choice != CHOICE_SONY ? open_choice(ui.choice, &gw, &gh) : NULL;
	if (ui.choice != CHOICE_SONY && !guide) {
		ui_say(&ui, &NO_PICTURE, "");
		return;
	}
	keep_copy(ui.choice, guide, gw, gh);
	sceIoMkdir("ur0:data", 0777);
	sceIoMkdir(VC_DIR, 0777);
	notes[0] = 0;
	int same = plugin_same();
	char *ours = read_all("app0:vitacolours.suprx", &len);
	int ok = same || (ours && write_all(VC_PLUGIN, ours, len));
	free(ours);
	if (!ok) {
		free(guide);
		ui_say(&ui, &NO_PLUGIN, "");
		return;
	}
	int bar = make_battery(), page = 1, copied = 1;
	if (!page_wanted())
		empty_folder(VC_LIVE);
	else if ((copied = copy_sony()))
		page = make_page(guide, gw, gh);
	free(guide);
	/* settings.cfg last: that is what the plugin watches. */
	if (!set_parts(!same || retry) || !write_choices()) {
		ui_say(&ui, &NO_SPACE, "");
		return;
	}
	sceIoRemove(VC_GUARD); /* a fresh try */
	int rc = change_config(home ? taiconfig_add : taiconfig_settings);
	if (rc < 0) {
		ui_say(&ui, &NO_LIST, "");
		return;
	}
	ui.installed = 1;
	ui_used(&ui, ui.choice);
	write_lists();
	ui_saved(&ui);
	/* Every time: the list may have been changed but not read again last time. */
	int reloaded = taiReloadConfig() >= 0;
	if (!page || !bar)
		ui_say(&ui, &SOME_PICTURES, "");
	else if (!home)
		ui_say(&ui, &SAVED_ORIGINAL, "");
	else if (!same || rc > 0 || !reloaded)
		ui_say(&ui, copied ? &SAVED_RESTART : &SAVED_RESTART_OPEN, "");
	else if (get_state(VC_HOME_FILES[HP_PAGE]) == VC_TRY)
		ui_say(&ui, &OPEN_PAGE, "");
	else
		ui_say(&ui, &SAVED_LIVE, "");
}

static void restore(void) {
	/* The list first: a plugin that is listed but gone would be worse. */
	if (change_config(taiconfig_remove) < 0) {
		ui_say(&ui, &NOT_REMOVED, "");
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
	empty_folder(KEPT);
	sceIoRmdir(KEPT);
	empty_folder(THUMBS);
	sceIoRmdir(THUMBS);
	static const char *const FILES[] = {LISTS, VC_CONFIG, VC_PLUGIN, VC_CELLS, VC_GUARD, VC_BOOT};
	for (unsigned i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++) {
		sceIoRemove(FILES[i]);
		left |= exists(FILES[i]);
	}
	for (int i = 0; i < VC_PARTS; i++)
		ui.on[i] = 0;
	ui.choice = CHOICE_SONY;
	ui.mines = 0;
	ui.installed = plugin_on();
	taiReloadConfig();
	ui_saved(&ui);
	ui.choice = ui.saved.choice = CHOICE_OURS;
	ui_say(&ui, left ? &PART_LEFT : &REMOVED, "");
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
		if (!newest[0] || when_of(&t) > when_of(&best)) {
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

/* How many pictures a second a real Vita shows, and how long it works on each, by what is on the screen. */
enum { T_THEMES, T_COLOURS, T_PICTURES, T_GRID, T_COUNT };
static struct { uint64_t work, all; int n; } took[T_COUNT];
static void list_times(char *to, size_t size) {
	static const char *const NAMES[T_COUNT] = {"themes", "colours", "pictures", "grid"};
	size_t at = (size_t)snprintf(to, size, "fps/ms:");
	for (int i = 0; i < T_COUNT; i++)
		if (took[i].n && took[i].all && at < size)
			at += (size_t)snprintf(to + at, size - at, " %s %d/%d", NAMES[i], (int)(took[i].n * 1000000ull / took[i].all), (int)(took[i].work / 1000 / (unsigned)took[i].n));
}

/* What was saved for the guide: none, ours, a photo, or our copy of one that has gone. */
static const char *saved_picture(void) {
	int c = ui.saved.choice;
	if (c < CHOICE_FILE)
		return c == CHOICE_SONY ? "none" : OUR_NAMES[c - CHOICE_OURS];
	return exists(ui.file[c - CHOICE_FILE]) ? "photo" : "copy";
}

/* Everything, as a file and to read, and the ends of the logs as a code for one photo. */
static void report(void) {
	static const char *const LOGS[] = {VC_LOG_HOME, VC_LOG_BEFORE, VC_LOG};
	static const char *const TITLES[] = {"home screen", "home screen, the start before", "Settings"};
	static const size_t SHARE[] = {250, 160, 70};
	static char brief[CODE_TEXT + 1];
	char states[HP_COUNT + 1] = "", boot = get_state(VC_BOOT), crash[180], plugins[220], times[90];
	for (int p = 0; p < HP_COUNT; p++) {
		char c = get_state(VC_HOME_FILES[p]);
		states[p] = c ? c : '-';
	}
	find_crash(crash, sizeof(crash));
	list_plugins(plugins, sizeof(plugins));
	list_times(times, sizeof(times));
	size_t short_at = (size_t)snprintf(brief, sizeof(brief), "VC " APP_VERSION "/" VC_VERSION " %s boot %c plugin %s pic %s\n%s\n%s%.150s\n", states, boot ? boot : '-',
	                                   plugin_same() ? "same" : ui.installed ? "OLD" : "off", saved_picture(), times, crash, plugins);
	size_t at = (size_t)snprintf(ui.report, sizeof(ui.report), "Vita Colors " APP_VERSION " with plugin " VC_VERSION ", parts %s, start %c\n%s\n%s%s%s", states, boot ? boot : '-', times, crash, plugins, notes);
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
	snprintf(ui.saved_to, sizeof(ui.saved_to), "%s", ok ? path : "It couldn't be saved. Is the memory card full?");
}

/* The home screen has copied Sony's pictures since the last save: make ours and have them tried. */
static int next_page(void) {
	if (!ui.installed || !plugin_same() || !page_wanted() || !exists(VC_SONY_DONE) || get_state(VC_HOME_FILES[HP_PAGE]) || ui.broken[ui.choice])
		return 0;
	int gw = 0, gh = 0;
	unsigned char *guide = ui.choice != CHOICE_SONY ? open_choice(ui.choice, &gw, &gh) : NULL;
	if (ui.choice != CHOICE_SONY && !guide)
		return 0; /* the page stays as it is */
	notes[0] = 0;
	if (!make_page(guide, gw, gh))
		note("not every picture could be made\n");
	free(guide);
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

/* What came through its test stays on from now. */
static void keep_worked(void) {
	int any = 0;
	for (int p = 0; p < HP_COUNT; p++)
		if (get_state(VC_HOME_FILES[p]) == VC_WORKED)
			any |= set_state(VC_HOME_FILES[p], VC_KEEP);
	if (any)
		write_choices(); /* so that the plugin looks again */
}

/* ---- the screen ---- */

/* Draws the next frame; whether more must follow. */
static int show(int ms) {
	uint64_t start = sceKernelGetProcessTimeWide();
	int more = ui_frame(&ui, ms), what = ui.mode == GRID ? T_GRID : ui.mode == EDIT ? (ui.part == P_GUIDE ? T_PICTURES : T_COLOURS) : T_THEMES;
	uint64_t drawn = sceKernelGetProcessTimeWide();
	gpu_show();
	if (!ui.above && (ui.mode == THEMED || ui.mode == EDIT || ui.mode == GRID)) {
		took[what].work += drawn - start;
		took[what].all += sceKernelGetProcessTimeWide() - start;
		took[what].n++;
	}
	return more;
}

static void act(Action a) {
	if (a == DO_REPORT)
		report();
	if (a == DO_FORGET)
		ui_forget(&ui);
	if (a == DO_LISTS || a == DO_FORGET) {
		keep_copies();
		write_lists();
	}
	if (a != DO_SAVE && a != DO_RETRY && a != DO_ORIGINAL && a != DO_RESTORE)
		return;
	rest_maker();
	ui.above = BUSY;
	for (int i = 0; show(16) && i < 20; i++)
		;
	if (a == DO_RESTORE) {
		restore();
		return;
	}
	if (a == DO_ORIGINAL) {
		memset(ui.on, 0, sizeof(ui.on));
		ui.choice = CHOICE_SONY;
	}
	save(a == DO_RETRY);
	if (ui.mode == THEMED) /* as it was, if that failed */
		ui.choice = ui.saved.choice;
}

/* The choice for a file by name: listed, or not but still there or with a copy of ours. */
static int find_file(const char *v, size_t len) {
	for (int i = 0; i < ui.files; i++)
		if (strlen(ui.file[i]) == len && !strncmp(ui.file[i], v, len))
			return CHOICE_FILE + i;
	char path[160], copy[80];
	if (len >= sizeof(path) || ui.files >= PICTURES)
		return CHOICE_SONY;
	memcpy(path, v, len);
	path[len] = 0;
	kept_path(path, copy, sizeof(copy));
	if (!exists(path) && !exists(copy))
		return CHOICE_SONY;
	int i = ui.files++;
	strcpy(ui.file[i], path);
	strcpy(found[i].path, path);
	found[i].when = found[i].size = 0;
	return CHOICE_FILE + i;
}

/* The choice for what was written down. */
static int named(const char *v, size_t len) {
	for (int i = 0; i < OURS; i++)
		if (strlen(OUR_NAMES[i]) == len && !strncmp(v, OUR_NAMES[i], len))
			return CHOICE_OURS + i;
	return find_file(v, len);
}

/* Copies of the pictures that are saved or in a kept theme, where there is none yet. */
static void keep_copies(void) {
	for (int i = -1; i < ui.mines; i++) {
		int c = i < 0 ? ui.saved.choice : ui.mine[i].choice, w, h;
		char copy[80];
		if (c < CHOICE_FILE)
			continue;
		kept_path(ui.file[c - CHOICE_FILE], copy, sizeof(copy));
		if (exists(copy))
			continue;
		unsigned char *px = open_choice(c, &w, &h);
		keep_copy(c, px, w, h);
		free(px);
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
		return named(v, len);
	}
	return CHOICE_SONY;
}

static void hello(void) {
	int len = 0, gone = 0;
	char names[120];
	ui.installed = plugin_on();
	sceIoMkdir("ux0:data", 0777);
	sceIoMkdir(OWN_DIR, 0777);
	sceIoMkdir(THUMBS, 0777);
	list_pictures();
	read_lists();
	char *cfg = read_all(VC_CONFIG, &len);
	if (cfg) {
		for (int i = 0; i < VC_PARTS; i++)
			ui.on[i] = vc_colour(cfg, i, &ui.colour[i]);
		ui.choice = choice_from(cfg, "guide");
		gone = ui.choice == CHOICE_SONY && strstr(cfg, "guide=") != NULL;
		ui_used(&ui, ui.choice);
	}
	free(cfg);
	if (ui.choice != CHOICE_SONY)
		got_thumb(ui.choice, small_picture(ui.choice));
	ui_saved(&ui);
	if (!ui.installed && ui.choice == CHOICE_SONY)
		ui.choice = ui.saved.choice = CHOICE_OURS; /* the themes come with the star, until someone chooses */
	keep_copies(); /* for pictures chosen before there were copies */
	char *g = read_all(VC_GUARD, &len), boot = get_state(VC_BOOT);
	if (ui.installed && plugin_same())
		keep_worked();
	if (!ui.installed) {
		;
	} else if (!plugin_same()) {
		ui_say(&ui, &UPDATED, "");
	} else if (list_parts(names, sizeof(names), "F")) {
		ui_say(&ui, &FROZE, names);
	} else if (boot >= '0' + VC_BOOT_LIMIT) {
		ui_say(&ui, &BOOT_FAILED, "");
	} else if (gone) {
		ui_say(&ui, &PICTURE_GONE, "");
	} else if (running() && (next_page() || (get_state(VC_HOME_FILES[HP_PAGE]) == VC_TRY && !list_parts(names, sizeof(names), "0")))) {
		ui_say(&ui, &OPEN_PAGE, "");
	} else if (list_parts(names, sizeof(names), "T0P") || get_state(VC_HOME_FILES[HP_COPY]) == VC_TRY || get_state(VC_HOME_FILES[HP_COPY]) == VC_OFF) {
		ui_say(&ui, &STILL_TRYING, names[0] ? names : "Settings page");
	} else if (g && g[0] >= '0' + VC_GUARD_LIMIT) {
		ui_say(&ui, &SETTINGS_FAILED, "");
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
	if (!gpu_init())
		sceKernelExitProcess(1);
	scePowerSetArmClockFrequency(444); /* as fast as any game may */
	sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);

	ui_init(&ui);
	hello();
	start_maker();
	unsigned last = ~0u;
	int touching = -1, held = 0, x = 0, y = 0, more = 1; /* touching: -1 until the finger that opened the app is gone */
	uint64_t then = sceKernelGetProcessTimeWide();
	for (;;) {
		SceCtrlData pad;
		SceTouchData touch;
		int redraw = more;
		memset(&pad, 0, sizeof(pad));
		memset(&touch, 0, sizeof(touch));
		sceCtrlPeekBufferPositive(0, &pad, 1);
		sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
		uint64_t t = sceKernelGetProcessTimeWide();
		int ms = (int)((t - then) / 1000);
		ms = ms < 1 ? 1 : ms > 200 ? 200 : ms;
		then = t;

		unsigned fresh = pad.buttons & ~last;
		/* Held directions repeat. */
		held = pad.buttons && pad.buttons == last ? held + ms : 0;
		if (held > 350) {
			fresh |= pad.buttons & (SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_LEFT | SCE_CTRL_RIGHT);
			held -= 60;
		}
		last = pad.buttons;
		for (unsigned i = 0; i < sizeof(KEYS) / sizeof(KEYS[0]); i++)
			if (fresh & KEYS[i].pad) {
				act(ui_key(&ui, KEYS[i].key));
				redraw = 1;
			}
		if (touch.reportNum && touching >= 0) {
			int nx = touch.report[0].x / 2, ny = touch.report[0].y / 2;
			int scroll = ui.scroll + ui.down;
			if (!touching || nx != x || ny != y) {
				act(ui_touch(&ui, touching ? MOVE : DOWN, nx, ny));
				redraw |= ui.slider >= 0 || ui.scroll + ui.down != scroll;
			}
			x = nx, y = ny;
			touching = 1;
		} else if (!touch.reportNum) {
			if (touching == 1) {
				act(ui_touch(&ui, UP, x, y));
				redraw = 1;
			}
			touching = 0;
		}
		redraw |= ui_tick(&ui, ms);
		redraw |= fetch_thumbs();
		more = 0;
		if (redraw)
			more = show(ms);
		else if (pad.buttons || touch.reportNum || !ui_idle(&ui)) /* or there was time to get something ready */
			sceDisplayWaitVblankStart();
	}
}
