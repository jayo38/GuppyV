# GuppyV

**GuppyV** = GuppyScreen para la Kobra 3 en vertical.

Mi propia versión de [GuppyScreen](https://github.com/coreflake1/guppyscreen) (fork de coreflake1, a su vez de ballaswag) adaptada para usar la **pantalla táctil de la Anycubic Kobra 3** (480x272, 4,3", táctil resistivo) **montada en vertical** (272x480), con Klipper/Kalico + Moonraker.

> *My own portrait-mode version of GuppyScreen for the Anycubic Kobra 3 screen (480x272, rotated to 272x480).*

## Qué cambia respecto al original

El original está pensado para pantallas horizontales (Creality K1/KE). Aquí:

- Interfaz rediseñada para **vertical**: barra de pestañas abajo, inicio con tarjetas de colores y botones 2x3 (incluye *Cooldown*), selectores, numpad, Mover, Extruir, Ajustes, Tune, Fine Tune, Z-Offset, Fans/LED, Consola, Print Status y File Manager adaptados.
- Todo el código nuevo va dentro de `KUtils::is_portrait()`: en horizontal se comporta como el original.
- Rotación por software (`display_rotate: 3`) y táctil configurado para el controlador Xptek xpt7603.
- Ficheros de arranque para Debian en pendrive (`kobra3/`).
- Simulador de escritorio en vertical (`sim.sh`, `shot.sh`) para diseñar sin tocar la impresora.

**Estado:** en uso diario en la impresora. Temas Dark/Medium/Light y color de acento en Ajustes, pitido al tocar (zumbador PWM), actualización desde GitHub.

## Hardware probado

- Anycubic Kobra 3 (Rockchip) con Debian y Kalico/Klipper + Moonraker arrancando desde pendrive.
- Pantalla 480x272, `/dev/fb0` 32 bpp, táctil `/dev/input/event0`.

## Compilar

Cross-compilación a ARM de 32 bits (hf), binario estático:

```sh
sudo apt-get install gcc-arm-linux-gnueabihf g++-arm-linux-gnueabihf cmake git
git clone --recurse-submodules https://github.com/jayo38/GuppyV.git
cd GuppyV
(cd spdlog && git apply ../patches/0002-spdlog_fmt_initializer_list.patch)
(cd lvgl && git apply ../patches/0003-lvgl-dpi-text-scale.patch && git apply ../patches/0004-lvgl-kobra3-vertical.patch)

export CROSS_COMPILE=arm-linux-gnueabihf- CC=arm-linux-gnueabihf-gcc CXX=arm-linux-gnueabihf-g++
export GUPPY_SMALL_SCREEN=1 EVDEV_CALIBRATE=1 GUPPYSCREEN_VERSION=GuppyV-vN
make wpaclient && make libhv.a && make libspdlog.a && make -j2
arm-linux-gnueabihf-strip -o guppyscreen build/bin/guppyscreen
```

> Los submódulos deben estar en las versiones del commit base (`062bf5c`). Si algún parche de LVGL falla, revisa que el submódulo no tenga ya cambios.

## Instalar en la Kobra 3

1. Descarga `guppyscreen` de [Releases](https://github.com/jayo38/GuppyV/releases/latest) y copia `kobra3/guppyconfig_base.json` (renómbralo a `guppyconfig.json`) a `/root/guppyscreen/`.
2. Copia `kobra3/guppy.sh` y `kobra3/S90guppyscreen` (init script con vigilante que relanza Guppy si se cae).
3. Pantalla en vertical: `"display_rotate": 3`. Al cambiarlo hay que recalibrar el táctil (3 cruces).
4. Edita `guppyconfig.json` solo con Guppy parado.

## Actualizar desde la pantalla

En **Ajustes → Update GuppyV** la pantalla ejecuta `/root/guppyscreen/update.sh`, que:

1. Descarga el último `guppyscreen` de las [Releases](https://github.com/jayo38/GuppyV/releases/latest) de este repo (y la última versión del propio `update.sh`).
2. Si es igual al instalado, no hace nada.
3. Si es nuevo, guarda el actual como `guppyscreen.anterior`, lo sustituye y reinicia Guppy.

El registro queda en `/tmp/guppyv_update.log`. También se puede lanzar a mano: `sh /root/guppyscreen/update.sh`.

Para la primera instalación, copia también `kobra3/update.sh` a `/root/guppyscreen/`.

Para publicar una versión nueva: compila, y sube el binario a una Release con el nombre exacto `guppyscreen` (y `kobra3/update.sh` como `update.sh`).

## Simulador (WSL / Linux)

```sh
./sim.sh          # compila y lanza la ventana vertical
./shot.sh out.png # captura automática (para revisar diseño)
```

## Licencia y créditos

GPL-3.0, igual que el proyecto original (ver [LICENSE](LICENSE)). Todo el mérito del programa base es de [ballaswag](https://github.com/ballaswag/guppyscreen) y [coreflake1](https://github.com/coreflake1/guppyscreen) y de LVGL. Este fork solo añade la adaptación vertical para la Kobra 3. README original: [README.upstream.md](README.upstream.md).
