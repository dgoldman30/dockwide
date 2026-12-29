#!/bin/zsh
# Build, make a profile for YOUR monitor, install it (asks for your password), and start the menu bar switch.
set -e
cd "${0:A:h}"
[[ "$(uname -m)" == x86_64 && "$(sysctl -in sysctl.proc_translated)" != 1 ]] || { echo "Intel Macs only for now. See docs/NOTES.md."; exit 1; }
./build.sh
./docksplit status || { echo "No supported dock found."; exit 1; }
[[ "$(./docksplit sinks)" == 2 ]] || { echo "Connect two monitors to the dock first."; exit 1; }
[[ -e profile.plist ]] || /usr/bin/python3 -I src/make-profile.py "$PWD"
read -r V P < monitor
D=/Library/Displays/Contents/Resources/Overrides/DisplayVendorID-$V
if [[ -e $D/DisplayProductID-$P ]]; then
  cmp -s $D/DisplayProductID-$P profile.plist || { echo "A different profile for this monitor already exists. Not overwriting it: $D/DisplayProductID-$P"; exit 1; }
else
  sudo mkdir -p $D && sudo install -m 644 -o root -g wheel profile.plist $D/DisplayProductID-$P
fi
touch enabled
A=~/Library/LaunchAgents/local.dockwide.plist
mkdir -p ${A:h}; rm -f $A
/usr/libexec/PlistBuddy -c "Add :Label string local.dockwide" -c "Add :ProgramArguments array" -c "Add :ProgramArguments:0 string $PWD/menubar" \
  -c "Add :WorkingDirectory string $PWD" -c "Add :RunAtLoad bool true" -c "Add :KeepAlive dict" -c "Add :KeepAlive:SuccessfulExit bool false" -c "Add :ProcessType string Interactive" \
  -c "Add :StandardOutPath string $PWD/log.txt" -c "Add :StandardErrorPath string $PWD/log.txt" $A >/dev/null
launchctl bootout gui/$(id -u)/local.dockwide 2>/dev/null || true
launchctl bootstrap gui/$(id -u) $A
echo "Done. Unplug the dock for 10 seconds, plug it back in, and give it about 15 seconds to split."
echo "If it stays mirrored, restart your Mac. Keep this folder where it is."
