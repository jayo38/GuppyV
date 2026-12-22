# GuppyV

**Pantalla táctil en vertical para la Anycubic Kobra 3 con Klipper.**

GuppyV convierte la pantalla de 4,3" de la Kobra 3 (480x272) en una interfaz **vertical** (272x480) pensada para el dedo: tarjetas grandes, temas, pitido al tocar, actualización desde la propia pantalla y **panel MMU para Happy Hare** (opcional).

<p align="center">
  <img src="docs/guppyv/inicio.png" width="200">
  <img src="docs/guppyv/mover.png" width="200">
  <img src="docs/guppyv/fine-tune.png" width="200">
</p>
<p align="center">
  <img src="docs/guppyv/consola.png" width="200">
  <img src="docs/guppyv/calibracion.png" width="200">
  <img src="docs/guppyv/macros.png" width="200">
</p>
<p align="center">
  <img src="docs/guppyv/impresion.png" width="200">
  <img src="docs/guppyv/mmu.png" width="200">
</p>

## Instalación rápida

En la impresora (Debian con Klipper/Kalico + Moonraker), por SSH:

```sh
curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/kobra3/install.sh | sh
```

Descarga la última versión de [Releases](https://github.com/jayo38/GuppyV/releases/latest), la instala en `/root/guppyscreen/` con su arranque automático y la lanza. La primera vez pide calibrar el táctil (3 cruces).

## Probarlo en otra impresora con KlipperScreen (experimental)

Para placas ARM (CB1, Raspberry Pi...) con systemd, Klipper y Moonraker. **No borra KlipperScreen**: lo para mientras pruebas. GuppyV se ve a 272x480, centrado y con marco negro alrededor.

```sh
curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/probar.sh -o probar.sh
sudo sh probar.sh
```

La primera vez pide calibrar el táctil: 3 cruces, 3 toques en cada una. Para volver a KlipperScreen:

```sh
sudo sh probar.sh volver
```

- Si reinicias la placa o GuppyV falla, vuelve KlipperScreen solo.
- `sudo sh probar.sh borrar` elimina la prueba; `sudo sh probar.sh log` enseña por qué no arranca.
- La pantalla tiene que medir al menos 272x480 (800x480 y 1024x600 valen). En una de 480x320: `sudo GIRAR=1 sh probar.sh`.
- Para actualizar, vuelve a lanzar `sudo sh probar.sh`; el botón Update de Ajustes es solo para la Kobra 3 con pendrive.
- Comprobado con pantallas simuladas; todavía no en una placa real.

## Qué tiene

- Interfaz **vertical** completa: inicio con el estado real de la impresora (Ready, Printing, Paused, Offline…), temperaturas y botones grandes, aviso con progreso y ETA al imprimir, Mover con joystick XY y barra Z, Extruir, Fine Tune, Z-Offset, ventiladores/LED, Consola con teclado, Macros, Archivos, estado de impresión y Ajustes.
- **Temas** Dark (por defecto) / Medium / Light y color de acento en Ajustes.
- **Pitido** al tocar usando el zumbador de la placa.
- **Update GuppyV** en Ajustes: baja la última versión de este repo y se reinicia sola.
- **Panel MMU (Happy Hare)**: ver más abajo. Solo aparece si la impresora tiene MMU.
- Si se cae, se relanza sola (vigilante en el init script).
- En horizontal sigue funcionando como el GuppyScreen original.

## Con MMU o sin MMU (mismo archivo)

Hay **una sola descarga** para las dos opciones. Al arrancar, GuppyV pregunta a Moonraker si existe Happy Hare (`mmu`):

- **Sin MMU**: el cuarto botón de inicio es el de **LED** y no verás nada del MMU.
- **Con MMU** (Happy Hare instalado): ese botón pasa a ser **MMU** (los LED siguen en la pestaña Tune), con:
  - Gates en tarjetas: tocar = seleccionar; mantener pulsado = editar material, color, estado y bobina de Spoolman.
  - Bypass (también editable con pulsación larga).
  - Cargar / descargar / expulsar / home / recover.
  - Puntos verdes = sensores de filamento activos.
  - Si no hay Spoolman, el selector de bobinas indica "not available".

No hay que configurar nada: si instalas o quitas Happy Hare, basta con reiniciar GuppyV.

## Hardware probado

- Anycubic Kobra 3 (Rockchip) con Debian y Kalico/Klipper + Moonraker arrancando desde pendrive.
- Pantalla 480x272, `/dev/fb0` 32 bpp, táctil `/dev/input/event0`.
- MMU: Happy Hare 4.2 con una EBB42 por USB.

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

## Instalar a mano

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

Para publicar una versión nueva basta con subir un tag (`git tag vN && git push origin vN`): GitHub Actions compila el binario ARM y crea la Release con `guppyscreen` y `update.sh`.

## Simulador (WSL / Linux)

```sh
./sim.sh          # compila y lanza la ventana vertical
./shot.sh out.png # captura automática (para revisar diseño)
```

## Agradecimientos y licencia

GPL-3.0, igual que el proyecto original (ver [LICENSE](LICENSE)). Todo el mérito del programa base es de [ballaswag](https://github.com/ballaswag/guppyscreen) y [coreflake1](https://github.com/coreflake1/guppyscreen) y de LVGL. GuppyV parte de su trabajo: gracias a los dos. README original: [README.upstream.md](README.upstream.md).
