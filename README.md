# duplicate-file-finder

Find identical files hiding in a folder tree — the same photo saved three
times, the same PDF in Downloads and Documents — and see how much space the
extra copies waste.

It is **read-only**: it never deletes or changes anything. You review the
list and decide what to remove.

## How it works

1. Scans the folder recursively (symlinks are skipped).
2. Groups files by size, so most files are never even opened.
3. Hashes same-size files, then compares the remaining candidates
   **byte for byte** — so every reported duplicate is an exact copy,
   never a false match.

## Build

Needs a C++17 compiler (g++ or clang++):

```bash
g++ -std=c++17 -O2 -o duplicate-file-finder src/main.cpp
# or simply:
make
```

## Usage

```bash
./duplicate-file-finder ~/Pictures
./duplicate-file-finder ~/Downloads --min-size 1048576   # only files >= 1 MB
./duplicate-file-finder ~/Documents --json               # machine-readable report
```

Example output:

```
Scanned 6 file(s).

3 copies, 16 bytes each (32 bytes wasted):
  /home/you/data/a-third.jpg
  /home/you/data/backup/a-copy.jpg
  /home/you/data/photos/a.jpg

Total: 1 group(s), 2 extra copy/copies, 32 bytes wasted.
Nothing was deleted. Review the list and remove copies yourself.
```

Groups are sorted by wasted space, biggest first, so the copies worth
deleting are at the top. Empty files are ignored unless you pass
`--min-size 0`.

## Tests

```bash
bash tests/run_tests.sh
```

## License

MIT — see [LICENSE](LICENSE).
