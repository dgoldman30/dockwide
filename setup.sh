#!/bin/zsh -f
# Build, make a profile for YOUR monitor, install it (Intel: asks for your password), and start the menu bar switch.
# Don't run this with sudo. On Intel it uses sudo for one step: creating one file in /Library/Displays.
set -e
cd "${0:A:h}" || exit 1
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
# The ids become part of a path used with sudo, so accept short hex numbers only.
read_ids() {
  [[ -f monitor && ! -L monitor ]] && read -r V P < monitor && [[ "$V" =~ '^[0-9a-f]{1,4}$' && "$P" =~ '^[0-9a-f]{1,4}$' ]]
}
[[ $EUID -ne 0 ]] || { echo "Run this without sudo."; exit 1; }
[[ "$(sysctl -in sysctl.proc_translated)" != 1 ]] || { echo "This Terminal is running under Rosetta. Use a normal one."; exit 1; }
ARM=0; [[ "$(uname -m)" == arm64 ]] && ARM=1
# The app starts at login from this folder, so nobody else may be able to change it.
[[ -O . && -z "$(find . -maxdepth 0 -perm +022)" ]] || { echo "Other users can change this folder. Move it into your home folder, or run: chmod go-w ."; exit 1; }

./build.sh
./docksplit status || exit 1
[[ "$(./docksplit sinks)" == 2 ]] || { echo "Connect two monitors to the dock first."; exit 1; }
if (( ARM )); then
  ./edid reset; sleep 3 # so we read the monitor's own data, not our earlier override
  ./edid read original.edid
fi
/usr/bin/python3 -I src/make-profile.py "$PWD"
read_ids || { echo "Unexpected monitor ids, stopping."; exit 1; }

if (( ! ARM )); then # Apple silicon needs no system file
  D=/Library/Displays/Contents/Resources/Overrides/DisplayVendorID-$V
  F=$D/DisplayProductID-$P
  if [[ -e $F ]]; then
    cmp -s $F profile.plist || { echo "A different profile for this monitor already exists. Not overwriting it: $F"; exit 1; }
  else
    echo "Your password is needed to create this file: $F"
    # profile.plist is opened as you, not as root.
    sudo /bin/sh -c 'umask 022 && mkdir -p "$1" && set -C && cat > "$2"' sh "$D" "$F" < profile.plist
    cmp -s $F profile.plist || { echo "The profile was not installed correctly."; exit 1; }
  fi
fi

touch enabled
A=~/Library/LaunchAgents/local.dockwide.plist
mkdir -p ${A:h}
T=$(mktemp)
plutil -create xml1 $T
plutil -insert Label -string local.dockwide $T
plutil -insert ProgramArguments -json '[]' $T
plutil -insert ProgramArguments.0 -string "$PWD/menubar" $T
plutil -insert WorkingDirectory -string "$PWD" $T
plutil -insert RunAtLoad -bool true $T
plutil -insert KeepAlive -json '{"SuccessfulExit":false}' $T
plutil -insert ProcessType -string Interactive $T
plutil -insert Umask -integer 63 $T
plutil -insert StandardOutPath -string "$PWD/log.txt" $T
plutil -insert StandardErrorPath -string "$PWD/log.txt" $T
mv -f $T $A
launchctl bootout gui/$EUID/local.dockwide 2>/dev/null || true
launchctl bootstrap gui/$EUID $A
echo "Done. Unplug the dock for 10 seconds, plug it back in, and give it about 15 seconds to split."
echo "If it stays mirrored, restart your Mac. Keep this folder where it is."
