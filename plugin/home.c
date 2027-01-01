/*
 * Vita Colours in the home screen (SceShell): the status bar's text and icons,
 * its background, the battery, and the pictures on Settings' page.
 *
 * Version 0.2 froze a real Vita here; 0.3 did only the icons and worked. So:
 * - the home screen is left alone for its first 15 seconds;
 * - each part is new until it has been tried. Parts are tried one after the
 *   other, and each is switched off on the card before it starts, so if one
 *   freezes the home screen it is off at the next start and nothing else new
 *   is tried until the person saves again;
 * - only SceShell's own imports are hooked: see paf.h for why;
 * - a widget that is fading is left alone;
 * - the icon in the corner is left alone: giving it a picture froze 0.4 too;
 * - a start that doesn't last counts, and after two in a row nothing runs.
 *
 * Colours are set on Sony's own widgets, in memory. The parts of the status bar
 * were learned from shoui520/psp2.
 */
#include "paf.h"

#include <psp2/io/dirent.h>

#include <psp2/kernel/processmgr.h>

#define NID_GET_TEXTURE 0x38FFFE8E /* Plugin::GetTexture(IDParam const &) */
#define ID_PARAM_HASH 12

#define PAGE_INFOBAR 0xFFD7E3F0u
#define INFORMATION_BAR 0x3A375CEFu
#define GROUP_PAGES 0x89588FB3u /* the house, then a small icon for each open app */
/* The battery's pictures, empty to full: the home screen asks for one every few
 * seconds on its drawing thread, which is where this starts. */
static const uint32_t CELLS[VC_CELL_N] = {0x78600544, 0x4A8AE255, 0x9E9CFCAB, 0xF85F0B80, 0x56E72F16};
/* clock, Wi-Fi, network kind, the unnamed one beside it, flight mode, sound */
static const uint32_t ICONS[] = {0x89FFAD08, 0x814605C6, 0x75180C2C, 0x78317AF1, 0xC6F5E77C, 0x7E23DC95};
#define ICONS_N (sizeof(ICONS) / sizeof(ICONS[0]))

#define SECOND 1000000
#define WAIT (15 * SECOND)   /* hands off */
#define SETTLE (30 * SECOND) /* the start has lasted; now anything new */
#define TRIAL (12 * SECOND)  /* the battery is asked for every 2.5 seconds */

static int stopped, layout_good, started, frames;
static SceInt64 began, now;
static SceIoStat loaded, last_seen;

/* ---- on, off, worked ---- */

static char state_read(const char *path) {
	char b[4];
	return read_file(path, b, sizeof(b)) == 1 ? b[0] : 0;
}

static int state_write(const char *path, char c) {
	SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
	if (fd < 0)
		return 0;
	int ok = sceIoWrite(fd, &c, 1) == 1;
	ok &= sceIoClose(fd) >= 0;
	sceIoSync("ur0:", 0); /* before a power cut can lose it */
	return ok && state_read(path) == c;
}

static const char *const PART[HP_COUNT] = {"icons", "bar", "battery", "copy", "page"};
static char want[HP_COUNT];           /* the states, as last read */
static volatile int on[HP_COUNT];     /* the parts running now */

/* ---- the choices ---- */

static uint32_t icons, bar;             /* 0xRRGGBB */
static int have_icons, have_bar;
static void *cells[VC_CELL_N]; /* textures, or NULL for Sony's */
static int textures;

static int read_pixels(SceUID fd, int w, int h, void **texture) {
	static uint32_t px[VC_CELL_W * VC_CELL_H];
	int size = w * h * 4;
	/* Textures are never given back, so only so many until the next restart. */
	if (textures > 90 || sceIoRead(fd, px, size) != size)
		return 0;
	textures++;
	*texture = make_texture(px, w, h);
	return *texture != NULL;
}

#define SAME(a, b) ((a).st_size == (b).st_size && !sceClibMemcmp(&(a).st_mtime, &(b).st_mtime, sizeof((a).st_mtime)))

static void load_battery(void) {
	static SceIoStat made_from;
	SceIoStat st;
	void *t[VC_CELL_N] = {0};
	/* Only if they changed, as textures are never given back. */
	sceClibMemset(&st, 0, sizeof(st));
	if (sceIoGetstat(VC_CELLS, &st) >= 0 && cells[0] && SAME(st, made_from))
		return;
	made_from = st;
	SceUID fd = sceIoOpen(VC_CELLS, SCE_O_RDONLY, 0);
	int all = fd >= 0;
	for (int i = 0; i < VC_CELL_N && all; i++)
		all = read_pixels(fd, VC_CELL_W, VC_CELL_H, &t[i]);
	if (fd >= 0)
		sceIoClose(fd);
	for (int i = 0; i < VC_CELL_N; i++)
		cells[i] = all ? t[i] : NULL;
}

