#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
bash tests/check.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
data=${XDG_DATA_HOME:-$HOME/.local/share}
bin=$HOME/.local/bin/kizami
desktop=$data/applications/kizami.desktop
svg=$data/icons/hicolor/scalable/apps/kizami.svg
png=$data/icons/hicolor/1024x1024/apps/kizami.png
backup=$(mktemp -d "$HOME/kizami-backup.XXXXXXXX")
echo "Backup directory: $backup"
for path in "$bin" "$desktop" "$svg" "$png"; do
    if [[ -e "$path" || -L "$path" ]]; then
        cp -a --parents "$path" "$backup/"
    fi
done
printf '%s\n' "$bin" "$desktop" "$svg" "$png" > "$backup/paths.txt"
python3 - "$bin" "$desktop" <<'PY'
from pathlib import Path
import sys
path=sys.argv[1]
if any(c in path for c in '\r\n%"$\\`'):
    sys.exit("Unsupported character in executable path")
existing=Path(sys.argv[2])
mode=""
if existing.is_file() and any(line.startswith("Exec=") and line.rstrip().endswith(" --kokei")
                              for line in existing.read_text().splitlines()):
    mode=" --kokei"
    print("Keeping the existing --kokei launcher preference.")
Path("build/kizami.desktop").write_text(Path("kizami.desktop").read_text().replace("Exec=kizami",f'Exec="{path}"{mode}'))
PY
if command -v desktop-file-validate >/dev/null; then desktop-file-validate build/kizami.desktop; fi
install -Dm755 build/kizami "$bin"
install -Dm644 assets/kizami.svg "$svg"
install -Dm644 assets/kizami.png "$png"
install -Dm644 build/kizami.desktop "$desktop"
touch "$data/icons/hicolor"
if command -v update-desktop-database >/dev/null; then update-desktop-database "$data/applications" || true; fi
echo "Installed $bin"
