#pragma once

#include <pebble.h>

// Keep the system font as the source, without bundling or downloading it.
typedef struct LecoScale LecoScale;
typedef struct { float width; int ascent, descent; } LecoScaleInk;
LecoScale *leco_scale_capture(GContext *ctx, int width, int height);
bool leco_scale_measure(const LecoScale *font,const char *text,float point,LecoScaleInk *ink);
void leco_scale_draw(GContext *ctx,const LecoScale *font,const char *text,
    float x,float baseline,float point,GColor color);
