#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 2 || $# -gt 3 || ( $# -eq 3 && $3 != --notarize ) ]]; then
    echo 'Usage: bash Packaging/macos/package.sh <Release artefacts> <output dir> [--notarize]' >&2
    exit 2
fi

artefacts=$1
out=$2
mode=${3:-}
work=$(mktemp -d "${TMPDIR:-/tmp}/wawa-package.XXXXXX")
trap 'rm -rf "$work"' EXIT

codesign_cmd=(codesign --force)
productbuild_cmd=(productbuild)
if [[ $mode == --notarize ]]; then
    : "${MACOS_APP_SIGN_IDENTITY:?Developer ID Application certificate required}"
    : "${MACOS_INSTALLER_SIGN_IDENTITY:?Developer ID Installer certificate required}"
    : "${MACOS_NOTARY_PROFILE:?notarytool keychain profile required}"
    codesign_cmd+=(--sign "$MACOS_APP_SIGN_IDENTITY" --options runtime --timestamp)
    productbuild_cmd+=(--sign "$MACOS_INSTALLER_SIGN_IDENTITY")
    notary_credentials=(--keychain-profile "$MACOS_NOTARY_PROFILE")
    if [[ -n ${MACOS_SIGN_KEYCHAIN:-} ]]; then
        codesign_cmd+=(--keychain "$MACOS_SIGN_KEYCHAIN")
        productbuild_cmd+=(--keychain "$MACOS_SIGN_KEYCHAIN")
        notary_credentials+=(--keychain "$MACOS_SIGN_KEYCHAIN")
    fi
else
    codesign_cmd+=(--sign -)
fi

version=$(plutil -extract CFBundleShortVersionString raw -o - "$artefacts/VST3/WAWA PANDA.vst3/Contents/Info.plist")
if [[ ! $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    printf 'Unexpected bundle version: %s\n' "$version" >&2
    exit 1
fi

payload="$work/root"
vst3='Library/Audio/Plug-Ins/VST3/WAWA PANDA.vst3'
au='Library/Audio/Plug-Ins/Components/WAWA PANDA.component'
camera='Applications/WAWA PANDA Camera.app'
camera_artifact="$artefacts/../../WawaPandaCamera_artefacts/Release/WAWA PANDA Camera.app"
entitlements="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/Camera.entitlements"
mkdir -p "$payload/$(dirname "$vst3")" "$payload/$(dirname "$au")" "$payload/Applications"
ditto "$artefacts/VST3/WAWA PANDA.vst3" "$payload/$vst3"
ditto "$artefacts/AU/WAWA PANDA.component" "$payload/$au"
ditto "$camera_artifact" "$payload/$camera"

for relative in "$vst3" "$au" "$camera"; do
    bundle="$payload/$relative"
    plist="$bundle/Contents/Info.plist"
    executable=$(plutil -extract CFBundleExecutable raw -o - "$plist")
    binary="$bundle/Contents/MacOS/$executable"
    runtime="$bundle/Contents/Frameworks/libonnxruntime.dylib"
    if [[ $(plutil -extract CFBundleShortVersionString raw -o - "$plist") != "$version" ]]; then
        printf 'Bundle version mismatch: %s\n' "$relative" >&2
        exit 1
    fi
    plutil -extract NSCameraUsageDescription raw -o - "$plist" >/dev/null
    xcrun lipo "$binary" -verify_arch arm64 x86_64
    xcrun lipo "$runtime" -verify_arch arm64 x86_64

    # 先签内嵌动态库，再签外层插件，避免改动破坏签名封印。
    "${codesign_cmd[@]}" "$runtime"
    if [[ $relative == "$camera" ]]; then
        "${codesign_cmd[@]}" --entitlements "$entitlements" "$bundle"
    else
        "${codesign_cmd[@]}" "$bundle"
    fi
    codesign --verify --deep --strict --verbose=2 "$bundle"
done

component_plist="$work/components.plist"
pkgbuild --analyze --root "$payload" "$component_plist"
count=0
while /usr/libexec/PlistBuddy -c "Print :$count:RootRelativeBundlePath" "$component_plist" >/dev/null 2>&1; do
    # pkgbuild 可能省略默认字段。明确指定安装目录行为和替换方式。
    if ! /usr/libexec/PlistBuddy -c "Set :$count:BundleIsRelocatable false" "$component_plist" 2>/dev/null; then
        /usr/libexec/PlistBuddy -c "Add :$count:BundleIsRelocatable bool false" "$component_plist"
    fi
    if ! /usr/libexec/PlistBuddy -c "Set :$count:BundleOverwriteAction upgrade" "$component_plist" 2>/dev/null; then
        /usr/libexec/PlistBuddy -c "Add :$count:BundleOverwriteAction string upgrade" "$component_plist"
    fi
    count=$((count + 1))
done
if [[ $count -ne 3 ]]; then
    printf 'Expected three bundles in pkgbuild analysis, found %s\n' "$count" >&2
    exit 1
fi

component="$work/WawaPanda.component.pkg"
pkgbuild --root "$payload" --component-plist "$component_plist" --install-location / \
    --identifier com.wawapanda.audio.wah.installer --version "$version" "$component"

prefix="WAWA-PANDA-$version-macOS-Universal"
if [[ $mode == --notarize ]]; then
    files=("$prefix.pkg")
else
    files=("$prefix-Test.pkg" "$prefix-VST3-Test.zip" "$prefix-AU-Test.zip" "$prefix-Camera-Test.zip")
    ditto -c -k --sequesterRsrc --keepParent "$payload/$vst3" "$work/${files[1]}"
    ditto -c -k --sequesterRsrc --keepParent "$payload/$au" "$work/${files[2]}"
    ditto -c -k --sequesterRsrc --keepParent "$payload/$camera" "$work/${files[3]}"
fi

installer="$work/${files[0]}"
"${productbuild_cmd[@]}" --package "$component" "$installer"

if [[ $mode == --notarize ]]; then
    # Apple 返回 Accepted 后才钉票并输出可分发的安装包。
    response="$work/notary-result.json"
    result=0
    xcrun notarytool submit "$installer" "${notary_credentials[@]}" --wait --timeout 20m \
        --output-format json > "$response" || result=$?
    cat "$response"
    status=$(plutil -extract status raw -o - "$response" 2>/dev/null || true)
    if [[ $result -ne 0 || $status != Accepted ]]; then
        if id=$(plutil -extract id raw -o - "$response" 2>/dev/null); then
            xcrun notarytool log "$id" "${notary_credentials[@]}" >&2 || true
        fi
        exit 1
    fi
    xcrun stapler staple "$installer"
    xcrun stapler validate "$installer"
    pkgutil --check-signature "$installer"
fi

mkdir -p "$out"
( cd "$work" && shasum -a 256 "${files[@]}" ) > "$work/SHA256SUMS-macOS.txt"
for file in "${files[@]}" SHA256SUMS-macOS.txt; do
    mv -f "$work/$file" "$out/$file"
done
