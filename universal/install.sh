#!/bin/sh
# GuppyV for any Klipper printer with a touch screen (Raspberry Pi, BTT CB1/Pi, Orange Pi...).
#
#   Install or repair:  curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh
#   Uninstall:          curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh -s uninstall
#   See the log:        curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh -s log
#
# KlipperScreen is only switched off, never removed: it comes back when you uninstall,
# and also by itself if GuppyV cannot start. Everything else is set on the screen
# (System > Resolution / Rotation / Theme). Options, only for unusual hardware,
# go after sudo: SCREEN=/dev/fbN TOUCH=/dev/input/eventN KS=service PORT=7125
set -e
REPO=jayo38/GuppyV
U=guppyv
KS=${KS:-KlipperScreen}
UNITS=${UNITS:-/etc/systemd/system}
FB=${SCREEN:-/dev/fb0}
fail() { echo "ERROR: $*" >&2; exit 1; }

[ "$(id -u)" = 0 ] || fail "run it with sudo"
command -v systemctl >/dev/null || fail "systemd is needed"
H=$(getent passwd "${SUDO_USER:-root}" | cut -d: -f6)
[ -n "$H" ] || fail "home folder not found"
D=$H/guppyv

# Switch GuppyV off and give the screen back to KlipperScreen (if it was in use)
go_back() {
  systemctl disable --now $U 2>/dev/null || true
  if [ -f "$D/.klipperscreen" ]; then
    systemctl enable --now "$KS" && echo "KlipperScreen is back."
  fi
}

case "${1:-install}" in
  install) ;;
  uninstall)
    go_back
    rm -f "$UNITS/$U.service"
    systemctl daemon-reload
    echo "GuppyV uninstalled. Your settings are still in $D (you can delete that folder)."
    exit 0 ;;
  log) journalctl -u $U -n 30 --no-pager; tail -n 40 "$D/guppyscreen.log" 2>/dev/null; exit 0 ;;
  *) fail "use: install | uninstall | log" ;;
esac

[ ! -e /etc/init.d/S90guppyscreen ] || fail "this is a Kobra 3 installation: use kobra3/install.sh"
[ -e "$FB" ] || fail "$FB does not exist: no screen found"
command -v curl >/dev/null || fail "curl is missing (sudo apt install curl)"
command -v python3 >/dev/null || fail "python3 is missing (sudo apt install python3)"

mkdir -p "$D/themes" "$D/thumbnails"
cd "$D"
REL=https://github.com/$REPO/releases/latest/download
RAW=https://raw.githubusercontent.com/$REPO/guppyv
echo "Downloading GuppyV..."
curl -fsSL --retry 2 -o guppyscreen.descarga "$REL/guppyscreen"
chmod +x guppyscreen.descarga
./guppyscreen.descarga --version || { rm -f guppyscreen.descarga; fail "GuppyV does not run on this board ($(uname -m)). It needs an ARM board that can run 32-bit programs."; }
curl -fsSL --retry 2 -o update.sh "$REL/update.sh"
for t in blue green pink purple red yellow; do curl -fsSL --retry 2 -o themes/$t.json "$RAW/themes/$t.json"; done
FIRST=
if [ ! -f guppyconfig.json ]; then
  FIRST=1
  curl -fsSL --retry 2 -o guppyconfig.json "$RAW/universal/guppyconfig_base.json"
fi

cat > guppy.sh <<'G'
#!/bin/sh
# used by the "Restart GuppyV" button
case "$1" in stop) systemctl stop guppyv ;; *) systemctl restart guppyv ;; esac
G
# Stops the text console from drawing over the screen (1) or gives it back (0)
cat > console.sh <<'G'
#!/bin/sh
python3 -c "import fcntl,sys; fcntl.ioctl(open('/dev/tty0','wb',0),0x4B3A,int(sys.argv[1]))" "$1" 2>/dev/null
exit 0
G
chmod +x update.sh guppy.sh console.sh

