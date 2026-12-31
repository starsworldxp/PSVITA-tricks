/* A pretend home screen for plugin/home.c, run as real ARM code by tests/run_home.py. */
#include "../plugin/paf.h"
#include <psp2/kernel/processmgr.h>
#include <stdarg.h>

static int bad, checks;
static void out(const char *s) {
	register const char *r0 __asm__("r0") = s;
	__asm__ volatile("svc 0" : : "r"(r0) : "memory");
}
static void num(int n) {
	char b[12];
	int i = 11;
	b[i] = 0;
	do b[--i] = (char)('0' + n % 10); while ((n /= 10) && i);
	out(b + i);
}
#define CHECK(c) do { checks++; if (!(c)) { bad++; out("FAILED line "); num(__LINE__); out(": " #c "\n"); } } while (0)

/* ---- C library ---- */
static int len(const char *s) { int n = 0; while (s[n]) n++; return n; }
int sceClibStrcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a - *b; }
int sceClibStrncmp(const char *a, const char *b, SceSize n) { for (; n; n--, a++, b++) { if (*a != *b) return *a - *b; if (!*a) break; } return 0; }
char *sceClibStrstr(const char *a, const char *b) { for (; *a; a++) if (!sceClibStrncmp(a, b, (SceSize)len(b))) return (char *)a; return 0; }
char *sceClibStrrchr(const char *s, int c) { const char *r = 0; for (; *s; s++) if (*s == c) r = s; return (char *)r; }
int sceClibMemcmp(const void *a, const void *b, SceSize n) { const char *x = a, *y = b; for (; n; n--) if (*x++ != *y++) return 1; return 0; }
void *sceClibMemset(void *d, int v, SceSize n) { volatile char *p = d; while (n--) *p++ = (char)v; return d; }
void *sceClibMemcpy(void *d, const void *s, SceSize n) { volatile char *p = d; const char *q = s; while (n--) *p++ = *q++; return d; }
int sceClibVsnprintf(char *d, SceSize n, const char *f, va_list ap) { /* just %s; the rest as it is */
	SceSize k = 0;
	for (; *f && k + 1 < n; f++) {
		if (f[0] == '%' && f[1] == 's') {
			for (const char *s = va_arg(ap, const char *); *s && k + 1 < n;) d[k++] = *s++;
			f++;
		} else
			d[k++] = *f;
	}
	d[k] = 0;
	return (int)k;
}
int sceClibSnprintf(char *d, SceSize n, const char *f, ...) { va_list ap; va_start(ap, f); int r = sceClibVsnprintf(d, n, f, ap); va_end(ap); return r; }

/* ---- files ---- */
static char file_name[12][80], file_data[12][60000];
static int file_size[12], file_time[12], at[12];
static char last_open[200];
static int find(const char *p) { for (int i = 0; i < 12; i++) if (!sceClibStrcmp(file_name[i], p)) return i; return -1; }
static int put(const char *p, const char *s, int n) {
	int i = find(p);
	if (i < 0) i = find("");
	sceClibMemcpy(file_name[i], p, (SceSize)len(p) + 1);
	if (s) sceClibMemcpy(file_data[i], s, (SceSize)n);
	file_size[i] = n;
	file_time[i]++;
	return i;
}
static void gone(const char *p) { int i = find(p); if (i >= 0) file_name[i][0] = 0; }
SceUID sceIoOpen(const char *p, int f, SceMode m) {
	(void)m;
	int i = find(p);
	sceClibMemcpy(last_open, p, (SceSize)len(p) + 1);
	if (i < 0) { if (!(f & SCE_O_CREAT)) return -1; i = put(p, 0, 0); }
	if (f & SCE_O_TRUNC) file_size[i] = 0;
	at[i] = f & SCE_O_APPEND ? file_size[i] : 0;
	return i + 1;
}
int sceIoClose(SceUID f) { (void)f; return 0; }
SceSSize sceIoRead(SceUID f, void *b, SceSize n) { int i = f - 1, left = file_size[i] - at[i]; if ((int)n > left) n = (SceSize)left; sceClibMemcpy(b, file_data[i] + at[i], n); at[i] += (int)n; return (SceSSize)n; }
SceSSize sceIoWrite(SceUID f, const void *b, SceSize n) { int i = f - 1; sceClibMemcpy(file_data[i] + at[i], b, n); at[i] += (int)n; file_size[i] = at[i]; file_time[i]++; return (SceSSize)n; }
int sceIoGetstat(const char *p, SceIoStat *st) { int i = find(p); sceClibMemcpy(last_open, p, (SceSize)len(p) + 1); if (i < 0) return -1; st->st_size = file_size[i]; st->st_mtime.microsecond = (unsigned)file_time[i]; return 0; }

