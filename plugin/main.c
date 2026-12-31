/*
 * Vita Colours: the plugin.
 *
 * This half runs inside the Settings app, and home.c inside the home screen.
 * It gives Settings' full-screen background a flat texture in the chosen
 * colour, in memory. No system file is opened for writing, and nothing
 * outlives the Settings app closing.
 *
 * Settings is drawn by Sony's ScePaf library. Its functions are looked up by ID
 * while running, so if one is missing the plugin just does nothing. IDs and
 * field positions are from GrapheneCt/ScePaf-RE; when it is safe to start and
 * how to make a texture were learned from Engram (MIT, chazzarchibald-ops).
 *
 * Files, all in ur0:data/vitacolours, are listed in shared.h.
 */
#include "paf.h"

static uint32_t colour; /* 0xRRGGBB */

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
	flat = make_texture(px, SIDE, SIDE);
}

static uint32_t done_ids[32];
static int done_n;

/* What was painted lately. Giving a background its texture over and over, twenty times a
 * second, is needless work beside the thread that draws it. Every two seconds is enough,
 * in case Settings has changed it back. */
#define AGAIN 120
static int frames;
static struct { void *w; uint32_t page, id; int at; } lately[32];

static int fresh(void *w, uint32_t page, uint32_t id) {
	int oldest = 0;
	for (int i = 0; i < 32; i++) {
		if (lately[i].w == w && lately[i].page == page && lately[i].id == id && frames - lately[i].at < AGAIN)
			return 1;
		if (lately[i].at < lately[oldest].at)
			oldest = i;
	}
	lately[oldest].w = w;
	lately[oldest].page = page;
	lately[oldest].id = id;
	lately[oldest].at = frames;
	return 0;
}

static void paint(void *w, uint32_t page) {
	uint32_t c = __builtin_bswap32(U32(w, W_COLOR)), id = U32(w, W_ID);
	/* Faint or near black: the shade behind a message, not a background. */
	if ((c & 0xFF) < 0xE0 || ((c >> 24) < 0x30 && (c >> 16 & 0xFF) < 0x30 && (c >> 8 & 0xFF) < 0x30))
		return;
	if (!flat_tried)
		make_flat();
	if (!flat)
		return;
	if ((c >> 8) == 0xFFFFFF && fresh(w, page, id))
		return;
	int rc = ((SetTextureFn)paf[F_SET_TEXTURE].fn)(w, &flat, 0, 0);
	if (rc >= 0 && (c >> 8) != 0xFFFFFF)
		set_rgb(w, 0xFFFFFF);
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

static void frame(void *arg) {
	(void)arg;
	frames++;
	if (frames == 1)
		guard_write(VC_GUARD, guard_read(VC_GUARD) + 1);
	if (frames == 120) {
		guard_write(VC_GUARD, 0);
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
	if (paf_find())
		((RegisterFn)paf[F_REGISTER].fn)(frame, NULL);
}

static void sync_hook(const void *param, void *cb, int option) {
	plugin_loading(param);
	TAI_CONTINUE(void, ready(&refs[H_SYNC]), param, cb, option);
}

static void async_hook(const void *param, void *cb, int option) {
	plugin_loading(param);
	TAI_CONTINUE(void, ready(&refs[H_ASYNC]), param, cb, option);
}

static void paf_ready(void) {
	if (uids[H_SYNC] < 0)
		uids[H_SYNC] = taiHookFunctionImport(&refs[H_SYNC], TAI_MAIN_MODULE, LIB_TOPLEVEL, 0xBE479650, sync_hook);
	if (uids[H_ASYNC] < 0)
		uids[H_ASYNC] = taiHookFunctionImport(&refs[H_ASYNC], TAI_MAIN_MODULE, LIB_TOPLEVEL, 0xF702E40A, async_hook);
	log_line("paf ready: 0x%08X 0x%08X", uids[H_SYNC], uids[H_ASYNC]);
}

static int sysmodule_hook(int id, SceSize args, void *argp, const void *opt) {
	int rc = TAI_CONTINUE(int, ready(&refs[H_SYSMODULE]), id, args, argp, opt);
	if (rc >= 0 && (uint32_t)id == 0x80000008u) /* PAF */
		paf_ready();
	return rc;
}

/* In case PAF came some other way: by now it is certainly there. */
static SceUID module_hook(const char *path, SceSize args, void *argp, int flags, void *opt, int *status) {
	SceUID rc = TAI_CONTINUE(SceUID, ready(&refs[H_MODULE]), path, args, argp, flags, opt, status);
	if (rc >= 0 && uids[H_SYNC] < 0 && uids[H_ASYNC] < 0)
		paf_ready();
	return rc;
}

void _start() __attribute__((weak, alias("module_start")));
int module_start(SceSize argc, const void *args) {
	char cfg[1024];
	tai_module_info_t ti;
	(void)argc;
	(void)args;
	if (read_file(VC_CONFIG, cfg, sizeof(cfg)) <= 0)
		return SCE_KERNEL_START_NO_RESIDENT;
	sceClibMemset(&ti, 0, sizeof(ti));
	ti.size = sizeof(ti);
	if (taiGetModuleInfo("SceShell", &ti) >= 0)
		return home_start() ? SCE_KERNEL_START_SUCCESS : SCE_KERNEL_START_NO_RESIDENT;
	if (taiGetModuleInfo("SceSettings", &ti) < 0 || !vc_colour(cfg, VC_SETTINGS, &colour))
		return SCE_KERNEL_START_NO_RESIDENT;
	log_open(VC_LOG);
	log_line("Vita Colours " VC_VERSION ", colour %06X, Settings %08X", (unsigned)colour, (unsigned)ti.module_nid);
	if (guard_read(VC_GUARD) >= VC_GUARD_LIMIT) {
		log_line("STOPPED: Settings closed early %d times in a row. Save a colour in the app to try again.", guard_read(VC_GUARD));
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
	home_stop();
	return SCE_KERNEL_STOP_SUCCESS;
}
