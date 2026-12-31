/*
 * Vita Colours in the home screen (SceShell): the status bar's text and icons,
 * the battery, the icon in the corner, and the pictures on Settings' page.
 *
 * Colours are set on Sony's own widgets, in memory. For the pictures, opening
 * one of Settings' page is answered with the recoloured copy in
 * ur0:data/vitacolours/livearea, if there is one: Sony's file is never touched.
 *
 * On firmware without Enso the hack runs after the home screen has started, so
 * this has to be able to join in late. The home screen asks for the battery's
 * picture every few seconds on its drawing thread: that is where it starts.
 *
 * The parts of the status bar were learned from shoui520/psp2.
 */
#include "paf.h"

#include <psp2/kernel/processmgr.h>

#define NID_GET_TEXTURE 0x38FFFE8E /* Plugin::GetTexture(IDParam const &) */
#define ID_PARAM_HASH 12

#define PAGE_INFOBAR 0xFFD7E3F0u
#define INFORMATION_BAR 0x3A375CEFu
#define GROUP_PAGES 0x89588FB3u  /* the house, then a small icon for each open app */
#define GROUP_CORNER 0x5BA2D706u
#define CORNER_BUTTON 0x718CB7FFu
#define BATTERY 0x91728B71u
static const uint32_t CELLS[VC_CELL_N] = {0x78600544, 0x4A8AE255, 0x9E9CFCAB, 0xF85F0B80, 0x56E72F16};

/* ---- what was chosen ---- */

static int icons_on, bar_on;
static uint32_t icons, bar;            /* 0xRRGGBB */
static void *cells[VC_CELL_N], *corner; /* textures, or NULL for Sony's */
static SceIoStat loaded, last_seen;
static int loads;

static int read_pixels(SceUID fd, int w, int h, void **texture) {
	static uint32_t px[VC_CORNER_W * VC_CORNER_H];
	int size = w * h * 4;
	*texture = NULL;
	if (sceIoRead(fd, px, size) != size)
		return 0;
	*texture = make_texture(px, w, h);
	return *texture != NULL;
}

static void load_choices(void) {
	char cfg[1024];
	int have = read_file(VC_CONFIG, cfg, sizeof(cfg)) > 0;
	icons_on = have && vc_colour(cfg, VC_ICONS, &icons);
	bar_on = have && vc_colour(cfg, VC_BAR, &bar);
	corner = NULL;
	for (int i = 0; i < VC_CELL_N; i++)
		cells[i] = NULL;
	/* Textures are never given back, so only so many until the next restart. */
	if (have && loads < 25) {
		SceUID fd = sceIoOpen(VC_CELLS, SCE_O_RDONLY, 0);
		if (fd >= 0) {
			for (int i = 0; i < VC_CELL_N && read_pixels(fd, VC_CELL_W, VC_CELL_H, &cells[i]); i++)
				;
			sceIoClose(fd);
		}
		fd = sceIoOpen(VC_CORNER, SCE_O_RDONLY, 0);
		if (fd >= 0) {
			read_pixels(fd, VC_CORNER_W, VC_CORNER_H, &corner);
			sceIoClose(fd);
		}
	}
	loads++;
	log_line("choices: icons %d %06X, bar %d %06X, battery %d, corner %d", icons_on, (unsigned)icons, bar_on,
	         (unsigned)bar, cells[VC_CELL_N - 1] != NULL, corner != NULL);
}

/* The app saves settings.cfg last. Read once it has been the same for two looks. */
static void watch_choices(void) {
	SceIoStat now;
	sceClibMemset(&now, 0, sizeof(now));
	if (sceIoGetstat(VC_CONFIG, &now) < 0)
		sceClibMemset(&now, 0, sizeof(now));
#define SAME(a, b) ((a).st_size == (b).st_size && !sceClibMemcmp(&(a).st_mtime, &(b).st_mtime, sizeof((a).st_mtime)))
	if (SAME(now, last_seen) && !SAME(now, loaded)) {
		loaded = now;
		load_choices();
	}
	last_seen = now;
}

/* ---- the status bar ---- */

static uint32_t sony_icons, sony_bar; /* their colours before, 0xRRGGBB00 */
static int icons_changed, bar_changed, visited, stopped, layout_good;