static void load_choices(void) {
	char cfg[1024];
	int have = read_file(VC_CONFIG, cfg, sizeof(cfg)) > 0;
	have_icons = have && vc_colour(cfg, VC_ICONS, &icons);
	have_bar = have && vc_colour(cfg, VC_BAR, &bar);
	for (int p = 0; p < HP_COUNT; p++) {
		want[p] = have ? state_read(VC_HOME_FILES[p]) : 0;
		if (!want[p])
			on[p] = 0;
	}
	if (on[HP_BATTERY])
		load_battery();
	char w[HP_COUNT + 1];
	for (int p = 0; p < HP_COUNT; p++)
		w[p] = want[p] ? want[p] : '-';
	w[HP_COUNT] = 0;
	log_line("choices %s: icons %06X, bar %06X", w, have_icons ? (unsigned)icons : 0, have_bar ? (unsigned)bar : 0);
}

/* The app saves settings.cfg last. Read once it has been the same for two looks. */
static void watch_choices(void) {
	SceIoStat st;
	sceClibMemset(&st, 0, sizeof(st));
	if (sceIoGetstat(VC_CONFIG, &st) < 0)
		sceClibMemset(&st, 0, sizeof(st));
	if (SAME(st, last_seen) && !SAME(st, loaded)) {
		loaded = st;
		load_choices();
	}
	last_seen = st;
}

/* ---- the status bar ---- */

static struct { uint32_t id, rgb; } sony[ICONS_N + 2]; /* their colours before */
static unsigned sony_n;

static int apart(uint32_t a, uint32_t b) {
	for (int i = 0; i < 24; i += 8) {
		int d = (int)(a >> i & 0xFF) - (int)(b >> i & 0xFF);
		if (d > 1 || d < -1)
			return 1;
	}
	return 0;
}

/* Whether it has been as solid as now since the last look, a quarter of a second ago. */
static int steady(const void *w) {
	static struct { const void *w; uint32_t alpha; } seen[ICONS_N + 2];
	static unsigned next;
	unsigned i = 0;
	uint32_t alpha = U32(w, W_ALPHA);
	while (i < ICONS_N + 2 && seen[i].w != w)
		i++;
	if (i < ICONS_N + 2 && seen[i].alpha == alpha)
		return 1;
	if (i == ICONS_N + 2)
		i = next++ % (ICONS_N + 2);
	seen[i].w = w;
	seen[i].alpha = alpha;
	return 0;
}

static void tint(void *w, int set, uint32_t rgb) {
	uint32_t is = widget_rgb(w), id = U32(w, W_ID);
	float alpha = F32(w, W_ALPHA);
	unsigned i = 0;
	if (!(alpha > 0.02f && alpha <= 1.0f)) { /* not showing */
		steady(w);
		return;
	}
	if (!steady(w))
		return;
	while (i < sony_n && sony[i].id != id)
		i++;
	if (!set) {
		if (i == sony_n)
			return;
		rgb = sony[i].rgb;
	}
	if (!apart(is, rgb))
		return;
	int first = i == sony_n;
	if (first) {
		if (sony_n == ICONS_N + 2)
			return;
		sony[sony_n].id = id;
		sony[sony_n++].rgb = is;
		log_line("colouring %08X, was %06X, alpha %d", (unsigned)id, (unsigned)is, (int)(alpha * 100));
	}
	set_rgb(w, rgb);
	if (first)
		log_line("  done, now %06X", (unsigned)widget_rgb(w));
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

static void paint_group(void *group) {
	uint32_t id = U32(group, W_ID);
	int set = on[HP_ICONS] && have_icons;
	for (int i = 0, n = children(group); i < n && !stopped; i++) {
		void *c = child(group, i);
		if (!c)
			return;
		if (id == GROUP_PAGES) {
			tint(c, set, icons);
			return;
		}
		for (unsigned k = 0; k < ICONS_N; k++)
			if (U32(c, W_ID) == ICONS[k])
				tint(c, set, icons);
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
			tint(root, on[HP_BAR] && have_bar, bar);
			for (int k = 0, g = children(root); k < g && !stopped; k++) {
				void *group = child(root, k);
				if (!group)
					return;
				paint_group(group);
			}
		}
	}
}

enum { H_TEXTURE, H_SYSMODULE, H_MANAGER, H_MANAGER2, H_COUNT };
static tai_hook_ref_t refs[H_COUNT];
static SceUID uids[H_COUNT] = {-1, -1, -1, -1};

