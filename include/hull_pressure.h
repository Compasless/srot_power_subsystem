#pragma once

#include <stdint.h>

namespace hull_pressure {

// Last valid absolute pressure in tenths of hPa. Zero means unavailable.
uint16_t current();
// The same sample's air temperature in 0.01 C; valid only while current() is nonzero.
int16_t temperature();
void start();

}  // namespace hull_pressure
