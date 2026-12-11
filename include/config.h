#pragma once
#include <stdint.h>

namespace config {
constexpr uint8_t HALL_PIN = 4;       // Board D2, active LOW: magnet present.
constexpr uint8_t POWER_PIN = 3;      // Board D1, active HIGH: thruster power enabled.
constexpr uint8_t VOLTAGE_PIN = 2;    // Board D0, ADC1_CH2: analog divider output.
constexpr uint8_t HULL_SDA_PIN = 8;   // Generic ESP32-C3 I2C SDA.
constexpr uint8_t HULL_SCL_PIN = 9;   // Generic ESP32-C3 I2C SCL.
constexpr uint8_t ESPNOW_CHANNEL = 1;
constexpr uint32_t HALL_ON_MS = 50;
constexpr uint32_t HALL_STALE_MS = 20;
constexpr uint32_t VOLTAGE_SAMPLE_MS = 10;
constexpr uint32_t VOLTAGE_AVERAGE_MS = 500;
constexpr uint32_t VOLTAGE_STALE_MS = 1000;
// Bench calibration: 14.34 V meter / 15.6838 V reported with ratio 10.1.
constexpr float VOLTAGE_DIVIDER_RATIO = 9.2346f;
static_assert(VOLTAGE_DIVIDER_RATIO > 0.0f, "Voltage divider ratio must be positive");
}