/* ---- the pictures on Settings' page: loaded from our copies ---- */

/*
 * Each page loads its pictures through a CacheManager, an object the home screen makes
 * for itself when it starts, and there through the virtual function CreateCache. Those
 * objects get a function table of ours, the same but for that function, which puts
 * another path in. So nothing outside the home screen's own memory changes.
 * If anything isn't as expected, the objects are left as they are and the page is Sony's.
 */
#define LIB_MISC 0x3D643CE8
#define VT_SLOTS 8
typedef struct { const char *s; uint32_t n, pad; } PafString;
typedef int (*CreateCacheFn)(void *, const PafString *, void *, const void *, void *, void *);
static CreateCacheFn create_real;
static uintptr_t own_table[2 + VT_SLOTS]; /* from two words before the first function */
static const uintptr_t *sony_table;
static int managers;
static volatile int page_new, page_hit; /* not yet come through; a copy has been loaded */
static SceInt64 page_hit_at;

/* Our copy of a picture on Settings' page, in buf; 0 for everything else. */
static int ours(const PafString *path, char *buf, int size) {
	static int logged;
	SceIoStat st;
	if (!on[HP_PAGE] || !path || !path->s || path->n > 255 || !sceClibStrstr(path->s, "NPXS10015/") || !sceClibStrstr(path->s, "livearea/contents/"))
		return 0;
	const char *name = sceClibStrrchr(path->s, '/') + 1;
	if (!name[0])
		return 0;
	sceClibSnprintf(buf, size, "%s/%s", VC_LIVE, name);
	sceClibMemset(&st, 0, sizeof(st));
	int there = sceIoGetstat(buf, &st) >= 0 && st.st_size > 0;
	if (logged++ < 16)
		log_line("page: %s %s", name, there ? "ours" : "Sony's");
	if (there && page_new && !page_hit) {
		page_hit = 1;
		page_hit_at = sceKernelGetSystemTimeWide();
		if (!state_write(VC_HOME_FILES[HP_PAGE], VC_OFF)) {
			on[HP_PAGE] = 0;
			return 0;
		}
	}
	return there;
}

static int create_cache(void *self, const PafString *path, void *out, const void *option, void *io, void *decode) {
	char buf[160]; /* ScePaf keeps a copy */
	PafString s = {buf, 0, 0};
	if (ours(path, buf, sizeof(buf))) {
		while (buf[s.n])
			s.n++;
		path = &s;
	}
	return create_real(self, path, out, option, io, decode);
}

static void take_over(void *manager) {
	const uintptr_t **table = manager;
	if (!create_real || !manager)
		return;
	if (!sony_table) {
		int slot = -1;
		for (int i = 0; i < 4; i++) /* the third, on 3.65 */
			if ((((*table)[i] ^ (uintptr_t)create_real) & ~1u) == 0)
				slot = i;
		if (slot < 0) {
			log_line("page: picture loaders are different here");
			create_real = NULL;
			return;
		}
		sceClibMemcpy(own_table, *table - 2, sizeof(own_table));
		own_table[2 + slot] = (uintptr_t)create_cache;
		sony_table = *table;
	}
	if (*table != sony_table)
		return;
	*table = own_table + 2;
	managers++;
}

/* CacheManager's constructor, as the home screen calls it. */
static void *manager_hook(void *self, const void *param) {
	void *r = TAI_CONTINUE(void *, ready(&refs[H_MANAGER]), self, param);
	take_over(self);
	return r;
}
static void *manager2_hook(void *self, const void *param) {
	void *r = TAI_CONTINUE(void *, ready(&refs[H_MANAGER2]), self, param);
	take_over(self);
	return r;
}

static void page_ready(void) {
	uintptr_t fn = 0;
	int rc = taiGetModuleExportFunc("ScePaf", LIB_MISC, 0x0B594581, &fn);
	if (rc < 0 || !fn) {
		log_line("page: no picture loader (0x%08X)", (unsigned)rc);
		return;
	}
	create_real = (CreateCacheFn)fn;
	uids[H_MANAGER] = taiHookFunctionImport(&refs[H_MANAGER], "SceShell", LIB_MISC, 0x29644C6E, manager_hook);
	uids[H_MANAGER2] = taiHookFunctionImport(&refs[H_MANAGER2], "SceShell", LIB_MISC, 0x717BE37A, manager2_hook);
	log_line("page: hooks %08X %08X", (unsigned)uids[H_MANAGER], (unsigned)uids[H_MANAGER2]);
}

