#!/bin/sh
# guppy.sh probar|parar (dentro del Debian). Arranque real: /etc/init.d/S90guppyscreen
case "$1" in
  probar|start|restart) /etc/init.d/S90guppyscreen restart;;
  parar|stop) /etc/init.d/S90guppyscreen stop;;
  *) echo "uso: $0 probar|parar";;
esac
