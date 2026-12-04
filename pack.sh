#!/bin/sh
# Build the release archive: pack.sh REPO_DIR OUT.lha (needs lha at /opt/homebrew/bin/lha)
set -eu
REPO=$1; OUT=$2
case $OUT in /*) ;; *) OUT=$PWD/$OUT;; esac
LHA=/opt/homebrew/bin/lha
cd "$REPO"
nice -n 19 make HappyCursor HappyCursorPrefs
ST=$(mktemp -d)
trap 'rm -rf "$ST"' EXIT
D=$ST/HappyCursor; mkdir -p "$D/docs"
cp HappyCursor HappyCursorPrefs README.md CHANGELOG.md LICENSE "$D/"
cp -R rexx include "$D/"
cp docs/HOW-IT-WORKS.md docs/USAGE.md "$D/docs/"
rm -f "$OUT"
# header level 2 as v1.0 (option 2); o5 = lh5
(cd "$ST" && "$LHA" -ao52 "$OUT" HappyCursor) >/dev/null
L=$("$LHA" l "$OUT"); echo "$L"
for f in HappyCursor/HappyCursor HappyCursor/HappyCursorPrefs HappyCursor/rexx/ HappyCursor/include/ HappyCursor/README.md HappyCursor/CHANGELOG.md HappyCursor/LICENSE HappyCursor/docs/HOW-IT-WORKS.md HappyCursor/docs/USAGE.md; do
  echo "$L" | grep -q " $f" || { echo "MISSING: $f" >&2; exit 1; }
done
echo "pack OK: $OUT"
