/* Everything the app tells people, in one place. tests/test_ui.c checks that it fits. */
#ifndef WORDS_H
#define WORDS_H

/* What main.c does for the screen. */
typedef enum { DO_NOTHING, DO_SAVE, DO_RETRY, DO_ORIGINAL, DO_RESTORE, DO_REPORT, DO_LISTS, DO_FORGET } Action;

typedef struct {
	const char *title, *text; /* %s: names of parts */
	const char *ok;           /* the button on the right, for X; NULL: "OK" */
	Action ok_does;
	const char *other;        /* the one on the left, for O; NULL: there is none */
	Action other_does;
} Words;

static const Words
	SAVED_RESTART = {.title = "Restart to finish",
		.text = "Turn your Vita off and on, and run your hack. Leave it on the home screen for two minutes while your colours appear."},
	SAVED_RESTART_OPEN = {.title = "Restart to finish",
		.text = "Turn your Vita off and on, and run your hack. Leave it on the home screen for two minutes, then open this app again."},
	SAVED_LIVE = {.title = "Saved",
		.text = "Your colours change within a minute. If one stays the same, restart your Vita and run your hack."},
	SAVED_ORIGINAL = {.title = "Back to the original",
		.text = "Restart your Vita to see it."},
	OPEN_PAGE = {.title = "One last thing",
		.text = "On the home screen, tap Settings and leave its page open for 20 seconds. If the page is already open, peel it away first."},
	STILL_TRYING = {.title = "Nearly there",
		.text = "Still starting: %s.\nWait a minute on the home screen. If you haven't restarted your Vita since saving, do that first."},
	ALREADY_ORIGINAL = {.title = "Nothing to change",
		.text = "Your Vita already has its original colours."},
	ASK_REMOVE = {.title = "Remove Vita Colours?",
		.text = "Your Vita goes back to its original look. Your photos and other plugins stay. Themes you kept are deleted.",
		.ok = "Remove", .ok_does = DO_RESTORE, .other = "Cancel"},
	REMOVED = {.title = "Removed",
		.text = "Restart your Vita to finish. After that you can delete this app."},
	PART_LEFT = {.title = "Removed",
		.text = "Restart your Vita to finish. One file couldn't be deleted, but that is harmless."},

	UPDATED = {.title = "Finish updating",
		.text = "Save your colours once more to start using the new version.",
		.ok = "Save", .ok_does = DO_SAVE, .other = "Later"},
	FROZE = {.title = "Turned off to be safe",
		.text = "%s.\nYour Vita froze or was turned off while this was starting. Everything else still works.",
		.other = "Try again", .other_does = DO_RETRY},
	BOOT_FAILED = {.title = "Turned off to be safe",
		.text = "The home screen closed early twice in a row, so its colours are off for now.",
		.other = "Try again", .other_does = DO_RETRY},
	SETTINGS_FAILED = {.title = "Turned off to be safe",
		.text = "The Settings app closed early several times, so its colour is off for now.",
		.other = "Try again", .other_does = DO_RETRY},
	BAD_PICTURE = {.title = "Choose another picture",
		.text = "This one is damaged, or more than 4096 pixels wide or high."},
	KEPT_THEME = {.title = "Theme kept",
		.text = "It is first in the row of themes. Press Done to use this look now."},
	ALREADY_KEPT = {.title = "Already kept", .text = "This look is one of your themes."},
	NO_ROOM = {.title = "Three is the most",
		.text = "Remove one of your themes first."},
	ASK_FORGET = {.title = "Remove this theme?",
		.text = "What is on your Vita now stays as it is.", .ok = "Remove", .other = "Cancel", .ok_does = DO_FORGET},
	NO_PICTURE = {.title = "Couldn't open your picture",
		.text = "Nothing was changed. Choose your picture again, or another one."},
	PICTURE_GONE = {.title = "Your picture has gone",
		.text = "It was moved or deleted. Choose another one in Customise."},
	SOME_PICTURES = {.title = "Saved, but not all of it",
		.text = "One of the pictures couldn't be made. Restart your Vita to see the rest."},
	NO_PLUGIN = {.title = "Couldn't save",
		.text = "Turn on \"Enable Unsafe Homebrew\" in HENkaku Settings and check there is free space. Then open this app again."},
	NO_SPACE = {.title = "Couldn't save",
		.text = "Check there is free space, then open this app again."},
	NO_LIST = {.title = "Couldn't save",
		.text = "The list of plugins can't be changed. Is there a config.txt in ur0:tai? It was left as it was."},
	NOT_REMOVED = {.title = "Couldn't remove it",
		.text = "The list of plugins can't be changed. Restart your Vita, then try again."};
#endif
