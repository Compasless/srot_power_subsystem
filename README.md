# SROT power subsystem

ESP32-C3 SuperMini firmware: an A3144 magnetic switch controls thruster power
through a MOSFET; an analog divider measures the **4S Li-ion thruster battery**
and broadcasts voltage and power-cut indication to
[srot-control-board](https://github.com/Compasless/srot-control-board).

## Wiring

The installed board's labels map **D0/D1/D2 to GPIO2/GPIO3/GPIO4**,
as confirmed on the hardware. D labels are not raw GPIO numbers; other
ESP32-C3 SuperMini variants may use different labels.

| Signal | Pin | Behavior |
|---|---|---|
| A3144 output | D2 / GPIO4 | LOW = magnet present; input pull-up enabled |
| MOSFET driver enable | D1 / GPIO3 | HIGH = power ON; LOW = OFF |
| Power-module voltage signal | D0 / GPIO2 / ADC1_CH2 | Divided analog voltage, never battery positive |
| Signal ground | GND | Common with sensor, module and MOSFET driver |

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
hall=1 magnet=NO power=OFF adc=1584 mV battery=15.998 V voltage=OK radio=UP queued=20 errors=0 err=0
```

`hall` is the raw sensor level; `power` is the commanded enable, with no
MOSFET feedback. `queued` counts accepted broadcast submissions, **not SROT
reception**; `err` is the latest ESP-IDF radio result. USB output never waits
for a monitor; lines are dropped if the output buffer is full.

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

`shared/espnow_proto.h` is a byte-for-byte copy from `srot-control-board` at
`ecf8840`. Preserve the mirror when changing either repository. The existing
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

| SROT parameter | Setting |
|---|---|
| `PM2_SRC` | 2, thruster Battery 2 from ESP-NOW |
| `ESPNOW_EN` | 0 = auto with `PM2_SRC=2`; 1 = force ON; -1 = force OFF |
| `PM2_VMULT` | 1.0 initially; optional receiver trim |
| `MOT_BAT_V_MAX` | 16.8 for standard 4S, if compensation is wanted after calibration |

The receiver's `src/drivers/espnow_link.cpp` checks size/magic and expires
packets after **2000 ms**. `task_lora_sd.cpp` applies `PM2_VMULT` and publishes
voltage/freshness and kill indication. Voltage feeds PM2 telemetry,
arming/low-battery checks and mixer compensation. The kill flag is **display
only**: the MOSFET cuts power independently of SROT arming/modes. On link loss
SROT clears the stale kill indication; that is not proof of live power.
Existing receiver tuning survives; verify its low-battery threshold after
calibrating this sender.

## Build, test and upload

Open this repository's `platformio.ini` in VS Code/PlatformIO. The DevKitM-1
profile targets the SuperMini's ESP32-C3, 4 MB flash and native USB Serial/JTAG;
the application uses the explicit GPIOs above.

```console
pio run -e esp32c3
pio test -e esp32c3 --upload-port COM10 --test-port COM10
pio run -e esp32c3 -t upload --upload-port COM10
pio device monitor --port COM10 --baud 115200
```

Use the C3's current COM port. Disconnect thruster power before testing/flashing.
Tests keep D1 LOW and exercise virtual inputs; **reflash the application after
tests**. If uploading cannot connect, hold BOOT, tap RESET, release BOOT, then upload.

Before connecting thrusters, measure D1: absent magnet -> LOW; held magnet
for 50 ms -> HIGH; removal -> LOW. Test sensor unplugging, chatter, both boot
states and unplugged USB. Verify Battery 2/kill indication on SROT and that
voltage withdraws when this sender stops. Builds and logic tests do not verify
electrical switching, calibration or receiver delivery.

## Repository workflow

This is the sixth independent SROT checkout, visible in the workbench as
`repos/srot_power_subsystem`. Run `python tools/srot_repos.py pull` from the
workbench first. Start topic branches from current `main` and submit PRs to
`main`; keep `main` as the default checkout and `r_n_d` for coordinated
experiments, syncing it after integration.
