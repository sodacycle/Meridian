#!/usr/bin/env bash
# ─────────────────────────────────────────────────────────────────────────────
# build-universal-appimage.sh — Build one AppImage for all Linux distributions
# Usage:  ./build-universal-appimage.sh [--skip-build | --test]
#
# An AppImage only starts on systems at least as new as the one it was built on.
# This script therefore builds inside AlmaLinux 8 (glibc 2.28, any 64-bit Intel or
# AMD processor) with the Qt that qt.io publishes. It needs no administrator rights
# and installs nothing on this computer: everything stays in tools/universal/.
# The first run downloads about 600 MB.
#
# --test also builds and runs the tests inside AlmaLinux 8.
# Needs: curl, tar, xz, bsdtar (libarchive) and unshare (util-linux 2.38 or newer).
# ─────────────────────────────────────────────────────────────────────────────
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
HOME_DIR="$SCRIPT_DIR/tools/universal"
BASE="$HOME_DIR/base"
QT="$HOME_DIR/qt"
DL="$HOME_DIR/dl"

QT_FOLDER="qt6_683"
QT_ID="qt.qt6.683"
QT_BUILD="6.8.3-0-202503201345"
QT_SUFFIX="Linux-RHEL_8_10-GCC-Linux-RHEL_8_10-X86_64.7z"
QT_URL="https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/$QT_FOLDER/$QT_FOLDER"
BASE_URL="https://images.linuxcontainers.org/images/almalinux/8/amd64/default"

info() { echo -e "\e[1;34m==> $*\e[0m"; }
die()  { echo -e "\e[1;31mERROR: $*\e[0m" >&2; exit 1; }

[[ "$(uname -m)" == "x86_64" ]] || die "This script only makes the x86_64 AppImage."
for tool in curl tar xz bsdtar unshare sha256sum; do
    command -v "$tool" &>/dev/null || die "$tool is needed."
done
OWN_ROOT=(unshare --user --map-auto --map-root-user)
"${OWN_ROOT[@]}" true 2>/dev/null || die "User namespaces with /etc/subuid and /etc/subgid entries are needed."

in_base() {
    ROOT="$BASE" PROJECT="$SCRIPT_DIR" QT="$QT" \
    "${OWN_ROOT[@]}" --mount --pid --fork --kill-child bash -c '
        set -e
        mount --rbind /dev "$ROOT/dev"
        mount -t proc proc "$ROOT/proc"
        mount -t tmpfs tmpfs "$ROOT/tmp"
        rm -f "$ROOT/etc/resolv.conf"
        cat /etc/resolv.conf > "$ROOT/etc/resolv.conf"
        mkdir -p "$ROOT/project" "$ROOT/opt/qt"
        mount --bind "$PROJECT" "$ROOT/project"
        mount --bind "$QT" "$ROOT/opt/qt"
        exec chroot "$ROOT" /usr/bin/env -i HOME=/root LANG=C.UTF-8 PATH=/usr/bin:/bin:/usr/sbin:/sbin bash -c "$1"
    ' _ "$1"
}

mkdir -p "$DL"

