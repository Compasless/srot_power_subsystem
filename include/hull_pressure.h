#pragma once

#include <stdint.h>

namespace hull_pressure {

// Last valid absolute pressure in tenths of hPa. Zero means unavailable.
uint16_t current();
void start();

}  // namespace hull_pressure
