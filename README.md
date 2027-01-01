# Vita Colours

![Vita Colours](app/sce_sys/livearea/contents/bg.png)

Give your hacked PS Vita's home screen new colours, from an app on the Vita itself.

> **First public release, and still a work in progress.** It was made entirely with AI and has been tested on one PS Vita.
> It runs inside the home screen, so please read [Before you install](#before-you-install). You use it at your own risk.

**[Download VitaColours.vpk](https://github.com/starsworldxp/PSVITA-tricks/raw/main/download/VitaColours.vpk)** (version 1.0)

![Choosing a theme](docs/themes.png)

Pick a ready-made theme, or press **Customise** and change any part on its own:

![Changing the top bar](docs/customise.png)

| Part | What it changes |
| --- | --- |
| **Page** | The Settings app and its page on the home screen |
| **Clock** | The time, battery percentage, Wi-Fi and Bluetooth |
| **Top bar** | The strip behind the clock. Dark colours suit a dark theme, light ones a light theme |
| **Battery** | The filling of the battery icon |
| **Picture** | The picture next to User's Guide on the Settings page. Use your own, or Plum the kitten |

Press **△ Shuffle** in Customise for a random matching look.

Press **Start** (Keep) in Customise to save a look and its picture as a theme of your own, up to three. They come first in
the row of themes, and **△** removes one.

![A theme of your own](docs/my-theme.png)

Everything works by touch or with the buttons.

## Before you install

- **At your own risk.** It comes with no warranty, and nobody involved is liable for problems or lost data. See
  [Licence](#licence).
- **Tested on one PS Vita, on firmware 3.65 with Ensō.** Other firmware and h-encore may work, but are untested.
- It is a plugin for the home screen, so a fault in it, or a clash with another home screen plugin, can freeze the home
  screen. Know how to start without plugins first: hold **L** while the Vita starts. See
  [If the Vita freezes](#if-the-vita-freezes).
- Back up your saves and your `config.txt` (in `ur0:tai`, or `ux0:tai` if you have one there).
- You need a hacked Vita with HENkaku or h-encore, and [VitaShell](https://github.com/TheOfficialFloW/VitaShell).
- In **HENkaku Settings**, turn on **Enable Unsafe Homebrew**. The app needs it to install its plugin.

## Install

1. Download [`VitaColours.vpk`](https://github.com/starsworldxp/PSVITA-tricks/raw/main/download/VitaColours.vpk) and copy it to your Vita.
2. Open it in VitaShell to install it. Say yes when it asks about extended permissions.
3. Open **Vita Colours**. Swipe to a theme and press **X**, or press **Square** to customise it first.
4. Turn the Vita fully off, then on. Start your hack again if it doesn't start by itself.
5. Leave the Vita on the home screen for two minutes. New colours are switched on one at a time, so that if one causes
   trouble, only that one is turned off.
6. For the Settings page, tap **Settings** on the home screen and leave its page open for 20 seconds, once.

That's it. From then on your colours come back whenever your hack is running. If you change them later, most show within a
minute, without a restart.

**To update**, install the new VPK over the old one and open it. It tells you if you need to do anything else.

## Use your own picture

1. Put a PNG or JPEG in `ux0:picture`, or save one in the Vita's browser.
2. In the app, press **Customise**, tap the picture, then **See all**. The newest pictures come first; press △ to flip the order.
3. Press □ on a picture to make it a favourite. Favourites and the last ones you used are then right there, without **See all**.
4. Press **Done**.

It can be up to 4096 pixels wide and high. The app keeps a copy of a picture you save, so you can move or delete the photo.

## Remove it

In the app, press **Start** for the menu and choose **Remove Vita Colours**. Restart the Vita. After that you can delete the app.
This also deletes the themes you kept. Your photos stay.

Do this before you delete the app, as deleting the app alone leaves the plugin on.

## If the Vita freezes

1. Hold the power button for 30 seconds, then turn the Vita on.
2. Start your hack again and open Vita Colours. It tells you which part it turned off. The rest still works.

**Can't get that far?** Start the Vita without plugins. Usually that means holding **L** while it starts. With
h-encore², hold **R** while opening it to get its menu, then hold **L** while choosing **Exit** until the home screen is
back. Then choose **Remove Vita Colours** in the app's menu.

**To remove it by hand**, use VitaShell to delete every line with `vitacolours.suprx` from the `config.txt` in `ur0:tai` (or
`ux0:tai`, if you have one there). Then delete `ur0:tai/vitacolours.suprx` and restart.

## Report a problem or suggest something

Feedback decides what goes into the next version: bugs, ideas, or just that it works on your model and firmware.

In the app, press **Start** for the menu, choose **Help** and take one sharp photo of the square code. It holds the log and the names of your home screen
plugins. [Open an issue](https://github.com/starsworldxp/PSVITA-tricks/issues) with the photo, your Vita model and
firmware, and what you did just before.

The full log is in `ux0:data/VitaColours/log.txt`.

## What it changes on your Vita

- No Sony system file is changed. Colours are applied in memory, and recoloured pictures are copies.
- It adds the plugin `ur0:tai/vitacolours.suprx`, and its lines in taiHEN's `config.txt` under `*NPXS10015`, `*NPXS10016`
  and `*main`.
- It keeps its files in `ur0:data/vitacolours`. That folder also has `config_backup.txt`, your `config.txt` from before the
  app first changed it.
- It doesn't use the internet.

Removing it takes out the plugin, its lines and your choices. It leaves the backup and the logs.

## For developers

| Where | What |
| --- | --- |
| `app/` | The app. Its messages are in `words.h`, its screens in `ui.c`, the drawing in `draw.c` |
| `plugin/main.c` | The plugin's half for the Settings app |
| `plugin/home.c` | The plugin's half for the home screen |
| `plugin/paf.c` | Sony's interface functions, found by ID while running |
| `app/art/` | The bubble and LiveArea art. `tools/make_art.py` makes the Vita's files from it |
| `tests/` | Tests that run on a computer, including one of the plugin against a pretend home screen |

To build, install [VitaSDK](https://vitasdk.org) with taiHEN, set `VITASDK`, and run:

```
cmake -S . -B build && cmake --build build
```

[`build.yml`](.github/workflows/build.yml) has the exact versions and how to run the tests.

**One rule if you change the plugin:** only hook imports of the app's own module (SceShell or SceSettings), never of ScePaf
or another shared library. All apps share one copy of those, so a hook there sends other apps to code they don't have.
`plugin/paf.h` has the details.

## Licence

[MIT](LICENSE): use it, change it and share it, and keep the notice. The parts made by others have their own licences, in
[THIRD_PARTY.md](THIRD_PARTY.md).

The software is provided as is, without warranty of any kind, and its authors are not liable for any damage from using it.

The code, art and text were made with Claude, an AI, and tested on a real Vita by the owner of this repository. This is an
unofficial project, not made or approved by Sony. PlayStation and PS Vita are trademarks of Sony Interactive Entertainment.

## Thanks

[vshPatch](https://github.com/KuromeSan/vshPatch) was the starting idea. It isn't used: this doesn't replace system files.
How Sony's interface works comes from [ScePaf-RE](https://github.com/GrapheneCt/ScePaf-RE),
[Engram](https://github.com/chazzarchibald-ops/engram-vita), [psp2](https://github.com/shoui520/psp2),
[VitaForge](https://github.com/josephinoo/vitaForge) and
[Start Screen Plus](https://github.com/rodingley/startscreenplus_vita); no code was copied from them. Built with
[VitaSDK](https://vitasdk.org) and [taiHEN](https://github.com/yifanlu/taiHEN). Letters are from [Inter](https://rsms.me/inter). Pictures are
read and written with [stb](https://github.com/nothings/stb). The square code is made with [Nayuki's QR code generator](https://github.com/nayuki/QR-Code-generator).