if [[ ! -f "$HOME_DIR/qt.ready" ]]; then
    info "Getting Qt..."
    rm -rf "$QT"; mkdir -p "$QT/lib"
    get_qt() {
        local package="$1" file="$2" sum
        [[ -f "$DL/$file" ]] || curl -fsSL -o "$DL/$file" "$QT_URL/$package/$file"
        sum="$(curl -fsSL "$QT_URL/$package/$file.sha256" | grep -oE '^[0-9a-f]{64}')"
        echo "$sum  $DL/$file" | sha256sum -c --quiet - || die "$file is damaged. Delete it and try again."
    }
    for module in qtbase qtdeclarative qtsvg qttools qttranslations; do
        get_qt "$QT_ID.linux_gcc_64" "$QT_BUILD$module-$QT_SUFFIX"
        bsdtar -xf "$DL/$QT_BUILD$module-$QT_SUFFIX" -C "$QT"
    done
    get_qt "$QT_ID.addons.qtpositioning.linux_gcc_64" "${QT_BUILD}qtpositioning-$QT_SUFFIX"
    bsdtar -xf "$DL/${QT_BUILD}qtpositioning-$QT_SUFFIX" -C "$QT"
    get_qt "$QT_ID.linux_gcc_64" "${QT_BUILD}icu-linux-Rhel8.6-x86_64.7z"
    bsdtar -xf "$DL/${QT_BUILD}icu-linux-Rhel8.6-x86_64.7z" -C "$QT/lib"
    # linuxdeploy-plugin-qt stops at plugins for databases and devices that are not installed
    find "$QT/plugins/sqldrivers" -name '*.so' ! -name libqsqlite.so -delete
    find "$QT/lib/cmake/Qt6Sql" -name 'Qt6Q*DriverPlugin*' ! -name 'Qt6QSQLite*' -delete
    rm -f "$QT/plugins/position/libqtposition_nmea.so" "$QT"/lib/cmake/Qt6Positioning/*[Nn]mea*
    touch "$HOME_DIR/qt.ready"
fi

if [[ ! -f "$HOME_DIR/base.ready" ]]; then
    info "Getting AlmaLinux 8..."
    if [[ ! -f "$DL/rootfs.tar.xz" ]]; then
        BUILD="$(curl -fsSL "$BASE_URL/" | grep -oE '20[0-9]{6}_[0-9:%A]+' | sort -u | tail -1)"
        curl -fsSL -o "$DL/SHA256SUMS" "$BASE_URL/$BUILD/SHA256SUMS"
        curl -fsSL -o "$DL/rootfs.tar.xz" "$BASE_URL/$BUILD/rootfs.tar.xz"
    fi
    (cd "$DL" && grep 'rootfs.tar.xz$' SHA256SUMS | sha256sum -c --quiet -) || die "rootfs.tar.xz is damaged. Delete it and try again."
    [[ -d "$BASE" ]] && "${OWN_ROOT[@]}" rm -rf "$BASE"
    mkdir -p "$BASE"
    "${OWN_ROOT[@]}" tar -xJf "$DL/rootfs.tar.xz" -C "$BASE" --numeric-owner --exclude='./dev/*'
    info "Installing the compiler inside it..."
    in_base '
        dnf -y -q install epel-release dnf-plugins-core &&
        dnf config-manager --set-enabled powertools &&
        dnf -y -q install gcc-toolset-13-gcc-c++ cmake make file which findutils binutils \
            mesa-libGL-devel mesa-libEGL-devel libxkbcommon-devel libxkbcommon-x11-devel \
            fontconfig freetype dbus-libs glib2 krb5-libs libxcb xcb-util xcb-util-cursor xcb-util-image \
            xcb-util-keysyms xcb-util-renderutil xcb-util-wm libSM libICE libX11-xcb libdrm \
            gtk3 openssl3-libs'
    touch "$HOME_DIR/base.ready"
fi

SETUP='source /opt/rh/gcc-toolset-13/enable
export PATH="/opt/qt/bin:$PATH" CMAKE_PREFIX_PATH=/opt/qt LD_LIBRARY_PATH="/opt/qt/lib:$LD_LIBRARY_PATH"
export MERIDIAN_BUILD_DIR=/project/build-universal MERIDIAN_LABEL=
cd /project'

if [[ "${1:-}" == "--test" ]]; then
    info "Testing inside AlmaLinux 8..."
    in_base "$SETUP
        cmake -S . -B build-universal-tests -DCMAKE_BUILD_TYPE=Release -DMERIDIAN_BUILD_TESTS=ON &&
        cmake --build build-universal-tests --parallel \$(nproc) &&
        QT_QPA_PLATFORM=offscreen ctest --test-dir build-universal-tests --output-on-failure --parallel 3 --timeout 300"
else
    info "Building inside AlmaLinux 8..."
    in_base "$SETUP
        ./build-appimage.sh ${1:-}"
fi
