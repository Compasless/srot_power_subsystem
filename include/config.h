#pragma once
#include <stdint.h>

namespace config {
constexpr uint8_t HALL_PIN = 4;       // Board D2, active LOW: magnet present.
constexpr uint8_t POWER_PIN = 3;      // Board D1, active HIGH: thruster power enabled.
constexpr uint8_t VOLTAGE_PIN = 2;    // Board D0, ADC1_CH2: analog divider output.
constexpr uint8_t ESPNOW_CHANNEL = 1;
constexpr uint32_t HALL_ON_MS = 50;
constexpr uint32_t HALL_STALE_MS = 20;
constexpr uint32_t VOLTAGE_SAMPLE_MS = 10;
constexpr uint32_t VOLTAGE_AVERAGE_MS = 500;
constexpr uint32_t VOLTAGE_STALE_MS = 1000;
// shortcut: provisional divider ratio, calibrate against a multimeter before use.
constexpr float VOLTAGE_DIVIDER_RATIO = 10.1f;
static_assert(VOLTAGE_DIVIDER_RATIO > 0.0f, "Voltage divider ratio must be positive");
}