/* ---- copying Sony's pictures, which the app may not read, a little at a time ---- */

/* 1 when finished. */
static int copy_step(void) {
	static const char *const FROM[] = {"ur0:appmeta/NPXS10015/livearea/contents", "vs0:app/NPXS10015/sce_sys/livearea/contents"};
	static char buf[16 * 1024];
	static int from = -1, seen, copied;
	static SceUID dir = -1, in = -1, out = -1;
	char path[320];
	if (in >= 0) {
		int n = sceIoRead(in, buf, sizeof(buf));
		if (n > 0 && sceIoWrite(out, buf, n) == n)
			return 0;
		copied += n == 0;
		if (n)
			log_line("  stopped, 0x%08X", (unsigned)n);
		sceIoClose(in);
		sceIoClose(out);
		in = out = -1;
		return 0;
	}
	if (dir < 0) {
		if (from < 0)
			sceIoMkdir(VC_SONY, 0777);
		if (++from == 2) {
			char c = (char)('0' + (copied > 9 ? 9 : copied));
			log_line("copied %d of Sony's pictures", copied);
			from = -1;
			state_write(VC_SONY_DONE, c);
			return 1;
		}
		dir = sceIoDopen(FROM[from]);
		seen = 0;
		log_line("folder %s: %08X", FROM[from], (unsigned)dir);
		return 0;
	}
	SceIoDirent e;
	sceClibMemset(&e, 0, sizeof(e));
	if (++seen > 60 || sceIoDread(dir, &e) <= 0) {
		sceIoDclose(dir);
		dir = -1;
		return 0;
	}
	const char *dot = sceClibStrrchr(e.d_name, '.');
	if (!dot || sceClibStrcmp(dot, ".png") || e.d_stat.st_size > 4 * 1024 * 1024)
		return 0;
	sceClibSnprintf(path, sizeof(path), "%s/%s", FROM[from], e.d_name);
	in = sceIoOpen(path, SCE_O_RDONLY, 0);
	sceClibSnprintf(path, sizeof(path), "%s/%s", VC_SONY, e.d_name);
	out = in >= 0 ? sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666) : -1;
	log_line("%s %d bytes: %08X %08X", e.d_name, (int)e.d_stat.st_size, (unsigned)in, (unsigned)out);
	if (out < 0 && in >= 0) {
		sceIoClose(in);
		in = -1;
	}
	return 0;
}


/* ---- one part after the other ---- */

static void start_part(int p) {
	log_line("starting: %s", PART[p]);
	if (p == HP_BATTERY)
		load_battery();
	on[p] = 1;
}

static int trial = -1;
static SceInt64 trial_at;

static void passed(int p, char c) {
	if (!want[p]) /* turned off in the app meanwhile */
		return;
	log_line("%s: all well, %s", PART[p], state_write(VC_HOME_FILES[p], c) ? "noted" : "NOT noted");
	want[p] = c;
}

static void try_parts(void) {
	static int copying;
	if (page_new && page_hit && now - page_hit_at > TRIAL) {
		page_new = 0;
		passed(HP_PAGE, VC_WORKED);
	}
	if (trial == HP_COPY && copying) {
		if (copy_step()) {
			copying = 0;
			passed(HP_COPY, VC_KEEP);
			on[HP_COPY] = 0;
			trial = -1;
		}
		return;
	}
	if (trial >= 0) {
		if (now - trial_at < TRIAL)
			return;
		passed(trial, VC_WORKED);
		trial = -1;
		return;
	}
	for (int p = 0; p < HP_COUNT; p++) {
		if (want[p] != VC_TRY || on[p])
			continue;
		if (p == HP_PAGE) { /* switched off on the card once the page is opened: until then it does nothing */
			page_new = 1;
			page_hit = 0;
			start_part(p);
			continue;
		}
		if (!state_write(VC_HOME_FILES[p], VC_OFF)) {
			want[p] = VC_PAUSED;
			continue;
		}
		trial = p;
		trial_at = now;
		copying = p == HP_COPY;
		start_part(p);
		return;
	}
}

static void frame(void *arg) {
	static int lasted, told;
	static const short MINUTES[] = {1, 2, 5, 10, 20, 40, 60, 120, 240};
	(void)arg;
	if (++frames % 15 || (now = sceKernelGetSystemTimeWide()) - began < WAIT)
		return;
	for (int p = 0; p < HP_COUNT; p++)
		if ((want[p] == VC_KEEP || want[p] == VC_WORKED) && !on[p] && p != HP_COPY)
			start_part(p);
	if (frames % 60 == 0)
		watch_choices();
	if (!stopped)
		paint_bar();
	if (now - began < SETTLE)
		return;
	if (!lasted) {
		lasted = 1;
		state_write(VC_BOOT, '0');
		log_line("the start has lasted, %d picture loaders", managers);
	}
	try_parts();
	/* So that after a crash the log tells roughly when it was. */
	if (told < (int)(sizeof(MINUTES) / sizeof(MINUTES[0])) && now - began > (SceInt64)MINUTES[told] * 60 * SECOND)
		log_line("still fine after %d min", MINUTES[told++]);
}

