#!/bin/sh
# GuppyV for any Klipper printer with a touch screen (Raspberry Pi, BTT CB1/Pi, Orange Pi...).
#
#   Install or repair:  curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh
#   Uninstall:          curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh -s uninstall
#   See the log:        curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh -s log
#
# If there is already another screen program (KlipperScreen, HelixScreen or any other),
# it is only switched off, never removed: GuppyV shows a "Keep GuppyV?" button to decide
# later, and the old one comes back by itself if GuppyV cannot start. Everything else is
# set on the screen (System > Resolution / Rotation / Theme). Options, only for unusual
# hardware, go after sudo: SCREEN=/dev/fbN TOUCH=/dev/input/eventN KS=service PORT=7125 YES=1
set -e
REPO=jayo38/GuppyV
U=guppyv
UNITS=${UNITS:-/etc/systemd/system}
fail() { echo "ERROR: $*" >&2; exit 1; }

[ "$(id -u)" = 0 ] || fail "run it with sudo"
command -v systemctl >/dev/null || fail "systemd is needed"
H=$(getent passwd "${SUDO_USER:-root}" | cut -d: -f6)
[ -n "$H" ] || fail "home folder not found"
D=$H/guppyv
LIST=$D/.other_screens     # services that were using the screen before GuppyV

# v16.2.0 only remembered KlipperScreen, with an empty file
if [ -f "$D/.klipperscreen" ]; then
  echo KlipperScreen >> "$LIST"
  rm -f "$D/.klipperscreen"
fi

# Switch GuppyV off and give the screen back to the program that was there
go_back() {
  if [ -f "$D/screens.sh" ]; then
    sh "$D/screens.sh" back force || true
  else
    systemctl disable --now $U 2>/dev/null || true
    for s in $(cat "$LIST" 2>/dev/null); do systemctl enable --now "$s" && echo "$s is back."; done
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
FB=$SCREEN
[ -n "$FB" ] || FB=$(sed -n 's/.*"fb_device": *"\([^"]*\)".*/\1/p' "$D/guppyconfig.json" 2>/dev/null || true)
FB=${FB:-/dev/fb0}
[ -e "$FB" ] || fail "$FB does not exist: no screen found"
command -v curl >/dev/null || fail "curl is missing (sudo apt install curl)"
command -v python3 >/dev/null || fail "python3 is missing (sudo apt install python3)"

mkdir -p "$D/themes" "$D/thumbnails"
cd "$D"
REL=https://github.com/$REPO/releases/latest/download
RAW=https://raw.githubusercontent.com/$REPO/guppyv
curl -fsSL --retry 2 -o screens.sh "$RAW/universal/screens.sh"
chmod +x screens.sh

# Is there another screen program?
NEW=$( { sh screens.sh find; for s in $KS; do echo "$s"; done; } | awk '!seen[$0]++')
if [ -n "$NEW" ]; then
  NAMES=$(echo $NEW | sed 's/ / and /g')
  echo "This printer already has another screen: $NAMES."
  if [ -z "$YES" ] && (: < /dev/tty) 2>/dev/null; then
    printf 'Switch it off and try GuppyV? You can go back at any time from the screen. [Y/n] '
    read -r a < /dev/tty || a=
    case "$a" in [nN]*) echo "Nothing changed."; exit 0 ;; esac
  fi
fi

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

[ -z "$NEW" ] || { cat "$LIST" 2>/dev/null || true; echo "$NEW"; } | awk 'NF && !seen[$0]++' > .list
[ -z "$NEW" ] || mv .list "$LIST"
OTHERS=$(sed 's/$/.service/' "$LIST" 2>/dev/null | tr '\n' ' ' | sed 's/ $//')

cat > "$UNITS/$U.service" <<G
[Unit]
Description=GuppyV touch screen for Klipper
After=multi-user.target
Conflicts=$OTHERS
# if it cannot start 6 times in a minute, the previous screen takes over
StartLimitIntervalSec=60
StartLimitBurst=6
OnFailure=$OTHERS

[Service]
WorkingDirectory=$D
ExecStartPre=/bin/sh $D/console.sh 1
ExecStart=$D/guppyscreen
ExecStopPost=/bin/sh $D/console.sh 0
Restart=always
RestartSec=2
# systemd 254+: do not call the previous screen between retries, only at the end
RestartMode=direct

[Install]
WantedBy=multi-user.target
G

for s in $NEW; do
  echo "Switching $s off (it is not removed)..."
  systemctl disable --now "$s" 2>/dev/null || true
done
systemctl stop $U 2>/dev/null || true
systemctl reset-failed $U 2>/dev/null || true
mv guppyscreen.descarga guppyscreen

# with GuppyV stopped, because it saves this file when it closes
FB="$FB" FIRST="$FIRST" NEW="$NEW" CUSTOM="$SCREEN" HOMEDIR="$H" XORG="${XORG:-/usr/share/X11/xorg.conf.d:/etc/X11/xorg.conf.d}" TOUCH="$TOUCH" PORT="$PORT" python3 - "$D" <<'PY'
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
try:                                                               # how the text console is turned
    rot = {1: 3, 2: 2, 3: 1}.get(int(open(e.get('FBROT', '/sys/class/graphics/fbcon/rotate')).read()), 0)
except (OSError, ValueError):
    line = open(e.get('CMDLINE', '/proc/cmdline')).read()
    m = re.search(r'fbcon=(?:\S*,)?rotate:([123])', line)
    if m: rot = {'1': 3, '2': 2, '3': 1}[m.group(1)]
    m = re.search(r'video=\S*,rotate=(90|180|270)', line)
    if m: rot = int(m.group(1)) // 90
for x in [x for p in e['XORG'].split(':') for x in sorted(glob.glob(p + '/*.conf'))]:   # the one KlipperScreen uses
    m = re.search(r'^\s*Option\s+"Rotate"\s+"(normal|left|right|inverted)"', open(x, errors='ignore').read(), re.M | re.I)
    if m: rot = {'normal': 0, 'left': 1, 'inverted': 2, 'right': 3}[m.group(1).lower()]
if w:
    a, b = (h, w) if rot % 2 else (w, h)
    print('Screen found: %dx%d, %s%s' % (a, b, 'landscape' if a > b else 'portrait', ', turned %d degrees' % (rot * 90) if rot else ''))
c['recommended_rotate'] = rot
if e['FIRST']: c['display_rotate'] = rot      # later on, your choice in Settings is kept
c.update(log_path=d + '/guppyscreen.log', thumbnail_path=d + '/thumbnails',
         guppy_init_script=d + '/guppy.sh')
if e['CUSTOM']: c['fb_device'] = e['FB']
c.setdefault('fb_device', e['FB'])
new = e['NEW'].split()
if new:                            # Home shows "Keep GuppyV?" until the user decides
    nice = {'lightdm': 'the desktop', 'gdm3': 'the desktop', 'sddm': 'the desktop', 'helixscreen': 'HelixScreen', 'guppyscreen': 'GuppyScreen'}
    c['screen_trial'] = {'name': ' and '.join(nice.get(n, n) for n in new),
                         'removable': new == ['KlipperScreen'] and os.path.isfile(e['HOMEDIR'] + '/KlipperScreen/screen.py')}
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
  [ -z "$NEW" ] || echo "To keep it or go back to $NAMES, touch \"Keep GuppyV?\" on the screen."
else
  echo "GuppyV could not start:"
  tail -n 10 guppyscreen.log 2>/dev/null || true
  go_back
  exit 1
fi
