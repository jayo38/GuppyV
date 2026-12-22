#!/bin/bash
# Recompila y lanza el simulador GuppyV (272x480 portrait como la Kobra 3)
cd ~/guppyv
export GUPPY_SMALL_SCREEN=1 GUPPYSCREEN_VERSION=sim
export LDFLAGS="-lm -Llibhv/lib -Lspdlog/build -l:libhv.a -latomic -lpthread -Lwpa_supplicant/wpa_supplicant/ -l:libwpa_client.a -lstdc++fs -l:libspdlog.a"

echo "[GuppyV] Compilando..."
make -j$(nproc) >/tmp/guppy_sim_build.log 2>&1 || {
  echo "ERROR de compilacion:"
  grep -E "error:|undefined reference" /tmp/guppy_sim_build.log | head -n 20
  exit 1
}

pkill -x guppyscreen 2>/dev/null || true
echo "[GuppyV] Abriendo ventana (DISPLAY=$DISPLAY)..."
cd ~/guppyv/build/bin
./guppyscreen
