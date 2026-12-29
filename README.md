# dockwide

Two monitors from one cable on a **Razer USB 4 Dock**, on an **Intel Mac**, with untested support for Apple silicon. No extra hardware, no DisplayLink, no firmware changes.

macOS doesn't support DisplayPort MST, so a Mac plugged into this dock shows the same picture on both monitors. `dockwide` switches the dock's video chip into a hidden split mode and has the Mac send one 3840×1080 picture. The dock sends the left half to one monitor and the right half to the other.

> **Experimental.** Confirmed on exactly one dock, one Intel MacBook Pro (macOS 15) and one pair of monitors. It uses undocumented macOS and Synaptics interfaces, so a macOS update could break it. Use it at your own risk.

## What you need

- An Intel Mac. **Apple silicon support is written but has never been run on a real one**, see [docs/NOTES.md](docs/NOTES.md).
- Razer USB 4 Dock (Synaptics VMM6210 video hub). The tool stops if it finds a different chip.
- Two monitors on the dock's video ports that both accept 1920×1080 at 60 Hz. They don't have to match.
- Xcode Command Line Tools (`xcode-select --install`)

## Install

Put this folder somewhere permanent inside your home folder, connect the dock with both monitors, then:

```
./setup.sh
```

Read the scripts first; they're short. `setup.sh` builds and tests the tools, makes a display profile from your own monitor's data, asks for your password to install that one file in `/Library/Displays` (Intel only; Apple silicon needs no password), and starts a small menu bar switch that opens at login. Then unplug the dock for 10 seconds and plug it back in. If the monitors stay mirrored, restart your Mac.

## Use

Click the split-screen icon in the menu bar to turn the split on or off. The icon only appears while the dock is connected with a monitor on it. The rest of the time the app sits idle, and with any other dock it leaves your screens alone. The split comes back by itself after a replug, wake or login, unless you turned it off.

The same controls work from Terminal:

```
./dockwide on       # split, and keep it automatic
./dockwide off      # back to mirroring, and stay that way
./dockwide status
./uninstall.sh      # remove everything
```

macOS sees one big screen, so a window manager such as [Rectangle](https://rectangleapp.com) is handy for filling one monitor at a time.

## Limits

- One 3840×1080 desktop, not two separate displays. Full-screen apps and the Dock span both monitors.
- Each monitor gets 1920×1080 at 60 Hz, even if it can do more.
- The profile belongs to the monitor macOS sees through the dock. If you swap monitors, run `./uninstall.sh`, then `./setup.sh` again.

## What it changes

- **On the dock:** one byte of volatile memory. Unplugging the dock resets it. There is no firmware or flash write in this code.
- **On the Mac:** one display profile in `/Library/Displays` (Intel only) and one LaunchAgent, `local.dockwide`.
- **Nothing else:** no network access, no dependencies, and no root process. See [SECURITY.md](SECURITY.md).

## Credits

This builds on work showing the same kind of split mode on other Synaptics docks: [kksimp/wd19-split](https://github.com/kksimp/wd19-split), [chdominguez/DockDesk](https://github.com/chdominguez/DockDesk) and [TinkeringDao/auxpane](https://github.com/TinkeringDao/auxpane). The Apple silicon profile method comes from [debakarr/edid-override](https://github.com/debakarr/edid-override). The vendor protocol and chip addresses come from [fwupd](https://github.com/fwupd/fwupd).

Written with [Claude Code](https://claude.com/claude-code). Not affiliated with Razer, Synaptics or Apple.

## Licence

LGPL-2.1-or-later, see [LICENSE](LICENSE).