/* ---- the system and taiHEN ---- */
static SceInt64 clock_now;
SceInt64 sceKernelGetSystemTimeWide(void) { return clock_now; }
SceUID sceKernelFindMemBlockByAddr(const void *p, SceSize n) { (void)n; return (uint32_t)p >= 0x81000000u ? 1 : -1; }
int sceKernelGetModuleInfo(SceUID m, SceKernelModuleInfo *i) { (void)m; i->segments[0].vaddr = (void *)0x81000000; i->segments[0].memsz = 0x1000000; return 0; }
int taiGetModuleInfo(const char *n, tai_module_info_t *i) { (void)n; i->modid = 1; return 0; }

struct hooked { char module[12]; uint32_t nid; const void *fn; struct _tai_hook_user user; } hooks[10];
static int hooks_n;
static SceUID open_real(const char *p, int f, SceMode m) { (void)f; (void)m; sceClibMemcpy(last_open, p, (SceSize)len(p) + 1); return 77; }
static SceUID async_real(const char *p, int f, SceMode m, void *o) { (void)o; return open_real(p, f, m); }
static int sony_texture = 5;
static void *get_texture_real(void **ret, void *plugin, const void *id) { (void)plugin; (void)id; *ret = &sony_texture; return ret; }
SceUID taiHookFunctionImportForUser(tai_hook_ref_t *ref, tai_hook_args_t *a) {
	struct hooked *h = &hooks[hooks_n++];
	sceClibMemcpy(h->module, a->module, 9);
	h->nid = a->func_nid;
	h->fn = a->hook_func;
	h->user.next = 0;
	h->user.old = a->func_nid == 0x38FFFE8E ? (void *)get_texture_real : a->func_nid == 0x6A7EA9FD ? (void *)async_real : a->func_nid == 0xBCA5B623 ? (void *)sceIoGetstat : (void *)open_real;
	*ref = (tai_hook_ref_t)&h->user;
	return hooks_n;
}
int taiHookRelease(SceUID u, tai_hook_ref_t r) { (void)u; (void)r; return 0; }
static const void *hooked(const char *m, uint32_t nid) { for (int i = 0; i < hooks_n; i++) if (hooks[i].nid == nid && !sceClibStrcmp(hooks[i].module, m)) return hooks[i].fn; return 0; }

