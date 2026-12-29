#!/bin/zsh -f
# Undo everything setup.sh did.
cd "${0:A:h}" || exit 1
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
# The ids become part of a path used with sudo, so accept short hex numbers only.
read_ids() {
  [[ -f monitor && ! -L monitor ]] && read -r V P < monitor && [[ "$V" =~ '^[0-9a-f]{1,4}$' && "$P" =~ '^[0-9a-f]{1,4}$' ]]
}
[[ $EUID -ne 0 ]] || { echo "Run this without sudo."; exit 1; }
launchctl bootout gui/$EUID/local.dockwide 2>/dev/null
rm -f ~/Library/LaunchAgents/local.dockwide.plist
if read_ids; then
  ./dockwide off
  F=/Library/Displays/Contents/Resources/Overrides/DisplayVendorID-$V/DisplayProductID-$P
  if [[ ! -e $F ]]; then echo "No profile installed."
  elif cmp -s $F profile.plist; then sudo /bin/rm "$F" && echo "Profile removed."
  else echo "Left alone, because it isn't the profile made here: $F"; fi
fi
echo "Done. You can delete this folder."
