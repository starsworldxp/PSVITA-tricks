/*
 * Vita Colours: the plugin.
 *
 * Runs only inside the Settings app. It gives Settings' full-screen background
 * a flat texture in the chosen colour, in memory. No system file is opened for
 * writing, and nothing outlives the Settings app closing.
 *
 * Settings is drawn by Sony's ScePaf library. Its functions are looked up by ID
 * while running, so if one is missing the plugin just does nothing. IDs and
 * field positions are from GrapheneCt/ScePaf-RE; when it is safe to start and
 * how to make a texture were learned from Engram (MIT, chazzarchibald-ops).
 *
 * Files, all in ur0:data/vitacolours: settings.cfg (the colour), guard (tries
 * in a row that did not last two seconds), log.txt (what was seen and done).
 */
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/sysmem.h>
#include <taihen.h>

#include "../shared.h"

void *memset(void *d, int v, size_t n) { return sceClibMemset(d, v, n); }
void *memcpy(void *d, const void *s, size_t n) { return sceClibMemcpy(d, s, n); }

/* Sony's functions take floats in FPU registers. */
#define SONY __attribute__((pcs("aapcs-vfp")))

/* ---- ScePaf functions ---- */

#define LIB_TOPLEVEL 0x4D9A9DD0
#define LIB_WIDGET 0x073F8C68
#define LIB_GRAPHICS 0xA070D6A7
#define LIB_COMMON 0x3C1965CD
#define LIB_STDC 0xA7D28DAE

enum { F_FIND, F_REGISTER, F_GET_CHILD, F_SET_COLOR, F_SET_TEXTURE, F_PLANE_TYPE,
       F_SURFACE, F_COPY, F_ADD_REF, F_POOL, F_NEW, F_COUNT };
static struct { uint32_t lib, nid; uintptr_t fn; } paf[F_COUNT] = {
	{LIB_TOPLEVEL, 0x004D98CC, 0}, /* Plugin::Find */
	{LIB_COMMON, 0x6735B503, 0},   /* MainThreadCallList::Register */
	{LIB_WIDGET, 0xB8CA08DA, 0},   /* Widget::GetChild */
	{LIB_WIDGET, 0x627CDA4E, 0},   /* Widget::SetColor */
	{LIB_WIDGET, 0x440A9334, 0},   /* Plane::SetTexture */
	{LIB_WIDGET, 0x60C533C8, 0},   /* Plane::TypeName */
	{LIB_GRAPHICS, 0x7C8B2A63, 0}, /* Surface::Surface(pool, ...) */
	{LIB_GRAPHICS, 0xE57728C4, 0}, /* Surface::Copy */
	{LIB_GRAPHICS, 0x29FC820B, 0}, /* Surface::AddRef */
	{LIB_GRAPHICS, 0xCDE30B64, 0}, /* gutil::GetDefaultSurfacePool */
	{LIB_STDC, 0xFC5CD359, 0},     /* operator new */
};

typedef void *(*FindFn)(const char *);
typedef void (*RegisterFn)(void (*)(void *), void *);
typedef void *(*GetChildFn)(void *, int);
typedef int (*SetColorFn)(void *, const float *, void *, int, int, float, void *, void *) SONY;
typedef int (*SetTextureFn)(void *, void *const *, int, uint32_t);
typedef const char *(*TypeNameFn)(void);
typedef int (*IsInheritFn)(void *, const char *);
typedef const char *(*GetTypeNameFn)(void *);
typedef void *(*SurfaceFn)(void *, void *, int, int, int, int, int, int, int);
typedef int (*CopyFn)(void *, int, const void *, int, int, int);
typedef int (*AddRefFn)(void *);
typedef void *(*PoolFn)(void);
typedef void *(*NewFn)(uint32_t);

