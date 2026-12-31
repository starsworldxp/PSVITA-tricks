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
static int read_only;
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
	if (read_only && (f & SCE_O_WRONLY)) return -1;
	if (f & SCE_O_TRUNC) file_size[i] = 0;
	at[i] = f & SCE_O_APPEND ? file_size[i] : 0;
	return i + 1;
}
int sceIoSync(const char *d, unsigned int u) { (void)d; (void)u; return 0; }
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
static void (*callback)(void *);
static void *f_find(const char *n) { return sceClibStrcmp(n, "indicator_plugin") ? 0 : plugin; }
static void f_register(void (*f)(void *), void *a) { (void)a; callback = f; }
static void *f_child(W *w, int i) { for (int k = 0; k < 14; k++) if (all[k] == w) return kids[k][i]; return 0; }
static int painted;
/* As Sony's: the bytes red first, all FF whenever the colour is white, and the alpha beside them. */
static void colour_core(W *w, const float *c) {
	uint32_t v = 0;
	for (int i = 3; i >= 0; i--) v = v << 8 | (uint32_t)(c[i] * 255);
	if (c[0] == 1 && c[1] == 1 && c[2] == 1) v = 0xFFFFFFFF;
	w->w[W_COLOR / 4] = v;
	*(float *)&w->w[W_ALPHA / 4] = c[3];
}
SONY static int f_colour(W *w, const float *c, void *t, int type, int m, float d, void *l, void *u) {
	CHECK(!t && type == 0x10001 && !m && d == 0 && !l && !u && !((uint32_t)c & 15));
	colour_core(w, c);
	painted++;
	return 0;
}
static int never(void) { CHECK(!"a texture made or set in the home screen"); return 0; }
int taiGetModuleExportFunc(const char *m, uint32_t lib, uint32_t nid, uintptr_t *fn) {
	(void)m; (void)lib;
	void *f = nid == 0x004D98CC ? (void *)f_find : nid == 0x6735B503 ? (void *)f_register : nid == 0xB8CA08DA ? (void *)f_child :
	          nid == 0x627CDA4E ? (void *)f_colour : (void *)never;
	*fn = (uintptr_t)f;
	return 0;
}
static void add(W *to, W *w, uint32_t id, float grey, float alpha) {
	int k = 0;
	float c[4] = {grey, grey, grey, alpha};
	while (all[k] != to) k++;
	w->w[W_ID / 4] = id;
	colour_core(w, c);
	w->w[W_PARENT / 4] = (uint32_t)to;
	kids[k][to->w[W_CHILDREN / 4]++] = w;
}
#define RGB(x) (widget_rgb(&(x)))
#define ALPHA(x) (*(float *)&(x).w[W_ALPHA / 4])
static int near(uint32_t a, uint32_t b) {
	for (int i = 0; i < 24; i += 8) { int d = (int)(a >> i & 255) - (int)(b >> i & 255); if (d > 1 || d < -1) return 0; }
	return 1;
}
static void run(int seconds) { for (int i = 0; i < seconds * 60; i++) { clock_now += 16667; if (callback) callback(0); } }
static void save(const char *s) { put(VC_CONFIG, s, len(s)); }
static char state(void) { int i = find(VC_HOME_STATE); return i < 0 ? 0 : file_data[i][0]; }

typedef void *(*TextureHook)(void **, void *, const void *);

