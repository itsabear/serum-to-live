#!/bin/bash
# Read-only inventory of an installed Divisimate, for behavioural research.
# Copies documentation, presets, plists and text resources. It never copies
# executable code (Mach-O binaries, dylibs, frameworks) and changes nothing.
#
# Usage:  bash divisimate_inventory.sh [path-to-folder-containing-Divisimate]
# Output: ~/Desktop/divisimate_inventory.zip

set -u
OUT="$(mktemp -d)/divisimate_inventory"
mkdir -p "$OUT"
MAX_BYTES=$((20 * 1024 * 1024))

SEARCH_ROOTS=("${1:-}" "$HOME/applications" "$HOME/Applications" "/Applications"
  "/Library/Audio/Plug-Ins" "$HOME/Library/Audio/Plug-Ins"
  "$HOME/Library/Application Support" "/Library/Application Support"
  "$HOME/Documents" "$HOME/Library/Preferences")

echo "Searching for Divisimate files..."
FOUND="$OUT/found_paths.txt"
: > "$FOUND"
for root in "${SEARCH_ROOTS[@]}"; do
  [ -n "$root" ] && [ -d "$root" ] || continue
  find "$root" -maxdepth 4 -iname '*divisimate*' 2>/dev/null >> "$FOUND"
done
sort -u "$FOUND" -o "$FOUND"
if [ ! -s "$FOUND" ]; then
  echo "Nothing named Divisimate found. Pass the folder path as an argument."
  exit 1
fi
cat "$FOUND"

is_code() {
  local d
  d="$(file -b "$1" 2>/dev/null)"
  case "$d" in *Mach-O*|*executable*|*"shared library"*|*"dynamically linked"*) return 0;; esac
  return 1
}

while IFS= read -r src; do
  safe="$(echo "$src" | sed 's#^/##; s#/#__#g')"
  dest="$OUT/files/$safe"
  mkdir -p "$dest"
  # Full listing with sizes (names only, no content) for structure.
  if [ -d "$src" ]; then
    find "$src" -exec ls -ld {} \; 2>/dev/null > "$dest/_listing.txt"
    files=$(find "$src" -type f \
      -not -path '*/MacOS/*' -not -path '*/Frameworks/*' -not -path '*/_CodeSignature/*' \
      -not -name '*.dylib' -not -name '*.so' 2>/dev/null)
  else
    ls -l "$src" > "$dest/_listing.txt"
    files="$src"
  fi
  while IFS= read -r f; do
    [ -n "$f" ] && [ -f "$f" ] || continue
    [ "$(stat -f%z "$f" 2>/dev/null || echo 0)" -le "$MAX_BYTES" ] || continue
    is_code "$f" && continue
    rel="${f#"$src"}"; rel="${rel#/}"; [ -z "$rel" ] && rel="$(basename "$f")"
    mkdir -p "$dest/$(dirname "$rel")"
    cp "$f" "$dest/$rel" 2>/dev/null
    # Make binary plists readable.
    case "$f" in *.plist) plutil -convert xml1 "$dest/$rel" 2>/dev/null;; esac
  done <<< "$files"
done < "$FOUND"

# Preferences domain, if any.
defaults domains 2>/dev/null | tr ',' '\n' | grep -i divisimate | while read -r dom; do
  defaults read "$dom" > "$OUT/defaults_$dom.txt" 2>/dev/null
done

ZIP="$HOME/Desktop/divisimate_inventory.zip"
( cd "$(dirname "$OUT")" && zip -qr "$ZIP" "$(basename "$OUT")" )
echo
echo "Done: $ZIP ($(du -h "$ZIP" | cut -f1))"
echo "No program code was copied. Look through it before sending if you like."
