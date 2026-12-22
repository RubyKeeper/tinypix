#!/bin/sh
set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"

if [ "$(id -u)" -eq 0 ] && [ -n "${SUDO_USER:-}" ]; then
    TARGET_USER="$SUDO_USER"
    TARGET_GROUP="$(id -gn "$TARGET_USER")"
    TARGET_HOME="$(getent passwd "$TARGET_USER" | cut -d: -f6)"
else
    TARGET_USER=""
    TARGET_GROUP=""
    TARGET_HOME="$HOME"
fi

PREFIX="${PREFIX:-$TARGET_HOME/.local}"
BINDIR="$PREFIX/bin"
DATADIR="$PREFIX/share"
DESKTOPDIR="$DATADIR/applications"
ICONDIR="$DATADIR/icons/hicolor/scalable/apps"

BIN_SRC="$SCRIPT_DIR/tinypix"
if [ ! -x "$BIN_SRC" ]; then
    echo "Ошибка: не найден исполняемый файл $BIN_SRC" >&2
    exit 1
fi

ICON_SRC="$SCRIPT_DIR/data/icons/scalable/apps/org.tinypix.editor.svg"
if [ ! -f "$ICON_SRC" ] && [ -f "$SCRIPT_DIR/org.tinypix.editor.svg" ]; then
    ICON_SRC="$SCRIPT_DIR/org.tinypix.editor.svg"
fi

mkdir -p "$BINDIR" "$DESKTOPDIR" "$ICONDIR"

install -m 0755 "$BIN_SRC" "$BINDIR/tinypix"

if [ -d "$SCRIPT_DIR/lib" ] && ls "$SCRIPT_DIR/lib"/*.so* >/dev/null 2>&1; then
    mkdir -p "$BINDIR/lib"
    cp -a "$SCRIPT_DIR/lib"/*.so* "$BINDIR/lib/"
fi

if [ -d "$SCRIPT_DIR/fonts" ] && find "$SCRIPT_DIR/fonts" -maxdepth 1 -type f \( -iname '*.ttf' -o -iname '*.otf' -o -iname '*.ttc' \) | grep -q .; then
    mkdir -p "$BINDIR/fonts"
    find "$SCRIPT_DIR/fonts" -maxdepth 1 -type f \( -iname '*.ttf' -o -iname '*.otf' -o -iname '*.ttc' \) \
        -exec install -m 0644 {} "$BINDIR/fonts/" \;
fi

if [ -f "$ICON_SRC" ]; then
    install -m 0644 "$ICON_SRC" "$ICONDIR/org.tinypix.editor.svg"
fi

if [ -f "$SCRIPT_DIR/tinypix.desktop" ]; then
    sed "s|^Exec=.*|Exec=\"$BINDIR/tinypix\" %f|" "$SCRIPT_DIR/tinypix.desktop" > "$DESKTOPDIR/tinypix.desktop"
    chmod 0644 "$DESKTOPDIR/tinypix.desktop"
fi

if [ -n "$TARGET_USER" ]; then
    case "$PREFIX" in
        "$TARGET_HOME"*)
            for d in "$TARGET_HOME/.local" "$PREFIX" "$BINDIR" "$DATADIR" "$DESKTOPDIR" \
                     "$DATADIR/icons" "$DATADIR/icons/hicolor" "$DATADIR/icons/hicolor/scalable" "$ICONDIR"; do
                if [ -d "$d" ] && [ "$(stat -c '%u' "$d")" -eq 0 ]; then
                    chown "$TARGET_USER:$TARGET_GROUP" "$d"
                fi
            done
            chown "$TARGET_USER:$TARGET_GROUP" "$BINDIR/tinypix"
            [ -d "$BINDIR/lib" ] && chown -R "$TARGET_USER:$TARGET_GROUP" "$BINDIR/lib"
            [ -d "$BINDIR/fonts" ] && chown -R "$TARGET_USER:$TARGET_GROUP" "$BINDIR/fonts"
            [ -f "$ICONDIR/org.tinypix.editor.svg" ] && chown "$TARGET_USER:$TARGET_GROUP" "$ICONDIR/org.tinypix.editor.svg"
            [ -f "$DESKTOPDIR/tinypix.desktop" ] && chown "$TARGET_USER:$TARGET_GROUP" "$DESKTOPDIR/tinypix.desktop"
            ;;
    esac
fi

if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$DESKTOPDIR" >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t "$DATADIR/icons/hicolor" >/dev/null 2>&1 || true
fi

echo "TinyPix установлен в $BINDIR/tinypix"
