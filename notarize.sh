#!/bin/bash
# Sign a temporary working copy of the development build and publish only verified releases.
set -euo pipefail
export LC_ALL=C

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
name="HARFANG Splat Viewer"
bundle="$name.app"
dist="$root/dist"
jobs="$root/build/notarization"
profile="${NOTARY_PROFILE:-martian-melodies-notary}"
identity="${IDENTITY:-}"
check=0
id=""

die() { echo "Error: $*" >&2; exit 1; }

case "${1:-}" in
    --help|-h)
        cat <<'HELP'
Usage: ./notarize.sh [--check | --resume SUBMISSION_ID]

Sign the app built by ./rebuild.sh, submit it to Apple, staple the ticket,
verify the extracted ZIP and publish the app, ZIP and SHA-256 file in dist/.

  --check       Check Apple credentials and test signing, packaging and launch
                on a temporary copy without submitting or publishing anything.
  --resume ID   Finish a previous submission using its original signed copy.

Set NOTARY_PROFILE to select a notarytool Keychain profile, IDENTITY to select
a full Developer ID Application name, or VIEWER_GPU_TESTS=OFF for headless use.
HELP
        exit 0 ;;
    --check) check=1; shift ;;
    --resume)
        [[ ${2:-} =~ ^[0-9a-fA-F-]{36}$ ]] || die "Expected an Apple submission ID."
        id="$2"; shift 2 ;;
esac
[[ $# == 0 ]] || die "Unknown argument. See ./notarize.sh --help."
[[ "$(uname -s)" == Darwin ]] || die "This script requires macOS."
for tool in notarytool stapler; do
    xcrun --find "$tool" >/dev/null || die "Install Xcode and select its developer tools."
done

if [[ -z "$id" ]]; then
    source_app="$dist/dev/$bundle"
    [[ -d "$source_app" ]] || die "Missing $source_app. Run ./rebuild.sh first."
    identities="$(security find-identity -v -p codesigning | awk -F '"' '$2 ~ /^Developer ID Application: / {print $2}')"
    [[ -n "$identities" ]] || die "No valid Developer ID Application certificate in the Keychain."
    if [[ -z "$identity" ]]; then
        [[ "$identities" != *$'\n'* ]] || die "Multiple signing identities. Set IDENTITY to the full certificate name."
        identity="$identities"
    fi
    grep -Fxq -- "$identity" <<<"$identities" || die "IDENTITY must match a valid Developer ID Application certificate."
    echo "Checking Keychain profile $profile..."
    xcrun notarytool history --keychain-profile "$profile" --output-format json >/dev/null ||
        die "Check NOTARY_PROFILE or run xcrun notarytool store-credentials \"$profile\"."
    mkdir -p "$jobs"
    work="$(mktemp -d "$jobs/job.XXXXXX")"
    mkdir "$work/stage"
    ditto --norsrc --noextattr "$source_app" "$work/stage/$bundle"
else
    work="$jobs/$id"
    [[ -f "$work/submission.json" ]] || die "No saved submission in $work."
    [[ "$(plutil -extract id raw "$work/submission.json")" == "$id" ]] || die "Submission ID mismatch."
fi

cd "$work"
app="stage/$bundle"
contents="$app/Contents"
plist="$contents/Info.plist"
[[ "$(plutil -extract CFBundleIdentifier raw "$plist")" == io.github.astrofra.harfang-splat-viewer ]] ||
    die "Unexpected app identifier."
version="$(plutil -extract CFBundleShortVersionString raw "$plist")"
[[ "$version" =~ ^[0-9]+[.][0-9]+[.][0-9]+$ ]] || die "Invalid app version."
binary="$contents/MacOS/$name"
helper="$contents/Helpers/gauss_simplify"
trainer="$contents/Helpers/OpenSplat.app"
[[ -x "$binary" ]] || die "Missing viewer executable."
arch="$(lipo -archs "$binary")"
case "$arch" in
    arm64|x86_64) ;;
    "arm64 x86_64"|"x86_64 arm64") arch=universal ;;
    *) die "Unexpected architecture: $arch" ;;
esac
stem="harfang-splat-viewer-$version-macos-$arch"
zip="$stem.zip"
echo "Preparing $stem in $work"

