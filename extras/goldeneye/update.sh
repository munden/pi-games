#!/bin/sh
# Called by "pg update" (the UPDATE button). Unpacks the prebuilt GoldenEye port named in ./package (it arrives with
# the repository, so nothing else is downloaded) into ~/goldeneye (another folder: PG_GE_DIR) after checking it against
# the sha256 pinned there: the program and the prepare-assets tool. It never touches data/ (your ROM and the files made from it), resolution or args. 64-bit OS only.
# Test switch: PG_GE_PACKAGE_FILE=<another tarball>.
set -eu
here=$(dirname "$0")
dir=${PG_GE_DIR:-$HOME/goldeneye}
val() { sed -n "s/^$1 *= *//p" "$here/package" | head -n 1; }
ver=$(val version); file=$(val file); sum=$(val sha256)
case $(uname -m) in aarch64|arm64) ;; *) echo "goldeneye: needs the 64-bit Raspberry Pi OS, skipped"; exit 0;; esac
mkdir -p "$dir/data"
if [ -f "$dir/ge007.aarch64" ] && [ "$(cat "$dir/.package" 2>/dev/null)" = "$sum" ]; then echo "goldeneye: up to date ($ver)"; exit 0; fi
tmp=$dir/.download; rm -rf "$tmp"; mkdir -p "$tmp"
trap 'rm -rf "$tmp"' EXIT
cp "${PG_GE_PACKAGE_FILE:-$here/$file}" "$tmp/p.tar.gz"
got=$(sha256sum "$tmp/p.tar.gz" | cut -d' ' -f1)
[ "$got" = "$sum" ] || { echo "goldeneye: the package does not match the expected file, not installed"; exit 1; }
tar -xzf "$tmp/p.tar.gz" -C "$tmp"
[ -f "$tmp/goldeneye/ge007.aarch64" ] || { echo "goldeneye: the package is incomplete"; exit 1; }
chmod +x "$tmp/goldeneye/ge007.aarch64"
toolsum() { [ -d "$1" ] && (cd "$1" && find . -type f ! -name '*.pyc' | LC_ALL=C sort | xargs sha256sum | sha256sum) || echo none; }
old_tool=$(toolsum "$dir/prepare-assets"); new_tool=$(toolsum "$tmp/goldeneye/prepare-assets")
rm -rf "$dir/prepare-assets"
mv "$tmp/goldeneye/prepare-assets" "$dir/prepare-assets"
mv -f "$tmp/goldeneye/ge007.aarch64" "$dir/ge007.aarch64"
for f in NOTICE.md build-info.txt; do [ -f "$tmp/goldeneye/$f" ] && mv -f "$tmp/goldeneye/$f" "$dir/$f"; done
# files made from the ROM by an older prepare-assets tool are made again on the next start
[ "$old_tool" = "$new_tool" ] || rm -f "$dir/data/.prepared"
echo "$sum" > "$dir/.package"
echo "goldeneye: installed $ver"
[ -f "$dir/data/ge007.ntsc-final.z64" ] || echo "goldeneye: now copy your ROM to $dir/data/ge007.ntsc-final.z64"
