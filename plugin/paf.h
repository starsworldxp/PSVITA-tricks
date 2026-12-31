/* What both halves of the plugin share: Sony's ScePaf functions, the log, the
 * crash guard, and looking at a pointer before following it. */
#ifndef VC_PAF_H
#define VC_PAF_H
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <taihen.h>

#include "../shared.h"

#define LIB_TOPLEVEL 0x4D9A9DD0
#define LIB_WIDGET 0x073F8C68
#define LIB_GRAPHICS 0xA070D6A7
#define LIB_COMMON 0x3C1965CD
#define LIB_STDC 0xA7D28DAE

enum { F_FIND, F_REGISTER, F_GET_CHILD, F_SET_TEXTURE, F_PLANE_TYPE,
       F_SURFACE, F_COPY, F_ADD_REF, F_POOL, F_NEW, F_COUNT };
extern struct PafFunction { uint32_t lib, nid; uintptr_t fn; } paf[F_COUNT];

typedef void *(*FindFn)(const char *);
typedef void (*RegisterFn)(void (*)(void *), void *);
typedef void *(*GetChildFn)(void *, int);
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
#define W_ALPHA 428      /* a float: how solid. The fourth byte of W_COLOR is not to be trusted. */
#define W_COLOR 432      /* bytes: red, green, blue, alpha */
#define VT_IS_INHERIT (0x64 / 4)
#define VT_TYPE_NAME (0x68 / 4)

#define U32(p, at) (*(const uint32_t *)((const char *)(p) + (at)))
#define F32(p, at) (*(const float *)((const char *)(p) + (at)))

int paf_find(void);              /* looks the functions up; 0 if one is missing */
int is_object(const void *p);    /* could p be something ScePaf made? */
int is_paf_widget(const void *w);
extern int can_ask;              /* whether the system can say if a heap address is real; -1 not known yet */
int address_known(const void *p);
void *make_texture(const uint32_t *px, int w, int h); /* 0xAABBGGRR; NULL if it can't. Kept for good. */
uint32_t widget_rgb(const void *w);                   /* 0xRRGGBB */
void set_rgb(void *w, uint32_t rgb);                  /* at once; how solid it is stays */

void log_open(const char *path); /* empty */
void log_keep(const char *path); /* going on where it ended */
void log_line(const char *fmt, ...);
int read_file(const char *path, char *buf, int cap);
int guard_read(const char *path);
void guard_write(const char *path, int n);

/*
 * Only ever hook the imports of the app's own module (SceShell in the home screen,
 * TAI_MAIN_MODULE in Settings), never those of ScePaf or another library. Libraries are one
 * copy in memory for every app: taiHEN puts the hook in for all of them, and any other
 * app then jumps to an address where this plugin isn't. 0.4 to 0.6 did that, which
 * crashed Settings and more. taiHEN doesn't refuse it.
 */

/* Other threads run by the time a hook is put in, and can get into it before taiHEN has
 * given its ref, which TAI_CONTINUE would then follow to nowhere. */
static inline tai_hook_ref_t ready(const tai_hook_ref_t *ref) {
	tai_hook_ref_t r;
	while (!(r = __atomic_load_n(ref, __ATOMIC_ACQUIRE)))
		sceKernelDelayThread(100);
	return r;
}

int home_start(void); /* the home screen's half */
void home_stop(void);
#endif