if [[ -z "$id" ]]; then
    [[ -x "$helper" && -f "$contents/Helpers/libomp.dylib" ]] || die "Incomplete app. Run ./rebuild.sh."
    timestamp=--timestamp
    if (( check )); then timestamp=--timestamp=none; fi
    # Sign dependencies first. The bundle signature covers its main executable.
    if [[ -d "$trainer" ]]; then
        [[ -x "$trainer/Contents/MacOS/opensplat" && -s "$trainer/Contents/Resources/default.metallib" ]] ||
            die "Incomplete OpenSplat helper. Run ./rebuild.sh --full."
        for item in "$trainer"/Contents/Frameworks/*.dylib "$trainer"; do
            codesign --force "$timestamp" --options runtime --sign "$identity" "$item"
        done
        codesign --verify --deep --strict "$trainer"
    fi
    for item in "$contents"/Frameworks/*.dylib "$contents"/Helpers/*.dylib "$helper" "$app"; do
        codesign --force "$timestamp" --options runtime --sign "$identity" "$item"
    done
    codesign --verify --deep --strict --verbose=2 "$app"
    if (( ! check )); then
        ditto -c -k --sequesterRsrc --keepParent "$app" "$stem-upload.zip"
        xcrun notarytool submit "$stem-upload.zip" --keychain-profile "$profile" --output-format json >submission.json
        id="$(plutil -extract id raw submission.json)"
        [[ "$id" =~ ^[0-9a-fA-F-]{36}$ ]] || die "Invalid submission ID. See $work/submission.json."
        [[ ! -e "$jobs/$id" ]] || die "Submission directory already exists: $jobs/$id"
        mv "$work" "$jobs/$id"
        work="$jobs/$id"
        cd "$work"
    fi
fi

if (( ! check )); then
    echo "Apple submission $id. To resume, run ./notarize.sh --resume $id"
    codesign --verify --deep --strict "$app"
    # Query the final status even if wait times out or reports a rejection.
    xcrun notarytool wait "$id" --keychain-profile "$profile" --timeout 15m || true
    xcrun notarytool info "$id" --keychain-profile "$profile" --output-format json >status.json
    status="$(plutil -extract status raw status.json)"
    [[ "$status" != "In Progress" ]] || die "Still processing. Run ./notarize.sh --resume $id later."
    xcrun notarytool log "$id" --keychain-profile "$profile" >notary-log.json
    [[ "$status" == Accepted ]] || die "Apple returned $status. See $work/notary-log.json."
    xcrun stapler staple "$app"
    xcrun stapler validate "$app"
fi

# Rebuild the ZIP after stapling, then test the copy customers will extract.
out="$(mktemp -d "$work/export.XXXXXX")"
ditto -c -k --sequesterRsrc --keepParent "$app" "$out/$zip"
cd "$out"
shasum -a 256 "$zip" >"$zip.sha256"
ditto -x -k "$zip" .
codesign --verify --deep --strict "$bundle"
if [[ -d "$bundle/Contents/Helpers/OpenSplat.app" ]]; then
    env -u VIEWER_OPENSPLAT "./$bundle/Contents/MacOS/$name" --check-bundled-trainer
fi
if (( ! check )); then
    xcrun stapler validate "$bundle"
    spctl --assess --type execute --verbose=4 "$bundle"
    if command -v syspolicy_check >/dev/null; then syspolicy_check distribution "$bundle"; fi
fi
if [[ "${VIEWER_GPU_TESTS:-ON}" == OFF ]]; then
    "./$bundle/Contents/MacOS/$name" --help
else
    "./$bundle/Contents/MacOS/$name" --smoke-reduce
fi
if (( check )); then
    cd "$root"
    rm -r "$work"
    echo "Checks passed. No submission or release was created."
    exit 0
fi

# Keep any displaced release artifacts with this submission for recovery.
mkdir -p "$dist"
previous="$(mktemp -d "$work/previous.XXXXXX")"
artifacts=("$bundle" "$zip" "$zip.sha256")
restore_previous() {
    local file
    for file in "${artifacts[@]}"; do
        if [[ ! -e "$out/$file" && -e "$dist/$file" ]]; then mv "$dist/$file" "$out/$file"; fi
        if [[ -e "$previous/$file" ]]; then mv "$previous/$file" "$dist/$file"; fi
    done
}
trap restore_previous EXIT
for file in "${artifacts[@]}"; do
    if [[ -e "$dist/$file" ]]; then mv "$dist/$file" "$previous/$file"; fi
    mv "$file" "$dist/$file"
done
cd "$dist"
shasum -a 256 -c "$zip.sha256"
trap - EXIT
printf '\nNotarized app: %s\nRelease: %s\nNotary log: %s\n' "$dist/$bundle" "$dist/$zip" "$work/notary-log.json"
