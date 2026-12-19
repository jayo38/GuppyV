#!/bin/sh
# GuppyV - boton "Update GuppyV" de Ajustes.
# Baja la ultima version publicada en GitHub (releases/latest) y, si es distinta
# de la instalada, la cambia y reinicia la pantalla. La anterior queda como
# guppyscreen.anterior para volver atras:
#   cp guppyscreen.anterior guppyscreen && /etc/init.d/S90guppyscreen restart
# El progreso va a /tmp/guppyv_update.status ("porcentaje texto", -1 = error),
# que la pantalla lee para pintar la barra.
REPO=jayo38/GuppyV
BASE="https://github.com/$REPO/releases/latest/download"
STATUS=/tmp/guppyv_update.status
DIR=$(cd "$(dirname "$0")" && pwd)
cd "$DIR" || exit 1

st() { echo "$1 $2" > "$STATUS"; echo "$2"; }
fail() { st -1 "$1"; rm -f guppyscreen.descarga; exit 1; }

echo "$(date) GuppyV update: $BASE"
st 2 "Checking GitHub..."

# El propio script tambien se actualiza (si falla, se sigue con el actual).
if curl -fsSL --retry 2 -o update.sh.descarga "$BASE/update.sh" && head -1 update.sh.descarga | grep -q '^#!/bin/sh'; then
  mv update.sh.descarga update.sh
else
  rm -f update.sh.descarga
fi

# Tamano del binario (ultimo Content-Length tras las redirecciones de GitHub).
TOTAL=$(curl -fsIL --retry 2 "$BASE/guppyscreen" | tr -d '\r' | awk 'tolower($1)=="content-length:"{n=$2} END{print n+0}')
st 5 "Downloading..."
rm -f guppyscreen.descarga
curl -fsSL --retry 2 -o guppyscreen.descarga "$BASE/guppyscreen" &
PID=$!
while kill -0 $PID 2>/dev/null; do
  if [ "${TOTAL:-0}" -gt 0 ] && [ -f guppyscreen.descarga ]; then
    SIZE=$(stat -c %s guppyscreen.descarga 2>/dev/null || echo 0)
    st $((5 + SIZE * 85 / TOTAL)) "Downloading $((SIZE / 1024)) / $((TOTAL / 1024)) KB"
  fi
  sleep 0.5
done
wait $PID || fail "Download failed"

if ! head -c 4 guppyscreen.descarga | grep -q ELF; then
  fail "Downloaded file is not a binary"
fi
if cmp -s guppyscreen.descarga guppyscreen; then
  rm -f guppyscreen.descarga
  st 100 "You already have the latest version"
  exit 0
fi

st 95 "Installing..."
cp guppyscreen guppyscreen.anterior
chmod +x guppyscreen.descarga
mv guppyscreen.descarga guppyscreen
sync
st 100 "Installed, restarting..."
sleep 1
/etc/init.d/S90guppyscreen restart
