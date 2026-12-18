#!/bin/sh
# Instalación de GuppyV en la Kobra 3 (Debian del pendrive):
#   curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/kobra3/install.sh | sh
set -e
REPO=jayo38/GuppyV
RAW=https://raw.githubusercontent.com/$REPO/guppyv
REL=https://github.com/$REPO/releases/latest/download
D=/root/guppyscreen
mkdir -p $D/themes
cd $D
[ -x /etc/init.d/S90guppyscreen ] && /etc/init.d/S90guppyscreen stop || true
echo "Descargando GuppyV..."
curl -fsSL -o guppyscreen.descarga "$REL/guppyscreen"
[ -f guppyscreen ] && cp guppyscreen guppyscreen.anterior
mv guppyscreen.descarga guppyscreen && chmod +x guppyscreen
curl -fsSL -o update.sh "$REL/update.sh" && chmod +x update.sh
curl -fsSL -o guppy.sh "$RAW/kobra3/guppy.sh" && chmod +x guppy.sh
for t in blue green pink purple red yellow; do curl -fsSL -o themes/$t.json "$RAW/themes/$t.json"; done
[ -f guppyconfig.json ] || curl -fsSL -o guppyconfig.json "$RAW/kobra3/guppyconfig_base.json"
curl -fsSL -o /etc/init.d/S90guppyscreen "$RAW/kobra3/S90guppyscreen" && chmod +x /etc/init.d/S90guppyscreen
sync
/etc/init.d/S90guppyscreen start
echo "GuppyV instalado en $D. Si es la primera vez, calibra el táctil (3 cruces)."
