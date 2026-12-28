# GuppyV guide: features and tips

English | [Español](GUIA.md) · [Back to the README](../README.md)

The things that are not always obvious at first sight.

- [What your printer.cfg needs](#what-your-printercfg-needs)
- [Things that only show up if you have them](#things-that-only-show-up-if-you-have-them)
- [Press and hold](#press-and-hold)
- [While printing](#while-printing)
- [Filament runout warning](#filament-runout-warning)
- [Extrude, Load and Unload](#extrude-load-and-unload)
- [Several hotends (Kalico)](#several-hotends-kalico)
- [MMU (Happy Hare)](#mmu-happy-hare)
- [More tips](#more-tips)

## What your printer.cfg needs

**Almost nothing: no GuppyV macros are required.** Printing, pausing and cancelling need these three sections. If you already use Mainsail or Fluidd with its `mainsail.cfg` or `fluidd.cfg`, you most likely have them; don't add them twice:

```ini
[virtual_sdcard]
path: ~/printer_data/gcodes
[display_status]
[pause_resume]
```

When you pause or cancel, the head only moves away if your `PAUSE` and `CANCEL_PRINT` macros do it. Load, Unload, Extrude and Test print don't use macros.

**Keep the bed hot while paused:** Klipper turns every heater off after 10 minutes idle, also in a pause, and the part can come loose. With Mainsail's macros (`mainsail.cfg`), set `variable_idle_timeout: 43200` in `[gcode_macro _CLIENT_VARIABLE]` (12 hours; it goes back to normal on resume).

Everything else is optional and listed in the next table.

## Things that only show up if you have them

GuppyV shows what is in your configuration. If something is missing, this is usually why:

| Feature | Needs |
|---|---|
| Filament warning and sensor row in Extrude | `[filament_switch_sensor ...]` or `[filament_motion_sensor ...]` in `printer.cfg` |
| MMU panel | Happy Hare |
| Choosing a spool | Spoolman enabled in Moonraker |
| Measuring the bed screws | `[screws_tilt_adjust]` |
| Measuring the bed mesh | `[bed_mesh]` and a probe |
| Saving the Z offset | Nothing special: it uses the probe or the endstop of your Z axis |
| Axis Twist compensation | `[axis_twist_compensation]` |
| Skew correction | `[skew_correction]` |
| Lights | An LED section (for example `[neopixel ...]`) or `[output_pin ...]` |
| Excluding objects while printing | `[exclude_object]` and a G-code with labeled objects |
| Choosing the hotend | Kalico (uses its PID profiles) |
| Cold extrusion | Kalico (mainline Klipper refuses it) |
| Input Shaper | An accelerometer and `[resonance_tester]`. It uses Klipper's own `SHAPER_CALIBRATE`. With one accelerometer fixed on each axis (`accel_chip_x` and `accel_chip_y`) it measures both in a row; with only one, it tells you when to move it. Values set by hand last until Klipper restarts |
| Resuming after a power cut | The macros in `recuperacion.cfg`, which **the installer does not add** |

## Press and hold

| Where | What it does |
|---|---|
| An **MMU** gate, or Bypass | Opens its editor. A short tap selects it |
| **−** and **+** when changing a value or editing Preheat | Keeps changing while you hold |
| **−** and **+** in the 3D bed mesh | Flattens or exaggerates the relief. A short tap zooms |

## While printing

- **Touch a value to change it:** nozzle, bed, speed, flow, fan or spool.
- **Z offset:** adjust it from **Tune**. If you change it, a **Save Z offset** button appears when the print ends or is cancelled. Saving restarts Klipper. If you don't save it, it stays applied until Klipper restarts. **Test print** prints five squares at different heights: tap the best one to save it, or print it again while adjusting by hand.

## Filament runout warning

**It only appears if you have a filament sensor in your `printer.cfg`.** For example:

```ini
[filament_switch_sensor my_sensor]
switch_pin: PB0            # the pin on your board
pause_on_runout: False
```

**Does the print pause?** It depends on the switch and on Klipper:

- **Pause on runout** on the screen: at the top of the print screen and in the sensor list in Extrude. Change it at any time, even while printing, with no Klipper restart. The icon is green with filament and red without.
  - With `pause_on_runout: False`, GuppyV sends the pause, so it must be running. The setting is saved.
  - With `pause_on_runout: True`, switching it off disables the sensor until Klipper restarts.
- `pause_on_runout: False` with the switch off: the warning appears and **the printer keeps printing**, even if nobody touches the screen.
- `pause_on_runout: True`: Klipper pauses. This is what it does if you leave the line out. The paused window comes up straight away, with its buttons off until the printer stops.

**The buttons:**

- **Still printing:** **Keep printing**, **Pause** or **Cancel print**. Keep printing and the X silence the warning until that print ends.
- **Paused:** **Load**, **Resume** or **Cancel print**. Load and Resume first heat back to the print temperature. Resume always goes back to the nozzle and bed temperatures the print had before the pause; to use others, change them after resuming. Resume works even if the sensor says there is no filament.
- **Cancel print** always asks first.

**Faulty sensor?** In **Extrude**, tap the sensor row and turn it off. It won't warn until Klipper restarts. The **eye** only hides it from the row: if it runs out of filament, it shows up first, in orange. With more than two, swipe the row sideways.

The warning appears when the sensor goes from "filament" to "no filament". It stays quiet while the MMU is enabled, because Happy Hare has its own warnings, and for cutter sensors (with `cut`, `corte` or `cortador` in the name).

## Extrude, Load and Unload

- **Extrude and Retract** only move the motor, using **Length** and **Speed**. They don't heat. Each tap queues another move; use STOP to cut them short. Below 170 °C they ask first. Moving filament while cold can grind it: use this to test the motor without filament.
- **Hotend target:** tap a temperature to heat to it. **Cooldown** turns the heater off and clears the mark.
- **Load and Unload** ask which filament it is and heat to its temperature. When done, they go back to the previous one. They don't use Length or Speed.
  - **Load** feeds 150 mm. The **gear** on the button sets how many and at what temperature; with a fixed temperature it no longer asks for the filament. The length also applies to Load in the no-filament window.
  - **Unload** pushes 20 mm and pulls 100 out.
  - You can end either with **Stop**.
- **Other** uses the temperature in **Settings > System > Def. Temp**.

## Several hotends (Kalico)

Each hotend needs its own PID. In **Extrude**, tap the name under **Hotend**:

- **Choose:** tap the one you have fitted. GuppyV remembers it even if you turn the printer off, also when you change it from Mainsail with `PID_PROFILE LOAD=name HEATER=extruder`.
- **Add:** name, nozzle and temperature. It calibrates and, when you save, restarts Klipper. Fit the hotend first, with the printer off, and start cold.
- **Pencil:** changes the name on the screen.

**Heater PID** always calibrates the chosen hotend. If the new one has a different temperature sensor, change it in `printer.cfg` too.

## MMU (Happy Hare)

- **Extrude** is inside the MMU panel. Its Load and Unload are done by the MMU, except in Bypass.

- **Short tap** on a gate: selects it.
- **Press and hold** a gate: change its material, color, status and Spoolman spool.
- **Press and hold Bypass:** choose the spool you feed by hand, so Spoolman counts what you use.
- **Recover:** if the MMU lost track, let it check the sensors or tell it whether filament is loaded.
- It is locked while printing; you can use it while paused.

## More tips

- **Files:** select a G-code and tap the pencil to rename or delete it.
- **Preheat:** the pencil changes the temperatures of each material.
- **Macros:** in **All Macros**, tap the star to add one to your favorites. Tap the name to see its parameters.
- **3D mesh:** drag with your finger to rotate it.
- **WiFi > Low Latency:** turns off WiFi power saving for a steadier connection. On some boards it also turns Bluetooth off.
- **Settings > System:** resolution, rotation, colors and place of the Print button.

Is something missing, or not working as described here? [Open an issue](https://github.com/jayo38/GuppyV/issues).
