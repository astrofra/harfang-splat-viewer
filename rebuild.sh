#!/bin/bash
# Build the viewer from scratch using the already installed HARFANG packages.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
app="HARFANG Splat Viewer.app"
gpu="${VIEWER_GPU_TESTS:-ON}"
full=OFF

while [[ $# -gt 0 ]]; do
    case "$1" in
    --help|-h)
        echo "Usage: ./rebuild.sh [--full] [--no-gpu]"
        echo "Build Release, run CTest and install dist/dev/$app."
        echo "Use --full to include OpenSplat with Metal on Apple Silicon."
        echo "Set HG_DIST to override ../install. Use --no-gpu without a graphical session."
        exit 0 ;;
    --no-gpu) gpu=OFF ;;
    --full) full=ON ;;
    *) echo "Unknown argument. See ./rebuild.sh --help." >&2; exit 2 ;;
    esac
    shift
done
[[ "$(uname -s)" == Darwin ]] || { echo "This script requires macOS." >&2; exit 1; }
for tool in cmake ninja ctest; do
    command -v "$tool" >/dev/null || { echo "Missing required tool: $tool" >&2; exit 1; }
done

# Isolate the asset compiler cache and bundle from all earlier builds.
mkdir -p "$root/build" "$root/dist/dev"
work="$(mktemp -d "$root/build/rebuild.XXXXXX")"
target="$root/dist/dev/$app"
cleanup() {
    local status=$?
    if [[ $status == 0 ]]; then
        cmake -E rm -r "$work"
    else
        if [[ -d "$work/previous.app" && ! -e "$target" ]]; then
            mv "$work/previous.app" "$target"
        fi
        echo "Build failed. Working directory: $work" >&2
    fi
}
trap cleanup EXIT

options=("-DVIEWER_BUNDLE_OPENSPLAT=$full")
if [[ "$full" == ON ]]; then
    options+=("-DVIEWER_OPENSPLAT_DOWNLOAD_DIR=${VIEWER_OPENSPLAT_DOWNLOAD_DIR:-$root/build/downloads}"
        "-DVIEWER_OPENSPLAT_SOURCE_DIR=${VIEWER_OPENSPLAT_SOURCE_DIR:-}"
        "-DVIEWER_OPENSPLAT_JOBS=${VIEWER_OPENSPLAT_JOBS:-3}")
fi
cmake -S "$root" -B "$work" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    "${options[@]}" \
    -DBUILD_TESTING=ON -DVIEWER_GPU_TESTS="$gpu" \
    -DHG_DIST="${HG_DIST:-$root/../install}" \
    -DHG_CPPSDK_PATH="${HG_CPPSDK_PATH:-}" \
    -DHG_CORE_PACKAGE_PATH="${HG_CORE_PACKAGE_PATH:-}" \
    -DHG_ASSETC_PATH="${HG_ASSETC_PATH:-}"
cmake --build "$work" --parallel
ctest --test-dir "$work" --output-on-failure
cmake --install "$work" --prefix "$work/install" --config Release --component viewer

# Only replace the development app after a successful install.
if [[ -e "$target" ]]; then mv "$target" "$work/previous.app"; fi
mv "$work/install/$app" "$target"
printf '\nReady: %s\n' "$target"
