#!/bin/sh
# Only downloads/extracts build dependencies into the supplied directory.
set -eu
repo=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
mkdir -p "${1:?usage: prepare-windows.sh BUILD_DEPS_DIRECTORY}"
cd "$1"
fetch() {
    name=$1
    url=$2
    if [ ! -f "$name" ]; then
        curl --fail --location --retry 3 --proto '=https' --proto-redir '=https' "$url" -o "$name"
    fi
}
fetch pidgin.tar.bz2 https://sourceforge.net/projects/pidgin/files/Pidgin/2.14.1/pidgin-2.14.1.tar.bz2/download
fetch pidgin-win32bin.zip https://sourceforge.net/projects/pidgin/files/Pidgin/2.14.1/pidgin-2.14.1-win32-bin.zip/download
fetch glib-dev.zip https://download.gnome.org/binaries/win32/glib/2.28/glib-dev_2.28.8-1_win32.zip
fetch gettext-runtime.zip https://download.gnome.org/binaries/win32/dependencies/gettext-runtime-dev_0.18.1.1-2_win32.zip
fetch zlib-dev.zip https://download.gnome.org/binaries/win32/dependencies/zlib-dev_1.2.5-2_win32.zip
sha256sum --check "$repo/ci/windows-deps.sha256"
tar -xf pidgin.tar.bz2
unzip -q -o pidgin-win32bin.zip
cp pidgin-2.14.1-win32bin/libpurple.dll pidgin-2.14.1/libpurple/
mkdir -p glib
unzip -q -o glib-dev.zip -d glib
unzip -q -o gettext-runtime.zip -d glib
unzip -q -o zlib-dev.zip -d glib
