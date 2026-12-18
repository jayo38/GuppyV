#!/bin/bash
# Recompila y lanza el simulador GuppyScreen (480x272, portrait como la Kobra 3)
cd ~/guppysim
export GUPPY_SMALL_SCREEN=1 GUPPYSCREEN_VERSION=sim
export LDFLAGS="-lm -Llibhv/lib -Lspdlog/build -l:libhv.a -latomic -lpthread -Lwpa_supplicant/wpa_supplicant/ -l:libwpa_client.a -lstdc++fs -l:libspdlog.a"
make -j$(nproc) || { echo "ERROR de compilacion"; read -p "Enter..."; exit 1; }
pkill -x guppyscreen
./build/bin/guppyscreen
