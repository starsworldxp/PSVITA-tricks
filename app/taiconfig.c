#include "taiconfig.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../shared.h"

/* The home screen, Settings, and Settings as other apps open it. */
static const char *const SECTIONS[] = {"main", "NPXS10015", "NPXS10016"};
#define MARK "# added by Vita Colours"

typedef struct {
	char *s;   /* without its line end */
	int eol;   /* 0 none, 1 \n, 2 \r\n */
} Line;
typedef struct {
	Line *l;
	int n, cap, eol, open_end, bad;
} Doc;

static void insert(Doc *d, int at, const char *s, size_t len, int eol) {
	if (d->n == d->cap) {
		int cap = d->cap ? d->cap * 2 : 64;
		Line *l = realloc(d->l, sizeof(Line) * (size_t)cap);
		if (!l) {
			d->bad = 1;
			return;
		}
		d->l = l;
		d->cap = cap;
	}
	char *copy = malloc(len + 1);
	if (!copy) {
		d->bad = 1;
		return;
	}
	memcpy(copy, s, len);
	copy[len] = 0;
	memmove(d->l + at + 1, d->l + at, sizeof(Line) * (size_t)(d->n - at));
	d->l[at].s = copy;
	d->l[at].eol = eol;
	d->n++;
}

static void drop(Doc *d, int at) {
	free(d->l[at].s);
	memmove(d->l + at, d->l + at + 1, sizeof(Line) * (size_t)(d->n - at - 1));
	d->n--;
}

static void parse(Doc *d, const char *t) {
	memset(d, 0, sizeof(*d));
	d->eol = strstr(t, "\r\n") ? 2 : 1;
	while (*t && !d->bad) {
		const char *e = strchr(t, '\n');
		size_t len = e ? (size_t)(e - t) : strlen(t);
		int eol = !e ? 0 : len && t[len - 1] == '\r' ? 2 : 1;
		insert(d, d->n, t, eol == 2 ? len - 1 : len, eol);
		t = e ? e + 1 : t + len;
	}
	d->open_end = !d->n || !d->l[d->n - 1].eol;
}

/* The text again, its end open or not as it was. Frees d. */
static char *finish(Doc *d) {
	size_t size = 1;
	for (int i = 0; i < d->n; i++)
		size += strlen(d->l[i].s) + 2;
	char *out = d->bad ? NULL : malloc(size), *p = out;
	for (int i = 0; i < d->n; i++) {
		int eol = i == d->n - 1 && d->open_end ? 0 : d->l[i].eol ? d->l[i].eol : d->eol;
		if (p) {
			size_t len = strlen(d->l[i].s);
			memcpy(p, d->l[i].s, len);
			p += len;
			if (eol == 2)
				*p++ = '\r';
			if (eol)
				*p++ = '\n';
		}
		free(d->l[i].s);
	}
	if (p)
		*p = 0;
	free(d->l);
	return out;
}

/* Whether the line is want, spaces around it and case aside. */
static int same(const char *s, const char *want) {
	size_t len = strlen(want);
	s += strspn(s, " \t");
	return !strncasecmp(s, want, len) && !s[len + strspn(s + len, " \t")];
}

static int is_header(const char *s) { return s[strspn(s, " \t")] == '*'; }

static int find_section(const Doc *d, const char *name) {
	for (int i = 0; i < d->n; i++) {
		const char *s = d->l[i].s + strspn(d->l[i].s, " \t");
		if (*s == '*' && same(s + 1, name))
			return i;
	}
	return -1;
}

static void remove_ours(Doc *d) {
	for (int i = 0; i < d->n;)
		if (same(d->l[i].s, VC_PLUGIN))
			drop(d, i);
		else
			i++;
	for (int i = 0; i < d->n;) {
		if (!same(d->l[i].s, MARK)) {
			i++;
			continue;
		}
		drop(d, i);
		/* The section made for the plugin goes too, unless it has been used since. */
		if (i < d->n && is_header(d->l[i].s) &&
		    (i + 1 == d->n || is_header(d->l[i + 1].s) || same(d->l[i + 1].s, MARK)))
			drop(d, i);
	}
}

char *taiconfig_remove(const char *text) {
	Doc d;
	parse(&d, text);
	remove_ours(&d);
	return finish(&d);
}

static char *add_from(const char *text, unsigned first) {
	Doc d;
	parse(&d, text);
	remove_ours(&d);
	for (unsigned k = first; k < sizeof(SECTIONS) / sizeof(SECTIONS[0]) && !d.bad; k++) {
		int at = find_section(&d, SECTIONS[k]);
		if (at < 0) {
			char head[16] = "*";
			strcat(head, SECTIONS[k]);
			insert(&d, d.n, MARK, strlen(MARK), d.eol);
			insert(&d, d.n, head, strlen(head), d.eol);
			insert(&d, d.n, VC_PLUGIN, strlen(VC_PLUGIN), d.eol);
			continue;
		}
		/* After the plugins already there, so theirs keep their order. */
		int last = at;
		for (int i = at + 1; i < d.n && !is_header(d.l[i].s); i++) {
			const char *s = d.l[i].s + strspn(d.l[i].s, " \t");
			if (*s && *s != '#')
				last = i;
		}
		insert(&d, last + 1, VC_PLUGIN, strlen(VC_PLUGIN), d.eol);
	}
	return finish(&d);
}

char *taiconfig_add(const char *text) { return add_from(text, 0); }
char *taiconfig_settings(const char *text) { return add_from(text, 1); }

int taiconfig_has(const char *text) {
	Doc d;
	int all = 1;
	parse(&d, text);
	for (unsigned k = 1; k < sizeof(SECTIONS) / sizeof(SECTIONS[0]); k++) {
		int found = 0, in = 0;
		for (int i = 0; i < d.n; i++) {
			const char *s = d.l[i].s + strspn(d.l[i].s, " \t");
			if (*s == '*')
				in = same(s + 1, SECTIONS[k]);
			else if (in && same(s, VC_PLUGIN))
				found = 1;
		}
		all &= found;
	}
	all &= !d.bad;
	free(finish(&d));
	return all;
}
