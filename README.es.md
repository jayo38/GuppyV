# GuppyV

**Una pantalla táctil ligera y moderna para impresoras con Klipper.** [English](README.md) | Español

GuppyV es una alternativa a KlipperScreen: botones grandes para el dedo, todo se ajusta desde la pantalla, y sin escritorio (X11) ni Python por detrás. Llena la pantalla en horizontal o en vertical e incluye un **panel MMU para Happy Hare**.

<p align="center">
  <img src="docs/guppyv/h-home.png" width="400">
  <img src="docs/guppyv/h-print.png" width="400">
  <img src="docs/guppyv/h-move.png" width="400">
  <img src="docs/guppyv/h-mmu.png" width="400">
</p>

## Instalar

Hace falta Klipper (o Kalico) con Moonraker, un sistema Debian con systemd (MainsailOS, Raspberry Pi OS, Armbian...) y una pantalla táctil. Entra por SSH y pega una línea:

```sh
curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh
```

El instalador detecta tu pantalla, usa su resolución completa y mantiene la orientación que tenía KlipperScreen. La primera vez, toca las 3 cruces para calibrar. Nada más.

**KlipperScreen no se borra, solo se apaga.** Vuelve sola si GuppyV no puede arrancar, o al desinstalar:

```sh
curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh -s uninstall
```

**Anycubic Kobra 3** con Debian y Klipper en su placa original (como root):

```sh
curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/kobra3/install.sh | sh
```

## Todo desde la pantalla

- **Settings > System:** resolución (la recomendada sale marcada), giro, tema, color, brillo y apagado de pantalla. Si una resolución o un giro no funcionan, a los 15 segundos vuelve a lo anterior.
- **Settings > WiFi, Printers, Spoolman.**
- **Settings > Update GuppyV:** baja la última versión y se reinicia.

El panel MMU aparece solo si la impresora tiene Happy Hare.

## Qué está probado

- **Kobra 3 (272x480 vertical):** en uso diario.
- **Manta M4P + CB1:** probada en ventana de 272x480; a pantalla completa es nuevo en la v16.2.0.
- **480x320, 800x480, 1024x600, 1280x720 y sus versiones verticales:** nuevas en la v16.2.0, comprobadas en el simulador.

Si algo se ve mal en la tuya, [abre un aviso](https://github.com/jayo38/GuppyV/issues) con una foto. Compilación, opciones y licencia: en el [README en inglés](README.md).
