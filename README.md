# PSVITA-tricks: Vita Colours

An app for a hacked PS Vita that changes the green background of the **Settings** app to a colour you pick.
The passcode screen and the battery icon are planned next.

**Status: version 0.1, not yet tried on a real Vita.** Made for firmware 3.74.

## Install

1. On GitHub, open **Actions**, then the newest **Build Vita Colours** run with a green tick. Download **VitaColours**
   at the bottom (you have to be signed in) and unzip it. Inside is `VitaColours.vpk`.
2. Copy `VitaColours.vpk` to the Vita with VitaShell and install it. Say yes to the extended permissions question:
   the app needs them to add its plugin.
3. Close Settings fully if it is open. Open **Vita Colours**, pick a colour, press **X**.
4. Open Settings.

If the colour doesn't change, open Vita Colours again and press **R**. The report is also saved as
`ux0:data/VitaColours_report.txt`.

## Undo

Try these in order:

1. In Vita Colours, press **Triangle** (Back to normal), then **X**. Close and reopen Settings.
2. If Settings crashes: just open it again. After three early crashes in a row, the plugin switches itself off.
3. If the Vita misbehaves: hold the power button until it turns off, and turn it on again. On 3.74 no plugin runs after
   a restart until you run the hack again. Then do step 1 before opening Settings.
4. By hand, in VitaShell: delete `ur0:tai/vitacolours.suprx`. The list from before the app first changed it is in
   `ur0:data/vitacolours/config_backup.txt`.

## What it changes

- No Sony system file (`vs0:`, `os0:` and so on) is written to. The colour exists only in memory, while Settings is open.
- It adds `ur0:tai/vitacolours.suprx`, the folder `ur0:data/vitacolours`, and that plugin's line under `*NPXS10015` and
  `*NPXS10016` (Settings) in taiHEN's `config.txt`, the list of plugins. "Back to normal" removes the plugin, the lines
  and the saved colour. It leaves the backup and the last report.

## Thanks

[vshPatch](https://github.com/KuromeSan/vshPatch) was the starting idea. It isn't used: this doesn't replace system files.
How Sony's interface library works comes from [ScePaf-RE](https://github.com/GrapheneCt/ScePaf-RE),
[Engram](https://github.com/chazzarchibald-ops/engram-vita) and
[Start Screen Plus](https://github.com/rodingley/startscreenplus_vita); no code was copied from them. Built with
[VitaSDK](https://vitasdk.org) and [taiHEN](https://github.com/yifanlu/taiHEN). Letters are from
[DejaVu Sans](https://dejavu-fonts.github.io).
