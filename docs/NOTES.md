# How it works

## The dock
- Video hub: Synaptics VMM6210 (DPCD `0x500`: OUI `90-CC-24`, chip id `0x6210`). Tested with hub firmware 6.5.106.
- `MSTM_CAP` (DPCD `0x021`) reads 0 on the test Mac. The hub reports two sinks and copies one picture to both.
- Vendor channel: DPCD `0x4B0`-`0x4DF`, the protocol in fwupd's `synaptics-mst` plugin.
- A settings block sits in hub RAM at `0x90000240` and starts `30 00 87 83`. It resembles the VMM53xx block at `0x1700` (`20 00 83 83`).
- Mode byte: `0x90000280`. `03` = mirror, `02` = split. It is volatile.

## The two things that made it work
1. **Order matters.** Set the mode byte first, then start the 3840x1080 picture. Changing it while the wide picture was already running left both monitors showing the same thing.
2. **The dock never offers 3840x1080 itself**, even after a monitor replug, so the Mac has to be told the mode exists. A display profile adds a 3840x1080@60 timing (266.64 MHz) to the monitor's EDID.

## Traps
- `CGDisplayCopyAllDisplayModes` hides the wide mode. The private `CGS` mode list shows it (`src/modes.c`).
- `IODisplayCreateInfoDictionary` in IOKit only reads `/System/Library/Displays`. CoreDisplay reads `/Library/Displays`. Checking with the first one makes a working profile look ignored.
- Reading the hub's flash returned only `ff`, so the firmware itself was never examined. The mode byte was identified by analogy and by testing.

## Apple silicon (written, never run on real hardware)
- Hub access uses the private `IODPDevice` calls on `DCPDPDeviceProxy`, as DockDesk does. The hub commands and safety checks are the same code as on Intel.
- Apple silicon is reported to ignore `/Library/Displays`, so `src/edid.c` lends macOS the profile at run time with `IOAVServiceSetVirtualEDIDMode`, as edid-override does. It is lost on unplug, so the menu bar app applies it again.
- Order: profile (the display reconnects), then split, then the wide picture.
- `./edid reset` goes back to the monitor's own data. Unplugging the dock should too.

Still unknown:
1. Whether the hub answers `IODPDevice` calls on an M1.
2. Whether macOS offers 3840x1080 after the profile is applied.
3. Whether the split survives the wide picture starting.

If it fails, `./dockwide status` and the last lines of `log.txt` show which one.
