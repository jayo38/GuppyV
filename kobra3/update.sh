#!/bin/sh
# GuppyV - boton "Update GuppyV" de Ajustes.
# Baja la ultima version publicada en GitHub (releases/latest) y, si es distinta
# de la instalada, la cambia y reinicia la pantalla. La anterior queda como
# guppyscreen.anterior para volver atras:
#   cp guppyscreen.anterior guppyscreen && /etc/init.d/S90guppyscreen restart
REPO=jayo38/GuppyV
BASE="https://github.com/$REPO/releases/latest/download"
DIR=$(cd "$(dirname "$0")" && pwd)
cd "$DIR" || exit 1

echo "$(date) GuppyV update: $BASE"

# El propio script tambien se actualiza (si falla, se sigue con el actual).
if curl -fsSL --retry 2 -o update.sh.descarga "$BASE/update.sh" && head -1 update.sh.descarga | grep -q '^#!/bin/sh'; then
  mv update.sh.descarga update.sh
else
  rm -f update.sh.descarga
fi

if ! curl -fsSL --retry 2 -o guppyscreen.descarga "$BASE/guppyscreen"; then
  echo "fallo al descargar"; rm -f guppyscreen.descarga; exit 1
fi
if ! head -c 4 guppyscreen.descarga | grep -q ELF; then
  echo "lo descargado no es un binario"; rm -f guppyscreen.descarga; exit 1
fi
if cmp -s guppyscreen.descarga guppyscreen; then
  echo "ya tienes la ultima version"; rm -f guppyscreen.descarga; exit 0
fi

cp guppyscreen guppyscreen.anterior
chmod +x guppyscreen.descarga
mv guppyscreen.descarga guppyscreen
echo "instalada la nueva version, reiniciando"
sync
/etc/init.d/S90guppyscreen restart