cat > "$UNITS/$U.service" <<G
[Unit]
Description=GuppyV touch screen for Klipper
After=multi-user.target
Conflicts=$KS.service
# if it cannot start 6 times in a minute, KlipperScreen takes over
StartLimitIntervalSec=60
StartLimitBurst=6
$([ -f .klipperscreen ] || systemctl is-enabled --quiet "$KS" 2>/dev/null || systemctl is-active --quiet "$KS" 2>/dev/null && echo "OnFailure=$KS.service")

[Service]
WorkingDirectory=$D
ExecStartPre=/bin/sh $D/console.sh 1
ExecStart=$D/guppyscreen
ExecStopPost=/bin/sh $D/console.sh 0
Restart=always
RestartSec=2

[Install]
WantedBy=multi-user.target
G

if systemctl is-enabled --quiet "$KS" 2>/dev/null || systemctl is-active --quiet "$KS" 2>/dev/null; then
  touch .klipperscreen
  echo "Switching KlipperScreen off (it is not removed)..."
  systemctl disable --now "$KS" 2>/dev/null || true
fi
systemctl stop $U 2>/dev/null || true
systemctl reset-failed $U 2>/dev/null || true
mv guppyscreen.descarga guppyscreen

# with GuppyV stopped, because it saves this file when it closes
FB="$FB" FIRST="$FIRST" XORG="${XORG:-/etc/X11/xorg.conf.d}" TOUCH="$TOUCH" PORT="$PORT" python3 - "$D" <<'PY'
import fcntl, glob, json, os, re, struct, sys
d = sys.argv[1]; f = d + '/guppyconfig.json'; e = os.environ
c = json.load(open(f))

# What screen is this? GuppyV always uses the whole screen; here we only find out how it is mounted
try:
    b = fcntl.ioctl(open(e['FB'], 'rb', 0), 0x4600, bytes(160))   # FBIOGET_VSCREENINFO
    w, h = struct.unpack_from('2I', b)
except OSError:
    w = h = 0
rot = 0
m = re.search(r'fbcon=(?:\S*,)?rotate:([123])', open('/proc/cmdline').read())
if m: rot = {'1': 3, '2': 2, '3': 1}[m.group(1)]
for x in sorted(glob.glob(e['XORG'] + '/*.conf')):                 # the one KlipperScreen uses
    m = re.search(r'^\s*Option\s+"Rotate"\s+"(normal|left|right|inverted)"', open(x, errors='ignore').read(), re.M | re.I)
    if m: rot = {'normal': 0, 'left': 1, 'inverted': 2, 'right': 3}[m.group(1).lower()]
if w:
    a, b = (h, w) if rot % 2 else (w, h)
    print('Screen found: %dx%d, %s%s' % (a, b, 'landscape' if a > b else 'portrait', ', turned %d degrees' % (rot * 90) if rot else ''))
c['recommended_rotate'] = rot
if e['FIRST']: c['display_rotate'] = rot      # later on, your choice in Settings is kept
c.update(log_path=d + '/guppyscreen.log', thumbnail_path=d + '/thumbnails',
         guppy_init_script=d + '/guppy.sh', fb_device=e['FB'])
c.setdefault('window_width', 0)    # 0 = whole screen
c.setdefault('window_height', 0)
if e['TOUCH']:
    c['touch_device'] = e['TOUCH']
    c.pop('touch_calibration_coeff', None)
if e['PORT']: c['printers'][c['default_printer']]['moonraker_port'] = int(e['PORT'])
json.dump(c, open(f, 'w'), indent=2)
PY

systemctl daemon-reload
systemctl enable --now $U || true
sleep ${WAIT:-8}
if systemctl is-active --quiet $U && [ "$(systemctl show -p NRestarts --value $U)" = 0 ]; then
  echo "GuppyV is running and will start by itself."
  echo "The first time, touch the 3 crosses to calibrate the screen."
else
  echo "GuppyV could not start:"
  tail -n 10 guppyscreen.log 2>/dev/null || true
  go_back
  exit 1
fi
