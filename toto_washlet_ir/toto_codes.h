// The values the S7A's remote puts in a Toto frame's two code fields.
#pragma once
#include <cstdint>

// Warm water and seat temperature: off, then levels 1 to 5
static const uint8_t TOTO_TEMP[] = {0x0, 0x8, 0xA, 0x1, 0x9, 0xD};
// Drying air temperature, levels 1 to 5 (there is no off)
static const uint8_t TOTO_DRY[] = {0x0, 0x8, 0x4, 0xC, 0x2, 0xA};

// The level a field value stands for, or -1
inline int toto_level(const uint8_t *table, int first, uint8_t value) {
  for (int i = first; i <= 5; i++)
    if (table[i] == value) return i;
  return -1;
}
