# GuppyV

**Una pantalla táctil ligera y moderna para impresoras con Klipper.** [English](README.md) | Español

GuppyV es una alternativa a KlipperScreen: botones grandes para el dedo, todo se ajusta desde la pantalla, y sin escritorio (X11) ni Python por detrás. Llena la pantalla en horizontal o en vertical e incluye un **panel MMU para Happy Hare**.

<p align="center">
  <img src="docs/guppyv/h-home-mmu.png" width="400" alt="Home with MMU, dark theme, red">
  <img src="docs/guppyv/h-home-light.png" width="400" alt="Home without MMU, light theme, blue">
  <img src="docs/guppyv/h-print.png" width="400" alt="Print screen, purple">
  <img src="docs/guppyv/h-mmu-light.png" width="400" alt="MMU panel, light theme">
  <img src="docs/guppyv/h-move.png" width="400" alt="Move, green">
  <img src="docs/guppyv/h-extrude.png" width="400" alt="Extrude">
  <img src="docs/guppyv/h-finetune.png" width="400" alt="Fine Tune: Z, speed and flow">
  <img src="docs/guppyv/h-mesh.png" width="400" alt="Bed mesh">
  <img src="docs/guppyv/h-files.png" width="400" alt="G-code list with preview, rename and delete">
  <img src="docs/guppyv/h-calibrating.png" width="400" alt="Calibrating window with progress and STOP">
  <img src="docs/guppyv/h-screws.png" width="400" alt="Bed screws: which one to turn and how much">
  <img src="docs/guppyv/h-zoffset.png" width="400" alt="Z offset, Unit 01 preset">
</p>
<p align="center">
  <img src="docs/guppyv/v-home.png" width="155" alt="Home in portrait">
  <img src="docs/guppyv/v-adjust.png" width="155" alt="Changing the speed while printing">
  <img src="docs/guppyv/v-mmu.png" width="155" alt="MMU in portrait">
  <img src="docs/guppyv/v-spools.png" width="155" alt="Spoolman">
  <img src="docs/guppyv/v-pid.png" width="155" alt="Nozzle calibration">
  <img src="docs/guppyv/v-keep.png" width="155" alt="Keep GuppyV or go back">
</p>
<p align="center">
  <img src="docs/guppyv/colors.png" width="810" alt="Mezcla cualquier tema con cualquier color"><br>
  <em>Mezcla cualquier tema con cualquier color.</em>
</p>
<p align="center">
  <img src="docs/guppyv/presets.png" width="810" alt="31 combinaciones de colores en Settings > System > Color Preset"><br>
  <em>31 combinaciones de colores en Settings > System > Color Preset. <a href="docs/themes/README.md">Ver cada una en seis pantallas</a>.</em>
</p>

## Instalar

Hace falta Klipper (o Kalico) con Moonraker, un sistema Debian con systemd (MainsailOS, Raspberry Pi OS, Armbian...) y una pantalla táctil. Entra por SSH y pega una línea:

```sh
curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh
```

El instalador detecta tu pantalla, usa su resolución completa e intenta mantener la orientación que tenía (si no, se cambia en Settings > System > Rotation). La primera vez, toca las 3 cruces para calibrar. Nada más.

**¿Hay que cambiar algo en `printer.cfg`?** Normalmente no: no hacen falta macros de GuppyV. [Qué necesita y qué es opcional](docs/GUIA.md#qué-necesita-tu-printercfg).

**¿Ya usas KlipperScreen, HelixScreen u otra pantalla?** El instalador la detecta, te pregunta y solo la apaga. En Home sale un botón pequeño, **Keep GuppyV?**, para quedarte con GuppyV, volver a la anterior o borrar KlipperScreen, todo desde la pantalla. La anterior también vuelve sola si GuppyV no puede arrancar, o al desinstalar:

```sh
curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh -s uninstall
```

**Anycubic Kobra 3** con Debian y Klipper en su placa original (como root):

```sh
curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/kobra3/install.sh | sh
```

## Todo desde la pantalla

- **Settings > System:** resolución (la mejor sale marcada), giro, sitio del botón Print (arriba o abajo), tema (oscuro, medio o claro), color (azul, rojo, verde, morado o rosa) o una de las 31 combinaciones ya hechas (Color Preset), brillo y apagado de pantalla. Si una resolución o un giro no funcionan, a los 15 segundos vuelve a lo anterior.
- **Settings > WiFi, Printers, Spoolman.**
- **Actualizaciones:** al arrancar mira en GitHub si hay versión nueva y pregunta si quieres actualizar (nunca durante una impresión). También puedes hacerlo desde **Settings > Update GuppyV**. Puedes cerrar la ventana: descarga e instala por detrás, y solo se reinicia la pantalla.

**Al imprimir**, toca la boquilla, la cama, la velocidad, el flujo, el ventilador o la bobina para cambiarlos sin salir de la pantalla. El Z offset se ajusta desde Tune, y al acabar te pregunta si quieres guardarlo.

**Parada de emergencia** siempre a la vista en la barra del menú.

**Calibraciones:** Z offset, malla de la cama, input shaper, tornillos de la cama (cuál girar y cuánto; necesita `[screws_tilt_adjust]`), PID (o MPC en Kalico) y más. Una ventana enseña el progreso, con un botón STOP.

**Archivos:** miniatura grande, renombrar y borrar.

El panel MMU aparece solo si la impresora tiene Happy Hare, y el aviso de fin de filamento solo si hay un sensor de filamento en tu `printer.cfg`.

**📖 [Guía de funciones y trucos](docs/GUIA.md):** qué se abre al mantener pulsado, sensores de filamento, Load y Unload, MMU y más.

## Qué está probado

- **Kobra 3 (272x480 vertical):** tamaño principal del diseño; la v16 aún no se ha probado en la impresora.
- **Manta M4P + CB1, 1024x768 horizontal:** v16.5.0 probada en la impresora; la v16.6.0 arregla lo que salió ahí.
- **480x320, 800x480, 1024x600, 1280x720 y sus versiones verticales:** comprobadas en el simulador.

Si algo se ve mal en la tuya, [abre un aviso](https://github.com/jayo38/GuppyV/issues) con una foto. Compilación, opciones y licencia: en el [README en inglés](README.md).
