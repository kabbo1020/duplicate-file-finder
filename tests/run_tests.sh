#!/usr/bin/env bash
# Tests for duplicate-file-finder. Builds the tool, then checks its output
# against a temporary folder tree. Exits non-zero on the first failure.
set -u
cd "$(dirname "$0")/.."

BIN="$(mktemp -d)/duplicate-file-finder"
g++ -std=c++17 -O2 -Wall -Wextra -o "$BIN" src/main.cpp || { echo "FAIL: build"; exit 1; }

DATA="$(mktemp -d)"
trap 'rm -rf "$DATA" "$(dirname "$BIN")"' EXIT
mkdir -p "$DATA/photos" "$DATA/backup"
printf 'same photo bytes' > "$DATA/photos/a.jpg"
printf 'same photo bytes' > "$DATA/backup/a-copy.jpg"
printf 'same photo bytes' > "$DATA/a-third.jpg"
printf 'unique content here' > "$DATA/photos/b.jpg"
printf 'same size diff!' > "$DATA/x.bin"   # 15 bytes
printf 'same size diff?' > "$DATA/y.bin"   # 15 bytes, different content
: > "$DATA/empty1"
: > "$DATA/empty2"

fail=0
check() { # check <name> <expected-substring> <actual>
  if printf '%s' "$3" | grep -qF "$2"; then
    echo "ok - $1"
  else
    echo "FAIL - $1 (expected to contain: $2)"
    echo "$3"
    fail=1
  fi
}

out="$("$BIN" "$DATA")"
check "finds the 3-copy group" "3 copies" "$out"
check "reports wasted bytes" "32 bytes wasted" "$out"
check "same-size different files are not duplicates" "1 group(s)" "$out"
check "empty files ignored by default" "Scanned 6 file(s)" "$out"

out="$("$BIN" "$DATA" --min-size 0)"
check "min-size 0 includes empty files" "2 group(s)" "$out"

out="$("$BIN" "$DATA" --json)"
check "json group count" '"duplicateGroups": 1' "$out"
check "json wasted bytes" '"wastedBytes": 32' "$out"

out="$("$BIN" "$DATA/photos")"
check "no duplicates in clean folder" "No duplicate files found." "$out"

"$BIN" "$DATA/does-not-exist" 2>/dev/null
[ $? -eq 2 ] && echo "ok - missing folder exits 2" || { echo "FAIL - missing folder exit code"; fail=1; }

"$BIN" --help | grep -q "Usage:" && echo "ok - help" || { echo "FAIL - help"; fail=1; }

[ "$fail" -eq 0 ] && echo "All tests passed." || echo "Some tests FAILED."
exit "$fail"
