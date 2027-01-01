/* A pretend home screen for plugin/home.c, run as real ARM code by tests/run_home.py. */
#include "../plugin/paf.h"
#include <psp2/io/dirent.h>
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
#define FILES 26
static char file_name[FILES][80], file_data[FILES][60000];
static int file_size[FILES], file_time[FILES], at[FILES];
static char last_open[200];
static int read_only;
static int find(const char *p) { for (int i = 0; i < FILES; i++) if (!sceClibStrcmp(file_name[i], p)) return i; return -1; }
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

int sceIoRemove(const char *p) { gone(p); return 0; }
int sceIoRename(const char *a, const char *b) { int i = find(a); if (i < 0 || find(b) >= 0) return -1; sceClibMemcpy(file_name[i], b, (SceSize)len(b) + 1); return 0; }
int sceIoMkdir(const char *p, SceMode m) { (void)p; (void)m; return 0; }
/* One folder, Sony's, with two pictures and something else. */
#define SONYS "vs0:app/NPXS10015/sce_sys/livearea/contents"
static int entry = -1;
SceUID sceIoDopen(const char *p) { if (sceClibStrcmp(p, SONYS)) return -1; entry = 0; return 50; }
int sceIoDclose(SceUID d) { CHECK(d == 50 && entry >= 0); entry = -1; return 0; }
int sceIoDread(SceUID d, SceIoDirent *e) {
	static const char *const N[] = {"bg0.png", "template.xml", "default_gate.png"};
	CHECK(d == 50 && entry >= 0);
	if (entry == 3) return 0;
	sceClibMemcpy(e->d_name, N[entry], (SceSize)len(N[entry]) + 1);
	entry++;
	return 1;
}

/* ---- the system and taiHEN ---- */
static SceInt64 clock_now;
SceInt64 sceKernelGetSystemTimeWide(void) { return clock_now; }
SceUID sceKernelFindMemBlockByAddr(const void *p, SceSize n) { (void)n; return (uint32_t)p >= 0x81000000u ? 1 : -1; }
int sceKernelGetModuleInfo(SceUID m, SceKernelModuleInfo *i) { (void)m; i->segments[0].vaddr = (void *)0x81000000; i->segments[0].memsz = 0x1000000; return 0; }
/* A hook's ref comes only after the hook is in: until then, whoever gets into it must wait. */
static tai_hook_ref_t *late, late_value;
static int waited;
int sceKernelDelayThread(SceUInt us) { (void)us; waited++; CHECK(late && waited < 5); if (late) *late = late_value; return 0; }
int taiGetModuleInfo(const char *n, tai_module_info_t *i) { (void)n; i->modid = 1; return 0; }

