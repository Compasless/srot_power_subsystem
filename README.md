# SROT Power Subsystem

**Local magnetic thruster power control. Calibrated battery telemetry for the SROT stack.**

[![Firmware and logic tests](https://github.com/Compasless/srot_power_subsystem/actions/workflows/firmware.yml/badge.svg)](https://github.com/Compasless/srot_power_subsystem/actions/workflows/firmware.yml)

![The power board switches the thruster pack locally and reports voltage and kill state to Hengla, which serves Arati ROS 2 and Bondor](docs/media/system.svg)

Firmware for the **ESP32-C3 power distribution board** in the Compasless SROT
ecosystem. A bare **A3144 Hall sensor** enables thruster power through a MOSFET
while a magnet is present. An analog power-module divider measures the
**4S Li-ion thruster battery**, and ESP-NOW carries its calibrated voltage
and physical power-cut indication to **SROT**, running **Hengla** firmware.

The companion's perception and missions stay in
[`arati_ws`](https://github.com/Compasless/arati_ws), real-time control stays in
Hengla, and operator tools stay in **Bondor**. The power switch works locally
without any of those links. It does not generate DShot or replace the ESCs.

## At a glance

| Property | Installed configuration |
|---|---|
| Hall input | **D2 = GPIO4**, active LOW |
| MOSFET enable | **D1 = GPIO3**, active HIGH |
| Voltage input | **D0 = GPIO2**, ADC1_CH2 |
| Switching | Boot OFF; 50 ms stable magnet to enable; next absent sample cuts power |
| Battery sensing | Calibrated millivolts, 10 ms sampling, 500 ms averaging |
| Divider factor | **9.2346**, measured against a **14.34 V** meter reference |
| Telemetry | ESP-NOW channel 1, power frames at 4 Hz, optional hull pressure at 1 Hz |
| Diagnostics | Native USB serial, **115200 baud, 4 Hz**, without waiting for a monitor |
| Companion path | Power board → Hengla → MAVLink → Arati / Bondor |

**Bench evidence:** eight device logic tests passed, both Hall states were
captured, the operator confirmed operation, and post-calibration voltage
averaged **14.3476 V** against the **14.34 V** reference. Live end-to-end
ROS/Bondor delivery is a separate acceptance check; see the
[validation record](docs/VALIDATION.md).

## Start here

Clone the default branch, open its `platformio.ini` in VS Code/PlatformIO,
and use the C3's current serial port:

```bash
git clone https://github.com/Compasless/srot_power_subsystem.git
cd srot_power_subsystem
pio run -e esp32c3
# Disconnect thruster power before flashing.
pio run -e esp32c3 -t upload --upload-port COM10
pio device monitor --port COM10 --baud 115200 --dtr 0 --rts 0
```

COM10 was the commissioning port, not a required identity. Select the power
board's port, not Hengla's USB port. GPIO labels vary across C3 boards: use
the confirmed map below rather than assuming D2 means GPIO2.

| Guide | Contents |
|---|---|
| [Wiring](#wiring) | Hall supply/output, MOSFET gate, voltage divider and ground |
| [Behavior and serial output](#behavior-and-serial-output) | Filtering, boot behavior, watchdog and diagnostics |
| [Voltage calibration](#voltage-calibration) | Formula, installed factor and recalibration |
| [Stack integration](docs/INTEGRATION.md) | Hengla ingest, MAVLink, ROS topics, Bondor/LoRa, freshness and arm gates |
| [Validation record](docs/VALIDATION.md) | Measured results, eight test cases and checks still to run |

## The ecosystem

| Repository | Responsibility |
|---|---|
| **srot_power_subsystem** — this repository | Physical magnetic power switch, battery divider, ESP-NOW transmitter |
| [srot-control-board](https://github.com/Compasless/srot-control-board) | **Hengla** flight controller and RP2350 thruster/RPM co-processor |
| [srot-ground-station](https://github.com/Compasless/srot-ground-station) | **Bondor** desktop GCS and ESP32-C3 LoRa bridge |
| [srot-esc-flasher](https://github.com/Compasless/srot-esc-flasher) | Bench ESC programming interface |
| [srot-esc-firmware](https://github.com/Compasless/srot-esc-firmware) | ESC firmware source and hardware targets |
| [srot-esc-configurator](https://github.com/Compasless/srot-esc-configurator) | Browser ESC configuration/programming tools |
| [arati_ws](https://github.com/Compasless/arati_ws) | Independent ROS 2 autonomy stack, missions, perception and companion safety gates |

Arati's existing `/arati/thruster_pack` and `/arati/safety` publications
consume Hengla telemetry. No ROS node opens this power board's diagnostic
port or receives ESP-NOW directly. Battery 1 remains the electronics pack;
Battery 2 is the thruster pack. The [integration guide](docs/INTEGRATION.md)
names the actual source paths and the different freshness windows.

## Repository map

```text
srot_power_subsystem/
├── src/main.cpp                 GPIO, ADC, ESP-NOW and nonblocking serial loop
├── include/config.h             Installed GPIO map, timings and divider factor
├── include/power_logic.h        Hall qualification and voltage validity/averaging
├── shared/espnow_proto.h        Mirrored Hengla wire contract
├── test/test_logic/test_main.cpp Logic and wire checks shared by native and device runners
├── platformio.ini               esp32c3 application/device tests and native tests
├── docs/INTEGRATION.md           Hengla, Arati, Bondor and ESC-stack boundaries
├── docs/VALIDATION.md            Bench evidence and acceptance checks
└── .github/workflows/firmware.yml Builds, tests and protocol-mirror verification
```

## Wiring

The installed board's labels map **D0/D1/D2 to GPIO2/GPIO3/GPIO4**,
as confirmed on the hardware. D labels are not raw GPIO numbers; other
ESP32-C3 SuperMini variants may use different labels.

| Signal | Pin | Behavior |
|---|---|---|
| A3144 output | D2 / GPIO4 | LOW = magnet present; input pull-up enabled |
| MOSFET driver enable | D1 / GPIO3 | HIGH = power ON; LOW = OFF |
| Power-module voltage signal | D0 / GPIO2 / ADC1_CH2 | Divided analog voltage, never battery positive |
| BME280 SDA / SCL (optional) | GPIO8 / GPIO9 | Generic ESP32-C3 I²C, 100 kHz, 3.3 V pull-ups |
| BME280 power (optional) | 3.3 V / GND | Common ground. I²C addresses 0x76 and 0x77 are probed. |
| Signal ground | GND | Common with sensor, module and MOSFET driver |

The BME280 pressure port measures the air inside the hull. If the breakout
exposes CSB, pull it up to 3.3 V for I²C. GPIO8 and GPIO9 are boot strapping
pins. Use pull-ups to 3.3 V and keep external hardware from holding either
line low during a normal reset.

Use a driver suitable for 3.3 V enable logic and the actual thruster current.
Fit a physical gate/enable **pulldown** (typically 10 kOhm) to keep power OFF
during reset, flashing or MCU power loss. Power the MCU and measurement module
upstream of the switched thruster output.

The original A3144 has an active-low open-collector output and a 4.5–24 V
supply specification. Supply it appropriately but pull its **output to 3.3 V**
(typically 4.7–10 kOhm). Remove/level-shift a breakout's 5 V output pull-up;
the ESP32 GPIO must not receive 5 V. Check your actual sensor's pinout.

The voltage input D0/GPIO2 is a
[boot strapping pin](https://documentation.espressif.com/esp32-c3_datasheet_en.pdf).
Qualify cold boots/resets with the divider connected across its operating range.
Software cannot fix a pre-boot strap conflict. The Hall input D2/GPIO4 is
not GPIO2.

Check the module's maximum signal voltage before connecting it. Keep D0
below **2.45 V** for this firmware's measurement range, adding a divider if
needed, and never exceed the GPIO electrical rating. A 100 nF capacitor from
D0 to GND near the MCU helps reject switching noise. See
[Espressif's ADC documentation](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/adc.html).

## Behavior and serial output

Power defaults OFF before serial/radio initialization. A magnet must hold the
Hall input LOW continuously for **50 ms** to enable power. A HIGH reading
cuts power on the next loop pass with **no OFF debounce**. Each pass yields
for 1 ms; a sampling gap of 20 ms or more restarts enable qualification.
Unplugging the Hall output reads OFF with the pull-up. A short to ground
looks like a magnet and cannot be distinguished by this digital input.

A one-second task watchdog resets a stalled loop; the output can remain ON
until that reset, and the external pulldown is required. This is not a hardware
emergency-stop guarantee. ESP-NOW loss does not control the local switch.
Failed radio initialization retries every two seconds only while power is OFF.

USB serial prints at **115200 baud, 4 Hz**:

```text
hall=0 magnet=YES power=ON adc=1554 mV battery=14.348 V voltage=OK radio=UP queued=123 errors=0 err=0 hull=1013.2 hPa
```

`hall` is the raw sensor level; `power` is the commanded enable, with no
MOSFET feedback. `queued` counts accepted broadcast submissions, **not SROT
reception**; `err` is the latest ESP-IDF radio result. USB output never waits
for a monitor; lines are dropped if the output buffer is full.
The BME280 reports absolute hull pressure in hPa. A missing sensor or invalid
reading shows `hull=-- hPa`. Sensor I²C and retries run in a separate,
lower-priority task. The Hall loop does not wait for pressure.

## Voltage calibration

`analogReadMilliVolts()` applies chip ADC calibration with 12-bit resolution
and 11 dB attenuation. Samples every 10 ms are averaged over 500 ms:

```text
battery volts = average ADC millivolts / 1000 * VOLTAGE_DIVIDER_RATIO
```

`include/config.h` uses the installed board's calibrated ratio of **9.2346**.
With the previous ratio of 10.1, 24 serial samples averaged 15.6838 V while
the operator's multimeter measured **14.34 V**:
`10.1 * 14.34 / 15.6838 = 9.2346`. This is a single-point calibration;
verify at other pack voltages and recalibrate after changing the module/divider.
A standard 4S Li-ion pack charges to 16.8 V (4.2 V/cell).

1. Measure pack voltage and D0-to-GND voltage with a multimeter.
2. Set `VOLTAGE_DIVIDER_RATIO = pack_voltage / D0_voltage`, rebuild and flash.
3. Fine-adjust with `new_ratio = old_ratio * meter_voltage / serial_voltage`.
4. Check at multiple pack voltages and while switching the MOSFET.

Include any additional divider in that ratio. Leave SROT's `PM2_VMULT=1.0`
when calibrating this sender to avoid applying the correction twice.

Samples below 100 mV or at/above 2450 mV invalidate voltage immediately;
recovery requires a clean averaging window. Averages expire after 1000 ms.
Invalid voltage is sent as **0 V**, while kill indication continues. SROT
already interprets 0 V as a missing battery and disables compensation and
low-battery checks. A floating ADC wire can still look plausible; use hardware
biasing if open-wire detection is required. Voltage never overrides Hall control.

## ESP-NOW and SROT setup

`shared/espnow_proto.h` mirrors the same header in `srot-control-board`.
CI checks the mirror against Hengla `main` (normalizing line endings).
Preserve the mirror when changing either repository. The existing
wire format and receiver firmware are compatible:

| Field | Wire representation |
|---|---|
| `magic` | uint8, `0x53` |
| `thruster_kill` | uint8, 0 = enabled, 1 = power cut |
| `aux_voltage` | float32, little endian, thruster battery volts |

The packed **6-byte** frame broadcasts to `FF:FF:FF:FF:FF:FF` on **channel 1
at 4 Hz**, Wi-Fi STA, no AP association, power saving disabled. There is no
encryption or delivery ACK. Disable any old `second-board` sender on that channel
to prevent interleaved readings; SROT accepts packets from either sender.

Fresh hull pressure uses a separate versioned four-byte frame about once per
second. Older SROT firmware ignores it. SROT's rounded badge between the
title and the electronics voltage shows gauge pressure to 0.1 kPa relative
to a saved open-hull reference. Set `HULL_REF_KPA=-1` in Bondor while
disarmed with the hull vented to take a fresh zero. The C3's USB log still
shows absolute pressure in hPa. The badge shows `P --` after 2.5 seconds
without a valid packet. No pressure reading is required to use the power
switch or the flight controller.

Both sender and Hengla receiver set Arduino's sleep preference before enabling
STA. The framework's delayed station-start handler therefore keeps modem sleep
disabled. Radio setup also checks the native channel and power-save calls.

| SROT parameter | Setting |
|---|---|
| `PM2_SRC` | 2, thruster Battery 2 from ESP-NOW |
| `ESPNOW_EN` | 0 = auto with `PM2_SRC=2`; 1 = force ON; -1 = force OFF |
| `PM2_VMULT` | 1.0 initially; optional receiver trim |
| `MOT_BAT_V_MAX` | 16.8 for standard 4S, if compensation is wanted after calibration |

The receiver's `src/drivers/espnow_link.cpp` checks size/magic and expires
packets after **2000 ms**. `task_lora_sd.cpp` applies `PM2_VMULT` and publishes
voltage/freshness and kill indication. Voltage feeds PM2 telemetry,
arming/low-battery checks and mixer compensation. Hengla's fresh-kill pre-arm
check refuses arming when `ARMING_CHECK=1` and the Hall board reports power cut,
including when the voltage measurement is invalid. The MOSFET cuts power
independently of SROT arming/modes. On link loss
SROT clears the stale kill indication; that is not proof of live power.
Existing receiver tuning survives; verify its low-battery threshold after
calibrating this sender.

## Build, test and upload

Open this repository's `platformio.ini` in VS Code/PlatformIO. The DevKitM-1
profile targets the SuperMini's ESP32-C3, 4 MB flash and native USB Serial/JTAG;
the application uses the explicit GPIOs above.

```console
pio run -e esp32c3
pio test -e native
pio test -e esp32c3 --upload-port COM10 --test-port COM10
pio run -e esp32c3 -t upload --upload-port COM10
pio device monitor --port COM10 --baud 115200
```

Use the C3's current COM port. Disconnect thruster power before testing/flashing.
Tests keep D1 LOW and exercise virtual inputs; **reflash the application after
tests**. If uploading cannot connect, hold BOOT, tap RESET, release BOOT, then upload.
The native tests require a desktop GCC/G++ toolchain and never touch the board.
CI runs them on Linux and also compiles the ESP32-C3 device test image.

Before connecting thrusters, measure D1: absent magnet -> LOW; held magnet
for 50 ms -> HIGH; removal -> LOW. Test sensor unplugging, chatter, both boot
states and unplugged USB. Verify Battery 2/kill indication on SROT and that
voltage withdraws when this sender stops. Builds and logic tests do not verify
electrical switching, calibration or receiver delivery.

## Repository workflow

This is the sixth independent SROT checkout, visible in the workbench as
`repos/srot_power_subsystem`. Run `python tools/srot_repos.py pull` from the
workbench first. Develop and publish on `main`, which is the default checkout.
The user retired `r_n_d`. Contributions to independently owned projects such
as `arati_ws` go through a fork and a PR to their `main`; their maintainers
review and merge them. Preserve the shared wire contract and describe any
cross-repository impact in the commit and integration documentation.

## Licence

[Apache License 2.0](LICENSE). Copyright 2026 Rakibul Islam and Muhammad Fahim Faisal (Compasless).

Use it, change it, sell what you build with it. Keep the copyright and [NOTICE](NOTICE), and say what you changed. The licence doesn't cover the Compasless, SROT, Hengla or Bondor names, beyond saying where the code came from.

It comes with no warranty. This code moves real thrusters: what you build with it, and what that does, is your responsibility and not ours.