/* ---- starting ---- */

static int paf_good;

/* What it returns is a pointer that counts who holds the texture, put where ret says. */
static void *texture_hook(void **ret, void *plugin, const void *id) {
	uint32_t hash = id ? U32(id, ID_PARAM_HASH) : 0;
	for (int i = 0; i < VC_CELL_N && paf_good; i++) {
		if (hash != CELLS[i])
			continue;
		if (!started) {
			started = 1;
			began = sceKernelGetSystemTimeWide();
			sceIoGetstat(VC_CONFIG, &loaded);
			last_seen = loaded;
			load_choices();
			((RegisterFn)paf[F_REGISTER].fn)(frame, NULL);
			log_line("started; waiting 15 seconds");
		}
		void *cell = cells[i];
		if (on[HP_BATTERY] && cell) {
			static int told;
			((AddRefFn)paf[F_ADD_REF].fn)(cell); /* the caller's, who gives it back */
			*ret = cell;
			if (!told)
				log_line("battery: gave picture %d", i);
			told = 1;
			return ret;
		}
	}
	return TAI_CONTINUE(void *, ready(&refs[H_TEXTURE]), ret, plugin, id);
}

static void paf_ready(void) {
	if (paf_good || !(paf_good = paf_find()))
		return;
	uids[H_TEXTURE] = taiHookFunctionImport(&refs[H_TEXTURE], "SceShell", LIB_TOPLEVEL, NID_GET_TEXTURE, texture_hook);
	log_line("paf ready: %08X", (unsigned)uids[H_TEXTURE]);
	page_ready();
}

static int sysmodule_hook(int id, SceSize args, void *argp, const void *opt) {
	int rc = TAI_CONTINUE(int, ready(&refs[H_SYSMODULE]), id, args, argp, opt);
	if (rc >= 0 && (uint32_t)id == 0x80000008u) /* PAF */
		paf_ready();
	return rc;
}

int home_start(void) {
	tai_module_info_t ti;
	char state[HP_COUNT], boot = state_read(VC_BOOT);
	int tries = boot >= '0' && boot <= '9' ? boot - '0' : 0, froze = -1, any = 0;
	for (int p = 0; p < HP_COUNT; p++) {
		state[p] = state_read(VC_HOME_FILES[p]);
		if (state[p] == VC_OFF)
			froze = p;
		any |= state[p] == VC_KEEP || state[p] == VC_TRY || state[p] == VC_WORKED;
	}
	if (tries >= VC_BOOT_LIMIT || (!any && froze < 0))
		return 0;
	/* If that can't be written down, don't start. */
	if (!state_write(VC_BOOT, (char)('0' + tries + 1)))
		return 0;
	if (froze >= 0) { /* one freeze is enough: nothing new until the next save */
		for (int p = 0; p < HP_COUNT; p++)
			if ((state[p] == VC_OFF && !state_write(VC_HOME_FILES[p], VC_FROZE)) ||
			    (state[p] == VC_TRY && !state_write(VC_HOME_FILES[p], VC_PAUSED)))
				return 0;
		/* The log tells how it went last time: keep it. */
		log_keep(VC_LOG_HOME);
		log_line("---- the next start: %s froze and is off", PART[froze]);
	} else {
		sceIoRemove(VC_LOG_BEFORE);
		sceIoRename(VC_LOG_HOME, VC_LOG_BEFORE);
		log_open(VC_LOG_HOME);
	}
	log_line("Vita Colours " VC_VERSION " in the home screen, start %d", tries + 1);
	sceClibMemset(&ti, 0, sizeof(ti));
	ti.size = sizeof(ti);
	if (taiGetModuleInfo("ScePaf", &ti) >= 0)
		paf_ready();
	else
		uids[H_SYSMODULE] = taiHookFunctionImport(&refs[H_SYSMODULE], "SceShell", 0x03FCF19D, 0xC3C26339, sysmodule_hook);
	return 1;
}

void home_stop(void) {
	for (int i = 0; i < H_COUNT; i++)
		if (uids[i] >= 0)
			taiHookRelease(uids[i], refs[i]);
}
