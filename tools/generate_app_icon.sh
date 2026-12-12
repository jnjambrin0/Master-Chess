#!/usr/bin/env bash
# Regenerates the macOS app icon assets from the raster master.
#
# Input  : gui/resources/app/icon-1024.png (canonical 1024x1024 RGBA master: macOS icon grid,
#          824 px rounded tile with 100 px transparent margin; Qt also loads it at runtime)
# Outputs:
#   gui/resources/macos/AppIcon.icns  (multi-resolution Apple icon bundle)
#   gui/resources/app/icon-512.png    (convenience raster for the README banner)
#   docs/assets/readme/icon-512.png   (README copy)
#
# Stock macOS tooling only: sips, iconutil.

set -euo pipefail

repo_root="$(cd "$(dirname "$0")/.." && pwd)"
master_png="${repo_root}/gui/resources/app/icon-1024.png"
app_dir="${repo_root}/gui/resources/app"
out_dir="${repo_root}/gui/resources/macos"
readme_dir="${repo_root}/docs/assets/readme"
iconset_dir="$(mktemp -d -t lce-iconset.XXXXXX)/AppIcon.iconset"
trap 'rm -rf "$(dirname "${iconset_dir}")"' EXIT

if [[ ! -f "${master_png}" ]]; then
    echo "error: master PNG not found at ${master_png}" >&2
    exit 1
fi

read -r width height < <(sips -g pixelWidth -g pixelHeight "${master_png}" |
    awk '/pixelWidth/ {w=$2} /pixelHeight/ {h=$2} END {print w, h}')
if [[ "${width}" != "1024" || "${height}" != "1024" ]]; then
    echo "error: master must be 1024x1024 (got ${width}x${height})" >&2
    exit 1
fi

mkdir -p "${iconset_dir}" "${out_dir}" "${app_dir}" "${readme_dir}"

# iconset naming follows Apple convention: <size>x<size>[@2x].png with declared sizes.
emit() {
    local pixels="$1"
    local target="$2"
    sips -s format png -z "${pixels}" "${pixels}" "${master_png}" \
        --out "${iconset_dir}/${target}" >/dev/null
}

emit 16   icon_16x16.png
emit 32   icon_16x16@2x.png
emit 32   icon_32x32.png
emit 64   icon_32x32@2x.png
emit 128  icon_128x128.png
emit 256  icon_128x128@2x.png
emit 256  icon_256x256.png
emit 512  icon_256x256@2x.png
emit 512  icon_512x512.png
cp "${master_png}" "${iconset_dir}/icon_512x512@2x.png"

iconutil -c icns "${iconset_dir}" -o "${out_dir}/AppIcon.icns"

# Convenience raster consumed by the README banner (Qt itself loads the 1024 master).
sips -s format png -z 512 512 "${master_png}" --out "${app_dir}/icon-512.png" >/dev/null
cp "${app_dir}/icon-512.png" "${readme_dir}/icon-512.png"

echo "Generated:"
echo "  $(shasum -a 256 "${out_dir}/AppIcon.icns" | awk '{print $1}')  AppIcon.icns"
echo "  $(shasum -a 256 "${app_dir}/icon-512.png" | awk '{print $1}')  icon-512.png"
