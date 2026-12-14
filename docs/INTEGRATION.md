# SROT power subsystem integration

The power board performs the physical thruster power cut locally. Its
ESP-NOW output feeds the existing Hengla telemetry path; the companion and
Bondor consume MAVLink from Hengla, not ESP-NOW from this board.

## Mongla frame identification

Hengla and Bondor use `mongla` for the seven-output vehicle with
`FRAME_CLASS=4`. Confirm `FRAME_ACT=4` on Hengla after reboot. The older
`mongla7` layout is class 3 and uses a different output order.

The power board switches the common thruster supply. It does not select a
frame or assign motor numbers. The frame rename requires no power-board
firmware change, calibration reset or change to either ESP-NOW packet.

## Ownership and links

| Component | Owns | Repository |
|---|---|---|
| Power board | A3144 input, MOSFET enable, thruster divider and ESP-NOW sender | [srot_power_subsystem](https://github.com/Compasless/srot_power_subsystem) |
| SROT / Hengla | Sensors, real-time control, software arming/failsafes, telemetry | [srot-control-board](https://github.com/Compasless/srot-control-board) |
| RP2350 Pico | Thruster output and RPM feedback | `src/pico/` in the control-board repository |
| Bondor and LoRa bridge | Operator interface and independent radio link | [srot-ground-station](https://github.com/Compasless/srot-ground-station) |
| ESC flasher | Bench programming interface | [srot-esc-flasher](https://github.com/Compasless/srot-esc-flasher) |
| ESC firmware | ESC source and supported hardware targets | [srot-esc-firmware](https://github.com/Compasless/srot-esc-firmware) |
| ESC configurator | Browser configuration/programming UI | [srot-esc-configurator](https://github.com/Compasless/srot-esc-configurator) |
| ROS 2 companion | Perception, missions, operator safety gates, ROS publication | [mongla_ws](https://github.com/fh1m/mongla_ws) |

The power board does not replace the Pico's DShot link or any ESC tooling.
Do not run the legacy AS5600 `second-board` sender alongside it: Hengla's
receiver accepts either source and their readings would interleave.

## Packet and receiver contract

Wi-Fi STA, fixed channel **1**, power saving disabled, unencrypted broadcast
to `FF:FF:FF:FF:FF:FF`, **4 Hz**. The packed frame is six bytes:

| Offset | Type | Meaning |
|---|---|---|
| 0 | uint8 | Magic `0x53` |
| 1 | uint8 | `0`: power enabled; `1`: power cut |
| 2 | float32, little endian | Thruster-pack volts; `0.0` means unavailable |

`shared/espnow_proto.h` mirrors Hengla's header. Its legacy encoder-fault
code `2` remains reserved for the old sender; the Hall board emits only 0/1.
Changing the layout requires coordinated firmware changes. Broadcast enqueue
success does not confirm reception, and this link provides no authentication.

The optional BME280 uses a second frame on the same channel at about 1 Hz.
Its four bytes are magic `0x48`, version `1`, and a little-endian uint16
absolute pressure in tenths of a hPa (3000–11000). The sender omits this
frame when pressure is unavailable. It cannot refresh the six-byte power
frame's receiver timeout. The OLED alone consumes it and hides the reading
after 2.5 seconds without a valid pressure frame. Deploy either firmware
first. Both must support the pressure frame for a reading to appear.

The sender and Hengla receiver set Arduino's cached sleep preference before
starting WiFi STA, keeping the asynchronous station-start handler awake. Native
channel/power-save setup errors enter their existing initialization failure paths.

Hengla's [receiver](https://github.com/Compasless/srot-control-board/blob/main/src/drivers/espnow_link.cpp)
checks minimum packet length and magic, takes a coherent value/time snapshot,
and expires it after **2000 ms**. Its
[maintenance task](https://github.com/Compasless/srot-control-board/blob/main/src/tasks/task_lora_sd.cpp)
applies `PM2_VMULT` once, and publishes voltage and freshness. Its
[sensor task](https://github.com/Compasless/srot-control-board/blob/main/src/tasks/task_sensor_read.cpp)
selects PM2 and marks it present only for a positive available voltage.

| Hengla parameter | Commissioning setting |
|---|---|
| `PM2_SRC` | `2`: ESP-NOW thruster battery |
| `ESPNOW_EN` | `0`: auto when a selected source needs it; `1`: force on; `-1`: force off |
| `PM2_VMULT` | `1.0` for the calibrated sender; any other value adds a receiver trim |
| `MOT_BAT_V_MAX` | `16.8` for a standard 4S pack only if voltage compensation is wanted and validated |

Select low-battery thresholds for the actual pack and operating load. This
project changes no parameter units, defaults version, motion command numbers
or existing tuning. A changed voltage calibration can affect when the
configured low-battery guard fires, so verify it after calibration.

## Direct USB to mongla_ws

Hengla's [MAVLink publisher](https://github.com/Compasless/srot-control-board/blob/main/src/comms/mav_stream.cpp)
sends `BATTERY_STATUS` id **0** for the electronics battery and id **1** for
the thruster battery, normally at **1 Hz**, with pack millivolts in
`voltages[0]`. A valid thruster battery also permits `NAMED_VALUE_FLOAT`
`KILL` at the named-value schedule, normally **2 Hz**: 0 live, 1 cut.
When PM2 is unavailable, direct USB suppresses both instance 1 and `KILL`.
`KILL_FAULT` is a separate Hengla fault indication; the Hall board does not
claim encoder diagnosis.

The companion connects to **Hengla's USB**, MAVLink 2 at **115200**, board
sysid/compid **1/1**. The C3 USB port is for its own flashing/diagnostics;
it is not the ROS flight-controller port. Keep one owner of the Hengla serial
port; Mongla's `auv_manager_node` owns its reader and heartbeat.

The existing [Mongla telemetry adapter](https://github.com/fh1m/mongla_ws/blob/main/src/mongla_control/mongla_control/fc/srot_telemetry.py)
already de-multiplexes battery ids. `SrotFC.telemetry().thruster_voltage` is
PM2; `battery_voltage` is PM1. `get_batteries()` uses a **5 s host cache** by
default, in addition to the board's timeout. It reports an unseen/expired
thruster battery as absent. Do not interpret a missing value as 0 V or power ON.

| Mongla surface | Meaning |
|---|---|
| `/mongla/thruster_pack` (`sensor_msgs/msg/BatteryState`) | Thruster volts; `present=false` and NaN voltage when unavailable |
| `/mongla/safety` (`mongla_interfaces/msg/MonglaSafety`) | `kill_switch`: UNKNOWN=0, CLEAR=1, TRIPPED=2 |
| `/mongla/state.battery_voltage` | Electronics battery, not the thruster pack |
| `SrotFC.check_thruster_power()` | Allows known live power; refuses known CUT and, by default, UNKNOWN |

Mongla cross-checks `KILL` against battery-instance-1 availability before
calling it clear. Its `allow_unknown_kill_switch` override is an explicit
bench escape hatch, not required for integration. No new ROS message, ESP-NOW
listener, protocol mirror or companion motion controller is needed.

Disarmed checks on the companion:

```bash
ros2 topic echo /mongla/thruster_pack
ros2 topic echo /mongla/safety
```

With the normal bring-up running and propulsion isolated, observe magnet
removal/reapplication, then stop the power-board transmitter. Wait through
**both** the board's 2 s timeout and the host's 5 s cache expiry; the ROS
result must become unavailable/UNKNOWN. Keep the companion heartbeat running
during this test: intentionally stopping it is a separate vehicle failsafe.

An invalid ADC window sends 0 V while preserving the raw ESP-NOW kill byte.
Hengla therefore withdraws PM2, disables voltage compensation/low-voltage
checking for that absent measurement, and suppresses its direct-USB `KILL`
publication. The host eventually shows UNKNOWN even though the Hall/MOSFET
still switches locally. This conservative behavior is inherited from the
existing contract, not a remote command to restore power.

## Bondor and LoRa

On direct USB, [Bondor's telemetry store](https://github.com/Compasless/srot-ground-station/blob/main/bondor/src/renderer/src/store/telemetry.ts)
handles `BATTERY_STATUS` id 1 as Battery 2 and consumes named values for
inspection. Its live UI should show current data/age rather than treating
cached values as proof of live power.

On LoRa, Hengla packs PM2 as `LoraSlow.aux_mv` and kill as `LT_FLAG_KILL`.
The [ground bridge](https://github.com/Compasless/srot-ground-station/blob/main/src/groundstation/main.cpp)
reconstructs `BATTERY_STATUS` id 1 when `aux_mv` is nonzero and emits `KILL`
from the flag. Its slow radio publication is not the direct-USB rate. In
particular, a bridge `KILL=0` alone does not prove power is live; use battery
availability and link freshness. LoRa is a parallel operator path, not an
extra hop between Mongla and Hengla.

## Acceptance and boundaries

The local physical cut operates through a loss of ROS, MAVLink, LoRa or ESP-NOW.
Hengla's fresh-kill pre-arm check refuses arming with `ARMING_CHECK=1` when the
Hall board reports power cut. Mongla also applies its host arm gate.
Telemetry reports the commanded MOSFET state. Drain voltage/current require
independent measurement. Software can remain armed during a physical cut.
Runtime output inhibition and re-arm latching remain tracked in Hengla issue #41.

The [validation record](VALIDATION.md) lists observed bench results separately
from the remaining live C3 → Hengla → ROS/Bondor checks. Software-contract
compatibility does not establish an end-to-end vehicle or water qualification.
