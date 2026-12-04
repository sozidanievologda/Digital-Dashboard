#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${BUILD_DIR:-$root/build-appimage}"
appdir="${APPDIR:-$root/build/appimage/AppDir}"
tools_dir="${TOOLS_DIR:-$root/.linuxdeploy}"
dist_dir="${DIST_DIR:-$root/dist}"
version="${VERSION:-1.0.0}"

[[ "$build_dir" = /* ]] || build_dir="$root/$build_dir"
[[ "$appdir" = /* ]] || appdir="$root/$appdir"
[[ "$tools_dir" = /* ]] || tools_dir="$root/$tools_dir"
[[ "$dist_dir" = /* ]] || dist_dir="$root/$dist_dir"

mkdir -p "$dist_dir" "$tools_dir"

cmake_args=(-S "$root" -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release)
qt_prefix="${CMAKE_PREFIX_PATH:-${QT_ROOT_DIR:-}}"
if [[ -n "$qt_prefix" ]]; then
    cmake_args+=("-DCMAKE_PREFIX_PATH=$qt_prefix")
fi

cmake "${cmake_args[@]}"
cmake --build "$build_dir" --parallel
rm -rf "$appdir"
cmake --install "$build_dir" --prefix "$appdir/usr"

desktop_file="$appdir/usr/share/applications/digital-dashboard.desktop"
icon_file="$appdir/usr/share/icons/hicolor/256x256/apps/digital-dashboard.png"
if [[ ! -f "$desktop_file" || ! -f "$icon_file" ]]; then
    echo "AppDir is missing desktop file or icon" >&2
    exit 1
fi

linuxdeploy="$tools_dir/linuxdeploy-x86_64.AppImage"
plugin="$tools_dir/linuxdeploy-plugin-qt-x86_64.AppImage"
if [[ ! -x "$linuxdeploy" ]]; then
    curl -fL "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage" -o "$linuxdeploy"
    chmod +x "$linuxdeploy"
fi
if [[ ! -x "$plugin" ]]; then
    curl -fL "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage" -o "$plugin"
    chmod +x "$plugin"
fi

if [[ -z "${QMAKE:-}" ]]; then
    if [[ -n "${QT_ROOT_DIR:-}" && -x "$QT_ROOT_DIR/bin/qmake" ]]; then
        export QMAKE="$QT_ROOT_DIR/bin/qmake"
    elif command -v qmake6 >/dev/null 2>&1; then
        export QMAKE="$(command -v qmake6)"
    elif command -v qmake >/dev/null 2>&1; then
        export QMAKE="$(command -v qmake)"
    fi
fi

export APPIMAGE_EXTRACT_AND_RUN=1
export NO_STRIP=1
export QML_SOURCES_PATHS="$root/qml"
export VERSION="$version"
export ARCH="${ARCH:-x86_64}"

cd "$root"
rm -f Digital_Dashboard*.AppImage
"$linuxdeploy" \
    --appdir "$appdir" \
    --plugin qt \
    --desktop-file "$desktop_file" \
    --icon-file "$icon_file" \
    --output appimage

shopt -s nullglob
images=(Digital_Dashboard*.AppImage)
if [[ ${#images[@]} -eq 0 ]]; then
    echo "linuxdeploy did not produce an AppImage" >&2
    exit 1
fi
mv -f "${images[@]}" "$dist_dir/"
echo "AppImage: $dist_dir/${images[0]}"
