#!/bin/sh
# GuppyV junto a KlipperScreen: se prueba sin desinstalar ni cambiar nada.
#
#   curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/probar.sh -o probar.sh
#   sudo sh probar.sh            descarga GuppyV y lo abre (KlipperScreen se para)
#   sudo sh probar.sh volver     cierra GuppyV y vuelve KlipperScreen
#   sudo sh probar.sh borrar     lo mismo y borra la carpeta de GuppyV
#   sudo sh probar.sh log        por que no ha arrancado
#
# No se instala ningun arranque: al reiniciar la placa sale KlipperScreen, y si
# GuppyV falla, tambien. Se ve a 272x480 centrado, con marco negro alrededor.
# Opciones: GIRAR=1|2|3 (90/180/270 grados), TACTIL=/dev/input/eventN,
#           PANTALLA=/dev/fbN, KS=servicio de KlipperScreen, PUERTO=7125
set -e
REPO=jayo38/GuppyV
KS=${KS:-KlipperScreen}
U=guppyv-prueba
fallo() { echo "ERROR: $*" >&2; exit 1; }

[ "$(id -u)" = 0 ] || fallo "ejecutalo con sudo"
command -v systemctl >/dev/null && command -v systemd-run >/dev/null || fallo "hace falta systemd"
CASA=$(getent passwd "${SUDO_USER:-root}" | cut -d: -f6)
[ -n "$CASA" ] || fallo "no encuentro tu carpeta de usuario"
D=$CASA/guppyv-prueba

volver() {
  systemctl stop $U 2>/dev/null || true
  systemctl reset-failed $U 2>/dev/null || true
  if [ -f "$D/.klipperscreen" ]; then systemctl start "$KS"; echo "KlipperScreen en marcha"; fi
}

case "${1:-abrir}" in
  volver) volver; exit 0 ;;
  borrar) volver; rm -rf "$D"; echo "Borrado $D"; exit 0 ;;
  log) journalctl -u $U -n 30 --no-pager; tail -n 30 "$D/guppyscreen.log" 2>/dev/null; exit 0 ;;
  abrir) ;;
  *) fallo "uso: $0 [volver|borrar|log]" ;;
esac

FB=${PANTALLA:-/dev/fb0}
[ -e "$FB" ] || fallo "no existe $FB: esta placa no da acceso directo a la pantalla"
command -v python3 >/dev/null || fallo "falta python3"
command -v curl >/dev/null || fallo "falta curl"

mkdir -p "$D/themes" "$D/thumbnails"
cd "$D"
echo "Descargando GuppyV..."
curl -fsSL -o guppyscreen.descarga "https://github.com/$REPO/releases/latest/download/guppyscreen"
chmod +x guppyscreen.descarga
./guppyscreen.descarga --version || { rm -f guppyscreen.descarga; fallo "este binario no funciona en esta placa ($(uname -m))"; }
mv guppyscreen.descarga guppyscreen
RAW=https://raw.githubusercontent.com/$REPO/guppyv
for t in blue green pink purple red yellow; do curl -fsSL -o themes/$t.json "$RAW/themes/$t.json"; done
[ -f guppyconfig.json ] || curl -fsSL -o guppyconfig.json "$RAW/kobra3/guppyconfig_base.json"

FB="$FB" TACTIL="$TACTIL" GIRAR="$GIRAR" PUERTO="$PUERTO" python3 - "$D" <<'PY'
import json, os, sys
d = sys.argv[1]; f = d + '/guppyconfig.json'
c = json.load(open(f))
e = os.environ
c.update(log_path=d + '/guppyscreen.log', thumbnail_path=d + '/thumbnails',
         guppy_init_script=d + '/guppy.sh', window_width=272, window_height=480, fb_device=e['FB'])
if e['TACTIL']: c['touch_device'] = e['TACTIL']
if e['GIRAR']: c['display_rotate'] = int(e['GIRAR'])
if e['TACTIL'] or e['GIRAR']: c.pop('touch_calibration_coeff', None)
if e['PUERTO']: c['printers'][c['default_printer']]['moonraker_port'] = int(e['PUERTO'])
json.dump(c, open(f, 'w'), indent=2)
PY

# Boton "Restart GuppyV"
cat > guppy.sh <<'G'
#!/bin/sh
touch "$(dirname "$0")/.reiniciar"
kill $PPID
G
# Salida normal (cambio de tema) o reinicio pedido: se vuelve a abrir. Fallo: se acaba.
cat > lanzar.sh <<'L'
#!/bin/sh
cd "$(dirname "$0")" || exit 1
rm -f .reiniciar
# la consola de texto deja de escribir encima de la pantalla
python3 -c "import fcntl; fcntl.ioctl(open('/dev/tty0','wb',0),0x4B3A,1)" 2>/dev/null
while :; do
  ./guppyscreen; r=$?
  [ $r = 0 ] || [ -f .reiniciar ] || exit $r
  rm -f .reiniciar; sleep 1
done
L
# Al cerrarse, por lo que sea, devuelve la consola y KlipperScreen (si estaba en marcha)
cat > cerrar.sh <<'C'
#!/bin/sh
python3 -c "import fcntl; fcntl.ioctl(open('/dev/tty0','wb',0),0x4B3A,0)" 2>/dev/null
[ -f "$(dirname "$0")/.klipperscreen" ] && systemctl --no-block start "$1"
exit 0
C
chmod +x guppy.sh lanzar.sh cerrar.sh

# si GuppyV ya estaba abierto, su cierre habra devuelto KlipperScreen
systemctl stop $U 2>/dev/null || true
systemctl reset-failed $U 2>/dev/null || true
if systemctl is-active --quiet "$KS" || systemctl is-enabled --quiet "$KS" 2>/dev/null; then
  touch .klipperscreen
  echo "Parando $KS (no se borra)..."
  systemctl stop "$KS"
  sleep 2
else
  rm -f .klipperscreen
  echo "Aviso: no veo el servicio $KS; si tu pantalla la usa otro programa, paralo antes"
fi
systemd-run --quiet --unit=$U --collect -p WorkingDirectory="$D" \
  -p ExecStopPost="/bin/sh $D/cerrar.sh $KS" /bin/sh "$D/lanzar.sh" \
  || { [ -f .klipperscreen ] && systemctl start "$KS"; fallo "no se pudo lanzar GuppyV"; }
sleep 4
if systemctl is-active --quiet $U; then
  echo "GuppyV abierto. La primera vez pide calibrar: 3 cruces, 3 toques en cada una."
  echo "Para volver a KlipperScreen: sudo sh $0 volver"
else
  echo "GuppyV se ha cerrado y vuelve KlipperScreen. Motivo:"
  tail -n 8 guppyscreen.log 2>/dev/null
  if tail -n 8 guppyscreen.log 2>/dev/null | grep -q "no cabe"; then echo "Prueba girado: sudo GIRAR=1 sh $0"; fi
  exit 1
fi
