/* Everything the app tells people, in one place. The first line of each is its heading,
 * then up to three lines of up to 864 dots: tests/test_ui.c checks that they fit. */
#ifndef WORDS_H
#define WORDS_H

typedef enum { NEUTRAL, GOOD_NEWS, PROBLEM } Mood;
typedef struct { Mood mood; const char *text; } Words; /* %s: names of parts */

static const Words
	WELCOME = {NEUTRAL, "Welcome! Pick some colours to start\n"
		"1. Choose what to change along the top. L and R switch between them.\n"
		"2. Pick a colour with the D-pad or by touch.\n"
		"3. Press Save. Nothing changes on your Vita until you do."},
	ALL_ON = {GOOD_NEWS, "Your colours are on\n"
		"Want something different? Change it above, then press Save."},
	WAIT = {NEUTRAL, "One moment..."},
	NOTHING_PICKED = {NEUTRAL, "Nothing to save yet\n"
		"Pick a colour above first."},

	SAVED_RESTART = {GOOD_NEWS, "Saved! Three steps to finish\n"
		"1. Turn the Vita fully off, then on. Start your hack again if it doesn't start by itself.\n"
		"2. Wait two minutes on the home screen. Don't take screenshots yet.\n"
		"3. Open this app again."},
	SAVED_LIVE = {GOOD_NEWS, "Saved!\n"
		"The home screen changes within a minute.\n"
		"For Settings, peel its page away and open it again.\n"
		"Something still the same? Restart the Vita and start your hack again."},
	SAVED_ORIGINAL = {GOOD_NEWS, "Saved! Everything is set to original\n"
		"Restart the Vita to see it.\n"
		"To take the plugin off as well, use Remove all."},
	SAVED_PAGE = {GOOD_NEWS, "Saved! One more thing: the Settings page\n"
		"1. Go to the home screen. If the Settings page is open there, peel it away.\n"
		"2. Tap the Settings bubble and leave its page open for 20 seconds.\n"
		"3. Open this app again."},
	OPEN_PAGE = {GOOD_NEWS, "Nearly done: the Settings page\n"
		"1. Go to the home screen. If the Settings page is open there, peel it away.\n"
		"2. Tap the Settings bubble and leave its page open for 20 seconds.\n"
		"3. Open this app again."},
	KEPT = {GOOD_NEWS, "All done, enjoy!\n"
		"Your colours come back whenever your hack is running."},
	STILL_TRYING = {NEUTRAL, "Not finished yet: %s\n"
		"Wait another minute on the home screen, then open this app again.\n"
		"Haven't restarted the Vita since you saved? Do that first."},
	TURNED_OFF = {GOOD_NEWS, "Turned off\n"
		"Restart the Vita to get the original look back."},
	REMOVED = {GOOD_NEWS, "Removed\n"
		"Restart the Vita to finish. After that you can delete this app."},
	CAME_THROUGH = {GOOD_NEWS, "Your new colours are working\n"
		"Have a look at the home screen first if you haven't yet."},

	UPDATED = {NEUTRAL, "This app has been updated\n"
		"Press Save once, then restart the Vita and start your hack again."},
	SOME_FROZE = {PROBLEM, "Turned off to be safe: %s\n"
		"The Vita froze or was switched off while trying it. The rest is fine.\n"
		"Help shows what you can do."},
	FROZE = {PROBLEM, "Turned off to be safe: %s\n"
		"The Vita froze or was switched off while trying it.\n"
		"To try again, use Remove all, then set your colours again.\n"
		"If it keeps happening, press START for Help."},
	BOOT_FAILED = {PROBLEM, "Turned off to be safe: the home screen colours\n"
		"The home screen closed early twice in a row.\n"
		"Save tries again. If it keeps happening, press START for Help."},
	SETTINGS_FAILED = {PROBLEM, "Turned off to be safe: the Settings colour\n"
		"The Settings app closed early several times.\n"
		"Save tries again. If it keeps happening, press START for Help."},
	BAD_PICTURE = {PROBLEM, "That picture can't be used\n"
		"It is damaged, or more than 4096 pixels wide or high.\n"
		"Pick another one. Nothing was changed."},
	SOME_PICTURES = {PROBLEM, "Saved, but one picture couldn't be made\n"
		"Everything else works. Restart the Vita to see it.\n"
		"Press START for Help."},
	NO_PLUGIN = {PROBLEM, "Couldn't save\n"
		"Turn on \"Enable Unsafe Homebrew\" in HENkaku Settings, and check there is free space.\n"
		"Then close this app and open it again."},
	NO_SPACE = {PROBLEM, "Couldn't save\n"
		"Check there is free space, then close this app and open it again."},
	NO_LIST = {PROBLEM, "Couldn't change the plugin list\n"
		"It was left as it was. Is there a config.txt in ur0:tai?"},
	NOT_REMOVED = {PROBLEM, "Couldn't change the plugin list\n"
		"Nothing was removed. Restart the Vita, then try again."},
	PART_LEFT = {GOOD_NEWS, "Removed, but one file couldn't be deleted\n"
		"That is harmless. Restart the Vita to finish."};
#endif
