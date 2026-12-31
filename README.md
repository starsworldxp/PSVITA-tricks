# PSVITA-tricks: Vita Colours

An app for a hacked PS Vita that recolours the **Settings** app and, as a test, the **clock and small icons** in the bar
at the top. Made for firmware 3.74.

**Status: version 0.3.** The Settings app colour is confirmed on a real Vita (3.74). The clock colour is not yet.

**Don't use version 0.2:** it froze a real Vita's home screen. The top bar's colour, battery, corner icon, Settings' page on
the home screen and own pictures were in it. They are out for now and are meant to come back one at a time. The passcode
screen is planned after that.

## Install or update

1. On GitHub, open **Actions**, then the newest **Build Vita Colours** run with a green tick. Download **VitaColours**
   at the bottom (you have to be signed in) and unzip it. Inside is `VitaColours.vpk`.
2. Copy `VitaColours.vpk` to the Vita with VitaShell and install it, over the old one if you have it. Say yes to the
   extended permissions question: the app needs them to add its plugin.
3. Open **Vita Colours**. **L / R** choose the part, the D-pad the colour. **X** saves.
4. Turn the Vita fully off, turn it on, and run your hack again.

## The clock's test

The clock colour runs once, as a test. It switches itself off before it starts, so if the home screen freezes it is already
off the next time.

1. After running your hack, wait a minute on the home screen. The colour appears after about 15 seconds.
2. Open Vita Colours. If the test went well, it asks whether to keep the colour. Only if you say yes does it come back
   after the next restart.

## Undo

1. If the Vita freezes: hold the power button for 30 seconds, turn it on, and run your hack again.
2. In Vita Colours, press **Triangle** (Undo all), then **X**. Restart the Vita.
3. If the hack itself freezes (h-encore²): hold **R** while opening it to get its menu, then hold **L** while choosing
   **Exit** until the home screen is back. That skips all plugins. Then do step 2.
4. By hand, in VitaShell: delete `ur0:tai/vitacolours.suprx`. The list from before the app first changed it is in
   `ur0:data/vitacolours/config_backup.txt`.

On 3.74 no plugin runs after a full restart until you run the hack again, so the Vita always starts as Sony made it.

If something doesn't change, press **START** in the app for the log. It is also saved as `ux0:data/VitaColours_report.txt`.

## What it changes

- No Sony system file (`vs0:`, `os0:` and so on) is written to. Colours exist only in memory.
- It adds `ur0:tai/vitacolours.suprx`, the folder `ur0:data/vitacolours`, and that plugin's line under `*NPXS10015` and
  `*NPXS10016` (Settings) in taiHEN's `config.txt`, the list of plugins. With a clock colour, also under `*main` (the home
  screen). "Undo all" removes the plugin, its lines and the saved choices. It leaves the backup and the logs.

## Thanks

[vshPatch](https://github.com/KuromeSan/vshPatch) was the starting idea. It isn't used: this doesn't replace system files.
How Sony's interface works comes from [ScePaf-RE](https://github.com/GrapheneCt/ScePaf-RE),
[Engram](https://github.com/chazzarchibald-ops/engram-vita), [psp2](https://github.com/shoui520/psp2),
[VitaForge](https://github.com/josephinoo/vitaForge) and
[Start Screen Plus](https://github.com/rodingley/startscreenplus_vita); no code was copied from them. Built with
[VitaSDK](https://vitasdk.org) and [taiHEN](https://github.com/yifanlu/taiHEN). Letters are from [DejaVu Sans](https://dejavu-fonts.github.io). The picture
code that is out for now uses [stb](https://github.com/nothings/stb).
