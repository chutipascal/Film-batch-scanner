#!/bin/sh
# Crea el lanzador de visor_v600 (con su icono) en el menú de aplicaciones
# y en el escritorio del usuario. Usa la ruta donde está este script, así
# que hay que volver a ejecutarlo si se mueve la carpeta del proyecto.
set -e

DIR=$(cd "$(dirname "$0")" && pwd)
APPS="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
DESK=$(xdg-user-dir DESKTOP 2>/dev/null || echo "$HOME/Desktop")
NAME=visor_v600.desktop

if [ ! -x "$DIR/visor_v600" ]; then
    echo "Build the application first (make)." >&2
    exit 1
fi

mkdir -p "$APPS"
cat > "$APPS/$NAME" <<EOF
[Desktop Entry]
Type=Application
Name=Visor V600
GenericName=Film Scanner
Comment=Scan negative strips, slides and 120 film with the Epson V600
Exec="$DIR/visor_v600"
Path=$DIR
Icon=$DIR/icons/visor_v600.svg
Terminal=false
Categories=Graphics;Scanning;
StartupWMClass=visor_v600
EOF
chmod +x "$APPS/$NAME"
update-desktop-database "$APPS" 2>/dev/null || true
echo "Menu entry:  $APPS/$NAME"

if [ -d "$DESK" ]; then
    cp "$APPS/$NAME" "$DESK/$NAME"
    chmod +x "$DESK/$NAME"
    # GNOME: marcarlo como de confianza para que se pueda abrir con doble clic
    gio set "$DESK/$NAME" metadata::trusted true 2>/dev/null || true
    echo "Desktop icon: $DESK/$NAME"
fi
