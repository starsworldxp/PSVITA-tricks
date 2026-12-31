/*
 * Vita Colours in the home screen (SceShell): the clock and the small icons
 * beside it, and nothing else.
 *
 * Version 0.2 did much more here and froze a real Vita, so this half now:
 * - switches itself off, on the card, before it does anything. Only after half
 *   a minute without trouble is it marked as having worked, and only when the
 *   person says so in the app does it start again after a restart;
 * - leaves the home screen alone for its first 15 seconds;
 * - sets the colour of six known widgets, never a texture, never a file.
 *
 * The parts of the status bar were learned from shoui520/psp2.
 */
#include "paf.h"

#include <psp2/kernel/processmgr.h>

#define NID_GET_TEXTURE 0x38FFFE8E /* Plugin::GetTexture(IDParam const &) */
#define ID_PARAM_HASH 12

#define PAGE_INFOBAR 0xFFD7E3F0u
#define INFORMATION_BAR 0x3A375CEFu
#define GROUP_PAGES 0x89588FB3u /* the house, then a small icon for each open app */
/* The battery's pictures, empty to full: the home screen asks for one every few
 * seconds on its drawing thread, which is where this starts. */
static const uint32_t CELLS[5] = {0x78600544, 0x4A8AE255, 0x9E9CFCAB, 0xF85F0B80, 0x56E72F16};
/* clock, Wi-Fi, network kind, the unnamed one beside it, flight mode, sound */
static const uint32_t ICONS[] = {0x89FFAD08, 0x814605C6, 0x75180C2C, 0x78317AF1, 0xC6F5E77C, 0x7E23DC95};
#define ICONS_N (sizeof(ICONS) / sizeof(ICONS[0]))

#define SECOND 1000000
#define WAIT (15 * SECOND)
#define TEST (30 * SECOND) /* from the first colour on */

static int icons_on, stopped, layout_good, started, confirmed;
static uint32_t icons; /* 0xRRGGBB */
static SceInt64 began, painted_at;
static SceIoStat loaded, last_seen;

/* ---- on, off, worked ---- */

static char state_read(void) {
	char b[4];
	return read_file(VC_HOME_STATE, b, sizeof(b)) == 1 ? b[0] : 0;
}

static int state_write(char c) {
	SceUID fd = sceIoOpen(VC_HOME_STATE, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
	if (fd < 0)
		return 0;
	int ok = sceIoWrite(fd, &c, 1) == 1;
	ok &= sceIoClose(fd) >= 0;
	sceIoSync("ur0:", 0); /* before a power cut can lose it */
	return ok && state_read() == c;
}

/* ---- the choice ---- */

static void load_choice(void) {
	char cfg[1024];
	icons_on = read_file(VC_CONFIG, cfg, sizeof(cfg)) > 0 && vc_colour(cfg, VC_ICONS, &icons);
	log_line("icons %d %06X", icons_on, (unsigned)icons);
}

/* The app saves settings.cfg last. Read once it has been the same for two looks. */
static void watch_choice(void) {
	SceIoStat now;
	sceClibMemset(&now, 0, sizeof(now));
	if (sceIoGetstat(VC_CONFIG, &now) < 0)
		sceClibMemset(&now, 0, sizeof(now));
#define SAME(a, b) ((a).st_size == (b).st_size && !sceClibMemcmp(&(a).st_mtime, &(b).st_mtime, sizeof((a).st_mtime)))
	if (SAME(now, last_seen) && !SAME(now, loaded)) {
		loaded = now;
		load_choice();
	}
	last_seen = now;
}

/* ---- the status bar ---- */

static struct { uint32_t id, rgb; } sony[ICONS_N + 1]; /* their colours before */
static unsigned sony_n;

static int apart(uint32_t a, uint32_t b) {
	for (int i = 0; i < 24; i += 8) {
		int d = (int)(a >> i & 0xFF) - (int)(b >> i & 0xFF);
		if (d > 1 || d < -1)
			return 1;
	}
	return 0;
}

static void tint(void *w) {
	uint32_t now = widget_rgb(w), id = U32(w, W_ID), want = icons;
	float alpha = F32(w, W_ALPHA);
	unsigned i = 0;
	if (!(alpha > 0.02f && alpha <= 1.0f)) { /* not showing */
		static int told;
		if (told < 12) {
			told++;
			log_line("%08X isn't showing (%08X)", (unsigned)id, (unsigned)U32(w, W_ALPHA));
		}
		return;
	}
	while (i < sony_n && sony[i].id != id)
		i++;
	if (!icons_on) {
		if (i == sony_n)
			return;
		want = sony[i].rgb;
	}
	if (!apart(now, want))
		return;
	int first = i == sony_n;
	if (first) {
		if (sony_n == ICONS_N + 1)
			return;
		sony[sony_n].id = id;
		sony[sony_n++].rgb = now;
		log_line("colouring %08X, was %06X, alpha %d", (unsigned)id, (unsigned)now, (int)(alpha * 100));
	}
	set_colour(w, want, alpha);
	if (first)
		log_line("  done, now %06X", (unsigned)widget_rgb(w));
	if (!painted_at)
		painted_at = sceKernelGetSystemTimeWide();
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
	int house = U32(group, W_ID) == GROUP_PAGES;
	for (int i = 0, n = children(group); i < n && !stopped; i++) {
		void *c = child(group, i);
		if (!c)
			return;
		if (house) {
			tint(c);
			return;
		}
		for (unsigned k = 0; k < ICONS_N; k++)
			if (U32(c, W_ID) == ICONS[k])
				tint(c);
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
			for (int k = 0, g = children(root); k < g && !stopped; k++) {
				void *group = child(root, k);
				if (!group)
					return;
				paint_group(group);
			}
		}
	}
}

