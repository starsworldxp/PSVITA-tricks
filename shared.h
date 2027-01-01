/* What the app and the plugin agree on. */
#ifndef VC_SHARED_H
#define VC_SHARED_H
#include <stdint.h>

#define VC_VERSION "0.8"
#define VC_DIR "ur0:data/vitacolours"
#define VC_CONFIG VC_DIR "/settings.cfg"
#define VC_GUARD VC_DIR "/guard"            /* Settings: starts in a row that didn't last */
#define VC_SONY VC_DIR "/sony"     /* copies of the pictures on Settings' page */
#define VC_SONY_DONE VC_SONY "/done"
#define VC_LIVE VC_DIR "/livearea" /* the same, recoloured by the app */
#define VC_CELLS VC_DIR "/battery.raw"   /* the battery, empty to full, one after the other */
#define VC_CELL_W 48 /* red, green, blue, alpha; the sizes are Sony's own */
#define VC_CELL_H 28
#define VC_CELL_N 5

/* The home screen's half, in parts that are each tried on their own, in this
 * order. A part has a file of one letter; no file: the part isn't wanted. */
enum { HP_ICONS, HP_BAR, HP_BATTERY, HP_COPY, HP_PAGE, HP_COUNT };
static const char *const VC_HOME_FILES[HP_COUNT] = {
	VC_DIR "/try_icons", VC_DIR "/try_bar", VC_DIR "/try_battery", VC_DIR "/try_copy", VC_DIR "/try_page"};
/* Names used by 0.6 and by 0.4 and 0.5. They change with a new plugin, so that the older
 * one, which runs on until the restart, doesn't start on parts meant for the new one. */
#define VC_OLD_FILES { \
	{VC_DIR "/part_icons", VC_DIR "/part_bar", VC_DIR "/part_battery", VC_DIR "/part_copy", VC_DIR "/part_page"}, \
	{VC_DIR "/state_icons", VC_DIR "/state_bar", VC_DIR "/state_battery", VC_DIR "/state_copy", VC_DIR "/state_page"}}
#define VC_TRY 'T'    /* the app: try it once */
#define VC_OFF '0'    /* being tried: written before it starts, so still there after a freeze */
#define VC_FROZE 'F'  /* was still OFF at the next start: stays off */
#define VC_PAUSED 'P' /* another part froze: not tried until the next save */
#define VC_WORKED 'W' /* came through: goes on, and the app asks the person */
#define VC_KEEP 'K'   /* start it each time */
#define VC_BOOT VC_DIR "/state_boot" /* starts in a row that didn't last, as a digit */
#define VC_BOOT_LIMIT 2
#define VC_OLD_STATE VC_DIR "/home_state" /* version 0.3's, for the clock */
/* The corner icon was a part until 0.4. It froze the home screen twice, soon after getting its picture. */
#define VC_OLD_CORNER VC_DIR "/state_corner"
#define VC_OLD_CORNER_PICTURE VC_DIR "/corner.raw"
#define VC_LOG VC_DIR "/log.txt"
#define VC_LOG_HOME VC_DIR "/log_home.txt"
#define VC_LOG_BEFORE VC_DIR "/log_home_before.txt" /* the start before this one */
#define VC_PLUGIN "ur0:tai/vitacolours.suprx"
#define VC_GUARD_LIMIT 3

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
