#!/bin/sh
# Adds Mercury Engine to your application menu, pointing at this folder.
# Run again after moving the folder. --remove takes it out.
set -e
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
data=${XDG_DATA_HOME:-"$HOME/.local/share"}
entry="$data/applications/io.github.johnson-cooper.mercury-engine.desktop"
if [ "$1" = "--remove" ]; then
  rm -f "$entry"
  echo "Removed $entry"
  exit 0
fi
mkdir -p "$data/applications"
cat > "$entry" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Mercury Engine
Comment=Make PlayStation 2 homebrew games
Exec="$here/mercury-engine" %f
Icon=$here/mercury-engine.png
Terminal=false
Categories=Development;IDE;
StartupWMClass=io.github.johnson-cooper.mercury-engine
DESKTOP
echo "Added $entry"
