# PSVITA-tricks: Vita Colours

An app for a hacked PS Vita that recolours the **Settings** app and its page on the home screen, the **clock and small
icons**, the **bar** at the top and the **battery**, and swaps the picture beside **User's Guide** for one of your own.
Made for firmware 3.74.

**Status: version 0.8, not yet tried on a real Vita.** Don't use 0.4, 0.5 or 0.6: they put hooks into a library that all
apps share, which is the likely cause of their crashes. 0.7 stopped doing that and had to drop Settings' page. 0.8 brings
the page back by changing only objects in the home screen's own memory. If they aren't as expected, the page stays green.

## Install or update

1. On GitHub, open **Actions**, then the newest **Build Vita Colours** run with a green tick. Download **VitaColours**
   at the bottom (you have to be signed in) and unzip it. Inside is `VitaColours.vpk`.
2. Copy `VitaColours.vpk` to the Vita with VitaShell and install it, over the old one if you have it. Say yes to the
   extended permissions question: the app needs them to add its plugin.
3. Open **Vita Colours**. **L / R** choose the part, the D-pad the colour. **X** saves.
4. Turn the Vita fully off, turn it on, and run your hack again. After an update too: until then the old version is still running.

## How new parts are tried

1. After running your hack, wait two minutes on the home screen. Nothing happens for 30 seconds, then one new part starts
   about every 12 seconds. Each is switched off on the card before it starts.
2. Open Vita Colours. It asks whether to keep the parts that came through. They come back after a restart
   unless you turn them off.
3. For Settings' page, the app then asks you to open that page once on the home screen. Peel it away first if it was open.

If the home screen freezes, hold power for 30 seconds, turn it on and run the hack again. The part that froze is off, and
nothing else new is tried until you press **X** in the app again. Turning the Vita off during the test counts as a freeze too.
To try such a part once more, use **Undo all** and set it up again. Don't take screenshots while parts are being tried. If two starts in a row don't last half a minute, everything
on the home screen stays off.

## Your own pictures

Save a PNG or JPEG in the Vita's browser, or copy it to `ux0:data/VitaColours`. Anything in the Vita's photos counts too.
It then appears under **Guide icon** in the app, after ours. It can be up to 4096 pixels wide and high.

## Undo

1. If the Vita freezes: hold the power button for 30 seconds, turn it on, and run your hack again.
2. In Vita Colours, press **Triangle** (Undo all), then **X**. Restart the Vita.
3. If the hack itself freezes (h-encore²): hold **R** while opening it to get its menu, then hold **L** while choosing
   **Exit** until the home screen is back. That skips all plugins. Then do step 2.
4. By hand, in VitaShell: delete `ur0:tai/vitacolours.suprx`. The list from before the app first changed it is in
   `ur0:data/vitacolours/config_backup.txt`.

On 3.74 no plugin runs after a full restart until you run the hack again, so the Vita always starts as Sony made it.

## If something goes wrong

Open Vita Colours and press **START**. It shows a square code with the important ends of the logs in it: **one photo** of that
screen is enough. A phone's camera can read it as text too. **START** again shows the whole log to read.

The whole log is also a file, `ux0:data/VitaColours/log.txt`, made anew each time the app is opened. In VitaShell: `ux0:`, `data`,
`VitaColours`. If the Vita itself left a crash file (`ux0:data/psp2core-...`), the log names it.

## What it changes

- No Sony system file (`vs0:`, `os0:` and so on) is written to. Settings' pictures are only read; the recoloured ones
  are copies in `ur0:data/vitacolours`.
- It adds `ur0:tai/vitacolours.suprx`, the folder `ur0:data/vitacolours`, and that plugin's line under `*NPXS10015` and
  `*NPXS10016` (Settings) in taiHEN's `config.txt`, the list of plugins. With anything on the home screen, also under
  `*main`. "Undo all" removes the plugin, its lines and the saved choices. It leaves the backup and the logs.

## Thanks

[vshPatch](https://github.com/KuromeSan/vshPatch) was the starting idea. It isn't used: this doesn't replace system files.
How Sony's interface works comes from [ScePaf-RE](https://github.com/GrapheneCt/ScePaf-RE),
[Engram](https://github.com/chazzarchibald-ops/engram-vita), [psp2](https://github.com/shoui520/psp2),
[VitaForge](https://github.com/josephinoo/vitaForge) and
[Start Screen Plus](https://github.com/rodingley/startscreenplus_vita); no code was copied from them. Built with
[VitaSDK](https://vitasdk.org) and [taiHEN](https://github.com/yifanlu/taiHEN). Letters are from [DejaVu Sans](https://dejavu-fonts.github.io). Pictures are
read and written with [stb](https://github.com/nothings/stb). The code is made with [Nayuki's QR code generator](https://github.com/nayuki/QR-Code-generator).
