#!/bin/sh
# Called by "pg update" (the UPDATE button). Downloads the prebuilt GoldenEye port named in ./package into ~/goldeneye
# (another folder: PG_GE_DIR), checks it against the sha256 pinned there, and unpacks the program and the prepare-assets
# tool. It never touches data/ (your ROM and the files made from it), resolution or args. 64-bit OS only.
# Test switch: PG_GE_PACKAGE_FILE=<a local tarball> skips the download.
set -eu
here=$(dirname "$0")
dir=${PG_GE_DIR:-$HOME/goldeneye}
val() { sed -n "s/^$1 *= *//p" "$here/package" | head -n 1; }
ver=$(val version); url=$(val url); sum=$(val sha256)
case $(uname -m) in aarch64|arm64) ;; *) echo "goldeneye: needs the 64-bit Raspberry Pi OS, skipped"; exit 0;; esac
mkdir -p "$dir/data"
if [ -f "$dir/ge007.aarch64" ] && [ "$(cat "$dir/.package" 2>/dev/null)" = "$sum" ]; then echo "goldeneye: up to date ($ver)"; exit 0; fi
tmp=$dir/.download; rm -rf "$tmp"; mkdir -p "$tmp"
trap 'rm -rf "$tmp"' EXIT
if [ -n "${PG_GE_PACKAGE_FILE:-}" ]; then cp "$PG_GE_PACKAGE_FILE" "$tmp/p.tar.gz"
elif command -v curl >/dev/null 2>&1; then curl -fsSL --retry 3 -o "$tmp/p.tar.gz" "$url"
else wget -q -O "$tmp/p.tar.gz" "$url"; fi
got=$(sha256sum "$tmp/p.tar.gz" | cut -d' ' -f1)
[ "$got" = "$sum" ] || { echo "goldeneye: the download does not match the expected file, not installed"; exit 1; }
tar -xzf "$tmp/p.tar.gz" -C "$tmp"
[ -f "$tmp/goldeneye/ge007.aarch64" ] || { echo "goldeneye: the download is incomplete"; exit 1; }
chmod +x "$tmp/goldeneye/ge007.aarch64"
rm -rf "$dir/prepare-assets"
mv "$tmp/goldeneye/prepare-assets" "$dir/prepare-assets"
mv -f "$tmp/goldeneye/ge007.aarch64" "$dir/ge007.aarch64"
for f in NOTICE.md build-info.txt; do [ -f "$tmp/goldeneye/$f" ] && mv -f "$tmp/goldeneye/$f" "$dir/$f"; done
# files made from the ROM by an older build are made again on the next start
rm -f "$dir/data/.prepared"
echo "$sum" > "$dir/.package"
echo "goldeneye: installed $ver"
[ -f "$dir/data/ge007.ntsc-final.z64" ] || echo "goldeneye: now copy your ROM to $dir/data/ge007.ntsc-final.z64"
