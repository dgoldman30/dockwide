# Security

## Reporting
Please use **Security > Report a vulnerability** on GitHub. This is a small project looked after by one person, so replies may take a few days.

## What this software can do
- **Runs as you, not as root.** `sudo` is used only on Intel, by `setup.sh` to create one display profile and by `uninstall.sh` to remove it. The ids that form its path must be 1-4 hex digits.
- **No network access.** The code opens no connections, collects nothing and updates nothing.
- **No special macOS permissions.** No Screen Recording, Accessibility, kernel extension or disabled System Integrity Protection.
- **No third-party dependencies.** Only what ships with macOS and Apple's Command Line Tools.
- **One write to the dock.** One byte of volatile memory, after checking the chip, the settings signature, and that the hub holds the right address. No firmware or flash command can be sent. `tests/fake_hub_test.c` breaks the exchange at every step to check this.

## What it doesn't protect against
- **Software already running as you.** The app runs from a folder you can write to, so malware in your account could replace it, as it could any program you build yourself. `setup.sh` refuses to install from a folder that other users can change.
- **Undocumented interfaces.** The dock protocol and part of the display API are not public. The mode byte's meaning was worked out by analogy and testing on one dock, with one hub firmware version.
- **A dock that lies.** Checks rely on what the hub reports about itself.

`profile.plist`, `original.edid` and `wide.edid` contain your monitor's serial number. They are readable only by you and ignored by git. On Intel, the installed copy in `/Library/Displays` can be read by other users of the same Mac.

## Automated checks
Every push builds with warnings as errors, runs the simulated dock tests with memory checkers on, and scans the C, Python and workflow files with CodeQL. CodeQL also runs weekly. The Swift app and shell scripts are not covered by CodeQL.