/* ---- ScePaf ---- */
typedef struct W { uint32_t w[128]; } W;
static W page, root, wifi_group, wifi, wifi_in, status, clock, battery, fill, dots, house, app_icon, corner_group, button;
static void *kids[14][6];
static W *all[14] = {&page, &root, &wifi_group, &wifi, &wifi_in, &status, &clock, &battery, &fill, &dots, &house, &app_icon, &corner_group, &button};
static uint32_t plugin[64], pages[3];
static int made, refs, textured;
static void *button_texture;
static void (*callback)(void *);
static void *f_find(const char *n) { return sceClibStrcmp(n, "indicator_plugin") ? 0 : plugin; }
static void f_register(void (*f)(void *), void *a) { (void)a; callback = f; }
static void *f_child(W *w, int i) { for (int k = 0; k < 14; k++) if (all[k] == w) return kids[k][i]; return 0; }
SONY static int f_colour(W *w, const float *c, void *t, int type, int m, float d, void *l, void *u) {
	uint32_t v = 0;
	CHECK(!t && type == 0x10001 && !m && d == 0 && !l && !u && !((uint32_t)c & 15));
	for (int i = 0; i < 4; i++) v = v << 8 | (uint32_t)(c[i] * 255 + 0.5f);
	w->w[W_COLOR / 4] = v;
	return 0;
}
static int f_texture(void *w, void *const *t, int o, uint32_t i) { CHECK(w == &button && !o && !i); button_texture = *t; textured++; return 0; }
static void *f_surface(void *s, void *pool, int w, int h, int fmt, int order, int a, int b, int c) { (void)c; CHECK(pool && w % 8 == 0 && h > 0 && fmt == 4 && order == 1 && a == 1 && b == 1); made++; return s; }
static int f_copy(void *s, int m, const void *p, int a, int pitch, int b) { (void)s; (void)m; (void)a; (void)b; CHECK(p && (pitch == 480 || pitch == 192)); return 0; }
static int f_ref(void *s) { (void)s; return ++refs; }
static void *f_pool(void) { return &made; }
static uint32_t heap[14][256];
static void *f_new(uint32_t n) { static int k; CHECK(n <= 1024 && k < 14); return heap[k++]; }
int taiGetModuleExportFunc(const char *m, uint32_t lib, uint32_t nid, uintptr_t *fn) {
	(void)m; (void)lib;
	void *f = nid == 0x004D98CC ? (void *)f_find : nid == 0x6735B503 ? (void *)f_register : nid == 0xB8CA08DA ? (void *)f_child : nid == 0x627CDA4E ? (void *)f_colour :
	          nid == 0xC93254D2 ? (void *)f_texture : nid == 0x7C8B2A63 ? (void *)f_surface : nid == 0xE57728C4 ? (void *)f_copy : nid == 0x29FC820B ? (void *)f_ref :
	          nid == 0xCDE30B64 ? (void *)f_pool : nid == 0xFC5CD359 ? (void *)f_new : (void *)f_pool;
	*fn = (uintptr_t)f;
	return 0;
}
static void add(W *to, W *w, uint32_t id, uint32_t colour) {
	int k = 0;
	while (all[k] != to) k++;
	w->w[W_ID / 4] = id;
	w->w[W_COLOR / 4] = colour;
	w->w[W_PARENT / 4] = (uint32_t)to;
	kids[k][to->w[W_CHILDREN / 4]++] = w;
}
#define COLOUR(x) ((x).w[W_COLOR / 4])
static void run(int frames) { for (int i = 0; i < frames; i++) { clock_now += 16667; callback(0); } }
static void save(const char *s) { put(VC_CONFIG, s, len(s)); }

typedef void *(*TextureHook)(void **, void *, const void *);
typedef SceUID (*OpenHook)(const char *, int, SceMode);
typedef SceUID (*AsyncHook)(const char *, int, SceMode, void *);

