#pragma once
#include <stdint.h>

// Original, square Dynamic glyphs. The grid fills Dynamic's existing ink
// box rather than imposing a fixed bitmap size. Keep the phone preview's
// matching sample grid in settings-fonts.js.
static const uint8_t s_pebble_style_digits[11][7] = {
  {31,17,17,17,17,17,31}, // 0
  {12,28,12,12,12,12,31}, // 1
  {31, 1, 1,31,16,16,31}, // 2
  {31, 1, 1,15, 1, 1,31}, // 3
  {17,17,17,31, 1, 1, 1}, // 4
  {31,16,16,31, 1, 1,31}, // 5
  {31,16,16,31,17,17,31}, // 6
  {31, 1, 2, 4, 4, 4, 4}, // 7
  {31,17,17,31,17,17,31}, // 8
  {31,17,17,31, 1, 1,31}, // 9
  {31,31, 0, 0, 0,31,31}, // :
};

static inline const uint8_t *pebble_style_digit(uint32_t code) {
  return code>='0' && code<=':' ? s_pebble_style_digits[code-'0'] : 0;
}
