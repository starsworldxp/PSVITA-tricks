/* What the app and the plugin agree on. */
#ifndef VC_SHARED_H
#define VC_SHARED_H
#include <stdint.h>

#define VC_VERSION "0.2"
#define VC_DIR "ur0:data/vitacolours"
#define VC_CONFIG VC_DIR "/settings.cfg"
#define VC_LIVE VC_DIR "/livearea" /* recoloured copies of the pictures on Settings' page */
#define VC_CORNER VC_DIR "/corner.raw"   /* the icon in the top right corner, drawn by the app */
#define VC_CELLS VC_DIR "/battery.raw"   /* the battery, empty to full, one after the other */
#define VC_CORNER_W 120 /* red, green, blue, alpha; the sizes are Sony's own */
#define VC_CORNER_H 110
#define VC_CELL_W 48
#define VC_CELL_H 28
#define VC_CELL_N 5
#define VC_GUARD VC_DIR "/guard"            /* Settings: starts in a row that didn't last */
#define VC_GUARD_HOME VC_DIR "/guard_home"  /* the home screen: the same */
#define VC_GUARD_PAGE VC_DIR "/guard_page"  /* Settings' page: openings that didn't last */
#define VC_LOG VC_DIR "/log.txt"
#define VC_LOG_HOME VC_DIR "/log_home.txt"
#define VC_PLUGIN "ur0:tai/vitacolours.suprx"
#define VC_GUARD_LIMIT 3
#define VC_GUARD_HOME_LIMIT 2

/* What can have a colour. In settings.cfg, "name=RRGGBB" on a line of its own;
 * a part that isn't there keeps Sony's colour. */
enum { VC_SETTINGS, VC_ICONS, VC_BAR, VC_BATTERY, VC_PARTS };
static const char *const VC_NAMES[VC_PARTS] = {"settings", "icons", "bar", "battery"};

static inline int vc_hex(const char *s, uint32_t *rgb) {
	uint32_t v = 0;
	for (int i = 0; i < 6; i++, s++) {
		int d = *s >= '0' && *s <= '9' ? *s - '0' : *s >= 'A' && *s <= 'F' ? *s - 'A' + 10 : *s >= 'a' && *s <= 'f' ? *s - 'a' + 10 : -1;
		if (d < 0)
			return 0;
		v = v << 4 | (uint32_t)d;
	}
	*rgb = v;
	return 1;
}

static inline int vc_colour(const char *s, int part, uint32_t *rgb) {
	while (*s) {
		const char *key = VC_NAMES[part], *p = s;
		while (*key && *p == *key)
			p++, key++;
		if (!*key && *p == '=')
			return vc_hex(p + 1, rgb);
		while (*s && *s != '\n')
			s++;
		if (*s)
			s++;
	}
	return 0;
}
#endif
