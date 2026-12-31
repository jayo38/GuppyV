# GuppyV

**A light, modern touch screen for Klipper printers.** English | [Español](README.es.md)

GuppyV is an alternative to KlipperScreen: big buttons made for fingers, everything set from the screen, and no desktop (X11) or Python running behind it. It fills the screen in landscape or portrait, and includes a full **MMU panel for Happy Hare**.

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
  <img src="docs/guppyv/colors.png" width="810" alt="Mix any theme with any accent color"><br>
  <em>Mix any theme with any accent color.</em>
</p>
<p align="center">
  <img src="docs/guppyv/presets.png" width="810" alt="31 color presets in Settings > System > Color Preset"><br>
  <em>31 color presets in Settings > System > Color Preset. <a href="docs/themes/README.md">See each one on six screens</a>.</em>
</p>

## Install

You need Klipper (or Kalico) with Moonraker, a Debian-based system with systemd (MainsailOS, Raspberry Pi OS, Armbian...), and a touch screen. Connect to the printer by SSH and paste one line:

```sh
curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh
```

The installer finds your screen, uses its full resolution, and tries to keep the orientation it had (if not, change it in Settings > System > Rotation). The first time, touch the 3 crosses to calibrate. That's all.

**Do I have to change my `printer.cfg`?** Usually not: no GuppyV macros are needed. [What it needs and what is optional](docs/GUIDE.md#what-your-printercfg-needs).

**Already using KlipperScreen, HelixScreen or another screen?** The installer finds it, asks you, and only switches it off. Home then shows a small **Keep GuppyV?** button: keep GuppyV, go back to the old screen, or delete KlipperScreen, all by touch. The old screen also comes back by itself if GuppyV cannot start, or when you uninstall:

```sh
curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh -s uninstall
```

**Anycubic Kobra 3** running Debian + Klipper on its original board (as root):

```sh
curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/kobra3/install.sh | sh
```

## Set everything from the screen

- **Settings > System:** resolution (the best one is marked), rotation, place of the Print button (top or bottom), theme (Dark / Medium / Light), accent color (blue, red, green, purple or pink), or one of 31 ready-made color presets, brightness and display sleep. If a new resolution or rotation doesn't work, GuppyV goes back to the previous one after 15 seconds.
- **Settings > WiFi, Printers, Spoolman.**
- **Updates:** at startup it checks GitHub for a new version and asks whether to update (never during a print). You can also use **Settings > Update GuppyV**. You can close the window: it downloads and installs in the background, and only the screen restarts.

## What it does

- **Home:** real printer status, temperatures, chart (landscape), print progress and ETA.
- **Emergency stop** always in the menu bar.
- **Move, Extrude, Fans, Preheat** (PLA, PETG, ABS/ASA and TPU, editable).
- **Print:** file list with big thumbnails, rename, delete, pause, cancel and exclude objects. While printing, touch the nozzle, bed, speed, flow, fan or spool to change it without leaving the screen. Z offset is adjusted from Tune, and you are asked whether to save it when the print ends.
- **Tune:** Z offset, bed mesh with 3D view, LEDs, power and **Maintenance**: step by step help for a cold pull or plastic stuck to the nozzle.
- **Calibration:** Z offset, bed mesh, input shaper, bed screws (which one to turn and how much, needs `[screws_tilt_adjust]`), PID (or MPC in Kalico) and more. A window shows the progress, with a STOP button.
- **Macros** with favorites and **Console** with keyboard.
- **MMU (Happy Hare):** appears by itself if your printer has one. Load, unload, eject, recover, edit each gate (material, color, spool) and see why it paused.
- **Filament runout warning:** only if you have a filament sensor in your `printer.cfg`.

**📖 [Guide: features and tips](docs/GUIDE.md):** what press and hold opens, filament sensors, Load and Unload, MMU and more.

## Screens and boards

| | Status |
|---|---|
| Anycubic Kobra 3, 272x480 portrait | Main design size; v16 not tested yet on the printer |
| BTT Manta M4P + CB1, 1024x768 landscape | v16.5.0 tried on the printer; v16.6.0 fixes what was found there |
| 480x320, 800x480, 1024x600, 1280x720 and their portrait versions | Checked in the simulator |

It needs an ARM board able to run 32-bit programs (the installer checks it before changing anything) and a screen available as `/dev/fb0`. If something looks wrong on yours, please [open an issue](https://github.com/jayo38/GuppyV/issues) with a photo and this log:

```sh
curl -fsSL https://raw.githubusercontent.com/jayo38/GuppyV/guppyv/universal/install.sh | sudo sh -s log
```

<details>
<summary>Options for unusual hardware</summary>

Write them after `sudo`, for example `| sudo TOUCH=/dev/input/event2 sh`:

- `SCREEN=/dev/fb1`: another screen.
- `TOUCH=/dev/input/event2`: another touch device.
- `PORT=7126`: another Moonraker port.
- `KS=name`: the service that uses the screen now, if the installer doesn't find it.
- `YES=1`: don't ask anything.
</details>

## Build

```sh
sudo apt-get install gcc-arm-linux-gnueabihf g++-arm-linux-gnueabihf cmake git
git clone --recurse-submodules https://github.com/jayo38/GuppyV.git
cd GuppyV
(cd spdlog && git apply ../patches/0002-spdlog_fmt_initializer_list.patch)
(cd lvgl && git apply ../patches/0003-lvgl-dpi-text-scale.patch)

export CROSS_COMPILE=arm-linux-gnueabihf- CC=arm-linux-gnueabihf-gcc CXX=arm-linux-gnueabihf-g++
export GUPPY_SMALL_SCREEN=1 EVDEV_CALIBRATE=1 GUPPYSCREEN_VERSION=GuppyV-dev
make wpaclient && make libhv.a && make libspdlog.a && make -j2
```

Simulator (Linux or WSL): `./sim.sh`. For another size: `GUPPY_SIM_SIZE=800x480 ./sim.sh`.

## Credits and license

GPL-3.0, like the original project (see [LICENSE](LICENSE)). GuppyV is built on GuppyScreen by [ballaswag](https://github.com/ballaswag/guppyscreen) and [coreflake1](https://github.com/coreflake1/guppyscreen), and on LVGL. Thank you! Original README: [README.upstream.md](README.upstream.md).
