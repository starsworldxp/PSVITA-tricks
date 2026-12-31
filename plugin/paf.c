#include "paf.h"

void *memset(void *d, int v, size_t n) { return sceClibMemset(d, v, n); }
void *memcpy(void *d, const void *s, size_t n) { return sceClibMemcpy(d, s, n); }

struct PafFunction paf[F_COUNT] = {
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
	{LIB_WIDGET, 0xC93254D2, 0},   /* Button::SetTexture */
};

/* ---- log ---- */

static int log_bytes;
static const char *log_path;

void log_open(const char *path) {
	log_path = path;
	SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
	if (fd >= 0)
		sceIoClose(fd);
}

void log_keep(const char *path) { log_path = path; }

void log_line(const char *fmt, ...) {
	char line[192];
	va_list ap;
	if (!log_path || log_bytes > 13 * 1024)
		return;
	va_start(ap, fmt);
	int n = sceClibVsnprintf(line, sizeof(line) - 1, fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if (n > (int)sizeof(line) - 2)
		n = sizeof(line) - 2;
	line[n++] = '\n';
	SceUID fd = sceIoOpen(log_path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
	if (fd < 0)
		return;
	sceIoWrite(fd, line, n);
	sceIoClose(fd);
	log_bytes += n;
}

/* ---- files and the crash guard ---- */

int read_file(const char *path, char *buf, int cap) {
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

int guard_read(const char *path) {
	char b[4];
	return read_file(path, b, sizeof(b)) > 0 && b[0] >= '0' && b[0] <= '9' ? b[0] - '0' : 0;
}

void guard_write(const char *path, int n) {
	char c = '0' + (n > 9 ? 9 : n);
	SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
	if (fd < 0)
		return;
	sceIoWrite(fd, &c, 1);
	sceIoClose(fd);
}

/* ---- looking at pointers before following them ---- */

int can_ask = -1; /* whether the system can say if a heap address is real */
static uint32_t paf_text, paf_text_size;

int address_known(const void *p) {
	return sceKernelFindMemBlockByAddr(p, 0) >= 0;
}

int is_object(const void *p) {
	uint32_t v = (uint32_t)p;
	if (v < 0x80000000u || v >= 0xF0000000u || (v & 3))
		return 0;
	return can_ask != 1 || address_known(p);
}

/* A widget of one of ScePaf's own kinds: its function table is inside ScePaf. */
int is_paf_widget(const void *w) {
	uint32_t vt = U32(w, 0);
	return !(vt & 3) && vt - paf_text < paf_text_size;
}

int paf_find(void) {
	tai_module_info_t ti;
	SceKernelModuleInfo mi;
	for (int i = 0; i < F_COUNT; i++) {
		int rc = taiGetModuleExportFunc("ScePaf", paf[i].lib, paf[i].nid, &paf[i].fn);
		if (i == F_BUTTON_TEXTURE && (rc < 0 || !paf[i].fn)) { /* only the corner icon needs it */
			paf[i].fn = 0;
			continue;
		}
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

/* ---- textures and colours ---- */

void *make_texture(const uint32_t *px, int w, int h) {
	void *pool = ((PoolFn)paf[F_POOL].fn)();
	void *s = pool ? ((NewFn)paf[F_NEW].fn)(0x400) : NULL; /* more than a Surface needs */
	if (!s) {
		log_line("texture: no memory (pool %p)", pool);
		return NULL;
	}
	sceClibMemset(s, 0, 0x400);
	((SurfaceFn)paf[F_SURFACE].fn)(s, pool, w, h, 4 /* RGBA8888 */, 1 /* linear */, 1, 1, 0);
	((AddRefFn)paf[F_ADD_REF].fn)(s); /* ours, never given back */
	int rc = ((CopyFn)paf[F_COPY].fn)(s, 0, px, 1, w * 4, 0);
	log_line("texture %dx%d: 0x%08X", w, h, rc);
	return rc >= 0 ? s : NULL;
}

uint32_t widget_rgb(const void *w) { return __builtin_bswap32(U32(w, W_COLOR)) >> 8; }

void set_colour(void *w, uint32_t rgb, float alpha) {
	float c[4] __attribute__((aligned(16)));
	for (int i = 0; i < 3; i++)
		c[i] = (float)(rgb >> (16 - 8 * i) & 0xFF) / 255.0f;
	c[3] = alpha;
	((SetColorFn)paf[F_SET_COLOR].fn)(w, c, NULL, 0x10001 /* ANIM_COLOR */, 0, 0.0f, NULL, NULL);
}
