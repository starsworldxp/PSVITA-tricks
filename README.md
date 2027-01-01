<div align="center">
<img src="docs/icon.png" width="220" alt="Vita Colors icon">

# Vita Colors

_Give your PS Vita's home screen new colors, from an app on the Vita itself!_

<b>Version:</b> <img src="docs/badge-version.png" height="22" alt="1.0"> | <b>Firmware:</b> <img src="docs/badge-tested.png" height="22" alt="tested on 3.65 with Ensō">

</div>

# Vita Colors

- Vita Colors is an app and a taiHEN plugin that recolor the home screen. No Sony system file is changed.
- Pick one of seven themes, make your own, or press Shuffle for a surprise.
- Put your own picture beside User's Guide on the Settings page.
- New parts are switched on one at a time. If one freezes the Vita, only that one is turned off.
- **Remove Vita Colors** in the app's menu puts everything back.

<div align="center">
<img src="docs/collage.png" width="100%" alt="The nine pictures that come with the app, each on a different color">
</div>

<div align="center">
<img src="docs/themes.png" width="49%" alt="Choosing a theme">
<img src="docs/customise.png" width="49%" alt="Choosing your own colors">
</div>

> [!CAUTION]
> This is the first public release and still a work in progress. It was made entirely with AI and has been tested on **one** PS
> Vita. It runs inside the home screen, so a fault in it, or a clash with another home screen plugin, can freeze the home
> screen. It comes with no warranty, and you use it at your own risk. Before you install, read
> [If the Vita freezes](#if-the-vita-freezes).

# Installation

| Version | Download | Changes |
| --- | --- | --- |
| **1.0** | [<img src="docs/button-download.png" height="42" alt="Download .vpk">](https://github.com/starsworldxp/VitaColors/raw/main/download/VitaColors.vpk) | [<img src="docs/button-changes.png" height="42" alt="What's new">](CHANGELOG.md) |

1. Download `VitaColors.vpk` and copy it to your Vita.
2. Open it in VitaShell to install it. Say yes when it asks about extended permissions.
3. Open **Vita Colors**. Swipe to a theme and press **X**, or press **Square** to customize it first.
4. Turn the Vita fully off, then on. Start your hack again if it doesn't start by itself.
5. Leave the Vita on the home screen for two minutes while the colors are switched on one by one.
6. For the Settings page, tap **Settings** on the home screen and leave its page open for 20 seconds, once.

From then on your colors come back whenever your hack is running. If you change them later, most show within a minute,
without a restart.

**To update**, install the new VPK over the old one and open it. It tells you if you need to do anything else.

## Requirements

- A hacked PS Vita with HENkaku
  - Tested on firmware 3.65 with Ensō. Other firmware and h-encore may work, but are untested
- [VitaShell](https://github.com/TheOfficialFloW/VitaShell)
- **Enable Unsafe Homebrew** turned on in HENkaku Settings. The app needs it to install its plugin
- A backup of your saves and your `config.txt` (in `ur0:tai`, or `ux0:tai` if you have one there)

# Features & Guides

Everything works by touch or with the buttons.

## Change one part at a time

Press **Customize** on any theme:

| Part | What it changes |
| --- | --- |
| **Page** | The Settings app and its page on the home screen |
| **Clock** | The time, battery percentage, Wi-Fi and Bluetooth |
| **Top bar** | The strip behind the clock |
| **Battery** | The filling of the battery icon |
| **Picture** | The picture beside User's Guide. Use your own, or one of nine that come with the app: a star, six hearts, a planet and sparkles |

## Shuffle

Press **△** in Customize for a random matching look.

## Keep your own themes

- Press **Start** (Keep) in Customize to save a look and its picture. You can keep up to three.
- They come first in the row of themes. Press **△** on one to remove it.

<div align="center"><img src="docs/my-theme.png" width="60%" alt="A theme of your own"></div>

## Use your own picture

- Put a PNG or JPEG in `ux0:picture`, or save one in the Vita's browser. It can be up to 4096 pixels wide and high.
- In the app, press **Customize**, tap the picture, then **See all**. The newest come first; **△** flips the order.
- **□** makes a picture a favorite. Favorites and the last ones you used are then right there, without **See all**.
- The app keeps a copy of a picture you save, so you can move or delete the photo.

## Remove it

- In the app, press **Start** for the menu and choose **Remove Vita Colors**. Then restart the Vita.
- This also deletes the themes you kept. Your photos and other plugins stay.
- Do this **before** you delete the app, as deleting the app alone leaves the plugin on.

## If the Vita freezes

1. Hold the power button for 30 seconds, then turn the Vita on.
2. Start your hack again if you need to, and open Vita Colors. It tells you which part it turned off.

**Can't get that far?** Start the Vita without plugins. With Ensō, hold **L** while it starts. With h-encore², hold **R** while
opening it to get its menu, then hold **L** while choosing **Exit** until the home screen is back. Then choose **Remove Vita
Colors** in the app's menu.

**To remove it by hand**, use VitaShell to delete every line with `vitacolours.suprx` from the `config.txt` in `ur0:tai` (or
`ux0:tai`, if you have one there). Then delete `ur0:tai/vitacolours.suprx` and restart.

## Report a problem or suggest something

Feedback decides what goes into the next version: bugs, ideas, or just that it works on your model and firmware.
[Open an issue](https://github.com/starsworldxp/VitaColors/issues) with:

- your Vita model and firmware, and what you did just before
- a sharp photo of the square code in the app, under **Start**, then **Help**. It holds the log and the names of your home
  screen plugins

The full log is in `ux0:data/VitaColours/log.txt`.

## What it changes on your Vita

- Colors are applied in memory, and recolored pictures are copies.
- The app was called Vita Colours at first, and its files still have that spelling.
- It adds the plugin `ur0:tai/vitacolours.suprx`, and its lines in taiHEN's `config.txt` under `*NPXS10015`, `*NPXS10016`
  and `*main`.
- It keeps its files in `ur0:data/vitacolours` and `ux0:data/VitaColours`. `config_backup.txt` in the first is your
  `config.txt` from before the app first changed it.
- It doesn't use the internet.

Removing it takes out the plugin, its lines and your choices. It leaves that backup and the logs.

# Building

Install [VitaSDK](https://vitasdk.org) with taiHEN, set `VITASDK`, and run:

```
cmake -S . -B build && cmake --build build
```

[`build.yml`](.github/workflows/build.yml) has the exact versions and how to run the tests.

| Where | What |
| --- | --- |
| `app/` | The app. Its messages are in `words.h`, its screens in `ui.c`, the drawing in `draw.c` |
| `plugin/main.c` | The plugin's half for the Settings app |
| `plugin/home.c` | The plugin's half for the home screen |
| `plugin/paf.c` | Sony's interface functions, found by ID while running |
| `app/art/` | The bubble and LiveArea art. `tools/make_art.py` makes the Vita's files from it |
| `tests/` | Tests that run on a computer, including one of the plugin against a pretend home screen |

**One rule if you change the plugin:** only hook imports of the app's own module (SceShell or SceSettings), never of ScePaf
or another shared library. All apps share one copy of those, so a hook there sends other apps to code they don't have.
`plugin/paf.h` has the details.

## License

[MIT License](LICENSE). The software is provided as is, without warranty of any kind, and its authors are not liable for any
damage from using it. Parts made by others have their own licenses, in [THIRD_PARTY.md](THIRD_PARTY.md).

This is an unofficial project, not made or approved by Sony. PlayStation and PS Vita are trademarks of Sony Interactive
Entertainment.

## Credits

- Code, art and text made with [Claude](https://claude.com), an AI, and tested on a real Vita by starsworldxp
- [VitaSDK](https://vitasdk.org) and [taiHEN](https://github.com/yifanlu/taiHEN), which it is built with
- [libvita2d](https://github.com/xerpi/libvita2d): MIT license
- [stb](https://github.com/nothings/stb): MIT license
- [Nayuki's QR code generator](https://github.com/nayuki/QR-Code-generator): MIT license
- [Inter](https://rsms.me/inter), the letters in the app, and [Michroma](https://github.com/googlefonts/Michroma-font), in the art: SIL Open Font License
- [vshPatch](https://github.com/KuromeSan/vshPatch), the starting idea
- [ScePaf-RE](https://github.com/GrapheneCt/ScePaf-RE), [Engram](https://github.com/chazzarchibald-ops/engram-vita),
  [psp2](https://github.com/shoui520/psp2), [VitaForge](https://github.com/josephinoo/vitaForge) and
  [Start Screen Plus](https://github.com/rodingley/startscreenplus_vita), for how Sony's interface works. No code was copied
  from them