static int apart(uint32_t a, uint32_t b) {
	for (int i = 8; i < 32; i += 8) {
		int d = (int)(a >> i & 0xFF) - (int)(b >> i & 0xFF);
		if (d > 1 || d < -1)
			return 1;
	}
	return 0;
}

static void tint(void *w, int on, uint32_t rgb, uint32_t *sony, int *changed) {
	uint32_t now = U32(w, W_COLOR), want = on ? rgb << 8 : *sony;
	if ((!on && !*changed) || !apart(now, want))
		return;
	if (on && !*changed) {
		*sony = now & 0xFFFFFF00u;
		*changed = 1;
	}
	set_colour(w, want | (now & 0xFF)); /* how solid it is stays Sony's choice */
}

static void *child(void *w, int i) {
	void *c = ((GetChildFn)paf[F_GET_CHILD].fn)(w, i);
	if (!is_object(c))
		return NULL;
	if ((void *)U32(c, W_PARENT) != w) {
		/* If even the first child doesn't name its parent, this firmware is different: stop for good. */
		if (!layout_good) {
			stopped = 1;
			log_line("STOPPED: widgets are laid out differently here");
		}
		return NULL;
	}
	layout_good = 1;
	return c;
}

static int children(void *w) {
	int n = (int)U32(w, W_CHILDREN);
	return n < 0 || n > 64 ? 0 : n;
}

static uint32_t logged[48];
static int logged_n;

static void log_once(void *w, int depth) {
	uint32_t id = U32(w, W_ID);
	for (int i = 0; i < logged_n; i++)
		if (logged[i] == id)
			return;
	if (logged_n == 48)
		return;
	logged[logged_n++] = id;
	log_line("bar %d %08X %dx%d col %08X", depth, (unsigned)id, (int)F32(w, W_SIZE), (int)F32(w, W_SIZE + 4),
	         (unsigned)U32(w, W_COLOR));
}

static void tint_all(void *w, int depth) {
	for (int i = 0, n = children(w); i < n && !stopped && ++visited < 80; i++) {
		void *c = child(w, i);
		if (!c)
			return;
		log_once(c, depth);
		if (U32(c, W_ID) == BATTERY)
			continue;
		tint(c, icons_on, icons, &sony_icons, &icons_changed);
		if (depth < 5)
			tint_all(c, depth + 1);
	}
}

static void paint_bar(void) {
	void *p = ((FindFn)paf[F_FIND].fn)("indicator_plugin");
	if (!p)
		return;
	if (can_ask < 0)
		can_ask = address_known(p) ? 1 : 0;
	if (!is_object(p))
		return;
	const uint32_t *pages = (const uint32_t *)U32(p, PLUGIN_PAGES);
	uint32_t n = U32(p, PLUGIN_PAGES + 4);
	if (!n || n > 64 || !is_object(pages))
		return;
	visited = 0;
	for (uint32_t i = 0; i < n && !stopped; i++) {
		void *page = (void *)pages[i * 3];
		if (!is_object(page) || U32(page, W_ID) != PAGE_INFOBAR)
			continue;
		for (int j = 0, m = children(page); j < m && !stopped; j++) {
			void *root = child(page, j);
			if (!root)
				return;
			if (U32(root, W_ID) != INFORMATION_BAR)
				continue;
			log_once(root, 0);
			tint(root, bar_on, bar, &sony_bar, &bar_changed);
			for (int k = 0, g = children(root); k < g && !stopped; k++) {
				void *group = child(root, k), *c;
				if (!group)
					return;
				log_once(group, 1);
				uint32_t id = U32(group, W_ID);
				if (id == GROUP_PAGES) {
					if (children(group) && (c = child(group, 0)))
						tint(c, icons_on, icons, &sony_icons, &icons_changed);
				} else if (id == GROUP_CORNER) {
					for (int q = 0, r = children(group); q < r && corner && paf[F_BUTTON_TEXTURE].fn && (c = child(group, q)); q++)
						if (U32(c, W_ID) == CORNER_BUTTON) {
							log_once(c, 2);
							((SetTextureFn)paf[F_BUTTON_TEXTURE].fn)(c, &corner, 0, 0);
						}
				} else {
					tint_all(group, 2);
				}
			}
		}
	}
	if (!icons_on && !stopped)
		icons_changed = 0;
	if (!bar_on && !stopped)
		bar_changed = 0;
}

