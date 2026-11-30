#!/bin/bash
# MR-1: install tools, build, test and open the simulator on this Mac.
# Run from Terminal:   bash ~/Dropbox/SANDBOX/Meterbox/install-mr1.sh
# (or drag this file into a Terminal window after typing "bash ").
# Safe to run again: it skips what's already done. Everything is logged to ~/Developer/mr-1/install.log.

set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/mr-1"
WORK="$HOME/Developer/mr-1"          # builds live outside Dropbox: thousands of files, no syncing
mkdir -p "$WORK"
LOG="$WORK/install.log"
exec > >(tee -a "$LOG") 2>&1

step() { printf "\n\033[1;38;5;202m▸ %s\033[0m\n" "$1"; }
ok()   { printf "  \033[32m✓ %s\033[0m\n" "$1"; }
fail() { printf "\n\033[1;31m✗ %s\033[0m\n  Send Claude the last lines of %s\n" "$1" "$LOG"; exit 1; }

echo "=== MR-1 install $(date) ==="

step "1/7  Apple command line tools"
if xcode-select -p >/dev/null 2>&1; then ok "installed"; else
  xcode-select --install >/dev/null 2>&1 || true
  echo "  A window opened: click Install, wait until it finishes, then run this script again."
  exit 0
fi

step "2/7  Homebrew"
for b in /opt/homebrew/bin/brew /usr/local/bin/brew; do [ -x "$b" ] && eval "$("$b" shellenv)"; done
if ! command -v brew >/dev/null 2>&1; then
  echo "  Installing Homebrew. It will ask for your Mac password (typing shows nothing, that's normal)."
  /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)" || fail "Homebrew install failed"
  for b in /opt/homebrew/bin/brew /usr/local/bin/brew; do [ -x "$b" ] && eval "$("$b" shellenv)"; done
  # make brew available in future Terminal windows too
  BREW="$(command -v brew)"
  grep -qs "brew shellenv" "$HOME/.zprofile" || echo "eval \"\$($BREW shellenv)\"" >> "$HOME/.zprofile"
fi
command -v brew >/dev/null 2>&1 || fail "Homebrew not found after install"
ok "$(brew --version | head -1)"

step "3/7  cmake and ninja"
for p in cmake ninja; do
  if brew list "$p" >/dev/null 2>&1; then ok "$p installed"; else brew install "$p" || fail "brew install $p failed"; fi
done

step "4/7  Copy the code out of Dropbox to $WORK"
[ -f "$SRC/CMakeLists.txt" ] || fail "Can't find the source at $SRC"
rsync -a --delete --exclude build --exclude install.log "$SRC/" "$WORK/" || fail "copy failed"
ok "code copied"

step "5/7  Build (the first time downloads JUCE and takes a few minutes)"
cd "$WORK"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release || fail "CMake configure failed"
cmake --build build || fail "build failed"
ok "built; plugins copied to ~/Library/Audio/Plug-Ins"

step "6/7  Tests and plugin checks"
ctest --test-dir build --output-on-failure || fail "measuring tests failed"
ok "measuring tests pass"
[ -d "$HOME/Library/Audio/Plug-Ins/VST3/MR-1.vst3" ] && ok "VST3 installed (Live)" || echo "  ! VST3 not found in ~/Library/Audio/Plug-Ins/VST3"
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true   # make macOS notice the new AU
if auval -v aufx Mr1M Sbhr 2>&1 | tail -4 | grep -q "AU VALIDATION SUCCEEDED"; then
  ok "AU passes validation (Logic)"
else
  echo "  ! AU validation didn't pass. Run: auval -v aufx Mr1M Sbhr   and send Claude the output."
fi

step "7/7  Opening the MR-1 simulator in demo mode"
APP="$WORK/build/plugin/MR1_artefacts/Release/Standalone/MR-1.app"
[ -d "$APP" ] || fail "simulator app not found"
open --env MR1_DEMO=1 "$APP" 2>/dev/null || (MR1_DEMO=1 "$APP/Contents/MacOS/MR-1" >/dev/null 2>&1 &)
ok "simulator open. Microphone prompt: you can say no, demo mode doesn't need it"

printf "\n\033[1;32mDone.\033[0m In Live: Settings › Plug-Ins › Use VST3 Plug-In System Folders › Rescan, then put MR-1 last on the Master track.\n"
printf "In Logic: Stereo Out › Audio FX › Audio Units › studiobehr › MR-1.\n"