/* how: T or K as the app writes them, or a letter it must not start on; X is a card that can't be written */
int test_main(int how) {
	uint32_t id[4] = {0, 0, 0, 0x12345678};
	void *got = 0;
	char c = (char)how;
	page.w[W_ID / 4] = 0xFFD7E3F0;
	add(&page, &root, 0x3A375CEF, 1, 0.6f);
	add(&root, &wifi_group, 0x6B85F455, 1, 0);
	add(&wifi_group, &wifi, 0x814605C6, 0.965f, 1);
	add(&wifi, &wifi_in, 0x51515151, 0.965f, 0.5f);
	add(&wifi_group, &dots, 0x75180C2C, 0.965f, 0); /* there, but not showing */
	add(&root, &status, 0xD62FC4E9, 1, 0);
	add(&status, &battery, 0x91728B71, 0.965f, 1);
	add(&battery, &fill, 0xFF5AB9B2, 1, 1);
	add(&status, &clock, 0x89FFAD08, 1, 1);
	add(&root, &app_icon, 0x89588FB3, 1, 0);
	add(&app_icon, &house, 2, 0.965f, 0.8f);
	add(&root, &corner_group, 0x5BA2D706, 1, 0);
	add(&corner_group, &button, 0x718CB7FF, 1, 1);
	pages[0] = (uint32_t)&page;
	plugin[PLUGIN_PAGES / 4] = (uint32_t)pages;
	plugin[PLUGIN_PAGES / 4 + 1] = 1;
	save("settings=E647B6\nicons=E538B1\nsaved=1\n");
	if (how != '-')
		put(VC_HOME_STATE, &c, 1);

	if (how != 'T' && how != 'K') {
		read_only = how == 'X';
		if (how == 'X')
			file_data[find(VC_HOME_STATE)][0] = 'T';
		CHECK(home_start() == 0 && hooks_n == 0);
		goto end;
	}
	CHECK(home_start() == 1);
	CHECK(state() == VC_HOME_OFF); /* off before anything is hooked or changed */
	CHECK(hooks_n == 1); /* and one hook only */
	TextureHook texture = (TextureHook)hooked("SceShell", 0x38FFFE8E);
	CHECK(texture != 0);
	CHECK(texture(&got, plugin, id) == &got && got == &sony_texture && !callback);
	id[3] = 0x9E9CFCAB;
	got = 0;
	CHECK(texture(&got, plugin, id) == &got && got == &sony_texture && callback); /* starts; the battery stays Sony's */
	run(14);
	CHECK(!painted && state() == VC_HOME_OFF); /* hands off at first */
	run(3);
	CHECK(near(RGB(clock), 0xE538B1) && near(RGB(wifi), 0xE538B1) && near(RGB(house), 0xE538B1));
	CHECK(ALPHA(clock) == 1 && ALPHA(house) == 0.8f);
	CHECK(painted == 3); /* each of the three once: not again and again */
	CHECK(RGB(root) == 0xFFFFFF && ALPHA(root) == 0.6f && ALPHA(wifi_group) == 0 && ALPHA(status) == 0 && ALPHA(app_icon) == 0);
	CHECK(ALPHA(dots) == 0 && near(RGB(battery), 0xF6F6F6) && RGB(fill) == 0xFFFFFF && RGB(button) == 0xFFFFFF && near(RGB(wifi_in), 0xF6F6F6));
	run(20);
	CHECK(painted == 3 && state() == VC_HOME_OFF); /* frozen before now: it stays off */
	run(15);
	CHECK(state() == (how == 'T' ? VC_HOME_WORKED : VC_HOME_KEEP));
	c = VC_HOME_KEEP;
	put(VC_HOME_STATE, &c, 1); /* the person: keep it */
	run(60);
	CHECK(state() == VC_HOME_KEEP);

	float grey[4] = {1, 1, 1, 1};
	colour_core(&clock, grey); /* Sony sets it again */
	run(1);
	CHECK(near(RGB(clock), 0xE538B1) && painted == 4);
	save("icons=00FF00\nsaved=2\n"); /* changed in the app: seen without a restart */
	run(4);
	CHECK(near(RGB(clock), 0x00FF00) && painted == 7);
	gone(VC_CONFIG); /* back to normal */
	run(4);
	CHECK(near(RGB(clock), 0xFFFFFF) && near(RGB(house), 0xF6F6F6) && near(RGB(wifi), 0xF6F6F6) && ALPHA(house) == 0.8f && painted == 10);
	run(4);
	CHECK(painted == 10);
end:
	num(checks);
	out(" checks, ");
	num(bad);
	out(" failed\n");
	return bad;
}
