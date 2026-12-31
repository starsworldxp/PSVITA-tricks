/* What the app and the plugin agree on. */
#ifndef VC_SHARED_H
#define VC_SHARED_H
#include <stdint.h>

#define VC_VERSION "0.1"
#define VC_DIR "ur0:data/vitacolours"
#define VC_CONFIG VC_DIR "/settings.cfg"
#define VC_GUARD VC_DIR "/guard"
#define VC_LOG VC_DIR "/log.txt"
#define VC_PLUGIN "ur0:tai/vitacolours.suprx"
#define VC_GUARD_LIMIT 3

/* "settings=RRGGBB" */
static inline int vc_parse_colour(const char *s, uint32_t *rgb) {
	const char *key = "settings=";
	uint32_t v = 0;
	while (*key)
		if (*s++ != *key++)
			return 0;
	for (int i = 0; i < 6; i++, s++) {
		int d = *s >= '0' && *s <= '9' ? *s - '0' : *s >= 'A' && *s <= 'F' ? *s - 'A' + 10 : *s >= 'a' && *s <= 'f' ? *s - 'a' + 10 : -1;
		if (d < 0)
			return 0;
		v = v << 4 | (uint32_t)d;
	}
	*rgb = v;
	return 1;
}
#endif
