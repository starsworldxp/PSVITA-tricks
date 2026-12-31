/* What the app and the plugin agree on. */
#ifndef VC_SHARED_H
#define VC_SHARED_H
#include <stdint.h>

#define VC_VERSION "0.3"
#define VC_DIR "ur0:data/vitacolours"
#define VC_CONFIG VC_DIR "/settings.cfg"
#define VC_GUARD VC_DIR "/guard"            /* Settings: starts in a row that didn't last */
/* The home screen's half: one letter, one of these. It starts only on TRY or
 * KEEP, and writes OFF before anything else. */
#define VC_HOME_STATE VC_DIR "/home_state"
#define VC_HOME_TRY 'T'    /* the app: try it once */
#define VC_HOME_OFF '0'    /* started, and not (yet) come through */
#define VC_HOME_WORKED 'W' /* came through the test: the person decides */
#define VC_HOME_KEEP 'K'   /* start it each time */
#define VC_LOG VC_DIR "/log.txt"
#define VC_LOG_HOME VC_DIR "/log_home.txt"
#define VC_PLUGIN "ur0:tai/vitacolours.suprx"
#define VC_GUARD_LIMIT 3

/* What can have a colour. In settings.cfg, "name=RRGGBB" on a line of its own;
 * a part that isn't there keeps Sony's colour. */
enum { VC_SETTINGS, VC_ICONS, VC_PARTS };
static const char *const VC_NAMES[VC_PARTS] = {"settings", "icons"};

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
