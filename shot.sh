#!/bin/bash
# uso: shot.sh salida.png [x,y ...]  (coordenadas de la ventana 544x960)
cd ~/guppysim
export GUPPY_SMALL_SCREEN=1 GUPPYSCREEN_VERSION=sim
export LDFLAGS="-lm -Llibhv/lib -Lspdlog/build -l:libhv.a -latomic -lpthread -Lwpa_supplicant/wpa_supplicant/ -l:libwpa_client.a -lstdc++fs -l:libspdlog.a"
make -j$(nproc) >/tmp/mk.log 2>&1 || { grep -m8 "error" /tmp/mk.log; exit 1; }
OUT=$1; shift
Xvfb :77 -screen 0 600x1000x24 >/dev/null 2>&1 &
XP=$!
sleep 1
cd build/bin
DISPLAY=:77 ./guppyscreen >/tmp/shot.log 2>&1 &
GP=$!
sleep 4
for c in "$@"; do
  DISPLAY=:77 xdotool mousemove ${c%,*} ${c#*,} mousedown 1 sleep 0.1 mouseup 1
  sleep 1.5
done
DISPLAY=:77 xwd -root -silent > /tmp/s.xwd
convert /tmp/s.xwd -trim +repage -resize 50% "$OUT"
kill $GP $XP 2>/dev/null
