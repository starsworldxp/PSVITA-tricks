#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../app/taiconfig.h"
#include "../shared.h"

static int bad;
#define CHECK(c) do { if (!(c)) { bad++; printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)

static void round_trip(const char *t) {
	char *a = taiconfig_add(t), *b = taiconfig_add(a), *r = taiconfig_remove(a);
	CHECK(taiconfig_has(a));
	CHECK(!strcmp(a, b)); /* adding twice is adding once */
	CHECK(!strcmp(r, t)); /* and removing gives back every byte */
	CHECK(!taiconfig_has(r));
	/* nothing of theirs is lost */
	char *copy = strdup(t);
	for (char *l = strtok(copy, "\r\n"); l; l = strtok(NULL, "\r\n"))
		CHECK(strstr(a, l));
	free(copy); free(a); free(b); free(r);
}

int main(void) {
	const char *stock = "# comment\n*KERNEL\nur0:tai/a.skprx\n\n*main\nur0:tai/henkaku.suprx\n"
	                    "*NPXS10015\nur0:tai/henkaku.suprx\n*NPXS10016\nur0:tai/henkaku.suprx\n";
	round_trip(stock);
	round_trip("");
	round_trip("*KERNEL\nux0:tai/x.skprx");
	round_trip("*main\r\nur0:tai/henkaku.suprx\r\n*NPXS10015\r\nur0:tai/henkaku.suprx");
	round_trip("*NPXS10015\n# note\n\n*ALL\nur0:tai/z.suprx\n\n\n");
	round_trip(" *npxs10016 \n\tur0:tai/henkaku.suprx\n*KERNEL\r\nmixed\n");
	round_trip("*NPXS10016\nur0:tai/henkaku.suprx");

	char *a = taiconfig_add(stock);
	CHECK(!strcmp(a, "# comment\n*KERNEL\nur0:tai/a.skprx\n\n*main\nur0:tai/henkaku.suprx\n"
	                 "*NPXS10015\nur0:tai/henkaku.suprx\n" VC_PLUGIN "\n*NPXS10016\nur0:tai/henkaku.suprx\n" VC_PLUGIN "\n"));
	free(a);
	/* A section the app made, that someone has since put a plugin in, stays. */
	a = taiconfig_remove("# added by Vita Colours\n*NPXS10015\n" VC_PLUGIN "\nur0:tai/other.suprx\n");
	CHECK(!strcmp(a, "*NPXS10015\nur0:tai/other.suprx\n"));
	free(a);
	/* A line turned off, or under another app, doesn't count. */
	CHECK(!taiconfig_has("*NPXS10015\n#" VC_PLUGIN "\n*NPXS10016\n" VC_PLUGIN "\n"));
	CHECK(!taiconfig_has("*main\n" VC_PLUGIN "\n"));

	uint32_t c = 0;
	CHECK(vc_parse_colour("settings=1a2B3c\n", &c) && c == 0x1A2B3C);
	CHECK(!vc_parse_colour("settings=12345", &c) && !vc_parse_colour("", &c));
	printf(bad ? "%d failed\n" : "all config checks passed\n", bad);
	return bad != 0;
}
