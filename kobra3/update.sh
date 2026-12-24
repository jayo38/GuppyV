#!/bin/sh
# GuppyV - boton "Update GuppyV" de Ajustes.
# Baja la ultima version publicada en GitHub (releases/latest) y, si es distinta
# de la instalada, la cambia y reinicia la pantalla. La anterior queda como
# guppyscreen.anterior para volver atras:
#   cp guppyscreen.anterior guppyscreen && /etc/init.d/S90guppyscreen restart
# El progreso va a /tmp/guppyv_update.status ("porcentaje texto"; -1 = error,
# -3 = sin red, -4 = hay red pero no internet: la pantalla ofrece ir a la WiFi),
# que la pantalla lee para pintar la barra.
REPO=jayo38/GuppyV
BASE="https://github.com/$REPO/releases/latest/download"
STATUS=/tmp/guppyv_update.status
DIR=$(cd "$(dirname "$0")" && pwd)
cd "$DIR" || exit 1

st() { echo "$1 $2" > "$STATUS"; echo "$2"; }
fail() { st -1 "$1"; rm -f guppyscreen.descarga; exit 1; }

# Algo de la red ha fallado: dice que es y sale. Vuelve si internet funciona.
# Solo cuentan las tarjetas de verdad (no tailscale0, docker0...) con cable o WiFi
# conectada y una direccion (toda la que tiene direccion sale en /proc/net/route).
check_net() {
  LINK=
  for i in $(awk 'NR>1 {print $1}' /proc/net/route 2>/dev/null | sort -u); do
    [ -e "/sys/class/net/$i/device" ] || continue
    [ "$(cat "/sys/class/net/$i/carrier" 2>/dev/null)" = 1 ] || continue
    if [ -d "/sys/class/net/$i/wireless" ] || [ -e "/sys/class/net/$i/phy80211" ]; then LINK="Wi-Fi"; break; fi
    LINK="Network"
  done
  CODE=
  if [ -z "$LINK" ]; then
    CODE=-3; MSG="No Wi-Fi. Connect to a network and try again."
  elif ! curl -fsS --connect-timeout 6 -m 10 http://deb.debian.org/debian/README 2>/dev/null | grep -qi debian; then
    CODE=-4; MSG="$LINK connected, but no internet. Check your router or choose another network."
  fi
  [ -z "$CODE" ] && return
  st $CODE "$MSG"; rm -f guppyscreen.descarga update.sh.descarga; exit 1
}

echo "$(date) GuppyV update: $BASE"
command -v curl >/dev/null || fail "curl is not installed"
st 1 "Checking the connection..."

# Tag de la ultima release (vX.Y.Z), para que Moonraker/Mainsail vean la version.
LATEST=$(curl -fsIL --connect-timeout 8 -m 20 --retry 1 -o /dev/null -w '%{url_effective}' "https://github.com/$REPO/releases/latest") || check_net
st 2 "Checking GitHub..."
TAG=$(echo "$LATEST" | sed 's|.*/tag/||')
# Moonraker vuelve a mirar actualizaciones (Mainsail muestra la version nueva al momento).
moon() { curl -fsS -m 10 -X POST "http://127.0.0.1:7125/machine/update/refresh?name=guppyv" >/dev/null 2>&1; }
info() {
  case "$TAG" in v*) printf '{"project_name":"GuppyV","project_owner":"jayo38","version":"%s","asset_name":"GuppyV.zip"}\n' "$TAG" > release_info.json ;; esac
}

# Script de arranque actualizado (vigilante que sobrevive al update de Moonraker).
# Solo en la Kobra 3: en las demas impresoras el arranque es de systemd (guppyv.service).
INIT=/etc/init.d/S90guppyscreen
if [ -e $INIT ] && curl -fsSL --retry 2 -o /tmp/S90guppyscreen.descarga "https://raw.githubusercontent.com/$REPO/guppyv/kobra3/S90guppyscreen" && head -1 /tmp/S90guppyscreen.descarga | grep -q '^#!/bin/sh'; then
  if ! cmp -s /tmp/S90guppyscreen.descarga /etc/init.d/S90guppyscreen; then
    cp /tmp/S90guppyscreen.descarga /etc/init.d/S90guppyscreen && chmod +x /etc/init.d/S90guppyscreen
  fi
fi
rm -f /tmp/S90guppyscreen.descarga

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
wait $PID || { check_net; fail "GitHub is not answering. Try again later."; }

if ! head -c 4 guppyscreen.descarga | grep -q ELF; then
  fail "Downloaded file is not a binary"
fi
if cmp -s guppyscreen.descarga guppyscreen; then
  rm -f guppyscreen.descarga
  info
  moon
  st 100 "You already have the latest version"
  exit 0
fi

st 95 "Installing..."
cp guppyscreen guppyscreen.anterior
chmod +x guppyscreen.descarga
mv guppyscreen.descarga guppyscreen
info
sync
moon
st 100 "Installed, restarting..."
sleep 1
if [ -e $INIT ]; then $INIT restart; else systemctl restart guppyv; fi
