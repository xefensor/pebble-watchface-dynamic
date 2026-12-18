#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "font_store.h"
enum { DISPLAY_V2_FIELDS=21,DISPLAY_V2_BYTES=92,DISPLAY_V3_FIELDS=DISPLAY_V2_FIELDS+FONT_ROLES,DISPLAY_V3_BYTES=8+4*DISPLAY_V3_FIELDS,DISPLAY_V4_FIELDS=DISPLAY_V3_FIELDS+1,DISPLAY_V4_BYTES=8+4*DISPLAY_V4_FIELDS,DISPLAY_V5_FIELDS=DISPLAY_V4_FIELDS+1,DISPLAY_V5_BYTES=8+4*DISPLAY_V5_FIELDS,DISPLAY_V6_FIELDS=DISPLAY_V5_FIELDS+2,DISPLAY_V6_BYTES=8+4*DISPLAY_V6_FIELDS,DISPLAY_FIELDS=DISPLAY_V6_FIELDS+1,DISPLAY_BYTES=8+4*DISPLAY_FIELDS,DISPLAY_LEGACY_FIELDS=13,DISPLAY_LEGACY_BYTES=60,DISPLAY_APPLIED=0,DISPLAY_SAVE_FAILED=1,DISPLAY_HELLO=1,
 DISPLAY_DAY_BG=0,DISPLAY_DAY_TEXT,DISPLAY_DAY_ACCENT,DISPLAY_NIGHT_BG,DISPLAY_NIGHT_TEXT,DISPLAY_NIGHT_ACCENT,
 DISPLAY_CLOCK,DISPLAY_STATUS,DISPLAY_ANIMATIONS,DISPLAY_VIBRATION,DISPLAY_TEXT_SIZE,DISPLAY_MODE,DISPLAY_MANUAL,
 DISPLAY_SPLIT,DISPLAY_ROWS,DISPLAY_HIDE_TITLES,DISPLAY_SHAKE,DISPLAY_LOWER_DAY_BG,DISPLAY_LOWER_DAY_TEXT,DISPLAY_LOWER_NIGHT_BG,DISPLAY_LOWER_NIGHT_TEXT,
 DISPLAY_FONTS=DISPLAY_V2_FIELDS, DISPLAY_DATE=DISPLAY_V3_FIELDS, DISPLAY_DECORATIONS=DISPLAY_V4_FIELDS, DISPLAY_DECORATION_DAY=DISPLAY_V5_FIELDS, DISPLAY_DECORATION_NIGHT, DISPLAY_BLACK_CORNERS=DISPLAY_V6_FIELDS, DISPLAY_DECORATION_AUTO=0x1000000, DISPLAY_DATE_DAY_MONTH=0,DISPLAY_DATE_MONTH_DAY=1, DISPLAY_FOLLOW=0,DISPLAY_QUIET=1,DISPLAY_EXPLICIT=2 };
typedef struct {uint32_t revision,value[DISPLAY_FIELDS];} DisplayPreferences;
bool display_valid(const DisplayPreferences *value);
void display_encode(const DisplayPreferences *value,uint8_t status,uint8_t flags,uint8_t bytes[DISPLAY_BYTES]);
bool display_decode(const uint8_t *bytes,size_t size,DisplayPreferences *value,uint8_t *status,uint8_t *flags);
void display_load(DisplayPreferences *value);
bool display_save(const DisplayPreferences *value);

void display_encode_legacy(const DisplayPreferences *,uint8_t,uint8_t,uint8_t bytes[DISPLAY_LEGACY_BYTES]);

void display_encode_v2(const DisplayPreferences *,uint8_t,uint8_t,uint8_t bytes[DISPLAY_V2_BYTES]);

void display_encode_v3(const DisplayPreferences *,uint8_t,uint8_t,uint8_t bytes[DISPLAY_V3_BYTES]);

void display_encode_v4(const DisplayPreferences *,uint8_t,uint8_t,uint8_t bytes[DISPLAY_V4_BYTES]);

void display_encode_v5(const DisplayPreferences *,uint8_t,uint8_t,uint8_t bytes[DISPLAY_V5_BYTES]);

void display_encode_v6(const DisplayPreferences *,uint8_t,uint8_t,uint8_t bytes[DISPLAY_V6_BYTES]);
