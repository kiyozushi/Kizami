#!/bin/bash
set -euo pipefail

data=${XDG_DATA_HOME:-$HOME/.local/share}

echo "Uninstalling Kizami..."

rm -f -- "$HOME/.local/bin/kizami"
rm -f -- "$data/applications/kizami.desktop"
rm -f -- "$data/icons/hicolor/scalable/apps/kizami.svg"
rm -f -- "$data/icons/hicolor/1024x1024/apps/kizami.png"

if command -v update-desktop-database >/dev/null; then
    update-desktop-database "$data/applications" || true
fi

echo "Kizami has been uninstalled."
echo "Your preferences and backups have been preserved."
