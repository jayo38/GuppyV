# Guía de GuppyV: funciones y trucos

[English](GUIDE.md) | Español · [Volver al README](../README.es.md)

Lo que no siempre se ve a simple vista. Los nombres de los botones van en inglés, como en la pantalla.

- [Qué necesita tu printer.cfg](#qué-necesita-tu-printercfg)
- [Lo que aparece solo si lo tienes](#lo-que-aparece-solo-si-lo-tienes)
- [Mantener pulsado](#mantener-pulsado)
- [Al imprimir](#al-imprimir)
- [Aviso de fin de filamento](#aviso-de-fin-de-filamento)
- [Extrude, Load y Unload](#extrude-load-y-unload)
- [Varios hotends (Kalico)](#varios-hotends-kalico)
- [MMU (Happy Hare)](#mmu-happy-hare)
- [Otros trucos](#otros-trucos)

## Qué necesita tu printer.cfg

**Casi nada: no hace falta ninguna macro de GuppyV.** Para imprimir, pausar y cancelar hacen falta estas tres secciones. Si ya usas Mainsail o Fluidd con su `mainsail.cfg` o `fluidd.cfg`, seguramente ya las tienes; no las repitas:

```ini
[virtual_sdcard]
path: ~/printer_data/gcodes
[display_status]
[pause_resume]
```

Al pausar o cancelar, el cabezal se aparta solo si lo hacen tus macros `PAUSE` y `CANCEL_PRINT`. Load, Unload, Extrude y Test print no usan macros.

**Que la cama no se enfríe en pausa:** Klipper lo apaga todo a los 10 minutos parado, también en pausa, y la pieza se puede despegar. Con las macros de Mainsail (`mainsail.cfg`), pon `variable_idle_timeout: 43200` en `[gcode_macro _CLIENT_VARIABLE]` (12 horas; al reanudar vuelve a lo normal).

El resto es opcional y va en la tabla siguiente.

## Lo que aparece solo si lo tienes

GuppyV enseña lo que hay en tu configuración. Si no ves algo, suele ser por esto:

| Función | Necesita |
|---|---|
| Aviso de filamento y fila de sensores en Extrude | `[filament_switch_sensor ...]` o `[filament_motion_sensor ...]` en `printer.cfg` |
| Panel MMU | Happy Hare |
| Elegir bobina | Spoolman activado en Moonraker |
| Medir los tornillos de la cama | `[screws_tilt_adjust]` |
| Medir la malla de la cama | `[bed_mesh]` y una sonda |
| Guardar el Z offset | Nada especial: usa la sonda o el final de carrera de tu eje Z |
| Compensar la torsión del eje (Axis Twist) | `[axis_twist_compensation]` |
| Corregir la escuadra (Skew) | `[skew_correction]` |
| Luces | Una sección de LED (por ejemplo `[neopixel ...]`) o `[output_pin ...]` |
| Excluir objetos al imprimir | `[exclude_object]` y un G-code con los objetos marcados |
| Elegir hotend | Kalico (usa sus perfiles PID) |
| Extrude en frío | Kalico (Klipper normal lo rechaza) |
| Input Shaper | Un acelerómetro y `[resonance_tester]`. Usa el `SHAPER_CALIBRATE` de Klipper. Si hay un acelerómetro fijo en cada eje (`accel_chip_x` y `accel_chip_y`), mide los dos seguidos; con uno solo, avisa para moverlo. Los valores puestos a mano duran hasta que Klipper se reinicie |
| Seguir tras un corte de luz | Las macros de `recuperacion.cfg`, que **el instalador no pone** |

## Mantener pulsado

| Dónde | Qué hace |
|---|---|
| Un gate del **MMU**, o Bypass | Abre su editor. Un toque corto lo selecciona |
| **−** y **+** al cambiar un valor o editar Preheat | Sigue cambiando sin soltar |
| **−** y **+** en la malla 3D de la cama | Aplana o exagera el relieve. Un toque corto acerca o aleja |

## Al imprimir

- **Toca un dato para cambiarlo:** boquilla, cama, velocidad, flujo, ventilador o bobina.
- **Z offset:** se ajusta desde **Tune**. Si lo cambias, al terminar o cancelar sale el botón **Save Z offset**. Al guardar, Klipper se reinicia. Si no lo guardas, sigue puesto hasta que Klipper se reinicie. **Test print** imprime cinco cuadros a distinta altura: tocas el que mejor ha quedado y lo guardas, o lo repites ajustándolo a mano.

## Aviso de fin de filamento

**Solo sale si tienes un sensor de filamento en tu `printer.cfg`.** Por ejemplo:

```ini
[filament_switch_sensor mi_sensor]
switch_pin: PB0            # el pin de tu placa
pause_on_runout: False
```

**¿Se pausa la impresión?** Depende del interruptor y de Klipper:

- **Pause on runout** en la pantalla: está arriba en la pantalla de impresión y en la lista de sensores de Extrude. Se cambia en cualquier momento, también imprimiendo y sin reiniciar Klipper. El icono es verde si hay filamento y rojo si no.
  - Con `pause_on_runout: False`, la pausa la manda GuppyV: tiene que estar en marcha. El ajuste se guarda.
  - Con `pause_on_runout: True`, apagarlo desactiva el sensor hasta que Klipper se reinicie.
- `pause_on_runout: False` y el interruptor apagado: sale el aviso y **la impresora sigue imprimiendo**, aunque nadie toque la pantalla.
- `pause_on_runout: True`: Klipper pausa. Es lo que hace si no pones la línea. Sale directamente la ventana de pausa, con los botones apagados hasta que la impresora se para.

**Los botones:**

- **Si sigue imprimiendo:** **Keep printing**, **Pause** o **Cancel print**. Keep printing y la X callan el aviso hasta que acabe esa impresión.
- **Si está en pausa:** **Load**, **Resume** o **Cancel print**. Load y Resume calientan antes a la temperatura de la impresión. Resume vuelve siempre a la boquilla y la cama que llevaba antes de la pausa; si quieres otras, cámbialas después de reanudar. Resume funciona aunque el sensor diga que no hay filamento.
- **Cancel print** siempre pregunta antes.

**¿Un sensor falla?** En **Extrude**, toca la fila del sensor y apágalo. No avisará hasta que Klipper se reinicie. El **ojo** solo lo quita de la fila: si se queda sin filamento, sale el primero, en naranja. Con más de dos, desliza la fila de lado.

El aviso sale cuando el sensor pasa de «hay» a «no hay» filamento. No sale con el MMU activado, porque Happy Hare ya lleva los suyos, ni por un sensor de cortador (con `cut`, `corte` o `cortador` en el nombre).

## Extrude, Load y Unload

- **Extrude y Retract** solo mueven el motor, con **Length** y **Speed**. No calientan. Cada toque suma otro movimiento a la cola; para cortarlos está STOP. Por debajo de 170 °C preguntan antes. Con filamento dentro, moverlo en frío puede morderlo: úsalo para probar el motor sin filamento.
- **Hotend target:** toca una temperatura y calienta. **Cooldown** apaga y quita la marca.
- **Load y Unload** preguntan qué filamento es y calientan a su temperatura. Al acabar, vuelven a la que había antes. No usan Length ni Speed.
  - **Load** mete 150 mm. Con el **engranaje** del botón eliges cuántos y a qué temperatura; con una temperatura fija ya no pregunta el filamento. Los milímetros valen también para el Load del aviso de falta de filamento.
  - **Unload** empuja 20 mm y saca 100.
  - Se pueden parar con **Stop**.
- **Other** usa la temperatura de **Settings > System > Def. Temp**.

## Varios hotends (Kalico)

Cada hotend necesita su propio PID. En **Extrude**, toca el nombre que sale debajo de **Hotend**:

- **Elegir:** toca el que tienes puesto. GuppyV lo recuerda aunque apagues la impresora, también si lo cambias desde Mainsail con `PID_PROFILE LOAD=nombre HEATER=extruder`.
- **Add:** nombre, boquilla y temperatura. Calibra y, al guardar, reinicia Klipper. Monta antes el hotend, con la impresora apagada, y empieza en frío.
- **Lápiz:** cambia el nombre en la pantalla.

**Heater PID** calibra siempre el hotend elegido. Si el nuevo lleva otro sensor de temperatura, hay que cambiarlo también en `printer.cfg`.

## MMU (Happy Hare)

- **Extrude** está dentro del panel MMU. Su Load y su Unload los hace el MMU, salvo en Bypass.

- **Toque corto** en un gate: lo selecciona.
- **Mantener pulsado** un gate: cambia su material, color, estado y bobina de Spoolman.
- **Mantener pulsado Bypass:** elige la bobina que metes a mano, para que Spoolman cuente lo que gastas.
- **Recover:** si el MMU se ha perdido, revisa los sensores o le dices tú si hay filamento cargado.
- Mientras imprime está bloqueado; en pausa se puede usar.

## Otros trucos

- **Archivos:** selecciona un G-code y toca el lápiz para renombrarlo o borrarlo.
- **Preheat:** el lápiz cambia las temperaturas de cada material.
- **Macros:** en **All Macros**, toca la estrella para añadir una a favoritos. Toca el nombre para ver sus parámetros.
- **Malla 3D:** arrastra con el dedo para girarla.
- **WiFi > Low Latency:** quita el ahorro de energía del WiFi, para una conexión más estable. En algunas placas también apaga el Bluetooth.
- **Settings > System:** resolución, giro, colores y sitio del botón Print.

¿Falta algo o no funciona como dice aquí? [Abre un aviso](https://github.com/jayo38/GuppyV/issues).
