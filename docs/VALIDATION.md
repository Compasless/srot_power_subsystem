# Bench validation and remaining checks

This record describes the installed ESP32-C3 power board. It does not certify
the entire vehicle or inherit water-test results from other SROT platforms.

## Verified on the bench

| Check | Evidence | Result |
|---|---|---|
| MCU and programming | esptool identified ESP32-C3, revision v0.4, 4 MB flash, native USB Serial/JTAG | Application uploaded and booted |
| Installed pin labels | Operator confirmed D0=GPIO2, D1=GPIO3, D2=GPIO4 | Recorded in `include/config.h` and README |
| Hall input | Captured GPIO4 LOW with magnet present and HIGH with magnet absent | Both states observed |
| Power control | Operator reported the assembled system works during mechanical checks | Operator confirmation; no instrumented switching-time/current result |
| Voltage reference | Operator's multimeter: 14.34 V; old ratio 10.1 averaged 15.683833 V over 24 fresh serial samples | Corrected ratio: 9.2346 |
| Calibration verification | After reflash, 23 valid samples averaged 14.347565 V, range 14.336–14.355 V | Mean difference from reference: +7.6 mV |
| ESP-NOW transmitter | Serial `radio=UP`, increasing `queued`, `errors=0` | Driver accepted broadcasts; not a receiver ACK |
| Runtime diagnostics | Recurring USB serial lines at 4 Hz | Hall, commanded power, ADC, pack voltage and radio results visible |
| Device unit tests | `pio test -e esp32c3 --upload-port COM10 --test-port COM10` | Eight tests passed on the actual C3 after calibration |

These measurements were taken during commissioning on 2026-12-09, with
thruster power disconnected for flashing and input checks. COM10 is that
Windows session's port, not a required device identity.

## Repeatable logic coverage

`test/test_logic/test_main.cpp` exercises the same production logic in
`include/power_logic.h` on the C3 and with `pio test -e native` on a host:

1. Boot OFF and the full 50 ms enable delay.
2. Immediate OFF on an absent sample and filtered re-enable.
3. Chatter never reaching the enable window.
4. A stale Hall sampling gap restarting qualification.
5. Millisecond timer rollover.
6. Voltage averaging and freshness expiry across rollover.
7. Invalid ADC input withdrawing voltage until a clean window.
8. Exact six-byte ESP-NOW layout, including float endianness.

CI runs the native cases, builds the application, compiles the device test
image and compares the protocol header with Hengla. CI cannot exercise a
magnet, a MOSFET, a battery or a radio receiver.

## Integration evidence

The [integration guide](INTEGRATION.md) follows the current receiver, MAVLink
publisher, LoRa bridge and Mongla adapter source. Existing companion tests
cover battery-instance separation, expiry and the CUT/CLEAR/UNKNOWN arm gate.
Their passing results establish software-contract compatibility, not a live
C3-to-Hengla-to-ROS radio/USB run.

## Still to qualify on the assembled vehicle

- The divider at multiple pack voltages, temperature and thruster loads.
- GPIO3's electrical switching latency, MOSFET temperature, peak current,
  reset/brownout behavior and the physical gate pulldown.
- Cold boots with D0/GPIO2 connected to the measurement divider.
- Live reception on Hengla, Battery 2 and kill indication on Bondor, and
  `/mongla/thruster_pack` plus `/mongla/safety` on the ROS companion.
- Sender shutdown and invalid-voltage tests through the whole stack,
  including the receiver and host's separate freshness windows.

Run these with propulsion isolated first. A single digital Hall input cannot
distinguish a short to ground from a magnet, and commanded power is not
measured MOSFET feedback.
