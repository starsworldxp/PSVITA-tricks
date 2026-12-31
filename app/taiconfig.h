/* Edits the text of taiHEN's config.txt. Every other line stays byte for byte,
 * and remove(add(text)) is text again. Results are malloc'd; NULL: no memory. */
#ifndef TAICONFIG_H
#define TAICONFIG_H
char *taiconfig_add(const char *text);      /* Settings, and the home screen */
char *taiconfig_settings(const char *text); /* Settings, and not the home screen */
char *taiconfig_remove(const char *text);
int taiconfig_has(const char *text); /* listed for Settings */
#endif
