#!/bin/sh
set -e

DIR="$(cd "$(dirname "$0")" && pwd)"
APP_DIR="$HOME/.local/share/applications"
ICON_DIR="$HOME/.local/share/icons/hicolor/scalable/apps"
ICON_SRC="$DIR/data/icons/scalable/apps/org.tinypix.editor.svg"
mkdir -p "$APP_DIR"

# Своя иконка, если она лежит рядом с бинарником; иначе — общая системная
ICON=applications-graphics
if [ -f "$ICON_SRC" ]; then
    mkdir -p "$ICON_DIR"
    cp "$ICON_SRC" "$ICON_DIR/org.tinypix.editor.svg"
    ICON=org.tinypix.editor
    gtk-update-icon-cache -q -t "$HOME/.local/share/icons/hicolor" 2>/dev/null || true
fi

cat > "$APP_DIR/tinypix.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=TinyPix
GenericName=Редактор изображений
Comment=Лёгкий портативный редактор изображений
Exec="$DIR/tinypix" %f
Icon=$ICON
Terminal=false
Categories=Graphics;2DGraphics;RasterGraphics;GTK;
MimeType=image/png;image/jpeg;image/bmp;image/webp;image/gif;
StartupNotify=true
EOF

update-desktop-database "$APP_DIR" 2>/dev/null || true
echo "TinyPix зарегистрирован из $DIR"
