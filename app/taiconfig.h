/* Edits the text of taiHEN's config.txt. Every other line stays byte for byte,
 * and remove(add(text)) is text again. Results are malloc'd; NULL: no memory. */
#ifndef TAICONFIG_H
#define TAICONFIG_H
char *taiconfig_add(const char *text);
char *taiconfig_remove(const char *text);
int taiconfig_has(const char *text); /* listed under every section it needs */
#endif