/* ---- starting ---- */

static int frames, trial;

static void frame(void *arg) {
	(void)arg;
	SceInt64 now;
	if (stopped || ++frames % 15 || (now = sceKernelGetSystemTimeWide()) - began < WAIT)
		return;
	if (frames % 60 == 0)
		watch_choice();
	paint_bar();
	if (!confirmed && painted_at && now - painted_at > TEST) {
		confirmed = 1;
		log_line("half a minute, all well: %s", state_write(trial ? VC_HOME_WORKED : VC_HOME_KEEP) ? "noted" : "NOT noted");
	}
}

enum { H_TEXTURE, H_SYSMODULE, H_COUNT };
static tai_hook_ref_t refs[H_COUNT];
static SceUID uids[H_COUNT] = {-1, -1};
static int paf_good;

/* Only looks at what is asked for: Sony's answer always goes back as it is.
 * That is a pointer that counts who holds the texture, put where ret says. */
static void *texture_hook(void **ret, void *plugin, const void *id) {
	if (!started && paf_good && id) {
		uint32_t hash = U32(id, ID_PARAM_HASH);
		for (int i = 0; i < 5; i++)
			if (hash == CELLS[i] && !started) {
				started = 1;
				began = sceKernelGetSystemTimeWide();
				sceIoGetstat(VC_CONFIG, &loaded);
				last_seen = loaded;
				load_choice();
				((RegisterFn)paf[F_REGISTER].fn)(frame, NULL);
				log_line("started; waiting 15 seconds");
			}
	}
	return TAI_CONTINUE(void *, refs[H_TEXTURE], ret, plugin, id);
}

static void paf_ready(void) {
	if (paf_good || !(paf_good = paf_find()))
		return;
	uids[H_TEXTURE] = taiHookFunctionImport(&refs[H_TEXTURE], "SceShell", LIB_TOPLEVEL, NID_GET_TEXTURE, texture_hook);
	log_line("paf ready: %08X", (unsigned)uids[H_TEXTURE]);
}

static int sysmodule_hook(int id, SceSize args, void *argp, const void *opt) {
	int rc = TAI_CONTINUE(int, refs[H_SYSMODULE], id, args, argp, opt);
	if (rc >= 0 && (uint32_t)id == 0x80000008u) /* PAF */
		paf_ready();
	return rc;
}

int home_start(void) {
	tai_module_info_t ti;
	char state = state_read();
	if (state != VC_HOME_TRY && state != VC_HOME_KEEP)
		return 0;
	/* Off from here on, whatever happens. If that can't be written down, don't start. */
	if (!state_write(VC_HOME_OFF))
		return 0;
	trial = state == VC_HOME_TRY;
	log_open(VC_LOG_HOME);
	log_line("Vita Colours " VC_VERSION " in the home screen, %s", trial ? "a test" : "kept");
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