int test_main(int again) {
	uint32_t id[4] = {0, 0, 0, 0x12345678};
	void *got = 0;
	page.w[W_ID / 4] = 0xFFD7E3F0;
	add(&page, &root, 0x3A375CEF, 0xC0C0D0FF);
	add(&root, &wifi_group, 0x6B85F455, 0xFFFFFF00);
	add(&wifi_group, &wifi, 0x75180C2C, 0xF6F6F6FF);
	add(&wifi, &wifi_in, 1, 0xF6F6F680);
	add(&root, &status, 0xD62FC4E9, 0xFFFFFF00);
	add(&status, &battery, 0x91728B71, 0xFFFFFFFF);
	add(&battery, &fill, 0xFF5AB9B2, 0xFFFFFFFF);
	add(&status, &clock, 0x89FFAD08, 0xF6F6F6FF);
	add(&root, &dots, 0x89588FB3, 0xFFFFFF00);
	add(&dots, &house, 2, 0xF6F6F6FF);
	add(&dots, &app_icon, 3, 0xFFFFFF80);
	add(&root, &corner_group, 0x5BA2D706, 0xFFFFFF00);
	add(&corner_group, &button, 0x718CB7FF, 0xFFFFFFFF);
	pages[0] = (uint32_t)&page;
	plugin[PLUGIN_PAGES / 4] = (uint32_t)pages;
	plugin[PLUGIN_PAGES / 4 + 1] = 1;

	save("settings=E647B6\nicons=E538B1\nbar=EABEF3\nbattery=E538B1\nsaved=1\n");
	put(VC_CORNER, 0, VC_CORNER_W * VC_CORNER_H * 4);
	put(VC_CELLS, 0, VC_CELL_W * VC_CELL_H * VC_CELL_N * 4);
	put(VC_LIVE "/bg0.png", "PINK", 4);
	if (again) { /* two crashes in a row: it has to stay out */
		put(VC_GUARD_HOME, "2", 1);
		CHECK(home_start() == 0 && hooks_n == 0);
		goto end;
	}
	CHECK(home_start() == 1);
	CHECK(file_data[find(VC_GUARD_HOME)][0] == '1');
	TextureHook texture = (TextureHook)hooked("SceShell", 0x38FFFE8E);
	OpenHook open = (OpenHook)hooked("ScePaf", 0x6C60AC61);
	AsyncHook async = (AsyncHook)hooked("ScePaf", 0x6A7EA9FD);
	CHECK(texture && open && async && hooked("ScePaf", 0xBCA5B623) && hooked("SceShell", 0x6C60AC61));

	CHECK(texture(&got, plugin, id) == &got && got == &sony_texture && !callback); /* any other texture: Sony's */
	id[3] = 0x9E9CFCAB;
	CHECK(texture(&got, plugin, id) == &got && got == heap[2] && callback && made == 6);
	int before = refs;
	texture(&got, plugin, id);
	CHECK(refs == before + 1 && made == 6); /* one count for the one who asked, no new texture */

	run(30);
	CHECK(COLOUR(root) == 0xEABEF3FF && COLOUR(wifi) == 0xE538B1FF && COLOUR(wifi_in) == 0xE538B180 && COLOUR(clock) == 0xE538B1FF);
	CHECK(COLOUR(house) == 0xE538B1FF && COLOUR(app_icon) == 0xFFFFFF80); /* the house, not an app's own icon */
	CHECK(COLOUR(battery) == 0xFFFFFFFF && COLOUR(fill) == 0xFFFFFFFF && COLOUR(wifi_group) == 0xFFFFFF00 && COLOUR(button) == 0xFFFFFFFF);
	CHECK(button_texture == heap[5]);
	COLOUR(clock) = 0xF6F6F6FF; /* Sony sets it again */
	run(10);
	CHECK(COLOUR(clock) == 0xE538B1FF);

	const char *bg = "vs0:app/NPXS10015/sce_sys/livearea/contents/bg0.png";
	run(700); /* twelve seconds */
	CHECK(file_data[find(VC_GUARD_HOME)][0] == '0');
	CHECK(open(bg, SCE_O_RDONLY, 0) == 77 && !sceClibStrcmp(last_open, VC_LIVE "/bg0.png"));
	CHECK(file_data[find(VC_GUARD_PAGE)][0] == '1');
	CHECK(async(bg, 0x10001, 0, 0) == 77 && !sceClibStrcmp(last_open, VC_LIVE "/bg0.png"));
	open("vs0:app/NPXS10015/sce_sys/livearea/contents/template.xml", SCE_O_RDONLY, 0);
	CHECK(!sceClibStrcmp(last_open, "vs0:app/NPXS10015/sce_sys/livearea/contents/template.xml")); /* no copy: Sony's */
	open("vs0:app/NPXS10014/sce_sys/livearea/contents/bg0.png", SCE_O_RDONLY, 0);
	CHECK(!sceClibStrcmp(last_open, "vs0:app/NPXS10014/sce_sys/livearea/contents/bg0.png")); /* another app's */
	open(bg, SCE_O_WRONLY, 0);
	CHECK(!sceClibStrcmp(last_open, bg)); /* never for writing */
	run(400);
	CHECK(file_data[find(VC_GUARD_PAGE)][0] == '0');

	save("icons=00FF00\nsaved=2\n"); /* changed in the app: seen without a restart */
	gone(VC_CELLS);
	run(200);
	CHECK(COLOUR(clock) == 0x00FF00FF && COLOUR(root) == 0xC0C0D0FF); /* the bar is Sony's again */
	texture(&got, plugin, id);
	CHECK(got == &sony_texture);
	gone(VC_CONFIG); /* back to normal */
	gone(VC_CORNER);
	run(200);
	CHECK(COLOUR(clock) == 0xF6F6F6FF && COLOUR(house) == 0xF6F6F6FF && COLOUR(wifi_in) == 0xF6F6F680);
	int t = textured;
	run(100);
	CHECK(textured == t);
end:
	num(checks);
	out(" checks, ");
	num(bad);
	out(" failed\n");
	return bad;
}