/* ---- the crash guards ---- */

static SceInt64 began, page_opened;
static volatile int start_pending, page_pending, page_openings;
static int live_on;

/* Called now and then, from the drawing thread or when a file is opened. */
static void settle(void) {
	SceInt64 now = sceKernelGetSystemTimeWide();
	if (start_pending && now - began > 10 * 1000 * 1000) {
		start_pending = 0;
		guard_write(VC_GUARD_HOME, 0);
		log_line("ten seconds, all well");
	}
	if (page_pending && now - page_opened > 5 * 1000 * 1000) {
		page_pending = 0;
		guard_write(VC_GUARD_PAGE, 0);
		log_line("Settings' page has been open five seconds, all well");
	}
}

static int frames;

static void frame(void *arg) {
	(void)arg;
	if (++frames % 10)
		return;
	settle();
	if (frames % 60 == 0)
		watch_choices();
	if (!stopped)
		paint_bar();
}

/* ---- the battery, and starting ---- */

enum { H_TEXTURE, H_OPEN, H_OPEN_ASYNC, H_STAT, H_SHELL_OPEN, H_SHELL_ASYNC, H_SHELL_STAT, H_SYSMODULE, H_COUNT };
static tai_hook_ref_t refs[H_COUNT];
static SceUID uids[H_COUNT] = {-1, -1, -1, -1, -1, -1, -1, -1};
static int started, paf_good;

/* What it returns is a pointer that counts who holds the texture, put where ret says. */
static void *texture_hook(void **ret, void *plugin, const void *id) {
	uint32_t hash = id ? U32(id, ID_PARAM_HASH) : 0;
	for (int i = 0; i < VC_CELL_N && paf_good; i++) {
		if (hash != CELLS[i])
			continue;
		if (!started) {
			started = 1;
			sceIoGetstat(VC_CONFIG, &loaded);
			last_seen = loaded;
			load_choices();
			((RegisterFn)paf[F_REGISTER].fn)(frame, NULL);
			log_line("started, at battery %d", i);
		}
		if (cells[i]) {
			((AddRefFn)paf[F_ADD_REF].fn)(cells[i]); /* the caller's, who gives it back */
			*ret = cells[i];
			return ret;
		}
	}
	return TAI_CONTINUE(void *, refs[H_TEXTURE], ret, plugin, id);
}

/* ---- the pictures on Settings' page ---- */

static const char *swap(const char *path, char *buf, int size, int opening) {
	static volatile int logged_paths;
	SceIoStat st;
	if (start_pending || page_pending)
		settle();
	if (!path || !sceClibStrstr(path, "NPXS10015/") || !sceClibStrstr(path, "livearea/contents/"))
		return path;
	const char *name = sceClibStrrchr(path, '/') + 1;
	int there = 0;
	if (name[0] && live_on) {
		sceClibSnprintf(buf, size, "%s/%s", VC_LIVE, name);
		sceClibMemset(&st, 0, sizeof(st));
		there = sceIoGetstat(buf, &st) >= 0 && st.st_size > 0 && !(st.st_mode & SCE_S_IFDIR);
	}
	if (logged_paths < 16) {
		logged_paths++;
		log_line("%s %s: %s", opening ? "open" : "look", path, there ? "ours" : "Sony's");
	}
	if (!there)
		return path;
	if (opening && !page_pending && page_openings < 3) {
		page_openings++;
		page_opened = sceKernelGetSystemTimeWide();
		guard_write(VC_GUARD_PAGE, guard_read(VC_GUARD_PAGE) + 1);
		page_pending = 1;
	}
	return buf;
}

#define OPEN_HOOK(name, h) \
	static SceUID name(const char *path, int flags, SceMode mode) { \
		char b[160]; \
		return TAI_CONTINUE(SceUID, refs[h], flags & SCE_O_WRONLY ? path : swap(path, b, sizeof(b), 1), flags, mode); \
	}
