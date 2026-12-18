#pragma once

#include <stdint.h>
#include "espnow_proto.h"

namespace hull_pressure {

struct Calibration {
    uint16_t t1;
    int16_t t2, t3;
    uint16_t p1;
    int16_t p2, p3, p4, p5, p6, p7, p8, p9;
};

// Bosch BME280 datasheet, Appendix A, floating-point compensation.
// Reject invalid or out-of-range readings instead of returning an endpoint.
// temp_cdeg, when given, receives the air temperature in 0.01 C for any reading
// that passes; it is left alone for one that does not.
inline uint16_t compensate(const Calibration& c, uint32_t raw_pressure,
                           uint32_t raw_temperature, int16_t* temp_cdeg = nullptr) {
    if (c.t1 == 0 || c.t1 == 0xffff || c.p1 == 0 || c.p1 == 0xffff ||
        raw_pressure == 0 || raw_pressure == 0x80000 || raw_pressure >= 0xfffff ||
        raw_temperature == 0 || raw_temperature == 0x80000 || raw_temperature >= 0xfffff) return 0;

    const double temp_delta = raw_temperature / 131072.0 - c.t1 / 8192.0;
    const double temp_fine = temp_delta * (8.0 * c.t2 + temp_delta * c.t3);
    const double temperature = temp_fine / 5120.0;
    if (temperature < -40 || temperature > 85) return 0;

    const double offset = temp_fine / 2.0 - 64000.0;
    const double trim = offset * offset * c.p6 / 131072.0 + offset * c.p5 / 2.0
                        + c.p4 * 65536.0;
    const double gain = c.p1 * (1.0 + (offset * offset * c.p3 / 524288.0
                                     + offset * c.p2) / 17179869184.0);
    if (gain <= 0) return 0;
    const double pressure = (1048576.0 - raw_pressure - trim / 4096.0) * 6250.0 / gain;
    const double corrected_pa = pressure + (c.p9 * pressure * pressure / 2147483648.0
                               + c.p8 * pressure / 32768.0 + c.p7) / 16.0;
    const double tenths_hpa = corrected_pa / 10.0;
    if (!(tenths_hpa >= ESPNOW_HULL_PRESSURE_MIN &&
          tenths_hpa <= ESPNOW_HULL_PRESSURE_MAX)) return 0;
    if (temp_cdeg) *temp_cdeg = static_cast<int16_t>(temperature * 100.0 + (temperature >= 0 ? 0.5 : -0.5));
    return static_cast<uint16_t>(tenths_hpa + 0.5);
}

}  // namespace hull_pressure
