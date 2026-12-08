#pragma once
#include <stdint.h>
#include "config.h"

struct HallSwitch {
    bool power_on = false;
    bool valid = false;
    bool magnet = false;
    uint32_t stamp_ms = 0;
    uint32_t magnet_since_ms = 0;

    bool update(bool present, uint32_t now) {
        const bool continuous = valid && (now - stamp_ms < config::HALL_STALE_MS);
        if (!continuous || !present) power_on = false;
        if (!continuous || !magnet || !present) magnet_since_ms = now;
        magnet = present;
        valid = true;
        stamp_ms = now;
        // Debounce only enabling: a single absent reading must cut power.
        if (present && now - magnet_since_ms >= config::HALL_ON_MS) power_on = true;
        return power_on;
    }
};

struct VoltageAverage {
    float volts = 0.0f;
    bool valid = false;
    uint32_t stamp_ms = 0;
    uint32_t sum_mv = 0;
    uint16_t samples = 0;
    bool bad_sample = false;

    void add(uint32_t millivolts) {
        // Stay inside the C3's calibrated 11 dB range; do not report clipping as a low pack.
        if (millivolts < 100 || millivolts >= 2450) {
            bad_sample = true;
            valid = false;
        }
        sum_mv += millivolts;
        ++samples;
    }

    void finish(uint32_t now) {
        valid = samples > 0 && !bad_sample;
        volts = valid ? (sum_mv / static_cast<float>(samples)) * 0.001f *
                          config::VOLTAGE_DIVIDER_RATIO : 0.0f;
        stamp_ms = now;
        sum_mv = 0;
        samples = 0;
        bad_sample = false;
    }

    float reported(uint32_t now) const {
        return valid && (now - stamp_ms < config::VOLTAGE_STALE_MS) ? volts : 0.0f;
    }
};
