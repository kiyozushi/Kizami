#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
"${CXX:-c++}" -Wall -Wextra -std=c++17 tests/shell.cpp -o "$work/shell"
"$work/shell"
echo 'Shell selection passed'
if command -v desktop-file-validate >/dev/null; then desktop-file-validate kizami.desktop; fi
if command -v fish >/dev/null; then
    fish --no-config -n assets/kokei.fish
    mkdir "$work/terminal"
    touch "$work/terminal/fetch.jsonc"
    cat > "$work/rolls.py" <<'PY'
print("4","Carbon","dedede","#fff8eb","#101012",sep="\n")
PY
    cat > "$work/fastfetch" <<'SH'
#!/bin/sh
seq 1 "$ROWS_TO_TEST"
SH
    chmod +x "$work/fastfetch"
    for n in 8 11; do
        KIZAMI_SOLID_CAPS=1 PATH="$work:$PATH" KOKEI_ROOT="$work" ROWS_TO_TEST=$n fish --no-config -c '
            set -g COLUMNS 100
            set -g LINES 10
            source assets/kokei.fish
            kokei_fetch
        ' > "$work/out"
        python3 - "$work/out" "$n" <<'PY'
import sys,re
from pathlib import Path
raw=Path(sys.argv[1]).read_text()
lines=re.sub(r'\x1b\[[0-9;]*m','',raw).splitlines()
rows=[s for s in lines if s.startswith(('┏','┃','┗'))]
assert raw.count('\uf8e0')==5 and raw.count('\uf8e1')==5
assert len(rows)==int(sys.argv[2]),repr(lines)
assert rows[0].startswith('┏') and rows[-1].startswith('┗')
for i,row in enumerate(rows,1):
    assert row[19:]==str(i),repr(row)
assert raw.count('\x1b[104m')==12
PY
    done
    echo 'Fish banner passed'
else
    echo 'No Fish installed. Skipping optional Fish banner checks.'
fi
