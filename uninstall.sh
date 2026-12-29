#!/bin/zsh
# Undo everything setup.sh did.
cd "${0:A:h}"
launchctl bootout gui/$(id -u)/local.dockwide 2>/dev/null; rm -f ~/Library/LaunchAgents/local.dockwide.plist
[[ -x dockwide && -x docksplit ]] && ./dockwide off
if [[ -e monitor ]]; then
  read -r V P < monitor; F=/Library/Displays/Contents/Resources/Overrides/DisplayVendorID-$V/DisplayProductID-$P
  cmp -s $F profile.plist && sudo rm $F && echo "Profile removed."
fi
echo "Done. You can delete this folder."
