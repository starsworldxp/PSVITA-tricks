# PSVITA-tricks: Vita Colours

An app for a hacked PS Vita that recolours parts of the system: the **Settings** app and its page on the home screen, the
**clock, Wi-Fi and other icons**, the **top bar**, the **battery**, the **icon in the top right corner** and the
**User's Guide picture**. Made for firmware 3.74. The passcode screen is planned next.

**Status: version 0.2.** The Settings app colour is confirmed on a real Vita (3.74). Everything on the home screen is new
and has only been tested on a computer.

## Install or update

1. On GitHub, open **Actions**, then the newest **Build Vita Colours** run with a green tick. Download **VitaColours**
   at the bottom (you have to be signed in) and unzip it. Inside is `VitaColours.vpk`.
2. Copy `VitaColours.vpk` to the Vita with VitaShell and install it, over the old one if you have it. Say yes to the
   extended permissions question: the app needs them to add its plugin.
3. Open **Vita Colours**. **L / R** choose the part, the D-pad the colour or picture. **SELECT** picks a pink set. **X** saves.
4. Once for each new version: turn the Vita fully off, turn it on, and run your hack again.

After that, changes to the top bar show a few seconds after saving. For Settings, peel its page away and open it again.

## Your own picture

For the corner icon and the User's Guide picture. Use a PNG or JPEG, best with one clear subject on a plain background:
the plain background is removed.

- On the Vita: open the picture in the browser, hold your finger on it and save it. Or
- from a computer or phone: copy it to `ux0:data/VitaColours/` with VitaShell.

Then open Vita Colours, go to **Corner icon** or **Guide icon**, press **Right** until yours shows, and press **X**.

## Undo

Try these in order:

1. In Vita Colours, press **Triangle** (Undo all), then **X**. Restart the Vita.
2. If the home screen or Settings crashes: restart the Vita and run your hack again. After two early crashes of the home
   screen, or three of Settings, that part of the plugin switches itself off.
3. On 3.74 no plugin runs after a full restart until you run the hack again, so the Vita always starts as Sony made it.
4. By hand, in VitaShell: delete `ur0:tai/vitacolours.suprx`. The list from before the app first changed it is in
   `ur0:data/vitacolours/config_backup.txt`.

If something doesn't change, press **START** in the app for the log. It is also saved as `ux0:data/VitaColours_report.txt`.

## What it changes

- No Sony system file (`vs0:`, `os0:` and so on) is written to. Colours exist only in memory. For Settings' page, the app
  reads Sony's pictures, makes recoloured copies in `ur0:data/vitacolours/livearea`, and the plugin shows those instead.
- It adds `ur0:tai/vitacolours.suprx`, the folders `ur0:data/vitacolours` and `ux0:data/VitaColours`, and that plugin's
  line under `*main` (the home screen), `*NPXS10015` and `*NPXS10016` (Settings) in taiHEN's `config.txt`, the list of
  plugins. "Undo all" removes the plugin, its lines, the copies and the saved choices. It leaves the backup, the logs and
  your own pictures.

## Thanks

[vshPatch](https://github.com/KuromeSan/vshPatch) was the starting idea. It isn't used: this doesn't replace system files.
How Sony's interface works comes from [ScePaf-RE](https://github.com/GrapheneCt/ScePaf-RE),
[Engram](https://github.com/chazzarchibald-ops/engram-vita), [psp2](https://github.com/shoui520/psp2),
[VitaForge](https://github.com/josephinoo/vitaForge) and
[Start Screen Plus](https://github.com/rodingley/startscreenplus_vita); no code was copied from them. Built with
[VitaSDK](https://vitasdk.org) and [taiHEN](https://github.com/yifanlu/taiHEN). Pictures are read and written with
[stb](https://github.com/nothings/stb). Letters are from [DejaVu Sans](https://dejavu-fonts.github.io). Plum the kitten was
drawn for this app (`tools/make_kitty.py`).
