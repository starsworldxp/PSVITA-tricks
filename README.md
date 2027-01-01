# Vita Colours

Change the colours of your hacked PS Vita's home screen, from an app on the Vita itself.

![The app, with the pink theme picked](docs/app.png)

| You can change | What it is |
| --- | --- |
| **Settings** | The Settings app and its page on the home screen |
| **Clock & icons** | The time, battery percentage, Wi-Fi and Bluetooth |
| **Top bar** | The strip behind the clock |
| **Battery** | The filling of the battery icon |
| **Guide icon** | The picture next to User's Guide on the Settings page. Use your own, or Plum the kitten |

Pick from 24 colours or mix your own. Change as many or as few as you like.

## Before you install

- **Tested on one PS Vita, on firmware 3.74.** Other firmware may work, but nobody has tried it yet.
- It is a plugin for the home screen, so a fault in it can freeze the home screen. A restart turns it off: see
  [If the Vita freezes](#if-the-vita-freezes).
- You need a hacked Vita with HENkaku or h-encore, and [VitaShell](https://github.com/TheOfficialFloW/VitaShell).
- In **HENkaku Settings**, turn on **Enable Unsafe Homebrew**. The app needs it to install its plugin.

## Install

1. Download [`VitaColours.vpk`](download/VitaColours.vpk) and copy it to your Vita.
2. Open it in VitaShell to install it. Say yes when it asks about extended permissions.
3. Open **Vita Colours**. Choose what to change with **L** and **R**, and pick a colour. **Select** picks a whole pink theme.
4. Press **X** to save.
5. Turn the Vita fully off, then on. Start your hack again if it doesn't start by itself.
6. Wait two minutes on the home screen, and don't take screenshots yet. New colours are switched on one at a time, so that
   if one causes trouble, only that one is turned off.
7. Open Vita Colours again and follow what it says. It asks if you want to keep the new colours. For the Settings page,
   it also asks you to open that page once.

That's it. From then on your colours come back whenever your hack is running. To change a colour later, pick it and save:
most changes show within a minute, without a restart.

**To update**, install the new VPK over the old one and open it. It tells you if you need to do anything else.

## Use your own picture

1. Put a PNG or JPEG in `ux0:picture`, or save one in the Vita's browser.
2. In the app, go to **Guide icon** and press **Right** until you see it.
3. Press **X** to save.

It can be up to 4096 pixels wide and high.

## Remove it

Press **Triangle** (Remove all) in the app, then **X**. Restart the Vita. After that you can delete the app.

Do this before you delete the app, as deleting the app alone leaves the plugin on.

## If the Vita freezes

1. Hold the power button for 30 seconds, then turn the Vita on.
2. Start your hack again and open Vita Colours. It tells you which part it turned off. The rest still works.

**Can't get that far?** Start the Vita without plugins. Usually that means holding **L** while it starts. With
h-encore², hold **R** while opening it to get its menu, then hold **L** while choosing **Exit** until the home screen is
back. Then use **Remove all** in the app.

**To remove it by hand**, delete `ur0:tai/vitacolours.suprx` in VitaShell.

## Report a problem

Press **Start** in the app and take one sharp photo of the square code. It holds the log and the names of your home screen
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

Remove all takes out the plugin, its lines and your choices. It leaves the backup and the logs.

## For developers

| Where | What |
| --- | --- |
| `app/` | The app. Everything it says is in `words.h` |
| `plugin/main.c` | The plugin's half for the Settings app |
| `plugin/home.c` | The plugin's half for the home screen |
| `plugin/paf.c` | Sony's interface functions, found by ID while running |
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

The code was written with Claude, an AI, and tested on a real Vita by the owner of this repository. This project has nothing to
do with Sony.

## Thanks

[vshPatch](https://github.com/KuromeSan/vshPatch) was the starting idea. It isn't used: this doesn't replace system files.
How Sony's interface works comes from [ScePaf-RE](https://github.com/GrapheneCt/ScePaf-RE),
[Engram](https://github.com/chazzarchibald-ops/engram-vita), [psp2](https://github.com/shoui520/psp2),
[VitaForge](https://github.com/josephinoo/vitaForge) and
[Start Screen Plus](https://github.com/rodingley/startscreenplus_vita); no code was copied from them. Built with
[VitaSDK](https://vitasdk.org) and [taiHEN](https://github.com/yifanlu/taiHEN). Letters are from [DejaVu Sans](https://dejavu-fonts.github.io). Pictures are
read and written with [stb](https://github.com/nothings/stb). The square code is made with [Nayuki's QR code generator](https://github.com/nayuki/QR-Code-generator).