/* Where things are in a Plugin and a Widget, in bytes. */
#define PLUGIN_PAGES 160 /* array of {page, view priority, page priority}, then its count */
#define W_SIZE 72        /* four floats */
#define W_ID 332
#define W_PARENT 360
#define W_CHILDREN 372
#define W_SHOW_ALPHA 416
#define W_COLOR 432      /* 0xRRGGBBAA */
#define VT_IS_INHERIT (0x64 / 4)
#define VT_TYPE_NAME (0x68 / 4)

#define U32(p, at) (*(const uint32_t *)((const char *)(p) + (at)))
#define F32(p, at) (*(const float *)((const char *)(p) + (at)))

/* ---- log ---- */

static int log_bytes;

static void log_open(void) {
	SceUID fd = sceIoOpen(VC_LOG, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
	if (fd >= 0)
		sceIoClose(fd);
}

static void log_line(const char *fmt, ...) {
	char line[192];
	va_list ap;
	if (log_bytes > 24 * 1024)
		return;
	va_start(ap, fmt);
	int n = sceClibVsnprintf(line, sizeof(line) - 1, fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if (n > (int)sizeof(line) - 2)
		n = sizeof(line) - 2;
	line[n++] = '\n';
	SceUID fd = sceIoOpen(VC_LOG, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
	if (fd < 0)
		return;
	sceIoWrite(fd, line, n);
	sceIoClose(fd);
	log_bytes += n;
}

/* ---- the colour and the crash guard ---- */

static uint32_t colour; /* 0xRRGGBB */

static int read_file(const char *path, char *buf, int cap) {
	SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
	if (fd < 0)
		return -1;
	int n = sceIoRead(fd, buf, cap - 1);
	sceIoClose(fd);
	if (n < 0)
		return -1;
	buf[n] = 0;
	return n;
}

static int guard_read(void) {
	char b[4];
	return read_file(VC_GUARD, b, sizeof(b)) > 0 && b[0] >= '0' && b[0] <= '9' ? b[0] - '0' : 0;
}

static void guard_write(int n) {
	char c = '0' + (n > 9 ? 9 : n);
	SceUID fd = sceIoOpen(VC_GUARD, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
	if (fd < 0)
		return;
	sceIoWrite(fd, &c, 1);
	sceIoClose(fd);
}

/* ---- looking at pointers before following them ---- */

static int can_ask = -1; /* whether the system can say if a heap address is real */
static uint32_t paf_text, paf_text_size;

static int address_known(const void *p) {
	return sceKernelFindMemBlockByAddr(p, 0) >= 0;
}

static int is_object(const void *p) {
	uint32_t v = (uint32_t)p;
	if (v < 0x80000000u || v >= 0xF0000000u || (v & 3))
		return 0;
	return can_ask != 1 || address_known(p);
}

/* A widget of one of ScePaf's own kinds: its function table is inside ScePaf. */
static int is_paf_widget(const void *w) {
	uint32_t vt = U32(w, 0);
	return !(vt & 3) && vt - paf_text < paf_text_size;
}

static int is_plane(void *w) {
	const uint32_t *vt = (const uint32_t *)U32(w, 0);
	return ((IsInheritFn)vt[VT_IS_INHERIT])(w, ((TypeNameFn)paf[F_PLANE_TYPE].fn)()) & 0xFF;
}

/* ---- painting ---- */

#define SIDE 16
static void *flat;    /* the texture in the chosen colour, kept while Settings runs */
static int flat_tried;
static int painted;   /* backgrounds given the colour, counted once a page */

static void make_flat(void) {
	static uint32_t px[SIDE * SIDE];
	flat_tried = 1;
	/* red in the lowest byte, solid alpha */
	uint32_t c = 0xFF000000u | (colour & 0xFF) << 16 | (colour & 0xFF00) | (colour >> 16 & 0xFF);
	for (int i = 0; i < SIDE * SIDE; i++)
		px[i] = c;
	void *pool = ((PoolFn)paf[F_POOL].fn)();
	void *s = pool ? ((NewFn)paf[F_NEW].fn)(0x400) : NULL; /* more than a Surface needs */
	if (!s) {
		log_line("texture: no memory (pool %p)", pool);
		return;
	}
	sceClibMemset(s, 0, 0x400);
	((SurfaceFn)paf[F_SURFACE].fn)(s, pool, SIDE, SIDE, 4 /* RGBA8888 */, 1 /* linear */, 1, 1, 0);
	((AddRefFn)paf[F_ADD_REF].fn)(s); /* ours, never given back */
	int rc = ((CopyFn)paf[F_COPY].fn)(s, 0, px, 1, SIDE * 4, 0);
	log_line("texture: 0x%08X", rc);
	if (rc >= 0)
		flat = s;
}

static uint32_t done_ids[32];
static int done_n;

static void paint(void *w, uint32_t page) {
	uint32_t c = U32(w, W_COLOR), id = U32(w, W_ID);
	/* Faint or near black: the shade behind a message, not a background. */
	if ((c & 0xFF) < 0xE0 || ((c >> 24) < 0x30 && (c >> 16 & 0xFF) < 0x30 && (c >> 8 & 0xFF) < 0x30))
		return;
	if (!flat_tried)
		make_flat();
	if (!flat)
		return;
	int rc = ((SetTextureFn)paf[F_SET_TEXTURE].fn)(w, &flat, 0, 0);
	if (rc >= 0 && (c >> 8) != 0xFFFFFF) {
		float white[4] __attribute__((aligned(16))) = {1, 1, 1, (float)(c & 0xFF) / 255.0f};
		((SetColorFn)paf[F_SET_COLOR].fn)(w, white, NULL, 0x10001 /* ANIM_COLOR */, 0, 0.0f, NULL, NULL);
	}
	for (int i = 0; i < done_n; i++)
		if (done_ids[i] == (page ^ id))
			return;
	if (done_n < 32) {
		done_ids[done_n++] = page ^ id;
		painted++;
		log_line("PAINTED page %08X plane %08X colour was %08X result 0x%08X", (unsigned)page, (unsigned)id,
		         (unsigned)c, rc);
	}
}

/* ---- going through Settings' pages ---- */

#define PAINT_DEPTH 4
#define LOG_DEPTH 5
static int visited, layout_bad, layout_good;

static void walk(void *w, int depth, uint32_t page, int log, int may_paint) {
	if (++visited > 300)
		return;
	float wide = F32(w, W_SIZE), high = F32(w, W_SIZE + 4);
	int ours = is_paf_widget(w);
	if (log) {
		const char *type = ours ? ((GetTypeNameFn)((const uint32_t *)U32(w, 0))[VT_TYPE_NAME])(w) : "?";
		log_line("%d %08X %s %dx%d col %08X show %d", depth, (unsigned)U32(w, W_ID), type ? type : "?", (int)wide,
		         (int)high, (unsigned)U32(w, W_COLOR), (int)(F32(w, W_SHOW_ALPHA) * 100));
	}
	if (may_paint && ours && wide >= 900 && wide <= 2000 && high >= 480 && high <= 1200 && is_plane(w))
		paint(w, page);
	if (depth >= (log ? LOG_DEPTH : PAINT_DEPTH))
		return;
	int n = (int)U32(w, W_CHILDREN);
	if (n < 0 || n > 1024)
		return;
	for (int i = 0; i < n && visited <= 300; i++) {
		void *c = ((GetChildFn)paf[F_GET_CHILD].fn)(w, i);
		if (!is_object(c))
			return;
		if ((void *)U32(c, W_PARENT) != w) {
			/* A child has to name its parent. If even the first doesn't, this
			 * firmware lays widgets out another way: stop for good. */
			if (layout_good)
				continue;
			layout_bad = 1;
			log_line("STOPPED: widgets are laid out differently here (depth %d)", depth);
			return;
		}
		layout_good = 1;
		walk(c, depth + 1, page, log, may_paint);
		if (layout_bad)
			return;
	}
}

/* The parts of Settings: known ones, then any other it loads. */
static char names[24][40] = {"system_settings_main", "system_settings_core", "system_settings_plugin"};
static int names_n = 3;
static uint32_t logged_pages[24];
static int logged_n;

static void look(void) {
	visited = 0;
	for (int k = 0; k < names_n; k++) {
		void *p = ((FindFn)paf[F_FIND].fn)(names[k]);
		if (!p)
			continue;
		if (can_ask < 0) /* PAF says this one is real: does the system know it? */
			can_ask = address_known(p) ? 1 : 0;
		if (!is_object(p))
			continue;
		const uint32_t *pages = (const uint32_t *)U32(p, PLUGIN_PAGES);
		uint32_t n = U32(p, PLUGIN_PAGES + 4);
		if (!n || n > 64 || !is_object(pages))
			continue;
		/* Theme & Background shows wallpapers full screen: those stay. */
		int may_paint = sceClibStrcmp(names[k], "theme_settings_plugin") != 0;
		for (uint32_t i = 0; i < n; i++) {
			void *page = (void *)pages[i * 3];
			if (!is_object(page))
				continue;
			uint32_t id = U32(page, W_ID);
			int log = logged_n < 24;
			for (int j = 0; j < logged_n; j++)
				if (logged_pages[j] == id)
					log = 0;
			if (log) {
				logged_pages[logged_n++] = id;
				log_line("page %08X of %s", (unsigned)id, names[k]);
			}
			walk(page, 0, id, log, may_paint);
			if (layout_bad)
				return;
		}
	}
}

static int frames;

static void frame(void *arg) {
	(void)arg;
	frames++;
	if (frames == 1)
		guard_write(guard_read() + 1);
	if (frames == 120) {
		guard_write(0);
		log_line("two seconds, all well: %d painted", painted);
	}
	if (!layout_bad && frames % 3 == 0)
		look();
}

/* ---- starting: once Settings loads its first PAF plugin, on its own thread ---- */

enum { H_SYSMODULE, H_MODULE, H_SYNC, H_ASYNC, H_COUNT };
static tai_hook_ref_t refs[H_COUNT];
static SceUID uids[H_COUNT] = {-1, -1, -1, -1};
static int started;

static int find_paf(void) {
	tai_module_info_t ti;
	SceKernelModuleInfo mi;
	for (int i = 0; i < F_COUNT; i++) {
		int rc = taiGetModuleExportFunc("ScePaf", paf[i].lib, paf[i].nid, &paf[i].fn);
		if (rc < 0 || !paf[i].fn) {
			log_line("STOPPED: function %d not found (0x%08X)", i, rc);
			return 0;
		}
	}
	sceClibMemset(&ti, 0, sizeof(ti));
	ti.size = sizeof(ti);
	sceClibMemset(&mi, 0, sizeof(mi));
	mi.size = sizeof(mi);
	if (taiGetModuleInfo("ScePaf", &ti) < 0 || sceKernelGetModuleInfo(ti.modid, &mi) < 0) {
		log_line("STOPPED: ScePaf can't be read");
		return 0;
	}
	paf_text = (uint32_t)mi.segments[0].vaddr;
	paf_text_size = mi.segments[0].memsz;
	return 1;
}

/* param is a Plugin::InitParam, whose first word points at the plugin's name. */
static void plugin_loading(const void *param) {
	const char *name = param ? *(const char *const *)param : NULL;
	if (name && name[0] && names_n < 24) {
		int known = 0;
		for (int i = 0; i < names_n; i++)
			known |= sceClibStrncmp(names[i], name, sizeof(names[0]) - 1) == 0;
		if (!known) {
			sceClibStrncpy(names[names_n], name, sizeof(names[0]) - 1);
			names_n++;
		}
		log_line("part: %s", name);
	}
	if (started)
		return;
	started = 1;
	if (find_paf())
		((RegisterFn)paf[F_REGISTER].fn)(frame, NULL);
}

static void sync_hook(const void *param, void *cb, int option) {
	plugin_loading(param);
	TAI_CONTINUE(void, refs[H_SYNC], param, cb, option);
}

static void async_hook(const void *param, void *cb, int option) {
	plugin_loading(param);
	TAI_CONTINUE(void, refs[H_ASYNC], param, cb, option);
}

static void paf_ready(void) {
	if (uids[H_SYNC] < 0)
		uids[H_SYNC] = taiHookFunctionImport(&refs[H_SYNC], TAI_MAIN_MODULE, LIB_TOPLEVEL, 0xBE479650, sync_hook);
	if (uids[H_ASYNC] < 0)
		uids[H_ASYNC] = taiHookFunctionImport(&refs[H_ASYNC], TAI_MAIN_MODULE, LIB_TOPLEVEL, 0xF702E40A, async_hook);
	log_line("paf ready: 0x%08X 0x%08X", uids[H_SYNC], uids[H_ASYNC]);
}

static int sysmodule_hook(int id, SceSize args, void *argp, const void *opt) {
	int rc = TAI_CONTINUE(int, refs[H_SYSMODULE], id, args, argp, opt);
	if (rc >= 0 && (uint32_t)id == 0x80000008u) /* PAF */
		paf_ready();
	return rc;
}

/* In case PAF came some other way: by now it is certainly there. */
static SceUID module_hook(const char *path, SceSize args, void *argp, int flags, void *opt, int *status) {
	SceUID rc = TAI_CONTINUE(SceUID, refs[H_MODULE], path, args, argp, flags, opt, status);
	if (rc >= 0 && uids[H_SYNC] < 0 && uids[H_ASYNC] < 0)
		paf_ready();
	return rc;
}

void _start() __attribute__((weak, alias("module_start")));
int module_start(SceSize argc, const void *args) {
	char cfg[64];
	tai_module_info_t ti;
	(void)argc;
	(void)args;
	sceClibMemset(&ti, 0, sizeof(ti));
	ti.size = sizeof(ti);
	if (taiGetModuleInfo("SceSettings", &ti) < 0)
		return SCE_KERNEL_START_NO_RESIDENT;
	if (read_file(VC_CONFIG, cfg, sizeof(cfg)) <= 0 || !vc_parse_colour(cfg, &colour))
		return SCE_KERNEL_START_NO_RESIDENT;
	log_open();
	log_line("Vita Colours " VC_VERSION ", colour %06X, Settings %08X", (unsigned)colour, (unsigned)ti.module_nid);
	if (guard_read() >= VC_GUARD_LIMIT) {
		log_line("STOPPED: Settings closed early %d times in a row. Save a colour in the app to try again.", guard_read());
		return SCE_KERNEL_START_NO_RESIDENT;
	}
	sceClibMemset(&ti, 0, sizeof(ti));
	ti.size = sizeof(ti);
	if (taiGetModuleInfo("ScePaf", &ti) >= 0)
		paf_ready();
	else
		uids[H_SYSMODULE] = taiHookFunctionImport(&refs[H_SYSMODULE], TAI_MAIN_MODULE, 0x03FCF19D, 0xC3C26339, sysmodule_hook);
	uids[H_MODULE] = taiHookFunctionImport(&refs[H_MODULE], TAI_MAIN_MODULE, 0xCAE9ACE6, 0x2DCC4AFA, module_hook);
	log_line("hooks: 0x%08X 0x%08X", uids[H_SYSMODULE], uids[H_MODULE]);
	return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args) {
	(void)argc;
	(void)args;
	for (int i = 0; i < H_COUNT; i++)
		if (uids[i] >= 0)
			taiHookRelease(uids[i], refs[i]);
	return SCE_KERNEL_STOP_SUCCESS;
}
