#!/bin/sh
# GuppyV: what to do with the screen program that was there before (KlipperScreen,
# HelixScreen...). Used by the installer and by the "Keep GuppyV?" button.
#   screens.sh find     services that are using the screen now
#   screens.sh back     stop GuppyV and start the previous one
#   screens.sh remove   delete KlipperScreen (the only one we know how to delete)
D=$(cd "$(dirname "$0")" && pwd)
LIST=$D/.other_screens
U=guppyv
PROC=${PROC:-/proc}

find_screens() {
  {
    for s in KlipperScreen helixscreen HelixScreen guppyscreen; do
      if systemctl is-enabled --quiet $s 2>/dev/null || systemctl is-active --quiet $s 2>/dev/null; then echo $s; fi
    done
    # any other program that has the screen open, by its service
    for p in "$PROC"/[0-9]*; do
      ls -l "$p/fd" 2>/dev/null | grep -Eq -- '-> /dev/(fb[0-9]|dri/card[0-9])' || continue
      sed -n 's#.*/system\.slice/\(.*/\)*\([^/]*\)\.service.*#\2#p' "$p/cgroup" 2>/dev/null | head -n 1
    done | grep -Ev '^(guppyv|systemd-.*|getty.*|user.*|plymouth.*|klipper.*|kalico.*|moonraker.*|crowsnest.*|webcamd.*|camera.*|ustreamer.*|nginx.*|ssh.*)$'
  } | awk '!seen[$0]++'
}

case "$1" in
  find) find_screens ;;
  back)
    systemctl disable --now $U 2>/dev/null
    ok=
    for s in $(cat "$LIST" 2>/dev/null); do
      systemctl enable --now "$s" 2>/dev/null
      sleep ${WAIT:-3}
      systemctl is-active --quiet "$s" && ok=1 && echo "$s is back."
    done
    # never leave the printer without a screen
    if [ -s "$LIST" ] && [ -z "$ok" ] && [ "$2" != force ]; then
      echo "The previous screen did not start: GuppyV stays."
      systemctl enable --now $U
      exit 1
    fi ;;
  remove)
    s=KlipperScreen
    H=$(dirname "$D")
    systemctl disable --now $s 2>/dev/null
    f=$(systemctl show -p FragmentPath --value $s 2>/dev/null)
    case "$f" in /etc/systemd/system/$s.service) rm -f "$f" ;; esac
    # only if it really is KlipperScreen
    [ -f "$H/KlipperScreen/screen.py" ] && rm -rf "$H/KlipperScreen"
    [ -f "$H/.KlipperScreen-env/bin/python" ] && rm -rf "$H/.KlipperScreen-env"
    # Moonraker would complain about updates of something that is gone
    for m in "$H"/printer*data/config/moonraker.conf; do
      grep -q '^\[update_manager KlipperScreen\]' "$m" 2>/dev/null || continue
      cp -p "$m" "$m.before-guppyv"
      awk '/^\[update_manager KlipperScreen\]/{s=1;next} s&&/^[[#]/{s=0} !s' "$m.before-guppyv" > "$m"
    done
    sed -i "/^$s\$/d" "$LIST" 2>/dev/null
    sed -i "s/ *$s\.service//" "${UNITS:-/etc/systemd/system}/$U.service"
    systemctl daemon-reload ;;
  *) echo "use: find | back | remove" >&2; exit 1 ;;
esac