#define ASYNC_HOOK(name, h) \
	static SceUID name(const char *path, int flags, SceMode mode, void *opt) { \
		char b[160]; \
		return TAI_CONTINUE(SceUID, refs[h], flags & SCE_O_WRONLY ? path : swap(path, b, sizeof(b), 1), flags, mode, opt); \
	}
#define STAT_HOOK(name, h) \
	static int name(const char *path, SceIoStat *st) { \
		char b[160]; \
		return TAI_CONTINUE(int, refs[h], swap(path, b, sizeof(b), 0), st); \
	}
OPEN_HOOK(open_hook, H_OPEN)
OPEN_HOOK(shell_open_hook, H_SHELL_OPEN)
ASYNC_HOOK(async_hook, H_OPEN_ASYNC)
ASYNC_HOOK(shell_async_hook, H_SHELL_ASYNC)
STAT_HOOK(stat_hook, H_STAT)
STAT_HOOK(shell_stat_hook, H_SHELL_STAT)

#define LIB_KERNEL 0xCAE9ACE6

static void hook(int h, const char *module, uint32_t lib, uint32_t nid, const void *fn) {
	if (uids[h] < 0)
		uids[h] = taiHookFunctionImport(&refs[h], module, lib, nid, fn);
}

static void paf_ready(void) {
	if (paf_good || !(paf_good = paf_find()))
		return;
	hook(H_TEXTURE, "SceShell", LIB_TOPLEVEL, NID_GET_TEXTURE, texture_hook);
	if (live_on) {
		hook(H_OPEN, "ScePaf", LIB_KERNEL, 0x6C60AC61, open_hook);
		hook(H_OPEN_ASYNC, "ScePaf", LIB_KERNEL, 0x6A7EA9FD, async_hook);
		hook(H_STAT, "ScePaf", LIB_KERNEL, 0xBCA5B623, stat_hook);
	}
	log_line("paf ready: texture %08X, open %08X %08X, look %08X", uids[H_TEXTURE], uids[H_OPEN], uids[H_OPEN_ASYNC],
	         uids[H_STAT]);
}

static int sysmodule_hook(int id, SceSize args, void *argp, const void *opt) {
	int rc = TAI_CONTINUE(int, refs[H_SYSMODULE], id, args, argp, opt);
	if (rc >= 0 && (uint32_t)id == 0x80000008u) /* PAF */
		paf_ready();
	return rc;
}

int home_start(void) {
	tai_module_info_t ti;
	int tries = guard_read(VC_GUARD_HOME), page_tries = guard_read(VC_GUARD_PAGE);
	log_open(VC_LOG_HOME);
	log_line("Vita Colours " VC_VERSION " in the home screen");
	if (tries >= VC_GUARD_HOME_LIMIT) {
		log_line("STOPPED: the home screen closed early %d times in a row. Save in the app to try again.", tries);
		return 0;
	}
	live_on = page_tries < VC_GUARD_HOME_LIMIT;
	if (!live_on)
		log_line("STOPPED: Settings' page closed the home screen %d times, so its pictures are Sony's.", page_tries);
	guard_write(VC_GUARD_HOME, tries + 1);
	began = sceKernelGetSystemTimeWide();
	start_pending = 1;
	if (live_on) {
		hook(H_SHELL_OPEN, "SceShell", LIB_KERNEL, 0x6C60AC61, shell_open_hook);
		hook(H_SHELL_ASYNC, "SceShell", LIB_KERNEL, 0x6A7EA9FD, shell_async_hook);
		hook(H_SHELL_STAT, "SceShell", LIB_KERNEL, 0xBCA5B623, shell_stat_hook);
	}
	sceClibMemset(&ti, 0, sizeof(ti));
	ti.size = sizeof(ti);
	if (taiGetModuleInfo("ScePaf", &ti) >= 0)
		paf_ready();
	else
		hook(H_SYSMODULE, "SceShell", 0x03FCF19D, 0xC3C26339, sysmodule_hook);
	log_line("hooks: %08X %08X %08X %08X", uids[H_SHELL_OPEN], uids[H_SHELL_ASYNC], uids[H_SHELL_STAT], uids[H_SYSMODULE]);
	return 1;
}

void home_stop(void) {
	for (int i = 0; i < H_COUNT; i++)
		if (uids[i] >= 0)
			taiHookRelease(uids[i], refs[i]);
}
