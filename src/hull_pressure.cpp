#include <Arduino.h>
#include <Wire.h>
#include "bme280_compensation.h"
#include "config.h"
#include "hull_pressure.h"

namespace hull_pressure {
namespace {

constexpr uint8_t REG_ID = 0xd0;
constexpr uint8_t REG_CALIBRATION = 0x88;
constexpr uint8_t REG_CTRL_HUM = 0xf2;
constexpr uint8_t REG_STATUS = 0xf3;
constexpr uint8_t REG_CTRL_MEAS = 0xf4;
constexpr uint8_t REG_PRESSURE = 0xf7;
constexpr uint8_t SENSOR_ID = 0x60;
constexpr uint8_t STATUS_BUSY = 0x09;  // Measuring or copying factory calibration.
constexpr uint8_t FORCED_SAMPLE = (1 << 5) | (4 << 2) | 1; // Temp ×1, pressure ×8.
constexpr uint32_t FRESH_MS = 1000;

portMUX_TYPE sample_mux = portMUX_INITIALIZER_UNLOCKED;
struct Sample {
    uint16_t pressure = 0;  // Zero is the invalid sentinel.
    int16_t temp_cdeg = 0;
    uint32_t stamp_ms = 0;
};
Sample latest;

bool readRegisters(uint8_t address, uint8_t reg, uint8_t* out, uint8_t count) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(address, count) != count)
        return false;
    for (uint8_t i = 0; i < count; ++i) {
        const int byte = Wire.read();
        if (byte < 0) return false;
        out[i] = static_cast<uint8_t>(byte);
    }
    return true;
}

bool writeRegister(uint8_t address, uint8_t reg, uint8_t value) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

uint16_t word(const uint8_t* bytes) {
    return uint16_t(bytes[0]) | (uint16_t(bytes[1]) << 8);
}

int16_t signedWord(const uint8_t* bytes) {
    return static_cast<int16_t>(word(bytes));
}

bool identify(uint8_t address, Calibration& calibration) {
    uint8_t id = 0, status = 0;
    uint8_t bytes[24];
    if (!readRegisters(address, REG_ID, &id, 1) || id != SENSOR_ID ||
        !readRegisters(address, REG_STATUS, &status, 1) || (status & STATUS_BUSY) ||
        !readRegisters(address, REG_CALIBRATION, bytes, sizeof(bytes)) ||
        !writeRegister(address, REG_CTRL_HUM, 0)) return false;
    calibration = {word(bytes), signedWord(bytes + 2), signedWord(bytes + 4),
                   word(bytes + 6), signedWord(bytes + 8), signedWord(bytes + 10),
                   signedWord(bytes + 12), signedWord(bytes + 14), signedWord(bytes + 16),
                   signedWord(bytes + 18), signedWord(bytes + 20), signedWord(bytes + 22)};
    return true;
}

uint32_t rawValue(const uint8_t* bytes) {
    return (uint32_t(bytes[0]) << 12) | (uint32_t(bytes[1]) << 4) | (bytes[2] >> 4);
}

uint16_t takeSample(uint8_t address, const Calibration& calibration, int16_t& temp_cdeg) {
    if (!writeRegister(address, REG_CTRL_MEAS, FORCED_SAMPLE)) return 0;
    delay(35);  // Beyond the Bosch maximum conversion time at these oversampling settings.
    uint8_t status = 0, bytes[6];
    if (!readRegisters(address, REG_STATUS, &status, 1) || (status & STATUS_BUSY) ||
        !readRegisters(address, REG_PRESSURE, bytes, sizeof(bytes))) return 0;
    return compensate(calibration, rawValue(bytes), rawValue(bytes + 3), &temp_cdeg);
}

void pressureTask(void*) {
    Wire.setTimeOut(5);
    if (!Wire.begin(config::HULL_SDA_PIN, config::HULL_SCL_PIN, 100000)) {
        vTaskDelete(nullptr);
        return;
    }
    Calibration calibration{};
    uint8_t address = 0;
    for (;;) {
        if (!address) {
            if (identify(0x76, calibration)) address = 0x76;
            else if (identify(0x77, calibration)) address = 0x77;
        }
        int16_t temp_cdeg = 0;
        const uint16_t pressure = address ? takeSample(address, calibration, temp_cdeg) : 0;
        const uint32_t now = millis();
        portENTER_CRITICAL(&sample_mux);
        latest.pressure = pressure;
        latest.temp_cdeg = temp_cdeg;
        latest.stamp_ms = now;
        portEXIT_CRITICAL(&sample_mux);
        if (!pressure) address = 0;
        delay(pressure ? 215 : 2000);
    }
}

}  // namespace

uint16_t current() {
    portENTER_CRITICAL(&sample_mux);
    const Sample sample = latest;
    portEXIT_CRITICAL(&sample_mux);
    return millis() - sample.stamp_ms < FRESH_MS ? sample.pressure : 0;
}

int16_t temperature() {
    portENTER_CRITICAL(&sample_mux);
    const int16_t t = latest.temp_cdeg;
    portEXIT_CRITICAL(&sample_mux);
    return t;
}

void start() {
    // Optional sensor I/O and retries run below the Arduino Hall/voltage loop.
    xTaskCreate(pressureTask, "hull-pressure", 3072, nullptr, tskIDLE_PRIORITY, nullptr);
}

}  // namespace hull_pressure