struct hooked { char module[12]; uint32_t nid; const void *fn; struct _tai_hook_user user; } hooks[10];
static int hooks_n;
static int sony_texture = 5;
static void *get_texture_real(void **ret, void *plugin, const void *id) { (void)plugin; (void)id; *ret = &sony_texture; return ret; }
/* Sony's picture loaders, each with a table of functions: two words, two others, CreateCache. */
typedef struct { const char *s; uint32_t n, pad; } Str;
typedef struct Loader { uintptr_t *table; int made; } Loader;
static int odd_table; /* another firmware's, with nothing known in it */
static char loaded_path[200];
static int other_called;
static int other(void) { other_called++; return 3; }
static int create_sony(Loader *l, const Str *path, void *to, const void *option, void *io, void *decode) {
	CHECK(l->made == 1 && to == &loaded_path && option == &odd_table && io == &waited && decode == &other_called && (int)path->n == len(path->s));
	sceClibMemcpy(loaded_path, path->s, path->n + 1);
	return 42;
}
static uintptr_t sony_table[12] = {0, 7, (uintptr_t)other, (uintptr_t)other, (uintptr_t)create_sony, 9, 9, 9, 9, 9, 9, 9};
static uintptr_t odd_functions[12] = {0, 7, (uintptr_t)other, (uintptr_t)other, (uintptr_t)other, 9, 9, 9, 9, 9, 9, 9};
static void *loader_real(Loader *l, const void *param) { CHECK(param == &odd_table); l->table = (odd_table ? odd_functions : sony_table) + 2; l->made = 1; return l; }
SceUID taiHookFunctionImportForUser(tai_hook_ref_t *ref, tai_hook_args_t *a) {
	/* A library is shared by every app: a hook in it crashes the others. */
	CHECK(!sceClibStrcmp(a->module, "SceShell"));
	struct hooked *h = &hooks[hooks_n++];
	sceClibMemcpy(h->module, a->module, 9);
	h->nid = a->func_nid;
	h->fn = a->hook_func;
	h->user.next = 0;
	h->user.old = a->func_nid == 0x38FFFE8E ? (void *)get_texture_real : (void *)loader_real;
	if (a->func_nid == 0x717BE37A) { hooks_n--; return -1; } /* only one of the two constructors is imported */
	late = ref;
	late_value = (tai_hook_ref_t)&h->user;
	void *got = 0;
	int before = waited;
	if (a->func_nid != 0x38FFFE8E) { Loader l; CHECK(((void *(*)(Loader *, const void *))h->fn)(&l, &odd_table) == &l && l.made == 1 && waited == before + 1); }
	else CHECK(((void *(*)(void **, void *, const void *))h->fn)(&got, 0, 0) == &got && got == &sony_texture && waited == before + 1);
	*ref = late_value;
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
static int painted; /* colours changed by the plugin */
static uint32_t was[14];
static void look(void) { for (int k = 0; k < 14; k++) if (all[k]->w[W_COLOR / 4] != was[k]) { painted++; was[k] = all[k]->w[W_COLOR / 4]; } }
/* As Sony's: the bytes red first, all FF whenever the colour is white, and the alpha beside them. */
static void colour_core(W *w, const float *c) {
	uint32_t v = 0;
	for (int i = 3; i >= 0; i--) v = v << 8 | (uint32_t)(c[i] * 255);
	if (c[0] == 1 && c[1] == 1 && c[2] == 1) v = 0xFFFFFFFF;
	w->w[W_COLOR / 4] = v;
	*(float *)&w->w[W_ALPHA / 4] = c[3];
	for (int k = 0; k < 14; k++) if (all[k] == w) was[k] = v;
}
static uint32_t heap[24][256] __attribute__((aligned(16)));
static int made, refs, pool;
static void *f_new(uint32_t n) { CHECK(n <= sizeof(heap[0]) && made < 24); return heap[made++]; }
static void *f_pool(void) { return &pool; }
static void *f_surface(void *s, void *p, int w, int h, int a, int b, int c, int d, int e) { CHECK(p == &pool && w % 8 == 0 && h > 0 && a == 4 && b == 1 && c == 1 && d == 1 && !e); return s; }
static int f_copy(void *s, int l, const void *px, int o, int stride, int f) { (void)s; (void)px; CHECK(!l && o == 1 && stride % 32 == 0 && !f); return 0; }
static int f_ref(void *s) { CHECK(s != 0); return ++refs; }
static int never(void) { CHECK(!"a function that isn't meant to be used"); return 0; }
int taiGetModuleExportFunc(const char *m, uint32_t lib, uint32_t nid, uintptr_t *fn) {
	(void)m; (void)lib;
	void *f = nid == 0x0B594581 ? (void *)create_sony : nid == 0x004D98CC ? (void *)f_find : nid == 0x6735B503 ? (void *)f_register : nid == 0xB8CA08DA ? (void *)f_child :
	          nid == 0xFC5CD359 ? (void *)f_new : nid == 0xCDE30B64 ? (void *)f_pool :
	          nid == 0x7C8B2A63 ? (void *)f_surface : nid == 0xE57728C4 ? (void *)f_copy : nid == 0x29FC820B ? (void *)f_ref : (void *)never;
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
static void run(int seconds) { for (int i = 0; i < seconds * 60; i++) { clock_now += 16667; if (callback) { callback(0); look(); } } }
static void save(const char *s) { put(VC_CONFIG, s, len(s)); }
static char state(const char *p) { int i = find(p); return i < 0 ? '-' : file_data[i][0]; }
static void states(const char *s) { for (int p = 0; p < HP_COUNT; p++) if (s[p] == '-') gone(VC_HOME_FILES[p]); else put(VC_HOME_FILES[p], s + p, 1); }
static int is(const char *s) { for (int p = 0; p < HP_COUNT; p++) if (state(VC_HOME_FILES[p]) != s[p]) return 0; return 1; }

typedef void *(*TextureHook)(void **, void *, const void *);
static TextureHook texture;
static void *battery_picture(void) {
	uint32_t id[4] = {0, 0, 0, 0x9E9CFCAB};
	void *got = 0;
	CHECK(texture(&got, plugin, id) == &got);
	return got;
}
/* Nothing of a part may show before it is off on the card. */
static int bar_pink(void) { return near(RGB(root), 0xEABEF3); }
static int icons_pink(void) { return near(RGB(clock), 0xE538B1); }
static void one_at_a_time(void) {
	int off = 0;
	for (int p = 0; p < HP_COUNT; p++) off += state(VC_HOME_FILES[p]) == VC_OFF;
	CHECK(off <= 1);
	if (state(VC_HOME_FILES[HP_ICONS]) == VC_TRY) CHECK(!icons_pink());
	if (state(VC_HOME_FILES[HP_BAR]) == VC_TRY) CHECK(!bar_pink());
	if (state(VC_HOME_FILES[HP_BATTERY]) == VC_TRY) CHECK(battery_picture() == &sony_texture);
}

#define BG SONYS "/bg0.png"
static Loader loader[6];
/* The home screen makes its six while it starts. */
static void make_loaders(void) {
	void *(*fn)(Loader *, const void *) = (void *(*)(Loader *, const void *))hooked("SceShell", 0x29644C6E);
	CHECK(fn != 0);
	for (int i = 0; fn && i < 6; i++) CHECK(fn(&loader[i], &odd_table) == &loader[i]);
}
/* Opens a picture as a page does, and tells which file was loaded. */
static int loads(const char *path, const char *from) {
	Str s = {path, (uint32_t)len(path), 0};
	Loader *l = &loader[2];
	typedef int (*Create)(Loader *, const Str *, void *, const void *, void *, void *);
	CHECK(((Create)l->table[2])(l, &s, loaded_path, &odd_table, &waited, &other_called) == 42);
	CHECK(((int (*)(void))l->table[0])() == 3 && ((int (*)(void))l->table[1])() == 3 && l->table[-1] == 7);
	return !sceClibStrcmp(loaded_path, from);
}
static void page_checks(void) {
	CHECK(loads(BG, VC_LIVE "/bg0.png"));
	CHECK(loads("ur0:appmeta/NPXS10015/livearea/contents/bg0.png", VC_LIVE "/bg0.png"));
	CHECK(loads(SONYS "/other.png", SONYS "/other.png")); /* no copy: Sony's */
	CHECK(loads("vs0:app/NPXS10014/sce_sys/livearea/contents/bg0.png", "vs0:app/NPXS10014/sce_sys/livearea/contents/bg0.png"));
	CHECK(loads("ux0:data/x.png", "ux0:data/x.png") && loads("", ""));
}

/* T: everything is new. K: everything is kept. Letters after those: starts it must
 * handle on its own; X is a card that can't be written. */
int test_main(int how) {
	uint32_t id[4] = {0, 0, 0, 0x12345678};
	void *got = 0;
	page.w[W_ID / 4] = 0xFFD7E3F0;
	page.w[0] = root.w[0] = button.w[0] = 0x81000000; /* a function table inside ScePaf */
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
	save("settings=E647B6\nicons=E538B1\nbar=EABEF3\nbattery=E538B1\nsaved=1\n");
	put(VC_CELLS, 0, VC_CELL_W * VC_CELL_H * VC_CELL_N * 4);

	put(BG, "SONY", 4);
	put(SONYS "/default_gate.png", "GATE", 4);

	if (how == 'F') { /* the last start froze on the battery: that one off, the new ones wait, the kept ones go on */
		states("K0TTT");
		put(VC_BOOT, "0", 1);
		CHECK(home_start() == 1 && is("KFPPP") && state(VC_BOOT) == '1');
		texture = (TextureHook)hooked("SceShell", 0x38FFFE8E);
		battery_picture();
		run(100);
		CHECK(icons_pink() && !bar_pink() && battery_picture() == &sony_texture && !made && hooks_n == 2);
		CHECK(is("KFPPP") && state(VC_BOOT) == '0');
		states("KFTPP"); /* saved again */
		save("settings=E647B6\nicons=E538B1\nbar=EABEF3\nbattery=E538B1\nsaved=2\n");
		run(8);
		CHECK(is("KF0PP") && !bar_pink() && battery_picture() == heap[2]);
		goto end;
	}
	if (how == 'B') { /* a kept part freezes the start, twice in a row */
		states("KKKKK");
		CHECK(home_start() == 1 && state(VC_BOOT) == '1');
		CHECK(home_start() == 1 && state(VC_BOOT) == '2');
		hooks_n = 0;
		CHECK(home_start() == 0 && !hooks_n && is("KKKKK"));
		goto end;
	}
	if (how == '-' || how == 'P') { /* nothing wanted, or only what waits */
		states(how == 'P' ? "PFP-P" : "-----");
		CHECK(home_start() == 0 && !hooks_n && state(VC_BOOT) == '-');
		goto end;
	}
	if (how == 'X') {
		states("TTTTT");
		put(VC_BOOT, "0", 1);
		read_only = 1;
		CHECK(home_start() == 0 && !hooks_n);
		goto end;
	}
	if (how == 'W') { /* came through, and nobody has answered yet: goes on all the same */
		put(VC_LOG_HOME, "BEFORE", 6);
		put(VC_LOG_BEFORE, "OLDER", 5);
		states("WWWKW");
		CHECK(home_start() == 1 && !sceClibStrncmp(file_data[find(VC_LOG_BEFORE)], "BEFORE", 6));
		texture = (TextureHook)hooked("SceShell", 0x38FFFE8E);
		battery_picture();
		run(60);
		CHECK(icons_pink() && bar_pink() && battery_picture() == heap[2] && is("WWWKW") && state(VC_BOOT) == '0');
		goto end;
	}
	if (how == 'D') { /* picture loaders that are different: the page stays Sony's, and the rest works */
		put(VC_LIVE "/bg0.png", "PINK", 4);
		states("KKKKK");
		odd_table = 1;
		CHECK(home_start() == 1);
		make_loaders();
		for (int i = 0; i < 6; i++) CHECK(loader[i].table == odd_functions + 2);
		texture = (TextureHook)hooked("SceShell", 0x38FFFE8E);
		battery_picture();
		run(40);
		CHECK(icons_pink() && is("KKKKK") && state(VC_BOOT) == '0');
		goto end;
	}
	if (how == 'S') { /* a fade is never cut short */
		states("K----");
		CHECK(home_start() == 1);
		texture = (TextureHook)hooked("SceShell", 0x38FFFE8E);
		battery_picture();
		for (int i = 0; i < 1800; i++) {
			ALPHA(clock) = 0.1f + (float)(i % 900) / 1000;
			clock_now += 16667;
			callback(0);
			CHECK(!icons_pink());
		}
		ALPHA(clock) = 1;
		run(1);
		CHECK(icons_pink() && ALPHA(clock) == 1);
		goto end;
	}
	if (how == 'O') { /* turned off in the app while it was being tried */
		states("T----");
		CHECK(home_start() == 1);
		texture = (TextureHook)hooked("SceShell", 0x38FFFE8E);
		battery_picture();
		run(33);
		CHECK(is("0----") && icons_pink());
		states("-----");
		save("settings=E647B6\nsaved=2\n");
		run(40);
		CHECK(is("-----") && RGB(clock) == 0xFFFFFF);
		goto end;
	}
	if (how == 'K') put(VC_LIVE "/bg0.png", "PINK", 4);
	states(how == 'K' ? "KKKKK" : "TTTT-");
	CHECK(home_start() == 1 && hooks_n == 2);
	make_loaders();
	texture = (TextureHook)hooked("SceShell", 0x38FFFE8E);
	CHECK(texture(&got, plugin, id) == &got && got == &sony_texture && !callback);
	CHECK(battery_picture() == &sony_texture && callback);
	run(14);
	CHECK(!painted && !made && hooks_n == 2); /* hands off at first */
	if (how == 'K') {
		run(3);
		CHECK(icons_pink() && bar_pink() && battery_picture() == heap[2] && made == 5);
		CHECK(near(RGB(wifi), 0xE538B1) && near(RGB(house), 0xE538B1) && ALPHA(house) == 0.8f && ALPHA(root) == 0.6f && painted == 4);
		page_checks();
		run(60);
		CHECK(is("KKKKK") && state(VC_BOOT) == '0' && made == 5 && painted == 4);
		float grey[4] = {1, 1, 1, 1};
		colour_core(&clock, grey); /* Sony sets it again */
		run(1);
		CHECK(icons_pink() && painted == 5);
		int before = refs;
		battery_picture();
		CHECK(refs == before + 1); /* one count for the one who asked */
		save("settings=E647B6\nicons=E538B1\nbar=EABEF3\nbattery=E538B1\nsaved=9\n");
		run(4);
		CHECK(made == 5); /* the same battery: no new textures */
		put(VC_CELLS, 0, VC_CELL_W * VC_CELL_H * VC_CELL_N * 4);
		save("settings=E647B6\nicons=E538B1\nbar=EABEF3\nbattery=E538B1\nsaved=10\n");
		run(4);
		CHECK(made == 10 && battery_picture() == heap[7]);
		states("K----");
		save("icons=00FF00\nsaved=2\n"); /* changed in the app: seen without a restart */
		run(4);
		CHECK(near(RGB(clock), 0x00FF00) && RGB(root) == 0xFFFFFF && ALPHA(root) == 0.6f && battery_picture() == &sony_texture);
		states("-----");
		gone(VC_CONFIG); /* back to normal */
		run(4);
		CHECK(RGB(clock) == 0xFFFFFF && near(RGB(house), 0xF6F6F6) && near(RGB(wifi), 0xF6F6F6) && ALPHA(house) == 0.8f);
		int p = painted;
		run(4);
		CHECK(painted == p);
		goto end;
	}
	run(15);
	CHECK(!painted && !made && state(VC_BOOT) == '1' && is("TTTT-"));
	for (int i = 0; i < 400; i++) { /* a quarter of a second at a time */
		clock_now += 16667 * 15 - 1;
		for (int k = 0; k < 15; k++) callback(0);
		look();
		one_at_a_time();
	}
	CHECK(is("WWWK-") && state(VC_BOOT) == '0');
	CHECK(icons_pink() && bar_pink() && battery_picture() == heap[2] && made == 5 && hooks_n == 2);
	CHECK(RGB(battery) != 0xE538B1 && RGB(fill) == 0xFFFFFF && RGB(button) == 0xFFFFFF && ALPHA(dots) == 0 && ALPHA(status) == 0);
	int c = find(VC_SONY "/bg0.png"), g = find(VC_SONY "/default_gate.png");
	CHECK(state(VC_SONY_DONE) == '2' && c >= 0 && g >= 0 && file_size[c] == 4 && !sceClibStrncmp(file_data[c], "SONY", 4) && !sceClibStrncmp(file_data[g], "GATE", 4));
	CHECK(find(VC_SONY "/template.xml") < 0 && loads(BG, BG));

	put(VC_LIVE "/bg0.png", "PINK", 4); /* the app: the rest kept, now the page, without a restart */
	states("KKKKT");
	save("settings=E647B6\nicons=E538B1\nbar=EABEF3\nbattery=E538B1\nsaved=3\n");
	run(60);
	CHECK(is("KKKKT") && hooks_n == 2); /* not opened yet: nothing to tell */
	page_checks();
	CHECK(is("KKKK0")); /* off on the card while it opens for the first time */
	run(14);
	CHECK(is("KKKKW"));
	page_checks();
	run(30);
	CHECK(is("KKKKW"));
	states("KKKK-"); /* turned off in the app */
	save("icons=E538B1\nsaved=4\n");
	run(4);
	CHECK(loads(BG, BG));
end:
	num(checks);
	out(" checks, ");
	num(bad);
	out(" failed\n");
	return bad;
}
