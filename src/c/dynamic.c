#include <pebble.h>
#include <math.h>
#include <pebble-xoce-ui/pebble-xoce-ui.h>
#include <pebble-xoce-ui/motion-clock.h>
#include "complication_data.h"
#include "context_data.h"
#include <pebble-watchface-core/readings.h>
#include <pebble-activities/pebble-activity-view.h>
#include "context_session.h"
#include "activity_presentation.h"
#include "activity_navigation.h"
#include "watch_layout.h"
#include "supporting_type.h"
#include "reading_presentation.h"
#include "reading_layout.h"
#include "reading_pages.h"
#include "reading_grid.h"
#include "split_layout.h"
#include "decoration_layout.h"
#include "generated_clock_glyphs.h"
#include "teko_digits.h"
#include "leco_scale.h"
#include "body_text_extents.h"
#include "font_raster.h"
#include "music_layout.h"
#include "native_reading.h"
#include "context_effects.h"
#include "native_settings.h"
#include "display_preferences.h"
#include "activity_plan_cache.h"
#include "hourly_rain.h"
#include "media_transition.h"

#define PERSIST_KEY_BACKGROUND_COLOR 2
#define PERSIST_KEY_TEXT_COLOR 3
#define PERSIST_KEY_TEXT_SHADOW 5
#define PERSIST_KEY_LARGE_TEXT 6
#define PERSIST_KEY_USE_12_HOUR 7
#define PERSIST_KEY_LAYOUT_STYLE 16
#define PERSIST_KEY_SHOW_STATUS 19
#define PERSIST_KEY_COMPLICATION_FIRST 20
#define PERSIST_KEY_CONTEXT_SESSION 61
#define PERSIST_KEY_ACCENT_COLOR 70
#define PERSIST_KEY_ANIMATIONS 71
#define PERSIST_KEY_CLOCK_FORMAT 72
#define PERSIST_KEY_VIBRATION 73
#define PERSIST_KEY_NIGHT_ENABLED 74
#define PERSIST_KEY_NIGHT_BACKGROUND 75
#define PERSIST_KEY_NIGHT_TEXT 76
#define PERSIST_KEY_NIGHT_ACCENT 77
#define NATIVE_INBOX_BYTES 6144
#define FULL_LAYOUT_HEIGHT PBL_DISPLAY_HEIGHT
#define FACE_WIDTH PBL_DISPLAY_WIDTH
#define MOTION_FRAME_MS XOCE_UI_PRESS_FRAME_MS
#define LAYOUT_DURATION_MS 250
#define INCOMING_DURATION_MS 231
#define SECONDARY_DROP WATCH_ROUND_ELSE(6,8)

enum { ACTIVITY_LINE_BYTES=PAV_TEXT_BYTES+PAV_LABEL_BYTES+8 };
typedef struct {
  const PavCard *card,*alternate;
  ActivityLayout layout;
  ReadingParts number;
  char main[ACTIVITY_LINE_BYTES],role[PAV_LABEL_BYTES+5];
  char support[ACTIVITY_LINE_BYTES],secondary[ACTIVITY_LINE_BYTES];
  bool numeric,needs_tick;
  int secondary_left,secondary_width,secondary_point;
  ActivityPlanCache cache;
} ActivityPlan;

typedef struct {
  ReadingParts parts;
  char text[COMPLICATION_MAX_TEXT_BYTES+5];
  char caption[COMPLICATION_MAX_LABEL_BYTES+16];
  char number[READING_PART_BYTES];
} ReadingMeasureScratch;

static HourlyRain s_hourly_rain;
static Window *s_window;
static Layer *s_window_layer, *s_background_layer, *s_context_layer;
#ifdef PBL_PLATFORM_EMERY
static Layer *s_bezel_layer;
#endif
static GColor s_background_color, s_text_color, s_accent_color;
static uint32_t s_decoration_rgb=DISPLAY_DECORATION_AUTO;
static GColor s_day_colors[3],s_night_colors[3];
static bool s_night_enabled;
static uint8_t s_vibration;
static uint32_t s_seen_burst;
static bool s_use_12_hour,s_app_focused=true;
static uint8_t s_clock_format;
static unsigned s_reading_page;
static bool s_gesture_subscribed,s_gesture_seen;
static uint32_t s_gesture_at;
static bool s_split,s_rows,s_grid,s_hide_titles,s_shake;
static GColor s_lower_background,s_lower_text;
static int *s_reading_ink_top;
/* Scoped to the compact idle paint pass; ordinary pairs keep their metrics. */
static bool s_grid_drawing;
static unsigned s_grid_pair_page;
static int s_reading_cell_bottom=FULL_LAYOUT_HEIGHT;
static int prv_reading_icon_size(void){return s_grid_drawing?14:18;}
static uint8_t prv_reading_mask(void);
static void prv_note_reading_ink(int top) {
  if(top<0)top=0;
  if(s_reading_ink_top&&top<*s_reading_ink_top)*s_reading_ink_top=top;
}
static void prv_sync_gesture(void);


static bool s_show_status, s_animations_enabled;
static BatteryChargeState s_battery;
// Allocate the shared engine, transient snapshots and raster scratch once.
// Keeping this bounded block off BSS avoids per-frame allocations and gives
// every owned resource one lifetime with explicit cleanup.
typedef struct {
  GFont body_fonts[BODY_METRIC_POINT_COUNT];
  bool body_loaded[BODY_METRIC_POINT_COUNT];
  DisplayPreferences display;
  uint8_t display_reply[DISPLAY_BYTES];
  unsigned display_attempts;
  uint32_t display_generation,display_flight;
  bool display_pending,outbox_display;
  uint8_t display_reply_size;
  WfcReadings core;
  WfcPhoneStatus legacy_context;
  DynamicContextSession session;
  PavState activities;
  GPoint clock_path_points[CLOCK_CONTOUR_MAX_POINTS];
  GPath clock_path;
  // Imported and bundled glyphs are rasterized one at a time on the app
  // thread. Share the larger scratch instead of reserving duplicate buffers.
  FontRasterPoint raster_points[FONT_MAX_POINTS];
  FontRasterContour raster_contours[FONT_MAX_CONTOURS];
  int32_t raster_crossings[FONT_MAX_POINTS];
  uint8_t clock_coverage[FACE_WIDTH];
  uint8_t imported_outline[4*FONT_MAX_POINTS+FONT_MAX_CONTOURS];
  // Three UTF-8 weekday scalars + separator + DD.MM. + NUL fit in24 bytes.
  char compact_date[24],time_text[6],weekday[13],numeric_date[8];
  char activity_identity[PAV_PROVIDER_BYTES+PAV_ID_BYTES+2];
  uint8_t activity_visual[8];
  ActivityPlan activity_plan;
  const ReadingLanguage *activity_shelf_language;
  uint8_t activity_shelf_states[2],activity_shelf_page;
  int activity_shelf_top;
  // Measurements and painting reuse these buffers sequentially on the app
  // thread. Activity layout also measures the readings.
  ReadingMeasureScratch reading_measure;
  MusicLines reading_lines;
  char ellipsis_prefix[COMPLICATION_MAX_TEXT_BYTES+5];
  char activity_caption[ACTIVITY_LINE_BYTES];
  char activity_value[ACTIVITY_LINE_BYTES],activity_suffix[ACTIVITY_LINE_BYTES];
  MediaTransition media_motion;
  ActivityNavigation navigation;
  WatchPose pose,pose_from,pose_target;
  FontRasterWork clock_raster_work;
} NativeState;
_Static_assert(FONT_MAX_POINTS>=CLOCK_GLYPH_MAX_POINTS,"Shared raster point capacity");
_Static_assert(FONT_MAX_CONTOURS>=CLOCK_GLYPH_MAX_CONTOURS,"Shared raster contour capacity");
static NativeState *s_native;
static LecoScale *s_classic_leco;
static bool s_classic_leco_attempted;
#define s_core (s_native->core)
#define s_body_fonts (s_native->body_fonts)
#define s_body_loaded (s_native->body_loaded)
#define s_reading_measure (s_native->reading_measure)
#define s_pose (s_native->pose)
#define s_pose_from (s_native->pose_from)
#define s_pose_target (s_native->pose_target)
#define s_clock_path_points (s_native->clock_path_points)
#define s_clock_path (s_native->clock_path)
#define s_clock_raster_points (s_native->raster_points)
#define s_clock_raster_contours (s_native->raster_contours)
#define s_clock_intersections (s_native->raster_crossings)
#define s_clock_coverage (s_native->clock_coverage)
#define s_compact_date_buffer (s_native->compact_date)
#define s_time_buffer (s_native->time_text)
#define s_weekday_buffer (s_native->weekday)
#define s_numeric_date_buffer (s_native->numeric_date)
#define s_context (s_native->legacy_context)
#define s_session (s_native->session)
#define s_activities (s_native->activities)
#define s_complications s_core.complications
#define s_has_complications s_core.has_complications
#define s_phone_connected s_core.phone_connected
static unsigned prv_reading_index(unsigned home){
 return reading_page_slot(s_grid_drawing?s_grid_pair_page:s_reading_page,home);
}
static const ComplicationSlot *prv_reading_slot(unsigned home){unsigned index=prv_reading_index(home);return index<COMPLICATION_SLOT_COUNT?&s_native->core.complications.slots[index]:NULL;}
static AppTimer *s_font_stage_timer;
static uint8_t s_font_reply[FONT_REPLY_BYTES];
static bool s_font_pending, s_outbox_font;
static uint32_t s_context_timer_deadline;
static AppTimer *s_context_timer, *s_startup_timer, *s_motion_timer,*s_activity_timer,*s_presentation_timer;
static const uint8_t s_body_points[] = {14,16,20,22,24,26,28,32};
#define BODY_FONT_COUNT (sizeof(s_body_points)/sizeof(s_body_points[0]))
static DynamicType s_type;
static unsigned s_font_role=FONT_ACTIVITIES;
static unsigned s_system_text_size;
static const uint8_t s_body_resources[BODY_FONT_COUNT] = {RESOURCE_ID_FONT_BODY_14,
  RESOURCE_ID_FONT_BODY_16,RESOURCE_ID_FONT_BODY_20,RESOURCE_ID_FONT_BODY_22,
  RESOURCE_ID_FONT_BODY_24,RESOURCE_ID_FONT_BODY_26,RESOURCE_ID_FONT_BODY_28,RESOURCE_ID_FONT_BODY_32};
static bool s_pose_ready, s_layout_active, s_slide_active, s_peek_transition;
static XoceUiMotionClock s_layout_clock,s_slide_clock;
static float s_slide_amount=1;
static bool s_private_rebaseline,s_plain_live_readings,s_reading_cache_write_failed;
static bool s_format_reply_pending,s_outbox_format_only,s_outbox_presentation,s_transport_ready;

static void prv_apply_unobstructed_layout(void);
static WatchPose prv_reading_pose(WatchPose pose,int height,int *bottom);
static void prv_sync_layers(void);
static void prv_send_clock_format(void);
static void prv_send_display(void);
static void prv_send_font(void);
static void prv_display_reply(const DisplayPreferences *value,uint8_t status,uint8_t flags);
static void prv_schedule_context_expiry(bool rebase);
static void prv_context_expired(void *context);
static MusicTextMetrics prv_music_measure(void *context,const char *text,int point);
static const ClockGlyph *prv_clock_glyph(uint32_t code);
static MusicTextMetrics prv_activity_clock_measure(void *context,const char *text,int point);
static void prv_activity_reset(void);
static int prv_activity_top(void);
static void prv_apply_colors(void);
#ifdef PBL_PLATFORM_EMERY
static void prv_sync_bezel(void);
#endif
static void prv_activity_clock_schedule(void);
static void prv_cancel_motion(void);
static void prv_schedule_motion(void);
static void prv_send_presentation(void);
static void prv_note_presentation(const PavCard *card,bool stable);

// Keep source validation/expiry running under system windows, but defer our
// own paint invalidations until the face is visible again. The OS can still
// request a background paint; the draw callbacks remain available for that.
static void prv_dirty(Layer *layer) {
  if(s_app_focused&&layer)layer_mark_dirty(layer);
}


// Fixed-width UTF-8 prefixes avoid one relocated pointer per weekday while
// preserving every supported abbreviation and Norwegian locale alias.
static const struct {char language[3];char days[7][5];} s_weekdays[]={
  {"en",{"SUN","MON","TUE","WED","THU","FRI","SAT"}},
  {"cs",{"NED","PON","ÚTE","STŘ","ČTV","PÁT","SOB"}},
  {"sk",{"NED","PON","UTO","STR","ŠTV","PIA","SOB"}},
  {"de",{"SON","MON","DIE","MIT","DON","FRE","SAM"}},
  {"fr",{"DIM","LUN","MAR","MER","JEU","VEN","SAM"}},
  {"es",{"DOM","LUN","MAR","MIÉ","JUE","VIE","SÁB"}},
  {"it",{"DOM","LUN","MAR","MER","GIO","VEN","SAB"}},
  {"pt",{"DOM","SEG","TER","QUA","QUI","SEX","SÁB"}},
  {"nl",{"ZON","MAA","DIN","WOE","DON","VRI","ZAT"}},
  {"pl",{"NIE","PON","WTO","ŚRO","CZW","PIĄ","SOB"}},
  {"da",{"SØN","MAN","TIR","ONS","TOR","FRE","LØR"}},
  {"sv",{"SÖN","MÅN","TIS","ONS","TOR","FRE","LÖR"}},
  {"fi",{"SUN","MAA","TII","KES","TOR","PER","LAU"}},
  {"hu",{"VAS","HÉT","KED","SZE","CSÜ","PÉN","SZO"}},
  {"ro",{"DUM","LUN","MAR","MIE","JOI","VIN","SÂM"}},
  {"tr",{"PAZ","PAZ","SAL","ÇAR","PER","CUM","CUM"}}
};
static const char *prv_get_localized_day(const char *locale,unsigned day) {
  unsigned row=0;
  if(day>6)day=0;
  if(locale&&locale[0]&&locale[1]&&
      (!locale[2]||locale[2]=='_'||locale[2]=='-')) {
    char a=locale[0],b=locale[1];
    if(a=='n'&&(b=='o'||b=='b'||b=='n')){a='d';b='a';}
    for(unsigned i=1;i<sizeof(s_weekdays)/sizeof(s_weekdays[0]);++i)
      if(s_weekdays[i].language[0]==a&&s_weekdays[i].language[1]==b){row=i;break;}
  }
  return s_weekdays[row].days[day];
}

static int prv_storage_size(void *context, uint32_t key) {
  (void)context;
  return persist_get_size(key);
}
static int prv_storage_read(void *context, uint32_t key, void *buffer, size_t length) {
  (void)context;
  return persist_read_data(key, buffer, length);
}
static int prv_storage_write(void *context, uint32_t key, const void *buffer, size_t length) {
  (void)context;
  const int written=persist_write_data(key,buffer,length);
  if(written!=(int)length)s_reading_cache_write_failed=true;
  return written;
}
static void prv_storage_remove(void *context, uint32_t key) {
  (void)context;
  persist_delete(key);
}

static void prv_remove_legacy_data(void) {
  // Keys2..7 remain theme/clock settings. Ignore the old layout choice and
  // never reinterpret obsolete provider-specific values as generic slot data.
  static const uint8_t keys[] = {1, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18};
  for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) { persist_delete(keys[i]); }
}

// The Core cache buffer is already sanitized. Only use it as an exact replay
// check if the previous live packet matched those bytes after sanitizing.
// A restored cache, a private/bitmap packet, or a freshness transition must
// still take the normal validation, expiry and storage path.
static bool prv_plain_reading_replay(const uint8_t *bytes,size_t length,time_t now) {
  if(!s_plain_live_readings||!bytes||length!=s_core.complication_packet_length||
      memcmp(bytes,s_core.complication_packet,length))return false;
  for(unsigned i=0;i<sizeof(s_core.was_fresh)/sizeof(s_core.was_fresh[0]);++i)
    if(s_core.was_fresh[i]!=complication_is_fresh(&s_core.complications.slots[i],now))return false;
  return true;
}



static bool prv_slot_text(const ComplicationSlot *slot, char *text, size_t capacity) {
  text[0] = '\0';
  if (!complication_is_fresh(slot, time(NULL))) {
    snprintf(text, capacity, "--");
    return true;
  }
  if (slot->flags & COMPLICATION_FLAG_TIMESTAMP) {
    const time_t value = (time_t)slot->timestamp;
    struct tm *local = value >= 0 && (uint64_t)value == slot->timestamp ? localtime(&value) : NULL;
    if (local != NULL && strftime(text, capacity, s_use_12_hour ? "%I:%M" : "%H:%M", local)) {
      if (s_use_12_hour && text[0] == '0') { memmove(text, text + 1, strlen(text)); }
      return true;
    }
    snprintf(text, capacity, "--");
    return true;
  }
  if ((slot->flags & COMPLICATION_FLAG_TEXT) && slot->text_length) {
    snprintf(text, capacity, "%s", slot->text);
    return true;
  }
  return false;
}

typedef struct {
  int width, height, x, y, source_x, source_y, source_width, source_height;
} BitmapLayout;

static BitmapLayout prv_bitmap_layout(const ComplicationSlot *slot, int size, bool cover) {
  if (!slot->width || !slot->height || size <= 0) { return (BitmapLayout){0}; }
  const ReadingCoverCrop crop = reading_cover_crop(slot->width, slot->height);
  const GRect fitted=cover?GRect(0,0,size,size):
      xoce_ui_fit_image(GRect(0,0,size,size),slot->width,slot->height);
  return (BitmapLayout){fitted.size.w, fitted.size.h, fitted.origin.x, fitted.origin.y,
      cover ? crop.x : 0, cover ? crop.y : 0,
      cover ? crop.size : slot->width, cover ? crop.size : slot->height};
}

static uint8_t prv_bitmap_pixel(const ComplicationSlot *slot, const BitmapLayout *layout,
                                int column, int row) {
  const int sx = layout->source_x + column * layout->source_width / layout->width;
  const int sy = layout->source_y + row * layout->source_height / layout->height;
  const uint8_t pair = slot->bitmap[sy * slot->stride + sx / 2];
  return slot->palette[sx % 2 ? pair & 15 : pair >> 4];
}

// Include contain-fit letterboxing and source transparency when aligning an
// icon. The same sampling path is used for drawing and visible-bound lookup.
static void prv_draw_bitmap(GContext *ctx, const ComplicationSlot *slot,
                            int x, int y, int size, GColor foreground, bool cover) {
  const BitmapLayout layout = prv_bitmap_layout(slot,size,cover);
  x += layout.x;
  y += layout.y;
  for (int row=0;row<layout.height;++row) {
    int start=0;uint8_t previous=0;
    for (int column=0;column<=layout.width;++column) {
      uint8_t color=column<layout.width?prv_bitmap_pixel(slot,&layout,column,row):0;
      if (!(slot->flags & COMPLICATION_FLAG_IMAGE))
        color=(foreground.argb&0x3f)|(color&0xc0);
      if(!(color&0xc0))color=0;
      if(color!=previous) {
        if(previous&0xc0) {
          if(previous!=s_background_color.argb)prv_note_reading_ink(y+row);
          graphics_context_set_fill_color(ctx,(GColor){.argb=previous});
          graphics_fill_rect(ctx,GRect(x+start,y+row,column-start,1),0,GCornerNone);
        }
        previous=color;start=column;
      }
    }
  }
}


static int prv_round(float number) { return (int)(number < 0 ? number-0.5f : number+0.5f); }
static size_t prv_body_index(int preferred) {
  size_t i=BODY_FONT_COUNT-1;
  while(i&&s_body_points[i]>preferred)--i;
  return i;
}
static int prv_point(int preferred) {
  return s_body_points[prv_body_index(preferred)];
}
static GFont prv_body(int point) {
  const size_t i=prv_body_index(point);
  if(!s_body_fonts[i]) {
    // All eight sizes remain available. Load only when this window needs
    // this size for measurement or drawing, then keep it until unload.
    s_body_fonts[i]=fonts_load_custom_font(resource_get_handle(s_body_resources[i]));
    s_body_loaded[i]=s_body_fonts[i]!=NULL;
    if(!s_body_fonts[i])s_body_fonts[i]=fonts_get_system_font(s_body_points[i]>=20?
        FONT_KEY_GOTHIC_24_BOLD:FONT_KEY_GOTHIC_14_BOLD);
  }
  return s_body_fonts[i];
}
static void prv_release_body_fonts(void) {
  for(size_t i=0;i<BODY_FONT_COUNT;++i) {
    // The SDK handles a custom-load result containing its own built-in
    // fallback; never pass our explicit system-font fallback to unload.
    if(s_body_loaded[i])fonts_unload_custom_font(s_body_fonts[i]);
    s_body_fonts[i]=NULL;s_body_loaded[i]=false;
  }
}
static uint32_t prv_pebble_preset(void) {
  const uint32_t *choices=s_native->display.value+DISPLAY_FONTS;
  const uint32_t clock=choices[FONT_CLOCK];
  // Retain the former Pebble OS selection on upgrade. Both presets use
  // the existing five-role settings, with explicit overrides taking priority.
  return choices[FONT_WATCHFACE]==FONT_GOTHIC && (clock==FONT_LECO || clock==FONT_TEKO)
      ?clock:FONT_DEFAULT;
}
static bool prv_inherits_classic(void) {
  return prv_pebble_preset()==FONT_LECO &&
      (s_font_role==FONT_CLOCK || (s_font_role>FONT_CLOCK &&
       !s_native->display.value[DISPLAY_FONTS+s_font_role]));
}
static bool prv_preset_readings(void) {
  return s_font_role==FONT_READINGS && prv_pebble_preset()==FONT_TEKO &&
      !s_native->display.value[DISPLAY_FONTS+FONT_READINGS];
}
static uint32_t prv_selected_font(void) {
  const uint32_t *choices=s_native->display.value+DISPLAY_FONTS;
  const uint32_t preset=prv_pebble_preset();
  if(preset && s_font_role>FONT_CLOCK && !choices[s_font_role]){
    if(s_font_role==FONT_ACTIVITIES)return preset;
    if(s_font_role==FONT_READINGS && preset==FONT_LECO)return FONT_LECO;
    return FONT_DEFAULT;
  }
  return font_choice(choices,s_font_role);
}
static uint32_t prv_body_font_id(void) {
  return s_font_role>FONT_CLOCK && prv_inherits_classic()?FONT_GOTHIC:prv_selected_font();
}

static bool prv_imported_glyph(uint32_t id,uint32_t code,FontGlyph *glyph) {
  if(font_store_glyph(id,code,glyph))return true;
  const uint32_t global=s_native->display.value[DISPLAY_FONTS+FONT_WATCHFACE];
  return global!=id&&font_store_glyph(global,code,glyph);
}

static GFont prv_system_font(uint32_t id,int point,int *size) {
  const char *key;
  if(id==FONT_BITHAM){
    *size=point>=42?42:30;
    key=*size==42?FONT_KEY_BITHAM_42_BOLD:FONT_KEY_BITHAM_30_BLACK;
  }else if(id==FONT_LECO){
    const bool classic=prv_pebble_preset()==FONT_LECO;
    if(classic){
      *size=point>=60?60:point>=42?42:point>=38?38:point>=36?36:point>=32?32:point>=26?26:20;
      key=*size==60?FONT_KEY_LECO_60_NUMBERS_AM_PM:*size==42?FONT_KEY_LECO_42_NUMBERS:
          *size==38?FONT_KEY_LECO_38_BOLD_NUMBERS:*size==36?FONT_KEY_LECO_36_BOLD_NUMBERS:
          *size==32?FONT_KEY_LECO_32_BOLD_NUMBERS:*size==26?FONT_KEY_LECO_26_BOLD_NUMBERS_AM_PM:
          FONT_KEY_LECO_20_BOLD_NUMBERS;
    }else{
      *size=point>=60?60:point>=42?42:point>=32?32:20;
      key=*size==60?FONT_KEY_LECO_60_BOLD_NUMBERS_AM_PM:*size==42?FONT_KEY_LECO_42_NUMBERS:
          *size==32?FONT_KEY_LECO_32_BOLD_NUMBERS:FONT_KEY_LECO_20_BOLD_NUMBERS;
    }
  }else{
    const bool classic_pair=id==FONT_GOTHIC && s_font_role>FONT_CLOCK && prv_inherits_classic();
    // Inherited Gothic is an optical companion to Classic LECO. At the
    // requested label sizes, the firmware font has less visible ink than
    // Roboto Condensed; rounding every tier down leaves labels too slight.
    *size=classic_pair?(point>=24?28:point>=20?24:point>=16?18:14):
        (point>=28?28:point>=24?24:point>=18?18:14);
    key=*size==28?FONT_KEY_GOTHIC_28_BOLD:*size==24?FONT_KEY_GOTHIC_24_BOLD:
        *size==18?FONT_KEY_GOTHIC_18_BOLD:FONT_KEY_GOTHIC_14_BOLD;
  }
  return fonts_get_system_font(key);
}

static GSize prv_measure_font(const char *text,GFont font) {
  return graphics_text_layout_get_content_size(text,font,GRect(0,0,2048,512),
      GTextOverflowModeFill,GTextAlignmentLeft);
}

static MusicTextMetrics prv_system_measure(const char *text,uint32_t id,int requested) {
  int point;
  const GFont font=prv_system_font(id,requested,&point);
  const GSize measured=prv_measure_font(text,font);
  const int ascent=*text?(point*4+4)/5:0;
  return (MusicTextMetrics){measured.w,ascent,body_text_descent(text,prv_point(point))};
}

typedef struct { float advance,low,high;int ascent,descent; } ImportedTextMetrics;
static ImportedTextMetrics prv_imported_measure(const char *text,uint32_t id,float point,bool numeric) {
  const float scale=point/FONT_UNITS;
  ImportedTextMetrics metrics={0};
  const unsigned char *cursor=(const unsigned char *)text;
  while(*cursor){
    const unsigned char *start=cursor;
    const uint32_t code=body_metric_next_codepoint(&cursor);
    FontGlyph glyph;
    float advance,left=0,right,top,bottom;
    if(prv_imported_glyph(id,code,&glyph)){
      advance=glyph.advance*scale;left=glyph.left*scale;right=glyph.right*scale;
      top=glyph.top*scale;bottom=-glyph.bottom*scale;
    }else if(numeric){
      const ClockGlyph *fallback=prv_clock_glyph(code);
      if(!fallback)continue;
      const float legacy=point/CLOCK_FONT_UNITS_PER_EM;
      advance=fallback->advance*legacy;left=fallback->x_min*legacy;right=fallback->x_max*legacy;
      top=fallback->y_max*legacy;bottom=-fallback->y_min*legacy;
    }else{
      char character[5];const size_t length=cursor-start;
      if(length>4)continue;
      memcpy(character,start,length);character[length]=0;
      const int body=prv_point(prv_round(point));
      advance=right=prv_measure_font(character,prv_body(body)).w;
      top=body_text_ascent(character,body);bottom=body_text_descent(character,body);
    }
    if(metrics.advance+left<metrics.low)metrics.low=metrics.advance+left;
    if(metrics.advance+right>metrics.high)metrics.high=metrics.advance+right;
    metrics.advance+=advance;
    const int ascent=(int)ceilf(top),descent=(int)ceilf(bottom);
    if(ascent>metrics.ascent)metrics.ascent=ascent;
    if(descent>metrics.descent)metrics.descent=descent;
  }
  if(metrics.advance>metrics.high)metrics.high=metrics.advance;
  return metrics;
}

// Classic date keeps its locale/weekday in system Gothic, while its
// day/month portion uses the exact same LECO glyphs as the main clock.
static const char *prv_classic_date(const char *text,int point,
    char prefix[24],LecoScaleInk *ink) {
  if(s_font_role!=FONT_DATE||!s_classic_leco||!prv_inherits_classic())return NULL;
  const char *suffix=text;
  while(*suffix&&(*suffix<'0'||*suffix>'9'))++suffix;
  size_t count=(size_t)(suffix-text);
  if(count>=24 || !leco_scale_measure(s_classic_leco,suffix,point,ink))return NULL;
  // Do not rely on the SDK preserving a trailing space in an independently
  // measured/drawn run: set the separator gap identically in measure and draw.
  while(count&&text[count-1]==' ')--count;
  memcpy(prefix,text,count);
  prefix[count]=0;
  return suffix;
}
static int prv_classic_date_gap(const char *prefix,int point) {
  return *prefix?(point>=24?5:4):0;
}
static MusicTextMetrics prv_body_measure(const char *text,int point) {
  const uint32_t id=prv_body_font_id();
  if(id==FONT_GOTHIC){
    char prefix[24];
    LecoScaleInk digits;
    if(prv_classic_date(text,point,prefix,&digits)){
      MusicTextMetrics ink=prv_system_measure(prefix,id,point);
      return (MusicTextMetrics){ink.width+prv_classic_date_gap(prefix,point)+(int)ceilf(digits.width),
          ink.ascent>digits.ascent?ink.ascent:digits.ascent,
          ink.descent>digits.descent?ink.descent:digits.descent};
    }
    return prv_system_measure(text,id,point);
  }
  if(id>FONT_TEKO){
    const ImportedTextMetrics metrics=prv_imported_measure(text,id,point,false);
    return (MusicTextMetrics){(int)ceilf(metrics.high-metrics.low),metrics.ascent,metrics.descent};
  }
  const BodyTextExtents ink=body_text_extents(text,point);
  return (MusicTextMetrics){prv_measure_font(text,prv_body(point)).w,ink.ascent,ink.descent};
}

static void prv_draw_imported(GContext *ctx,const char *text,uint32_t id,float x,
    float baseline,float point,GColor color,bool numeric,int width,GTextAlignment alignment);

static GSize prv_measure(const char *text,int point) {
  const MusicTextMetrics metrics=prv_body_measure(text,prv_point(point));
  return GSize(metrics.width,metrics.ascent+metrics.descent);
}

static int prv_text_ascent(const char *text,int point) {
  const uint32_t id=prv_body_font_id();
  return id?prv_body_measure(text,point).ascent:body_text_ascent(text,point);
}

static int prv_text_descent(const char *text,int point) {
  const uint32_t id=prv_body_font_id();
  return id?prv_body_measure(text,point).descent:body_text_descent(text,point);
}

static void prv_text(GContext *ctx,const char *text,int point,int x,int baseline,
                     int width,GColor color,GTextAlignment alignment) {
  point=prv_point(point);
  if(width<=0)return;
  const uint32_t id=prv_body_font_id();
  if(id>FONT_TEKO){
    prv_draw_imported(ctx,text,id,x,baseline,point,color,false,width,alignment);
    return;
  }
  int size=point;
  const GFont font=id==FONT_GOTHIC?prv_system_font(id,point,&size):prv_body(point);
  char prefix[24];
  LecoScaleInk digits;
  const char *tail=prv_classic_date(text,point,prefix,&digits);
  if(tail){
    const int prefix_width=prv_measure_font(prefix,font).w;
    const int gap=prv_classic_date_gap(prefix,point);
    const int total=prefix_width+gap+(int)ceilf(digits.width);
    if(alignment==GTextAlignmentCenter)x+=(width-total)/2;
    else if(alignment==GTextAlignmentRight)x+=width-total;
    if(prefix_width){
      graphics_context_set_text_color(ctx,color);
      graphics_draw_text(ctx,prefix,font,GRect(x,baseline-size,prefix_width+1,size+12),
          GTextOverflowModeFill,GTextAlignmentLeft,NULL);
    }
    leco_scale_draw(ctx,s_classic_leco,tail,x+prefix_width+gap,baseline,point,color);
    return;
  }
  if(s_reading_ink_top&&color.argb!=s_background_color.argb){
    const int ascent=prv_text_ascent(text,point);
    if(ascent>0)prv_note_reading_ink(baseline-ascent);
  }
  graphics_context_set_text_color(ctx,color);
  graphics_draw_text(ctx,text,font,GRect(x,baseline-size,width,size+12),
      GTextOverflowModeFill,alignment,NULL);
}
static void prv_ellipsize(char *text,size_t capacity,int point,int width) {
  if(prv_measure(text,point).w<=width) return;
  if(capacity<4){if(capacity)text[0]='\0';return;}
  char *const prefix=s_native->ellipsis_prefix;
  const size_t limit=sizeof(s_native->ellipsis_prefix);
  const size_t prefix_capacity=capacity-3<limit?capacity-3:limit;
  watch_layout_copy_utf8(text,prefix,prefix_capacity);
  while(watch_layout_pop_utf8(prefix)) {
    const size_t length=strlen(prefix);
    if(length+4>capacity)continue;
    memcpy(text,prefix,length);memcpy(text+length,"…",4);
    if(prv_measure(text,point).w<=width) return;
  }
  memcpy(text,"…",4);
}
static GColor prv_accent_color(void) {
  return (GColor){.argb=s_split?reading_panel_accent_ink(s_accent_color.argb,s_background_color.argb):
      reading_accent_ink(s_accent_color.argb,s_background_color.argb,s_text_color.argb)};
}
static GColor prv_warning_color(void) {
  return (GColor){.argb=reading_warning_ink(s_background_color.argb)};
}
static GColor prv_muted_text(float alpha) {
  const uint8_t ink=reading_secondary_ink(s_text_color.argb,s_background_color.argb);
  alpha=watch_clamp(alpha);
  const unsigned r=prv_round(watch_lerp((s_background_color.argb>>4)&3,(ink>>4)&3,alpha));
  const unsigned g=prv_round(watch_lerp((s_background_color.argb>>2)&3,(ink>>2)&3,alpha));
  const unsigned b=prv_round(watch_lerp(s_background_color.argb&3,ink&3,alpha));
  return (GColor){.argb=0xc0|(r<<4)|(g<<2)|b};
}
static const ClockGlyph *prv_clock_glyph(uint32_t code) {
  for(unsigned i=0;i<CLOCK_GLYPH_COUNT;++i) if(clock_glyphs[i].code==code) return &clock_glyphs[i];
  return NULL;
}
static const ClockGlyph *prv_display_glyph(uint32_t code,bool teko) {
  if(!teko)return prv_clock_glyph(code);
  for(unsigned i=0;i<sizeof(teko_glyphs)/sizeof(teko_glyphs[0]);++i)
    if(teko_glyphs[i].code==code)return &teko_glyphs[i];
  return NULL;
}
static float prv_vector_width(const char *text,float point) {
  const uint32_t id=prv_selected_font();
  LecoScaleInk classic;
  if(prv_inherits_classic()&&leco_scale_measure(s_classic_leco,text,point,&classic))return classic.width;
  unsigned advance=0;
  const unsigned char *cursor=(const unsigned char *)text;
  while(*cursor) {
    const ClockGlyph *glyph=prv_display_glyph(body_metric_next_codepoint(&cursor),id==FONT_TEKO);
    if(glyph==NULL) return -1;
    advance+=glyph->advance;
  }
  if(prv_preset_readings()){
    const int size=prv_point(prv_round(point));
    if(point>=90)return prv_body_measure(text,32).width*point/32;
    return prv_body_measure(text,size).width;
  }
  if(id>FONT_TEKO){
    const ImportedTextMetrics metrics=prv_imported_measure(text,id,point,true);
    return metrics.high-metrics.low;
  }
  if(id&&id!=FONT_TEKO){
    const int size=prv_round(point);
    if(size>=90){
      // Layout fitters use 100px as a normalized design size.
      int nominal;
      (void)prv_system_font(id,60,&nominal);
      return prv_system_measure(text,id,nominal).width*point/nominal;
    }
    return prv_system_measure(text,id,size).width;
  }
  return advance*point/CLOCK_FONT_UNITS_PER_EM;
}
static bool prv_same_point(GPoint a,GPoint b) { return a.x==b.x&&a.y==b.y; }
static bool prv_collinear(GPoint a,GPoint b,GPoint c) {
  const int32_t ax=b.x-a.x,ay=b.y-a.y,bx=c.x-b.x,by=c.y-b.y;
  return ax*by-ay*bx==0 && ax*bx+ay*by>=0;
}
// A dense font outline can collapse several vertices onto one physical
// pixel. Feed GPath a clean polygon rather than zero-length/repeated edges.
static unsigned prv_pixel_polygon(unsigned count) {
  unsigned out=0;
  for(unsigned i=0;i<count;++i) {
    const GPoint point=s_clock_path_points[i];
    if(out&&prv_same_point(s_clock_path_points[out-1],point))continue;
    while(out>=2&&prv_collinear(s_clock_path_points[out-2],s_clock_path_points[out-1],point))--out;
    s_clock_path_points[out++]=point;
  }
  if(out>1&&prv_same_point(s_clock_path_points[0],s_clock_path_points[out-1]))--out;
  bool changed=true;
  while(changed&&out>3) {
    changed=false;
    if(prv_collinear(s_clock_path_points[out-1],s_clock_path_points[0],s_clock_path_points[1])) {
      memmove(s_clock_path_points,s_clock_path_points+1,(--out)*sizeof(GPoint));changed=true;
    }
    if(out>3&&prv_collinear(s_clock_path_points[out-2],s_clock_path_points[out-1],s_clock_path_points[0])) {
      --out;changed=true;
    }
  }
  return out;
}
static void prv_gpath_glyph(GContext *ctx,const ClockGlyph *glyph,
                            const ClockContour *contours,const ClockPoint *points,
                            float x,float baseline,float scale,GColor color) {
    prv_note_reading_ink(prv_round(baseline-glyph->y_max*scale));
    for(unsigned i=0;i<glyph->contour_count;++i) {
      const ClockContour *contour=&contours[glyph->first_contour+i];
      for(unsigned j=0;j<contour->point_count;++j) {
        const ClockPoint p=points[contour->first_point+j];
        s_clock_path_points[j]=GPoint(prv_round(x+p.x*scale),prv_round(baseline-p.y*scale));
      }
      s_clock_path.num_points=prv_pixel_polygon(contour->point_count);
      if(s_clock_path.num_points<3)continue;
      graphics_context_set_fill_color(ctx,contour->hole ? s_background_color : color);
      gpath_draw_filled(ctx,&s_clock_path);
    }
}
typedef struct { GContext *ctx; GColor colors[FONT_RASTER_COVERAGE+1]; int left,right; } ClockPaint;
static void prv_clock_row(void *context,int y,int first,int end,const uint8_t *coverage) {
  ClockPaint *paint=context;
  if(first<paint->left)first=paint->left;
  if(end>paint->right)end=paint->right;
  for(int x=first;x<end;) {
    const GColor color=paint->colors[coverage[x]];
    const int begin=x++;
    while(x<end&&paint->colors[coverage[x]].argb==color.argb)++x;
    if(color.argb==s_background_color.argb)continue;
    prv_note_reading_ink(y);
    graphics_context_set_fill_color(paint->ctx,color);
    graphics_fill_rect(paint->ctx,GRect(begin,y,x-begin,1),0,GCornerNone);
  }
}
static bool prv_raster_glyph(ClockPaint *paint,const ClockGlyph *glyph,
                             const ClockContour *contours,const ClockPoint *points,
                             float x,float baseline,float scale) {
  if(glyph->contour_count>CLOCK_GLYPH_MAX_CONTOURS)return false;
  unsigned at=0;
  for(unsigned i=0;i<glyph->contour_count;++i) {
    const ClockContour *contour=&contours[glyph->first_contour+i];
    if(at+contour->point_count>CLOCK_GLYPH_MAX_POINTS)return false;
    s_clock_raster_contours[i]=(FontRasterContour){at,contour->point_count};
    for(unsigned j=0;j<contour->point_count;++j) {
      const ClockPoint p=points[contour->first_point+j];
      s_clock_raster_points[at++]=(FontRasterPoint){
        prv_round((x+p.x*scale)*FONT_RASTER_ONE),
        prv_round((baseline-p.y*scale)*FONT_RASTER_ONE)};
    }
  }
  FontRasterWork *work=&s_native->clock_raster_work;
  work->points=s_clock_raster_points;work->point_count=at;
  work->contours=s_clock_raster_contours;work->contour_count=glyph->contour_count;
  work->width=FACE_WIDTH;work->height=FULL_LAYOUT_HEIGHT;
  work->scratch=(FontRasterScratch){s_clock_coverage,sizeof(s_clock_coverage),
      s_clock_intersections,CLOCK_GLYPH_MAX_POINTS};
  work->draw_row=prv_clock_row;work->context=paint;work->nonzero=false;
  return font_raster_sweep(work);
}
static ClockPaint prv_font_paint(GContext *ctx,GColor color,int left,int right) {
  ClockPaint paint={.ctx=ctx,.left=left,.right=right};
  const unsigned fr=(color.argb>>4)&3,fg=(color.argb>>2)&3,fb=color.argb&3;
  const unsigned br=(s_background_color.argb>>4)&3,bg=(s_background_color.argb>>2)&3,bb=s_background_color.argb&3;
  for(unsigned i=0;i<=FONT_RASTER_COVERAGE;++i) {
    const unsigned back=FONT_RASTER_COVERAGE-i,half=FONT_RASTER_COVERAGE/2;
    paint.colors[i]=(GColor){.argb=0xc0|
      (((fr*i+br*back+half)/FONT_RASTER_COVERAGE)<<4)|
      (((fg*i+bg*back+half)/FONT_RASTER_COVERAGE)<<2)|
       ((fb*i+bb*back+half)/FONT_RASTER_COVERAGE)};
  }
  return paint;
}

static int16_t prv_font_coordinate(const uint8_t *bytes) {
  return (int16_t)(bytes[0]|bytes[1]<<8);
}

static void prv_draw_imported(GContext *ctx,const char *text,uint32_t id,float x,
    float baseline,float point,GColor color,bool numeric,int width,GTextAlignment alignment) {
  const ImportedTextMetrics metrics=prv_imported_measure(text,id,point,numeric);
  const float actual=metrics.high-metrics.low;
  ClockPaint paint=prv_font_paint(ctx,color,numeric?0:prv_round(x),numeric?FACE_WIDTH:prv_round(x)+width);
  if(!numeric && actual<width){
    if(alignment==GTextAlignmentCenter)x+=(width-actual)/2;
    if(alignment==GTextAlignmentRight)x+=width-actual;
  }
  x-=metrics.low;
  const float scale=point/FONT_UNITS;
  const unsigned char *cursor=(const unsigned char *)text;
  while(*cursor && x<paint.right){
    const unsigned char *start=cursor;
    const uint32_t code=body_metric_next_codepoint(&cursor);
    FontGlyph glyph;
    if(prv_imported_glyph(id,code,&glyph)){
      if(glyph.bytes && glyph.bytes<=sizeof(s_native->imported_outline) &&
          font_store_outline(&glyph,s_native->imported_outline)){
        unsigned at=0,points=0,contours=0;
        while(at<glyph.bytes && contours<FONT_MAX_CONTOURS){
          const unsigned count=s_native->imported_outline[at++];
          if(count<3||points+count>FONT_MAX_POINTS||at+count*4>glyph.bytes)break;
          s_native->raster_contours[contours++]=(FontRasterContour){points,count};
          for(unsigned i=0;i<count;++i){
            const int16_t px=prv_font_coordinate(s_native->imported_outline+at);
            const int16_t py=prv_font_coordinate(s_native->imported_outline+at+2);
            s_native->raster_points[points++]=(FontRasterPoint){
              prv_round((x+px*scale)*FONT_RASTER_ONE),
              prv_round((baseline-py*scale)*FONT_RASTER_ONE)};
            at+=4;
          }
        }
        const FontRasterScratch scratch={s_clock_coverage,sizeof(s_clock_coverage),
            s_native->raster_crossings,FONT_MAX_POINTS};
        if(at==glyph.bytes){
          FontRasterWork *work=&s_native->clock_raster_work;
          work->points=s_native->raster_points;work->point_count=points;
          work->contours=s_native->raster_contours;work->contour_count=contours;
          work->width=FACE_WIDTH;work->height=FULL_LAYOUT_HEIGHT;work->scratch=scratch;
          work->draw_row=prv_clock_row;work->context=&paint;work->nonzero=true;
          font_raster_sweep(work);
        }
      }
      x+=glyph.advance*scale;
    }else if(numeric){
      const ClockGlyph *fallback=prv_clock_glyph(code);
      const float legacy=point/CLOCK_FONT_UNITS_PER_EM;
      if(fallback){
        prv_raster_glyph(&paint,fallback,clock_contours,clock_points,x,baseline,legacy);
        x+=fallback->advance*legacy;
      }
    }else{
      char character[5];const size_t length=cursor-start;
      if(length>4)continue;
      memcpy(character,start,length);character[length]=0;
      const int body=prv_point(prv_round(point)),left=prv_round(x);
      const GFont font=prv_body(body);
      const int advance=prv_measure_font(character,font).w;
      if(left>=paint.left && left+advance<=paint.right){
        graphics_context_set_text_color(ctx,color);
        graphics_draw_text(ctx,character,font,GRect(left,prv_round(baseline)-body,
            advance+1,body+12),GTextOverflowModeFill,GTextAlignmentLeft,NULL);
        if(color.argb!=s_background_color.argb)
          prv_note_reading_ink(prv_round(baseline)-body_text_ascent(character,body));
      }
      x+=advance;
    }
  }
}

static void prv_vector(GContext *ctx,const char *text,float x,float baseline,float point,GColor color) {
  const uint32_t id=prv_selected_font();
  LecoScaleInk classic;
  if(prv_inherits_classic()&&leco_scale_measure(s_classic_leco,text,point,&classic)){
    if(color.argb!=s_background_color.argb)prv_note_reading_ink(prv_round(baseline)-classic.ascent);
    leco_scale_draw(ctx,s_classic_leco,text,x,baseline,point,color);
    return;
  }
  if(prv_preset_readings()){
    const int size=prv_point(prv_round(point));
    const int width=prv_body_measure(text,size).width;
    prv_text(ctx,text,size,prv_round(x),prv_round(baseline),width+2,color,GTextAlignmentLeft);
    return;
  }
  if(id>FONT_TEKO){
    prv_draw_imported(ctx,text,id,x,baseline,point,color,true,0,GTextAlignmentLeft);
    return;
  }
  if(id&&id!=FONT_TEKO){
    int size;
    const GFont font=prv_system_font(id,prv_round(point),&size);
    const GSize bounds=prv_measure_font(text,font);
    if(color.argb!=s_background_color.argb)prv_note_reading_ink(prv_round(baseline)-(size*4+4)/5);
    graphics_context_set_text_color(ctx,color);
    graphics_draw_text(ctx,text,font,GRect(prv_round(x),prv_round(baseline)-size,bounds.w+1,size+12),
        GTextOverflowModeFill,GTextAlignmentLeft,NULL);
    return;
  }
  ClockPaint paint=prv_font_paint(ctx,color,0,FACE_WIDTH);
  const float scale=point/CLOCK_FONT_UNITS_PER_EM;
  const bool teko=id==FONT_TEKO;
  const ClockContour *contours=teko?teko_contours:clock_contours;
  const ClockPoint *points=teko?teko_points:clock_points;
  const unsigned char *cursor=(const unsigned char *)text;
  while(*cursor) {
    const ClockGlyph *glyph=prv_display_glyph(body_metric_next_codepoint(&cursor),teko);
    if(glyph==NULL)return;
    // A bounded static scanline preserves subpixel outlines; GPath remains a
    // safe fallback if a future asset exceeds the reviewed scratch capacity.
    if(!prv_raster_glyph(&paint,glyph,contours,points,x,baseline,scale))
      prv_gpath_glyph(ctx,glyph,contours,points,x,baseline,scale,color);
    x+=glyph->advance*scale;
  }
}
static uint32_t prv_millis(void) {
  time_t seconds; uint16_t millis;
  time_ms(&seconds,&millis);
  return (uint32_t)seconds*1000u+millis;
}
static const PavCard *prv_primary_activity(void) {
  return pav_state_select(&s_activities,(uint32_t)time(NULL),0);
}
static void prv_clear_media_motion(void){media_transition_clear(&s_native->media_motion);}
static void prv_end_media_slide(void){media_paint_clear(&s_native->media_motion.outgoing);}
static void prv_media_replaced(const PavCard *incoming){
  media_transition_start(&s_native->media_motion,incoming,(uint32_t)time(NULL),s_phone_connected);
}
static WatchPose prv_full_pose(void) {
  if(prv_primary_activity())return watch_pose_context(false);
  WatchPose pose=watch_pose_idle();
  if(s_grid){
    // Four readings need two rows; keep the same clock point but restore
    // the shallower header so the first row does not collide with tall glyphs.
    pose.clock_y=WATCH_ROUND_ELSE(106,104);pose.date_y=WATCH_ROUND_ELSE(40,31);
    pose.number_size=28;pose.row_y=reading_grid_row(reading_grid_secondary(s_type.secondary),0);
  }
  return pose;
}
static int prv_pose_height(void) {
  return s_window_layer?layer_get_unobstructed_bounds(s_window_layer).size.h:FULL_LAYOUT_HEIGHT;
}
static WatchPose prv_pose_at_height(int height) {
  return watch_pose_at_height(s_pose,height);
}
static WatchPose prv_fit_pose(WatchPose pose,int height) {
  return prv_reading_pose(pose,height,NULL);
}
/* Visibility and Peek depend only on pose blend fields, never on text fit. */
static WatchPose prv_unfitted_pose(void) {
  return prv_pose_at_height(prv_pose_height());
}
static WatchPose prv_current_pose(void) {
  const int height=prv_pose_height();
  return prv_fit_pose(prv_pose_at_height(height),height);
}
static void prv_private_clear(void) {
  prv_cancel_motion();
  prv_activity_reset();memset(&s_native->activity_plan,0,sizeof(s_native->activity_plan));
}
static uint32_t prv_advance_motion(XoceUiMotionClock *clock,uint32_t now,uint32_t duration) {
  // A cache miss or expensive imported outline can occupy most of a short
  // transition. Don't let one delayed callback consume the remaining slide.
  // Keep the existing elapsed-time behavior for built-in fonts.
  const uint32_t *choices=s_native->display.value+DISPLAY_FONTS;
  for(unsigned role=FONT_CLOCK;role<FONT_ROLES;++role) {
    if(font_choice(choices,role)>FONT_TEKO) {
      const uint32_t interval=now-clock->sampled;
      if(interval>2*MOTION_FRAME_MS && interval<=500u)clock->sampled=now-2*MOTION_FRAME_MS;
      break;
    }
  }
  return xoce_ui_motion_advance(clock,now,MOTION_FRAME_MS,duration);
}
static void prv_motion_frame(void *context) {
  (void)context;s_motion_timer=NULL;
  if(!s_app_focused){prv_cancel_motion();s_pose=s_pose_target;return;}
  if(!s_layout_active&&!s_slide_active)return;
  const bool layout_was_moving=s_layout_active;
  const uint32_t now=prv_millis();
  if(s_layout_active) {
    const float t=watch_clamp(prv_advance_motion(&s_layout_clock,now,LAYOUT_DURATION_MS)/(float)LAYOUT_DURATION_MS);
    s_pose=watch_pose_between(s_pose_from,s_pose_target,watch_ease_in_out(t));
    if(t>=1) { s_pose=s_pose_target;s_layout_active=false; }
  }
  if(s_slide_active) {
    const float progress=prv_advance_motion(&s_slide_clock,now,INCOMING_DURATION_MS)/(float)INCOMING_DURATION_MS;
    s_slide_amount=watch_incoming(progress);
    if(progress>=1){s_slide_active=false;s_slide_amount=1;prv_end_media_slide();}
  }
  // An item-only transition, including its final frame, changes no
  // clock, readings or frame geometry. Still paint the final activity so
  // its confirmed presentation and any visible countdown can resume.
  if(layout_was_moving) {
    prv_sync_layers();
    if(!s_layout_active&&s_slide_active)prv_dirty(s_background_layer);
  } else prv_dirty(s_context_layer);
  if(s_layout_active || s_slide_active) prv_schedule_motion();
  else prv_activity_clock_schedule();
}
static void prv_cancel_motion(void) {
  if(s_motion_timer) { app_timer_cancel(s_motion_timer);s_motion_timer=NULL; }
  s_layout_active=false;s_slide_active=false;s_slide_amount=1;prv_clear_media_motion();
}
static void prv_schedule_motion(void) {
  if((!s_layout_active&&!s_slide_active)||s_motion_timer||!s_app_focused)return;
  s_motion_timer=app_timer_register(MOTION_FRAME_MS,prv_motion_frame,NULL);
  if(!s_motion_timer) {
    // A decorative allocation failure must settle the visible composition,
    // rather than leave a partial incoming paint waiting for the next minute.
    prv_cancel_motion();s_pose=s_pose_target;
    prv_sync_layers();prv_activity_clock_schedule();
  }
}
static void prv_apply_unobstructed_layout(void) {
  if(s_window_layer==NULL) return;
  const bool motion=s_app_focused && s_animations_enabled && !s_peek_transition &&
      layer_get_unobstructed_bounds(s_window_layer).size.h>=FULL_LAYOUT_HEIGHT;
  const PavCard *activity=prv_primary_activity();
  char identity[PAV_PROVIDER_BYTES+PAV_ID_BYTES+2]={0};
  if(activity)snprintf(identity,sizeof(identity),"%s|%s",activity->provider,activity->id);
  const bool replaced=s_native->activity_identity[0]&&activity&&
      (strcmp(identity,s_native->activity_identity)||
       (activity->presentation==PAV_PRESENTATION_MEDIA&&
        memcmp(activity->visual_token,s_native->activity_visual,8)));
  if(replaced&&motion) {
    prv_media_replaced(activity);
    s_native->activity_plan.cache.drawn=false;
    s_slide_active=true;s_slide_amount=0;s_slide_clock=(XoceUiMotionClock){prv_millis(),0};
  }
  if(!activity){s_slide_active=false;prv_clear_media_motion();s_native->activity_identity[0]=0;}
  else {
    memcpy(s_native->activity_identity,identity,sizeof(identity));
    memcpy(s_native->activity_visual,activity->visual_token,8);
  }
  const WatchPose target=prv_full_pose();
  const bool layout_changed=!s_pose_ready||s_layout_active||
      memcmp(&target,&s_pose_target,sizeof(target))!=0;
  if(layout_changed)s_native->activity_plan.cache.drawn=false;
  if(!s_pose_ready) {s_pose=s_pose_from=s_pose_target=target;s_pose_ready=true;}
  else if(memcmp(&target,&s_pose_target,sizeof(target))!=0) {
    s_pose_from=s_pose;s_pose_target=target;s_layout_clock=(XoceUiMotionClock){prv_millis(),0};s_layout_active=motion;
    if(!motion)s_pose=target;
  }
  if(!motion) {prv_cancel_motion();s_pose=s_pose_target;}
  if(layout_changed||s_peek_transition)prv_sync_layers();
  else if(s_context_layer)prv_dirty(s_context_layer);
  prv_activity_clock_schedule();
  prv_schedule_motion();
}
static void prv_sync_layers(void) {
  if(!s_app_focused || !s_background_layer || !s_context_layer) return;
  const int surface_height=prv_pose_height();
  const WatchPose unfitted=prv_pose_at_height(surface_height);
  const float reveal=watch_smooth((watch_context_visibility(unfitted)-0.72f)/0.28f);
  int top=86;
  if(s_layout_active||unfitted.peek>0) {
    const WatchPose p=prv_fit_pose(unfitted,surface_height);
    // Keep incoming activity ink below the moving reading group. Offset the
    // bounds by the same amount so clipping does not move its final geometry.
    const float bottom=p.row_y+(prv_activity_top()>86?p.label_y+8:p.number_size*0.5f+6);
    const int clear=prv_round(bottom+0.499f);
    if(clear>top)top=clear;
  }
  // The lowered Round shelf extends to y=238. Keep its descenders inside
  // the context layer as the parent reveals it.
  const int bottom=86+prv_round((WATCH_ROUND_ELSE(238,228)-86)*reveal);
  const int height=bottom>top?bottom-top:0;
  layer_set_frame(s_context_layer,GRect(0,top,FACE_WIDTH,height));
  layer_set_bounds(s_context_layer,GRect(0,top-86,FACE_WIDTH,height));
  layer_set_hidden(s_context_layer,height<=0);
  prv_dirty(s_context_layer);
  if(!(s_slide_active&&!s_layout_active))prv_dirty(s_background_layer);
}
static void prv_schedule_context_expiry(bool rebase) {
  time_t now;uint16_t milliseconds;time_ms(&now,&milliseconds);
  if(s_native->activity_plan.cache.valid&&
      (int64_t)now>=(int64_t)s_native->activity_plan.cache.valid_until)
    memset(&s_native->activity_plan,0,sizeof(s_native->activity_plan));
  uint32_t next=dynamic_context_prune(&s_context,now);
  const uint32_t activity_next=pav_state_prune(&s_activities,(uint32_t)now);
  if(activity_next&&(!next||activity_next<next))next=activity_next;
  // Ordinary provider/phone updates often leave the same expiry in place.
  // Keep the existing wakeup unless the earliest deadline changes. Refresh
  // relative time on minute/focus events to handle wall-clock adjustments.
  if(!rebase&&s_context_timer&&next==s_context_timer_deadline)return;
  if(s_context_timer){app_timer_cancel(s_context_timer);s_context_timer=NULL;}
  s_context_timer_deadline=0;
  if(next>(uint32_t)now) {
    const uint32_t seconds=next-(uint32_t)now;
    s_context_timer=app_timer_register((seconds>3600?3600:seconds)*1000-milliseconds,prv_context_expired,NULL);
    if(s_context_timer)s_context_timer_deadline=next;
  }
}
static void prv_activity_clock_tick(void *context) {
  (void)context;s_activity_timer=NULL;
  if(!s_app_focused)return;
  pav_state_prune(&s_activities,(uint32_t)time(NULL));
  if(s_context_layer)prv_dirty(s_context_layer);
  prv_activity_clock_schedule();
}
static void prv_context_expired(void *context) {
  (void)context;s_context_timer=NULL;
  if(s_background_layer)prv_dirty(s_background_layer);
  prv_schedule_context_expiry(false);prv_apply_unobstructed_layout();
}

static void prv_draw_drop(GContext *ctx,int cx,int cy,int radius,GColor color) {
  const int r=radius<4?4:radius,belly=r*2/3;
  GPoint points[]={GPoint(cx,cy-r),GPoint(cx-belly,cy+r/3),GPoint(cx+belly,cy+r/3)};
  GPath path={.num_points=3,.points=points};
  graphics_context_set_fill_color(ctx,color);gpath_draw_filled(ctx,&path);
  graphics_fill_circle(ctx,GPoint(cx,cy+r/3),belly);
}
static void prv_draw_symbol(GContext *ctx,const ComplicationSlot *slot,int cx,int cy,
                            int size,unsigned kind) {
  const GColor ink=prv_accent_color();
  graphics_context_set_stroke_color(ctx,ink);graphics_context_set_fill_color(ctx,ink);
  graphics_context_set_stroke_width(ctx,2);
  if(!(slot->flags&COMPLICATION_FLAG_BITMAP)) {
    int top=cy;
    if(kind==COMPLICATION_SEMANTIC_TEMPERATURE||kind==COMPLICATION_SEMANTIC_UV)top=cy-9;
    else if(kind==COMPLICATION_SEMANTIC_HUMIDITY)top=cy-(size/2<4?4:size/2);
    else if(kind==COMPLICATION_SEMANTIC_PRECIPITATION)top=cy-8;
    else if(kind==COMPLICATION_SEMANTIC_WIND)top=cy-6;
    else if(kind==COMPLICATION_SEMANTIC_BATTERY) {
      const bool phone=slot->source_kind==COMPLICATION_SOURCE_PHONE||slot->detail==COMPLICATION_DETAIL_PHONE_BATTERY;
      top=cy+((phone?-8:-4)*size/20)-1;
    } else if(kind==COMPLICATION_SEMANTIC_CONDITION)top=cy-3*size/20-4*size/20-1;
    if(top<cy)prv_note_reading_ink(top);
  }
  if(slot->flags&COMPLICATION_FLAG_BITMAP)prv_draw_bitmap(ctx,slot,cx-size/2,cy-size/2,size,ink,false);
  else if(kind==COMPLICATION_SEMANTIC_HUMIDITY)prv_draw_drop(ctx,cx,cy,size/2,ink);
  else if(kind==COMPLICATION_SEMANTIC_PRECIPITATION) {
    // Rain is a cloud with falling strokes; humidity is a single droplet.
    graphics_fill_circle(ctx,GPoint(cx-3,cy-3),4);
    graphics_fill_circle(ctx,GPoint(cx+2,cy-4),4);
    graphics_fill_rect(ctx,GRect(cx-7,cy-3,14,5),3,GCornersAll);
    for(int x=-4;x<=4;x+=4)graphics_draw_line(ctx,GPoint(cx+x,cy+5),GPoint(cx+x-1,cy+8));
  } else if(kind==COMPLICATION_SEMANTIC_TEMPERATURE) {
    graphics_draw_round_rect(ctx,GRect(cx-2,cy-8,4,13),2);
    graphics_fill_circle(ctx,GPoint(cx,cy+5),4);
    graphics_draw_line(ctx,GPoint(cx,cy-5),GPoint(cx,cy+5));
  } else if(kind==COMPLICATION_SEMANTIC_BATTERY) {
    const bool phone=slot->source_kind==COMPLICATION_SOURCE_PHONE||slot->detail==COMPLICATION_DETAIL_PHONE_BATTERY;
    xoce_ui_draw_content_icon(ctx,phone?XOCE_ICON_PHONE:XOCE_ICON_BATTERY,GPoint(cx,cy),size,ink);
  } else if(kind==COMPLICATION_SEMANTIC_WIND) {
    for(int y=-5;y<=5;y+=5)graphics_draw_line(ctx,GPoint(cx-7,cy+y),GPoint(cx+6-(y?2:0),cy+y));
  } else if(kind==COMPLICATION_SEMANTIC_UV) {
    graphics_draw_circle(ctx,GPoint(cx,cy),3);
    for(int d=-1;d<=1;d+=2) {
      graphics_draw_line(ctx,GPoint(cx+d*6,cy),GPoint(cx+d*8,cy));
      graphics_draw_line(ctx,GPoint(cx,cy+d*6),GPoint(cx,cy+d*8));
    }
  } else if(kind==COMPLICATION_SEMANTIC_CONDITION)
    xoce_ui_draw_content_icon(ctx,XOCE_ICON_WEATHER,GPoint(cx,cy),size,ink);
  graphics_context_set_stroke_width(ctx,1);
}
static bool prv_draw_number(GContext *ctx,const ReadingParts *parts,float center,float baseline,
                            float point,float unit_point,float width,bool preserve_format) {
  char number[READING_PART_BYTES];
  if(preserve_format)watch_layout_copy_utf8(parts->number,number,sizeof(number));
  else reading_native_number(parts->number,number,sizeof(number));
  const float vector_unit_width=parts->unit[0]?prv_vector_width(parts->unit,unit_point):0;
  const bool vector_unit=vector_unit_width>=0;
  const int body_unit_point=prv_point(prv_round(unit_point)<s_type.secondary?
      s_type.secondary:prv_round(unit_point));
  const float unit_width=vector_unit?vector_unit_width:prv_measure(parts->unit,body_unit_point).w;
  float number_width=prv_vector_width(number,point);
  if(number_width<0)return false;
  if(number_width+unit_width>width) {
    point*=((width-unit_width)/number_width);
    if(point<16)return false;
    number_width=prv_vector_width(number,point);
  }
  const float x=center-(number_width+unit_width)/2;
  prv_vector(ctx,number,x,baseline,point,s_text_color);
  if(unit_width) {
    if(vector_unit)prv_vector(ctx,parts->unit,x+number_width,baseline,unit_point,s_text_color);
    else prv_text(ctx,parts->unit,body_unit_point,prv_round(x+number_width),
        prv_round(baseline),prv_round(unit_width)+3,s_text_color,GTextAlignmentLeft);
  }
  return true;
}
static void prv_utility_text(GContext *ctx,const char *text,bool date,int x,int baseline,
    int width,GColor color,GTextAlignment alignment) {
  prv_text(ctx,text,date?s_type.date:s_type.secondary,
      x,baseline,width,color,alignment);
}
static int prv_reading_height(void) {
  const int height=s_window_layer?layer_get_unobstructed_bounds(s_window_layer).size.h:FULL_LAYOUT_HEIGHT;
  return s_grid_drawing&&s_reading_cell_bottom<height?s_reading_cell_bottom:height;
}
static ReadingNumberLayout s_reading_numbers[2];
#ifdef PBL_ROUND
static int s_reading_width=88,s_reading_centers[2];
static void prv_reading_band(WatchPose pose) {
  const int inset=6;
  const int top=prv_round(pose.row_y-(s_grid_drawing?18:24)),bottom=prv_round(pose.row_y+(s_grid_drawing?18:pose.label_y+10));
  const GRect band=xoce_ui_circle_band(GRect(0,0,FACE_WIDTH,FULL_LAYOUT_HEIGHT),
      GRect(0,top,FACE_WIDTH,bottom-top),inset);
  s_reading_width=band.size.w/2-10;
  s_reading_centers[0]=band.origin.x+band.size.w/4;
  s_reading_centers[1]=band.origin.x+3*band.size.w/4;
}
#define READING_WIDTH s_reading_width
#else
#define READING_WIDTH READING_CONTENT_WIDTH
#endif
static const char *prv_caption(const ComplicationSlot *slot,unsigned kind,unsigned home,const char *locale,char *buffer,size_t capacity){
  reading_caption(slot,kind,prv_reading_index(home),locale,buffer,capacity);
  if(s_hide_titles&&reading_state(slot,time(NULL))==READING_VALUE)
    watch_layout_copy_utf8(reading_qualifier(slot,kind,locale),buffer,capacity);
  return buffer;
}
static void prv_fit_reading_numbers(WatchPose pose) {
  ReadingMeasureScratch *const scratch=&s_reading_measure;
  ReadingNumberInput input[2]={0};
  const time_t now=time(NULL);
  if(s_has_complications)for(unsigned i=0;i<2;++i){
    const ComplicationSlot *slot=prv_reading_slot(i);
    if(!slot||!complication_is_selected(slot)||reading_state(slot,now)!=READING_VALUE||
        !prv_slot_text(slot,scratch->text,sizeof(scratch->text)))continue;
    const bool numeric=reading_parts(scratch->text,&scratch->parts);
    const unsigned kind=reading_semantic(slot,&scratch->parts,numeric);
    prv_caption(slot,kind,i,i18n_get_system_locale(),scratch->caption,sizeof(scratch->caption));
    if(numeric){
      reading_native_number(scratch->parts.number,scratch->number,sizeof(scratch->number));
      const bool symbol=(slot->flags&COMPLICATION_FLAG_BITMAP)||
          (kind>=COMPLICATION_SEMANTIC_TEMPERATURE&&kind<=COMPLICATION_SEMANTIC_CONDITION);
      input[i]=(ReadingNumberInput){prv_vector_width(scratch->number,100),
          scratch->parts.unit[0]?prv_measure(scratch->parts.unit,s_type.secondary).w:0,prv_reading_icon_size(),symbol,
          symbol&&!strcmp(scratch->parts.unit,"%"),scratch->caption[0]!=0};
    }else{
      const float width=prv_vector_width(scratch->text,100);
      if(width>0)input[i]=(ReadingNumberInput){width,0,0,false,false,true};
    }
  }
#ifdef PBL_ROUND
  prv_reading_band(pose);
  const int widths[]={s_reading_width,s_reading_width};
  reading_number_pair_in(input,prv_round(pose.number_size),widths,s_reading_numbers);
#else
  reading_number_pair(input,prv_round(pose.number_size),s_reading_numbers);
#endif
}
static WatchPose prv_measure_reading_pose(WatchPose pose,int height,int *bottom) {
  ReadingMeasureScratch *const scratch=&s_reading_measure;
  if(s_grid&&!s_grid_drawing&&pose.context<.001f&&pose.peek<.001f){
    if(bottom)*bottom=FULL_LAYOUT_HEIGHT-2;
    return pose;
  }
  if(s_rows&&pose.context<.001f&&pose.peek<.001f){
    const int row=s_type.secondary+10<30?30:s_type.secondary+10;
    int top=prv_round(pose.row_y-pose.number_size*.5f);
    if(top+2*row>height-4)top=height-4-2*row;
    if(top<pose.clock_y+6){pose.clock_y=top-6;}
    pose.row_y=top+row*.5f;pose.label_y=row;pose.number_size=pose.number_size>28?28:pose.number_size;
    if(bottom)*bottom=top+2*row;
    return pose;
  }
  prv_fit_reading_numbers(pose);
  int first_height=0,second_ascent=0,second_descent=0;
  bool second_line=false;
  if(s_has_complications)for(unsigned i=0;i<2;++i) {
    const ComplicationSlot *slot=prv_reading_slot(i);
    if(!slot||!complication_is_selected(slot))continue;
    const ReadingState state=reading_state(slot,time(NULL));
    const bool value=state==READING_VALUE&&prv_slot_text(slot,scratch->text,sizeof(scratch->text));
    if(!value)snprintf(scratch->text,sizeof(scratch->text),"%s",reading_state_label(state,i18n_get_system_locale()));
    const bool numeric=value&&reading_parts(scratch->text,&scratch->parts);
    const unsigned kind=reading_semantic(slot,&scratch->parts,numeric);
    prv_caption(slot,kind,i,i18n_get_system_locale(),scratch->caption,sizeof(scratch->caption));
    if(s_grid_drawing&&state!=READING_VALUE&&!scratch->caption[0])
      watch_layout_copy_utf8(reading_label(slot,kind,prv_reading_index(i),i18n_get_system_locale()),scratch->caption,sizeof(scratch->caption));
    MusicTextMetrics first;
    const char *second=scratch->caption;
    bool has_second=scratch->caption[0]!=0,overflow=false;
    if(numeric) {
      reading_native_number(scratch->parts.number,scratch->number,sizeof(scratch->number));
      const ReadingNumberLayout fit=s_reading_numbers[i];overflow=fit.overflow;
      first=fit.overflow?prv_music_measure(NULL,reading_overflow_label(i18n_get_system_locale()),s_type.secondary):
          prv_activity_clock_measure(NULL,scratch->number,fit.point);
      if(!fit.overflow&&!fit.unit_below&&scratch->parts.unit[0]) {
        const MusicTextMetrics unit=prv_music_measure(NULL,scratch->parts.unit,s_type.secondary);
        if(unit.ascent>first.ascent)first.ascent=unit.ascent;
        if(unit.descent>first.descent)first.descent=unit.descent;
      }
      if(!has_second&&fit.unit_below){second=scratch->parts.unit;has_second=true;}
    } else if(value&&prv_vector_width(scratch->text,100)>0) {
      const ReadingNumberLayout fit=s_reading_numbers[i];overflow=fit.overflow;
      first=fit.overflow?prv_music_measure(NULL,reading_overflow_label(i18n_get_system_locale()),s_type.secondary):
          prv_activity_clock_measure(NULL,scratch->text,fit.point);
    } else {
      first=prv_music_measure(NULL,scratch->text,s_type.secondary);
      if(first.width>READING_WIDTH&&!has_second){second=scratch->text;has_second=true;}
    }
    /* Overflow can wrap just like a text-only value. Reserve its second
     * line before placing the clock/activity, using the same fit as paint. */
    if(overflow&&!has_second&&first.width>READING_WIDTH){
      second=reading_overflow_label(i18n_get_system_locale());has_second=true;
    }
    if(first.ascent+first.descent>first_height)first_height=first.ascent+first.descent;
    if(has_second) {
      const MusicTextMetrics ink=prv_music_measure(NULL,second,s_type.secondary);
      if(ink.ascent>second_ascent)second_ascent=ink.ascent;
      if(ink.descent>second_descent)second_descent=ink.descent;
      second_line=true;
    }
  }
  pose=dynamic_reading_pose(pose,height,first_height,second_ascent,second_descent,second_line);
  if(bottom)*bottom=prv_round(pose.row_y+(second_line?pose.label_y+second_descent:(first_height+1)/2));
  return pose;
}
static WatchPose prv_reading_pose(WatchPose pose,int height,int *bottom) {
  const unsigned previous=s_font_role;
  s_font_role=FONT_READINGS;
  const WatchPose result=prv_measure_reading_pose(pose,height,bottom);
  s_font_role=previous;
  return result;
}

static void prv_reading_caption(GContext *ctx,const char *caption,const char *qualifier,
                                 int center,const WatchPose *p) {
  const int baseline=prv_round(p->row_y+p->label_y);
  if(!caption[0]||
      baseline+prv_text_descent(caption,s_type.secondary)>prv_reading_height()-2)return;
  int caption_width=READING_WIDTH;
#ifdef PBL_ROUND
  if(s_grid_drawing){
    const int top=baseline-prv_text_ascent(caption,s_type.secondary);
    const int bottom=baseline+prv_text_descent(caption,s_type.secondary);
    const GRect band=xoce_ui_circle_band(GRect(0,0,FACE_WIDTH,FULL_LAYOUT_HEIGHT),GRect(0,top,FACE_WIDTH,bottom-top+1),6);
    caption_width=band.size.w/2-10;
    center=band.origin.x+band.size.w*(center<FACE_WIDTH/2?1:3)/4;
  }
#endif
  char fitted[COMPLICATION_MAX_LABEL_BYTES+16];
  watch_layout_copy_utf8(caption,fitted,sizeof(fitted));
  prv_ellipsize(fitted,sizeof(fitted),s_type.secondary,caption_width);
  // Keep the full qualifier. A separator plus an ellipsis adds no identity.
  const size_t qualifier_length=strlen(qualifier);
  if(qualifier[0]&&(strncmp(fitted,qualifier,qualifier_length)||
      (strcmp(fitted,caption)&&strlen(fitted)<=qualifier_length+7)))
    watch_layout_copy_utf8(qualifier,fitted,sizeof(fitted));
  prv_utility_text(ctx,fitted,false,center-caption_width/2,baseline,
      caption_width,prv_muted_text(1),GTextAlignmentCenter);
}
static void prv_age_mark(GContext *ctx,int center,const WatchPose *p) {
  const GPoint at=GPoint(center+47,prv_round(p->row_y+p->label_y)-3);
  if(at.y+2>prv_reading_height()-2)return;
  prv_note_reading_ink(at.y-3);
  // The outer column margin keeps this marker clear of a full-width qualifier.
  graphics_context_set_stroke_width(ctx,1);graphics_context_set_stroke_color(ctx,prv_muted_text(1));
  graphics_draw_circle(ctx,at,2);
  graphics_draw_line(ctx,at,GPoint(at.x,at.y-1));
  graphics_draw_line(ctx,at,GPoint(at.x+1,at.y+1));
}
static int prv_reading_text(GContext *ctx,const char *text,int center,const WatchPose *p,
                            bool second_line,GColor color,bool complete) {
  const int second=prv_round(p->row_y+p->label_y);
  second_line=second_line&&second+prv_text_descent(text,s_type.secondary)<=prv_reading_height()-2;
  MusicLines *const lines=&s_native->reading_lines;
  music_wrap(text,s_type.secondary,READING_WIDTH,second_line?2:1,false,
      prv_music_measure,NULL,lines);
  if(complete&&!lines->complete)return 0;
  for(int i=0;i<lines->count;++i) {
    const char *line=lines->text[i];
    const MusicTextMetrics ink=prv_body_measure(line,s_type.secondary);
    const int ascent=ink.ascent,descent=ink.descent;
    const int baseline=i?second:prv_round(p->row_y+(ascent-descent)/2.0f);
    if(baseline+descent>prv_reading_height()-2)return 0;
    prv_text(ctx,line,s_type.secondary,center-READING_WIDTH/2,baseline,
        READING_WIDTH,color,GTextAlignmentCenter);
  }
  return lines->count;
}
static void prv_draw_reading(GContext *ctx,unsigned index,const WatchPose *p) {
  if(!s_has_complications)return;
  const ComplicationSlot *slot=prv_reading_slot(index);
  if(!slot||!complication_is_selected(slot))return;
  #ifdef PBL_ROUND
  const int center=s_reading_centers[index],icon_size=prv_reading_icon_size();
#else
  const int center=index?150:50,icon_size=prv_reading_icon_size();
#endif
  const char *locale=i18n_get_system_locale();
  const ReadingState state=reading_state(slot,time(NULL));
  ReadingMeasureScratch *const scratch=&s_reading_measure;
  const bool has_text=state==READING_VALUE&&prv_slot_text(slot,scratch->text,sizeof(scratch->text));
  const bool numeric=has_text&&reading_parts(scratch->text,&scratch->parts);
  const unsigned kind=reading_semantic(slot,&scratch->parts,numeric);
  prv_caption(slot,kind,index,locale,scratch->caption,sizeof(scratch->caption));
  if(state!=READING_VALUE) {
    // Unavailable/expired sources retain public identity, never old values.
    prv_reading_text(ctx,reading_state_label(state,locale),center,p,false,prv_muted_text(1),false);
    prv_reading_caption(ctx,scratch->caption[0]?scratch->caption:reading_label(slot,kind,prv_reading_index(index),locale),
        reading_qualifier(slot,kind,locale),center,p);
    return;
  }
  const bool bitmap=(slot->flags&COMPLICATION_FLAG_BITMAP)!=0;
  const bool aged=reading_is_aged(slot,time(NULL));
  bool second_line=false;
  if(bitmap&&!has_text) {
    const int size=prv_round(p->number_size);
    if(p->row_y+size/2.0f<=prv_reading_height()-2) {
      prv_draw_bitmap(ctx,slot,center-size/2,prv_round(p->row_y-size/2),size,prv_accent_color(),false);
    }
  } else if(numeric) {
    reading_native_number(scratch->parts.number,scratch->number,sizeof(scratch->number));
    const int unit_width=scratch->parts.unit[0]?prv_measure(scratch->parts.unit,s_type.secondary).w:0;
    const ReadingNumberLayout layout=s_reading_numbers[index];
    if(layout.overflow)goto overflow;
    {
      float x=center-layout.width/2.0f;
      if(layout.icon) {prv_draw_symbol(ctx,slot,prv_round(x+icon_size/2.0f),prv_round(p->row_y),icon_size,kind);x+=icon_size+READING_ICON_GAP;}
      MusicTextMetrics ink=prv_activity_clock_measure(NULL,scratch->number,layout.point);
      if(!layout.unit_below&&scratch->parts.unit[0]) {
        const MusicTextMetrics unit_ink=prv_body_measure(scratch->parts.unit,s_type.secondary);
        const int ascent=unit_ink.ascent,descent=unit_ink.descent;
        if(ascent>ink.ascent)ink.ascent=ascent;
        if(descent>ink.descent)ink.descent=descent;
      }
      const float baseline=p->row_y+(ink.ascent-ink.descent)/2.0f;
      prv_vector(ctx,scratch->number,x,baseline,layout.point,s_text_color);
      if(scratch->parts.unit[0]) {
        const int left=layout.unit_below?center-unit_width/2:prv_round(x+layout.number_width+READING_UNIT_GAP);
        prv_text(ctx,scratch->parts.unit,s_type.secondary,left,
            layout.unit_below?prv_round(p->row_y+p->label_y):prv_round(baseline),unit_width+2,s_text_color,GTextAlignmentLeft);
      }
      second_line=layout.unit_below;
    }
  } else if(has_text) {
    // Clock-like scalars keep every glyph; arbitrary numeric shapes must not
    // become an ellipsis merely because their unit is not in our formatter.
    const float at100=prv_vector_width(scratch->text,100);
    if(at100>0) {
      const ReadingNumberLayout layout=s_reading_numbers[index];
      if(!layout.overflow) {
        const MusicTextMetrics ink=prv_activity_clock_measure(NULL,scratch->text,layout.point);
        prv_vector(ctx,scratch->text,center-layout.width/2.0f,p->row_y+(ink.ascent-ink.descent)/2.0f,layout.point,s_text_color);
      } else goto overflow;
    } else {
      const bool number=(slot->semantic_flags&COMPLICATION_SEMANTIC_VALUE)!=0;
      const int lines=prv_reading_text(ctx,scratch->text,center,p,!scratch->caption[0],s_text_color,number);
      second_line=lines>1;
      if(number&&!lines)goto overflow;
    }
  } else goto overflow;
  goto finish;
 overflow:
  second_line=prv_reading_text(ctx,reading_overflow_label(locale),center,p,!scratch->caption[0],s_text_color,false)>1;
 finish:
  if(!second_line&&scratch->caption[0])prv_reading_caption(ctx,scratch->caption,reading_qualifier(slot,kind,locale),center,p);
  if(aged)prv_age_mark(ctx,center,p);
}
static void prv_draw_reading_grid(GContext *ctx,WatchPose pose,int height){
  const DynamicType original=s_type;
  s_type.secondary=reading_grid_secondary(s_type.secondary);
  const unsigned next=reading_grid_next_page(prv_reading_mask(),s_reading_page);
  s_grid_drawing=true;
  const int shift=height<FULL_LAYOUT_HEIGHT?15:0;
  for(unsigned row=0;row<2;++row){
    s_grid_pair_page=row?next:s_reading_page;
    s_reading_cell_bottom=row?height:reading_grid_row(s_type.secondary,1)-20-shift;
    WatchPose pair=pose;pair.row_y=reading_grid_row(s_type.secondary,row)-shift;pair.number_size=28;pair.label_y=0;
    pair=prv_reading_pose(pair,prv_reading_height(),NULL);
#ifdef PBL_ROUND
    // A shifted row may have a different chord. Time 2 has a fixed width
    // and can reuse the number fit computed during the pose measurement.
    prv_fit_reading_numbers(pair);
#endif
    prv_draw_reading(ctx,0,&pair);prv_draw_reading(ctx,1,&pair);
  }
  s_reading_cell_bottom=FULL_LAYOUT_HEIGHT;s_grid_drawing=false;s_type=original;
}
static void prv_draw_reading_row(GContext *ctx,unsigned home,WatchPose pose){
 const ComplicationSlot *slot=prv_reading_slot(home);if(!s_has_complications||!slot||!complication_is_selected(slot))return;
 const char *locale=i18n_get_system_locale();const ReadingState state=reading_state(slot,time(NULL));
 ReadingMeasureScratch *const scratch=&s_reading_measure;
 bool value=state==READING_VALUE&&prv_slot_text(slot,scratch->text,sizeof(scratch->text));
 if(!value)snprintf(scratch->text,sizeof(scratch->text),"%s",reading_state_label(state,locale));
 bool numeric=value&&reading_parts(scratch->text,&scratch->parts);unsigned kind=reading_semantic(slot,&scratch->parts,numeric);
 prv_caption(slot,kind,home,locale,scratch->caption,sizeof(scratch->caption));
 if(!s_hide_titles&&!scratch->caption[0])watch_layout_copy_utf8(reading_label(slot,kind,reading_page_slot(s_reading_page,home),locale),scratch->caption,sizeof(scratch->caption));
 const int center=prv_round(pose.row_y+home*pose.label_y),height=s_type.secondary+10;
 GRect band=GRect(8,center-height/2,FACE_WIDTH-16,height);
#ifdef PBL_ROUND
 band=xoce_ui_circle_band(GRect(0,0,FACE_WIDTH,FULL_LAYOUT_HEIGHT),band,8);
#endif
 int left=band.origin.x,right=left+band.size.w;const bool symbol=(slot->flags&COMPLICATION_FLAG_BITMAP)||(kind>=COMPLICATION_SEMANTIC_TEMPERATURE&&kind<=COMPLICATION_SEMANTIC_CONDITION);
 if(symbol){prv_draw_symbol(ctx,slot,left+9,center,18,kind);left+=22;}
 const int baseline=center+(prv_text_ascent(scratch->text,s_type.secondary)-prv_text_descent(scratch->text,s_type.secondary))/2;
 if(numeric){
   reading_native_number(scratch->parts.number,scratch->number,sizeof(scratch->number));
   const int unit=scratch->parts.unit[0]?prv_measure(scratch->parts.unit,s_type.secondary).w+2:0;
   const char *qualifier=reading_qualifier(slot,kind,locale);
   const int required=qualifier[0]?prv_measure(qualifier,s_type.secondary).w+8:0;
   int point=prv_round(pose.number_size),width;
   while(point>22&&prv_vector_width(scratch->number,point)+unit+required>right-left)point-=2;
   width=prv_round(prv_vector_width(scratch->number,point))+unit;
   if(width+required<=right-left){
     MusicTextMetrics ink=prv_activity_clock_measure(NULL,scratch->number,point);
     int numeric_baseline=center+(ink.ascent-ink.descent)/2;
     int label_width=right-left-width-8;if(label_width<0)label_width=0;
     prv_ellipsize(scratch->caption,sizeof(scratch->caption),s_type.secondary,label_width);
     if(required&&strcmp(scratch->caption,qualifier))watch_layout_copy_utf8(qualifier,scratch->caption,sizeof(scratch->caption));
     if(scratch->caption[0])prv_text(ctx,scratch->caption,s_type.secondary,left,baseline,label_width,prv_muted_text(1),GTextAlignmentLeft);
     prv_vector(ctx,scratch->number,right-width,numeric_baseline,point,s_text_color);
     if(unit)prv_text(ctx,scratch->parts.unit,s_type.secondary,right-unit+2,baseline,unit,s_text_color,GTextAlignmentLeft);
     return;
   }
   snprintf(scratch->text,sizeof(scratch->text),"%s",reading_overflow_label(locale));
 }
 if(!value&&(slot->flags&COMPLICATION_FLAG_BITMAP)){/* unavailable state wins over old artwork */}
 int width=prv_measure(scratch->text,s_type.secondary).w;
 int label_width=right-left-width-8;
 if(label_width>0){prv_ellipsize(scratch->caption,sizeof(scratch->caption),s_type.secondary,label_width);if(scratch->caption[0])prv_text(ctx,scratch->caption,s_type.secondary,left,baseline,label_width,prv_muted_text(1),GTextAlignmentLeft);}
 if(width>right-left){prv_ellipsize(scratch->text,sizeof(scratch->text),s_type.secondary,right-left);width=right-left;}
 prv_text(ctx,scratch->text,s_type.secondary,right-width,baseline,width,s_text_color,GTextAlignmentLeft);
}
static void prv_lower_palette(bool lower,GColor *background,GColor *text){
 *background=s_background_color;*text=s_text_color;
 if(lower&&s_split){s_background_color=s_lower_background;s_text_color=s_lower_text;}
}
static bool prv_watch_battery_warning(BatteryChargeState charge) {
  return charge.charge_percent<=10&&!charge.is_charging;
}
static void prv_draw_disconnected(GContext *ctx,int top,int split_y) {
  const int size=20,inset=4;
  GRect band=GRect(inset,top,FACE_WIDTH-2*inset,size);
#ifdef PBL_ROUND
  band=xoce_ui_circle_band(GRect(0,0,FACE_WIDTH,FULL_LAYOUT_HEIGHT),band,inset);
#endif
  const int x=band.origin.x+band.size.w-size;
  const GColor background=top+size/2>=split_y?s_lower_background:s_background_color;
  const GColor badge={.argb=reading_warning_ink(background.argb)};
  const GColor glyph={.argb=reading_contrast_ink(badge.argb)};
  graphics_context_set_fill_color(ctx,badge);
  graphics_fill_rect(ctx,GRect(x,top,size,size),4,GCornersAll);
  // Pebble rounds a two-pixel line up to three pixels. The mask preserves
  // the two-pixel stroke and the gap between the Bluetooth rune and its slash.
  static const uint16_t disconnected_glyph[16]={
    0x00c3,0x01c7,0x03ce,0x0edc,0x1cb8,0x1c70,0x0ee0,0x01c0,
    0x0380,0x0760,0x0ef8,0x1cdc,0x3acc,0x73c0,0x61c0,0x00c0
  };
  graphics_context_set_fill_color(ctx,glyph);
  for(int row=0;row<16;++row){
    uint16_t bits=disconnected_glyph[row];
    int column=0;
    while(bits){
      while(!(bits&1)){bits>>=1;++column;}
      const int start=column;
      while(bits&1){bits>>=1;++column;}
      graphics_fill_rect(ctx,GRect(x+2+start,top+2+row,column-start,1),0,GCornerNone);
    }
  }
}
static void prv_draw_status(GContext *ctx,WatchPose p,int split_y) {
  if(!s_show_status)return;
  const bool active=p.context>.75f;
  const int y=active?WATCH_ROUND_ELSE(29,8):
      prv_round(watch_lerp(watch_lerp(WATCH_ROUND_ELSE(135,130),WATCH_ROUND_ELSE(79,50),watch_clamp(p.context)),WATCH_ROUND_ELSE(93,100),p.peek));
  const bool watch_battery_low=prv_watch_battery_warning(s_battery);
  const bool phone_battery_low=wfc_phone_status_fresh(&s_context,time(NULL));
  if(watch_battery_low||phone_battery_low) {
    int x=active?FACE_WIDTH-55:5;
#ifdef PBL_ROUND
    const GRect band=xoce_ui_circle_band(GRect(0,0,FACE_WIDTH,FULL_LAYOUT_HEIGHT),
        GRect(4,y-1,FACE_WIDTH-8,12),1);
    x=active?band.origin.x+band.size.w-52:band.origin.x+1;
#endif
    const GColor ink=prv_warning_color();
    if(watch_battery_low) {
      xoce_ui_draw_content_icon(ctx,XOCE_ICON_BATTERY,GPoint(x+5,y+5),12,ink);x+=12;
    }
    if(phone_battery_low)xoce_ui_draw_content_icon(ctx,XOCE_ICON_PHONE,GPoint(x+4,y+5),12,ink);
  }
  if(!s_phone_connected)prv_draw_disconnected(ctx,y-4,split_y);
}
typedef struct { const char *text; int point,left,baseline,width,bottom; } DatePaint;

static DatePaint prv_date_paint(WatchPose pose,int clock_top,int clock_right) {
  const unsigned previous=s_font_role;
  s_font_role=FONT_DATE;
  DatePaint paint={0};
  const int wanted=prv_round(pose.date_y),gap=3;
  const bool alongside=pose.context>.75f;
  for(unsigned attempt=0;attempt<(alongside?2:4);++attempt) {
    const char *date=alongside||attempt%2?s_numeric_date_buffer:s_compact_date_buffer;
    const int point=attempt<(alongside?1:2)?s_type.date:s_type.secondary;
    const MusicTextMetrics ink=prv_body_measure(date,prv_point(point));
    const int latest=clock_top-gap-ink.descent;
    const int baseline=alongside||wanted<latest?wanted:latest;
    if(baseline-ink.ascent<WATCH_ROUND_ELSE(12,3))continue;
    int left=8,right=FACE_WIDTH-8;
#ifdef PBL_ROUND
    const GRect band=xoce_ui_circle_band(GRect(0,0,FACE_WIDTH,FULL_LAYOUT_HEIGHT),
        GRect(0,baseline-ink.ascent,FACE_WIDTH,ink.ascent+ink.descent+1),7);
    left=band.origin.x;right=left+band.size.w;
#endif
    // Do not let the date cross the clock during entry, exit or Peek.
    if(alongside&&left<clock_right+8)left=clock_right+8;
    if(ink.width+2>right-left)continue;
    int x=prv_round(pose.date_x)-ink.width/2;
    if(x<left)x=left;
    if(x+ink.width+2>right)x=right-ink.width-2;
    paint=(DatePaint){date,point,x,baseline,ink.width+2,baseline+ink.descent};
    break;
  }
  s_font_role=previous;
  return paint;
}

static bool prv_reading_home_configured(unsigned index) {
  const ComplicationSlot *slot=prv_reading_slot(index);
  return slot&&complication_is_selected(slot);
}
static GRect prv_dock_rule_band(int y) {
#ifdef PBL_ROUND
  return xoce_ui_circle_band(GRect(0,0,FACE_WIDTH,FULL_LAYOUT_HEIGHT),GRect(0,y,FACE_WIDTH,5),16);
#else
  return GRect(13,y,FACE_WIDTH-26,1);
#endif
}
static GColor prv_decoration_ink(GColor automatic){
  return s_decoration_rgb==DISPLAY_DECORATION_AUTO?automatic:GColorFromHEX(s_decoration_rgb);
}
static bool prv_decorations(void) {
  return s_native->display.value[DISPLAY_DECORATIONS]!=0;
}
// The layout owns the rail. Glyph bounds may nudge it within the safe
// gutter but choosing a font does not select a different decoration style.
static int prv_dock_y(WatchPose pose,int clock_bottom,int reading_top,int height) {
  const bool idle=pose.context<.001f&&pose.peek<.001f;
  int wanted=prv_round(pose.clock_y)+WATCH_ROUND_ELSE(15,15);
  if(idle&&s_rows)wanted=WATCH_ROUND_ELSE(139,126);
  if(idle&&s_grid)wanted=WATCH_ROUND_ELSE(119,118);
  if(!idle)wanted=prv_round(pose.clock_y)+WATCH_ROUND_ELSE(7,8);
  return decoration_rail_y(clock_bottom,reading_top,height,wanted);
}
static void prv_draw_dock(GContext *ctx,WatchPose pose,int y,int clock_bottom,int reading_top,int height) {
  if(y<0)return;
  const bool left=prv_reading_home_configured(0),right=prv_reading_home_configured(1);
  if(!left&&!right)return;
  const bool decorated=prv_decorations();
  const ReadingPageMarks marks=s_shake&&pose.peek<.001f?
      reading_page_marks(prv_reading_mask(),s_reading_page):(ReadingPageMarks){0,0};
  if(!decorated&&marks.count<2)return;
  const GRect band=prv_dock_rule_band(y);
  const int inset=band.origin.x,end=band.origin.x+band.size.w,mid=FACE_WIDTH/2;
  const GColor rule=prv_muted_text(.58f);
  if(decorated){
    graphics_context_set_fill_color(ctx,prv_decoration_ink(rule));
    graphics_fill_rect(ctx,GRect(inset,y,band.size.w,1),0,GCornerNone);
    if(pose.context<.001f&&pose.peek<.001f) {
      // The caps sit at the edge, outside the two reading columns. This
      // does not change just because one font has a taller glyph.
      graphics_fill_rect(ctx,GRect(inset,y,1,6),0,GCornerNone);
      graphics_fill_rect(ctx,GRect(end-1,y,1,6),0,GCornerNone);
    }
    const bool stacked=s_rows&&pose.context<.001f&&pose.peek<.001f;
    if(left&&right&&!stacked&&prv_round(pose.row_y)+10<height-4) {
      graphics_fill_rect(ctx,GRect(mid,prv_round(pose.row_y)-10,1,20),0,GCornerNone);
    }
  }
  const int mark_height=y>clock_bottom&&y+1<reading_top?3:1,mark_y=y-mark_height/2;
  const GColor accent=prv_accent_color();
  if(marks.count<2){
    graphics_context_set_fill_color(ctx,prv_decoration_ink(accent));
    graphics_fill_rect(ctx,GRect(mid-11,mark_y,23,mark_height),mark_height/2,GCornersAll);
  }else{
    const int first=mid-4*(marks.count-1);
    for(unsigned i=0;i<marks.count;++i){
      const bool active=i==marks.active;
      const int half=active?3:1;
      graphics_context_set_fill_color(ctx,active?accent:rule);
      graphics_fill_rect(ctx,GRect(first+(int)i*8-half,mark_y,2*half+1,mark_height),mark_height/2,GCornersAll);
    }
  }
}
typedef struct { char code[3];const char *rain,*now; } RainWords;
static const RainWords *prv_rain_words(const char *locale) {
  static const RainWords words[]={
    {"en","Rain","Now"},{"cs","Déšť","Teď"},{"sk","Dážď","Teraz"},
    {"de","Regen","Jetzt"},{"fr","Pluie","Maintenant"},{"es","Lluvia","Ahora"},
    {"it","Pioggia","Ora"},{"pt","Chuva","Agora"},{"nl","Regen","Nu"},
    {"pl","Deszcz","Teraz"},{"da","Regn","Nu"},{"sv","Regn","Nu"},
    {"no","Regn","Nå"},{"nb","Regn","Nå"},{"nn","Regn","No"},
    {"fi","Sade","Nyt"},{"hu","Eső","Most"},{"ro","Ploaie","Acum"},
    {"tr","Yağmur","Şimdi"}};
  if(locale)for(unsigned i=1;i<sizeof(words)/sizeof(words[0]);i++)
    if(!strncmp(locale,words[i].code,2))return &words[i];
  return &words[0];
}

static void prv_draw_rain_glance(GContext *ctx,const RainGlance *rain,int baseline,
    GColor background,GColor text) {
  const unsigned best=rain_glance_pick(rain);
  if(best==RAIN_VISIBLE)return;
  const unsigned chance=rain->chance[best];
  const RainWords *words=prv_rain_words(i18n_get_system_locale());
  char clock[12]={0},line[48];
  const char *when=words->now;
  if(best) {
    const time_t stamp=(time_t)rain->starts[best];
    const struct tm *hour=localtime(&stamp);
    if(hour) {
      if(s_use_12_hour)snprintf(clock,sizeof(clock),"%d:%02d %s",hour->tm_hour%12?hour->tm_hour%12:12,
          hour->tm_min,hour->tm_hour<12?"AM":"PM");
      else snprintf(clock,sizeof(clock),"%02d:%02d",hour->tm_hour,hour->tm_min);
    }
    when=clock;
  }
  if(best&&clock[0])snprintf(line,sizeof(line),"%s %s · %u%%",words->rain,when,chance);
  else if(!best)snprintf(line,sizeof(line),"%s · %u%%",when,chance);
  else snprintf(line,sizeof(line),"%u%%",chance);
  int point=prv_point(s_type.secondary>20?20:s_type.secondary);
  GRect band=GRect(11,baseline-point,FACE_WIDTH-22,point+3);
#ifdef PBL_ROUND
  band=xoce_ui_circle_band(GRect(0,0,FACE_WIDTH,FULL_LAYOUT_HEIGHT),band,8);
#endif
  const GColor previous_bg=s_background_color,previous_text=s_text_color;
  s_background_color=background;s_text_color=text;
  s_font_role=FONT_READINGS;
  int width=prv_measure(line,point).w;
  const int available=band.size.w-19;
  if(width>available&&best&&clock[0]) {
    snprintf(line,sizeof(line),"%s · %u%%",when,chance);
    width=prv_measure(line,point).w;
  }
  if(width>available&&when[0]) {
    snprintf(line,sizeof(line),"%u%%",chance);
    width=prv_measure(line,point).w;
  }
  // Imported reading fonts can exceed even the numeric fallback on a
  // short circular chord; do not paint beyond the reserved safe band.
  if(width>available){s_background_color=previous_bg;s_text_color=previous_text;return;}
  // Reserve the same symmetric margin with decorations either on or off.
  // A tighter face keeps the words rather than switching them just for chrome.
  const int side_space=12;
  if(width+2*side_space>available){
    for(int smaller=point-1;smaller>=14;--smaller){
      const int fit=prv_measure(line,smaller).w;
      if(fit+2*side_space<=available){point=smaller;width=fit;break;}
    }
  }
  const int room=(available-width)/2;
  const int left=band.origin.x+room;
  if(prv_decorations()&&room>=5) {
    const int rule=room>=side_space?8:room-4;
    const int y=baseline-prv_point(s_type.secondary>20?20:s_type.secondary)/4;
    graphics_context_set_fill_color(ctx,prv_decoration_ink(prv_muted_text(.5f)));
    graphics_fill_rect(ctx,GRect(band.origin.x,y,rule,1),0,GCornerNone);
    graphics_fill_rect(ctx,GRect(band.origin.x+band.size.w-rule,y,rule,1),0,GCornerNone);
  }
  prv_draw_drop(ctx,left+6,baseline-point/4,5,prv_accent_color());
  prv_text(ctx,line,point,left+19,baseline,width+2,text,GTextAlignmentLeft);
  s_background_color=previous_bg;s_text_color=previous_text;
}
#ifdef PBL_ROUND
static float prv_round_clock_width(WatchPose pose,MusicTextMetrics clock) {
  const GRect band=xoce_ui_circle_band(GRect(0,0,FACE_WIDTH,FULL_LAYOUT_HEIGHT),
      GRect(0,prv_round(pose.clock_y)-clock.ascent,FACE_WIDTH,clock.ascent+clock.descent+1),6);
  const float left=pose.clock_x-band.origin.x,right=band.origin.x+band.size.w-pose.clock_x;
  return 2*(left<right?left:right);
}
#endif
static void prv_draw_background(Layer *layer,GContext *ctx) {
  const unsigned previous=s_font_role;
  s_font_role=FONT_CLOCK;
  if(prv_pebble_preset()==FONT_LECO && !s_classic_leco_attempted && s_window_layer){
    const GRect frame=layer_get_frame(s_window_layer);
    if(frame.origin.x==0 && frame.origin.y==0 && prv_pose_height()>=FULL_LAYOUT_HEIGHT){
      // A one-time calibration in this layer before painting any user
      // content. The normal fill below replaces it in the same frame.
      s_classic_leco_attempted=true;
      s_classic_leco=leco_scale_capture(ctx,FACE_WIDTH,FULL_LAYOUT_HEIGHT);
      s_native->activity_shelf_top=0;
    }
  }
  graphics_context_set_fill_color(ctx,s_split?s_lower_background:s_background_color);
  graphics_fill_rect(ctx,layer_get_bounds(layer),0,GCornerNone);
  graphics_context_set_antialiased(ctx,true);
  RainGlance rain;
  const bool show_rain=s_hourly_rain.base&&!s_layout_active&&!s_peek_transition&&
      s_pose.context<.001f&&prv_pose_height()>=FULL_LAYOUT_HEIGHT&&
      rain_glance(&s_hourly_rain,(uint32_t)time(NULL),&rain);
  const int rain_baseline=WATCH_ROUND_ELSE(FULL_LAYOUT_HEIGHT-32,FULL_LAYOUT_HEIGHT-11);
  const WatchPose p=show_rain?prv_reading_pose(s_pose,rain_baseline-22,NULL):prv_current_pose();
  float point=p.clock_size,width=prv_vector_width(s_time_buffer,point);
#ifdef PBL_ROUND
  MusicTextMetrics clock=prv_activity_clock_measure(NULL,s_time_buffer,prv_round(point));
  const float available=prv_round_clock_width(p,clock);
  if(available>0&&width>available) {
    // At the round shoulder a shorter glyph also gains horizontal room.
    // Make a bounded search rather than sizing off the unscaled chord.
    float lower=point*available/width,upper=point;
    for(unsigned i=0;i<3;++i) {
      const float candidate=(lower+upper)*.5f;
      const MusicTextMetrics ink=prv_activity_clock_measure(NULL,s_time_buffer,prv_round(candidate));
      if(prv_vector_width(s_time_buffer,candidate)<=prv_round_clock_width(p,ink))lower=candidate;
      else upper=candidate;
    }
    point=lower;width=prv_vector_width(s_time_buffer,point);
    clock=prv_activity_clock_measure(NULL,s_time_buffer,prv_round(point));
  }
#else
  const float available=watch_lerp(184,108,watch_clamp(p.context));
  if(available>0&&width>available){
    point*=available/width;
    width=prv_vector_width(s_time_buffer,point);
    while(prv_selected_font()==FONT_LECO && !s_classic_leco && width>available && point>20){
      point-=1; width=prv_vector_width(s_time_buffer,point);
    }
    if(prv_selected_font()!=FONT_LECO)width=available;
  }
  const MusicTextMetrics clock=prv_activity_clock_measure(NULL,s_time_buffer,prv_round(point));
#endif
  const DatePaint date=prv_date_paint(p,prv_round(p.clock_y)-clock.ascent,prv_round(p.clock_x+width/2));
  const int clock_bottom=prv_round(p.clock_y)+clock.descent;
  const int header_bottom=date.bottom>clock_bottom?date.bottom:clock_bottom;
  const bool dock=!s_layout_active&&!s_peek_transition;
  int reading_top=FULL_LAYOUT_HEIGHT;
  if(s_split||dock)s_reading_ink_top=&reading_top;
  GColor background,text;prv_lower_palette(true,&background,&text);
  s_font_role=FONT_READINGS;
  if(s_grid&&p.context<.001f&&p.peek<.001f&&!s_layout_active&&!s_peek_transition){prv_draw_reading_grid(ctx,p,show_rain?rain_baseline-22:FULL_LAYOUT_HEIGHT);}
  else if(s_rows&&p.context<.001f&&p.peek<.001f){prv_draw_reading_row(ctx,0,p);prv_draw_reading_row(ctx,1,p);}
  else {prv_draw_reading(ctx,0,&p);prv_draw_reading(ctx,1,&p);}
  s_reading_ink_top=NULL;
  s_font_role=FONT_CLOCK;
  s_background_color=background;s_text_color=text;
  const int height=prv_pose_height();
  const int rail_y=dock?prv_dock_y(p,header_bottom,reading_top,height):-1;
  int divider=FULL_LAYOUT_HEIGHT;
  if(s_split){
    const int first=reading_top==FULL_LAYOUT_HEIGHT?prv_round(p.row_y-p.number_size*.35f):reading_top;
    divider=rail_y>=0?rail_y:split_boundary(header_bottom,first,FULL_LAYOUT_HEIGHT);
    graphics_context_set_fill_color(ctx,s_background_color);
    graphics_fill_rect(ctx,GRect(0,0,FACE_WIDTH,divider),0,GCornerNone);
  }
  if(rail_y>=0){
    GColor dock_bg,dock_ink;prv_lower_palette(true,&dock_bg,&dock_ink);
    prv_draw_dock(ctx,p,rail_y,header_bottom,reading_top,height);
    s_background_color=dock_bg;s_text_color=dock_ink;
  }
  prv_vector(ctx,s_time_buffer,p.clock_x-width/2,p.clock_y,point,s_text_color);
  if(date.text){
    s_font_role=FONT_DATE;
    prv_text(ctx,date.text,date.point,date.left,date.baseline,date.width,s_text_color,GTextAlignmentLeft);
  }
  if(show_rain)prv_draw_rain_glance(ctx,&rain,rain_baseline,s_split?s_lower_background:s_background_color,
      s_split?s_lower_text:s_text_color);
  prv_draw_status(ctx,p,divider);
  s_font_role=previous;
}
static MusicTextMetrics prv_music_measure(void *context,const char *text,int point) {
  (void)context;
  return prv_body_measure(text,prv_point(point));
}
static void prv_activity_reset(void) {
  s_native->activity_identity[0]=0;
  memset(s_native->activity_visual,0,sizeof(s_native->activity_visual));
  memset(&s_native->activity_plan,0,sizeof(s_native->activity_plan));
}
static MusicTextMetrics prv_activity_clock_measure(void *context,const char *text,int point) {
  (void)context;int ascent=0,descent=0;
  LecoScaleInk classic;
  if(prv_inherits_classic()&&leco_scale_measure(s_classic_leco,text,point,&classic))
    return (MusicTextMetrics){prv_round(classic.width),classic.ascent,classic.descent};
  const uint32_t id=prv_selected_font();
  if(prv_preset_readings())return prv_body_measure(text,prv_point(point));
  if(id>FONT_TEKO){
    const ImportedTextMetrics metrics=prv_imported_measure(text,id,point,true);
    return (MusicTextMetrics){(int)ceilf(metrics.high-metrics.low),metrics.ascent,metrics.descent};
  }
  if(id&&id!=FONT_TEKO)return prv_system_measure(text,id,point);
  const unsigned char *cursor=(const unsigned char *)text;
  while(*cursor) {
    const ClockGlyph *glyph=prv_display_glyph(body_metric_next_codepoint(&cursor),id==FONT_TEKO);
    if(!glyph)return (MusicTextMetrics){0};
    if(glyph->y_max>ascent)ascent=glyph->y_max;
    if(-glyph->y_min>descent)descent=-glyph->y_min;
  }
  return (MusicTextMetrics){prv_round(prv_vector_width(text,point)),
      (ascent*point+CLOCK_FONT_UNITS_PER_EM-1)/CLOCK_FONT_UNITS_PER_EM,
      (descent*point+CLOCK_FONT_UNITS_PER_EM-1)/CLOCK_FONT_UNITS_PER_EM};
}
static MusicTextMetrics prv_activity_value_measure(void *context,const char *text,int point) {
  ActivityPlan *plan=context;ReadingParts parts;
  MusicTextMetrics result=prv_music_measure(NULL,text,point);
  if(reading_parts(text,&parts)&&activity_simple_unit(parts.unit)) {
    const char *number=parts.number;
    const MusicTextMetrics numeric=prv_activity_clock_measure(NULL,number,point);
    if(numeric.width) {
      const int unit_point=dynamic_unit_point(s_type,point);
      MusicTextMetrics unit=prv_activity_clock_measure(NULL,parts.unit,unit_point);
      const float numeric_width=prv_vector_width(number,point);
      float unit_width=parts.unit[0]?prv_vector_width(parts.unit,unit_point):0;
      if(unit_width<0){unit=prv_music_measure(NULL,parts.unit,s_type.secondary);unit_width=unit.width;}
      result=numeric;result.width=(int)(numeric_width+unit_width+0.999f);
      if(unit.ascent>result.ascent)result.ascent=unit.ascent;
      if(unit.descent>result.descent)result.descent=unit.descent;
    }
  }
  if(plan&&plan->card->directions[0]) {
    result.width+=40;
    if(result.ascent<24)result.ascent=24;
    if(result.descent<8)result.descent=8;
  }
  return result;
}
static void prv_activity_append(char *text,size_t capacity,const char *tail) {
  if(!tail||!tail[0])return;
  const size_t length=strlen(text);
  if(length+4>=capacity)return;
  if(length)watch_layout_copy_utf8(" · ",text+length,capacity-length);
  watch_layout_copy_utf8(tail,text+strlen(text),capacity-strlen(text));
}
static bool prv_activity_line(const PavCard *card,const PavDatum *datum,uint32_t now,
    int width,int point,bool wrap_essential,const char *state,const char *qualifier,char *text,size_t capacity) {
  char *const value=s_native->activity_value;
  const size_t value_capacity=sizeof(s_native->activity_value);
  text[0]=0;
  if(!pav_format_item(card,datum,now,s_phone_connected,text,capacity))return false;
  const bool essential=datum->type!=PAV_TEXT;
  if(essential&&state&&state[0])prv_activity_append(text,capacity,state);
  if(essential&&prv_measure(text,point).w>width)return wrap_essential;
  const char *label=activity_role(card,datum);
  if(label[0]) {
    if(datum->type==PAV_TEXT) {
      watch_layout_copy_utf8(text,value,value_capacity);
      watch_layout_copy_utf8(label,text,capacity);
      watch_layout_copy_utf8(": ",text+strlen(text),capacity-strlen(text));
      watch_layout_copy_utf8(value,text+strlen(text),capacity-strlen(text));
    } else prv_activity_append(text,capacity,label);
  }
  if(!essential&&state&&state[0]) {
    watch_layout_copy_utf8(text,value,value_capacity);
    watch_layout_copy_utf8(state,text,capacity);prv_activity_append(text,capacity,value);
  }
  if(qualifier&&qualifier[0])prv_activity_append(text,capacity,qualifier);
  if(essential) {
    if(!pav_format_item(card,datum,now,s_phone_connected,value,value_capacity))return false;
    if(state&&state[0])prv_activity_append(value,value_capacity,state);
    const int value_width=prv_measure(value,point).w;
    if(prv_measure(text,point).w>width) {
      const size_t n=strlen(value);
      char *const suffix=s_native->activity_suffix;
      const size_t suffix_capacity=sizeof(s_native->activity_suffix);
      watch_layout_copy_utf8(text+n,suffix,suffix_capacity);
      if(width-value_width<prv_measure(" · …",point).w)suffix[0]=0;
      else prv_ellipsize(suffix,suffix_capacity,point,width-value_width);
      watch_layout_copy_utf8(value,text,capacity);
      watch_layout_copy_utf8(suffix,text+strlen(text),capacity-strlen(text));
    }
  } else prv_ellipsize(text,capacity,point,width);
  return prv_measure(text,point).w<=width;
}
static __attribute__((noinline)) int prv_activity_top(void) {
  // Tracks often swap without changing the readings. Do not look up and
  // measure their glyphs again for each motion frame. Model/settings writes
  // invalidate the shelf, and the per-slot state catches expiry and rollback.
  const ReadingLanguage *language=reading_language(i18n_get_system_locale());
  const time_t now=time(NULL);
  uint8_t states[2]={0};
  bool cacheable=true;
  if(s_has_complications)for(unsigned i=0;i<2;++i){
    const ComplicationSlot *slot=prv_reading_slot(i);
    if(slot&&complication_is_selected(slot)){
      states[i]=1+reading_state(slot,now);
      // A selected absolute time can reformat without a new packet (OS
      // 12/24-hour preference or timezone), unlike fixed scalar/text data.
      if(slot->flags&COMPLICATION_FLAG_TIMESTAMP)cacheable=false;
    }
  }
  if(cacheable&&s_native->activity_shelf_top&&s_native->activity_shelf_page==s_reading_page&&
      s_native->activity_shelf_language==language&&
      !memcmp(s_native->activity_shelf_states,states,sizeof(states)))return s_native->activity_shelf_top;
  int bottom=0;
  prv_reading_pose(watch_pose_context(false),FULL_LAYOUT_HEIGHT,&bottom);
  // Let the stage immediately follow actual ink, not an empty caption
  // row; keep complex qualifiers and second-line units outside the stage.
  // Reserve the same settled reading shelf for every preset. The Time 2
  // context layer begins at 86; a rail placed above that was clipped.
  const int minimum=WATCH_ROUND_ELSE(108,86),top=bottom+5;
  s_native->activity_shelf_language=language;
  s_native->activity_shelf_page=s_reading_page;
  memcpy(s_native->activity_shelf_states,states,sizeof(states));
  const int shelf=top>minimum?top:minimum;
  s_native->activity_shelf_top=cacheable?shelf:0;
  return shelf;
}

static void prv_prepare_activity(const PavCard *card,uint32_t now,ActivityPlan *out) {
  const ReadingLanguage *language=reading_language(i18n_get_system_locale());
  const int top=prv_activity_top();
  if(out->layout.top==top&&activity_plan_current(&out->cache,card,language,now,s_phone_connected))return;
  memset(out,0,sizeof(*out));out->card=card;
  pav_format_item(card,&card->main,now,s_phone_connected,out->main,sizeof(out->main));
  const bool media=card->presentation==PAV_PRESENTATION_MEDIA;
  if(!media) {
    if(card->source_state==PAV_PAUSED) {
      watch_layout_copy_utf8(reading_language(i18n_get_system_locale())->paused,out->role,sizeof(out->role));
      prv_activity_append(out->role,sizeof(out->role),activity_role(card,&card->main));
    } else watch_layout_copy_utf8(activity_role(card,&card->main),out->role,sizeof(out->role));
    prv_ellipsize(out->role,sizeof(out->role),s_type.secondary,180);
    if(pav_datum_visible(card,&card->support,now,s_phone_connected)&&
        !prv_activity_line(card,&card->support,now,card->support.type==PAV_TEXT?2048:180,s_type.secondary,true,
            NULL,NULL,out->support,sizeof(out->support)))out->support[0]=0;
  }
  int secondary_left=10,secondary_width=180;
#ifdef PBL_ROUND
  const GRect secondary_band=xoce_ui_circle_band(GRect(0,0,FACE_WIDTH,FULL_LAYOUT_HEIGHT),
      GRect(0,192,FACE_WIDTH,40+SECONDARY_DROP-2),6);
  secondary_left=secondary_band.origin.x;secondary_width=secondary_band.size.w;
#endif
  out->secondary_left=secondary_left;out->secondary_width=secondary_width;
  out->secondary_point=s_type.secondary;
  out->alternate=pav_state_select(&s_activities,now,1);
  if(out->alternate) {
    const PavDatum *datum=activity_compact_datum(out->alternate);
    const unsigned selected=out->alternate->compact_item?1:0;
    const bool glyph=out->alternate->directions[selected]||out->alternate->identity_symbol||
        ((out->alternate->flags&PAV_HAS_IMAGE)&&out->alternate->presentation!=PAV_PRESENTATION_MEDIA);
    const int width=secondary_width-(glyph?ACTIVITY_SECONDARY_ICON+6:0);
    const char *state=out->alternate->source_state==PAV_PAUSED?language->paused:NULL;
    const char *qualifier=pav_qualifier(out->alternate);
    bool fitted=false;
    if(pav_datum_visible(out->alternate,datum,now,s_phone_connected)){
      fitted=prv_activity_line(out->alternate,datum,now,width,out->secondary_point,false,
          state,qualifier,out->secondary,sizeof(out->secondary));
      // The Round chin can be narrower than a paused timer's full reading.
      // Keep the entire value and state at the largest supported point that
      // actually fits; do not make a short time look valid by clipping it.
      if(!fitted&&datum->type!=PAV_TEXT){
        static const uint8_t compact_points[]={24,22,20,16,14};
        for(unsigned i=0;i<sizeof(compact_points);++i){
          const int point=compact_points[i];
          if(point>=out->secondary_point)continue;
          if(prv_activity_line(out->alternate,datum,now,width,point,false,state,
              qualifier,out->secondary,sizeof(out->secondary))){
            out->secondary_point=point;fitted=true;break;
          }
        }
      }
    }
    if(!fitted){out->alternate=NULL;out->secondary[0]=0;}
    else if(datum->type==PAV_CLOCK&&!activity_role(out->alternate,datum)[0]&&
        strcmp(activity_identity(out->alternate),qualifier))
      activity_footer_optional(out->secondary,sizeof(out->secondary),activity_identity(out->alternate),
          out->secondary_point,width,prv_music_measure,NULL);
  }
  const bool scalar=card->main.type==PAV_VALUE;
  out->numeric=scalar&&reading_parts(out->main,&out->number)&&activity_simple_unit(out->number.unit)&&
      prv_activity_clock_measure(NULL,out->number.number,26).width>0;
  const bool vector=card->main.type==PAV_CLOCK;
  const char *footer=media?activity_media_footer(card,now,s_phone_connected,
      language->paused,out->support,sizeof(out->support)):activity_identity(card);
  const char *layout_role=out->role,*layout_support=out->support;
  bool footer_symbol=true;int footer_point=media?dynamic_music_artist_point(s_type):s_type.body;
  const bool fold_support=!media&&out->support[0]&&card->main.type!=PAV_TEXT;
  if(!media&&(out->role[0]||fold_support)) {
    char *const caption=s_native->activity_caption;
    const size_t caption_capacity=sizeof(s_native->activity_caption);
    caption[0]=0;
    const char *paused=card->source_state==PAV_PAUSED?language->paused:"";
    if(paused[0])watch_layout_copy_utf8(paused,caption,caption_capacity);
    if(fold_support) {
      if(caption[0])prv_activity_append(caption,caption_capacity,out->support);
      else watch_layout_copy_utf8(out->support,caption,caption_capacity);
    }
    /* Required state/datum goes first. Optional identity is what ellipsizes. */
    if(prv_measure(caption,s_type.body).w>144)footer_symbol=false;
    if(prv_measure(caption,s_type.body).w>180&&paused[0]&&fold_support) {
      /* The formatter admitted the atomic detail at22pt. A forced second
       * line must retain that fit, rather than ellipsizing its final unit. */
      if(prv_measure(out->support,s_type.body).w>180)footer_point=s_type.secondary;
      watch_layout_copy_utf8(paused,caption,caption_capacity);
      const size_t at=strlen(caption);
      if(at+1<caption_capacity){caption[at]='\n';caption[at+1]=0;watch_layout_copy_utf8(out->support,caption+at+1,caption_capacity-at-1);}
      footer_symbol=false;
    } else if(prv_measure(caption,s_type.body).w>180&&prv_measure(caption,s_type.secondary).w<=180) {
      footer_point=s_type.secondary;footer_symbol=false;
    }
    const char *label=activity_role(card,&card->main);
    activity_footer_optional(caption,caption_capacity,label,footer_point,footer_symbol?144:180,prv_music_measure,NULL);
    activity_footer_optional(caption,caption_capacity,activity_identity(card),footer_point,footer_symbol?144:180,prv_music_measure,NULL);
    if(fold_support||!out->support[0]) {
      watch_layout_copy_utf8(caption,out->support,sizeof(out->support));footer=out->support;layout_support="";
    } else {
      watch_layout_copy_utf8(caption,out->role,sizeof(out->role));footer=out->role;
    }
    layout_role="";
  }
  const MusicTextMetrics secondary_ink=prv_music_measure(NULL,out->secondary,out->secondary_point);
  const int secondary_height=secondary_ink.ascent+secondary_ink.descent+4>ACTIVITY_SECONDARY_HEIGHT?
      secondary_ink.ascent+secondary_ink.descent+4:ACTIVITY_SECONDARY_HEIGHT;
#ifdef PBL_ROUND
  const int bottom=232;
  const int inset=6;
  const GRect surface=GRect(0,0,FACE_WIDTH,FULL_LAYOUT_HEIGHT);
  const GRect main_band=xoce_ui_circle_band(surface,GRect(0,top,FACE_WIDTH,bottom-50-top>1?bottom-50-top:1),inset);
  const GRect footer_band=xoce_ui_circle_band(surface,GRect(0,bottom-40,FACE_WIDTH,40),inset);
  const int paired_bottom=bottom-secondary_height-4;
  // The primary footer moves off the round chin when it shares its
  // stage. Measure that actual chord instead of throwing away its width.
  const GRect paired_band=xoce_ui_circle_band(surface,GRect(0,paired_bottom-40,FACE_WIDTH,40),inset);
  const ActivityGeometry geometry={main_band.origin.x,main_band.size.w,bottom,footer_band.origin.x,footer_band.size.w,
      paired_band.origin.x,paired_band.size.w};
  activity_layout_build_in(out->main,layout_role,layout_support,footer,media,vector,scalar,
      out->alternate!=NULL,(card->flags&PAV_HAS_IMAGE)!=0,
      pav_meter_visible(card,now,s_phone_connected),footer_symbol,footer_point,
      s_type.secondary,top,prv_music_measure,
      vector?prv_activity_clock_measure:scalar?prv_activity_value_measure:prv_music_measure,out,&out->layout,s_type.body,s_type.secondary,secondary_height,geometry);
#else
  activity_layout_build_type(out->main,layout_role,layout_support,footer,media,vector,scalar,
      out->alternate!=NULL,(card->flags&PAV_HAS_IMAGE)!=0,
      pav_meter_visible(card,now,s_phone_connected),footer_symbol,footer_point,
      s_type.secondary,top,prv_music_measure,
      vector?prv_activity_clock_measure:scalar?prv_activity_value_measure:prv_music_measure,out,&out->layout,s_type.body,s_type.secondary,secondary_height);
#endif
  out->layout.secondary_baseline=activity_centered_baseline(out->layout.secondary_top,
      secondary_height,secondary_ink);
  if(scalar&&card->directions[0]){
#ifdef PBL_ROUND
    out->layout.left=out->layout.content_left+40;out->layout.width=out->layout.content_width-40;
#else
    out->layout.left=50;out->layout.width=140;
#endif
  }
  out->needs_tick=out->layout.main.count&&activity_view_needs_tick(card,
      out->layout.support.count>0||(fold_support&&out->layout.footer.count>0),out->alternate,out->layout.secondary,now,s_phone_connected);
  // Preserve a single plan; a clock changes once per displayed second, while
  // static layouts survive animation frames and route heartbeats. Even hidden
  // datums participate in the expiry key so promotion/compact fit is rechecked.
  uint32_t expiry=UINT32_MAX;bool time_sensitive=false;
  for(unsigned i=0;i<s_activities.snapshot.count;++i) {
    const PavCard *item=&s_activities.snapshot.items[i];
    time_sensitive|=activity_datum_changes(item,&item->main,now,s_phone_connected)||
        activity_datum_changes(item,&item->support,now,s_phone_connected);
    const uint32_t ends[]={item->source_valid_until,item->main.valid_until,item->support.valid_until};
    for(unsigned j=0;j<3;++j)if(ends[j]>now&&ends[j]<expiry)expiry=ends[j];
  }
  out->cache=(ActivityPlanCache){card,language,now,expiry,true,s_phone_connected,time_sensitive,false};
}
static void prv_activity_clock_schedule(void) {
  const PavCard *card=prv_primary_activity();bool needed=false;
  if(card&&s_app_focused&&s_window_layer&&!s_peek_transition&&!s_layout_active&&!s_slide_active&&
      layer_get_unobstructed_bounds(s_window_layer).size.h>=FULL_LAYOUT_HEIGHT&&
      watch_context_visibility(s_pose)>0.72f) {
    prv_prepare_activity(card,(uint32_t)time(NULL),&s_native->activity_plan);
    needed=s_native->activity_plan.needs_tick;
  }
  if(!needed&&s_activity_timer){app_timer_cancel(s_activity_timer);s_activity_timer=NULL;}
  if(needed&&!s_activity_timer) {
    time_t seconds;uint16_t milliseconds;time_ms(&seconds,&milliseconds);
    s_activity_timer=app_timer_register(1000u-milliseconds,prv_activity_clock_tick,NULL);
  }
}
static void prv_draw_activity_image(GContext *ctx,const PavCard *activity,int x,int y,int size) {
  if(!(activity->flags&PAV_HAS_IMAGE)||!activity->width||!activity->height) {
    if(activity->presentation==PAV_PRESENTATION_MEDIA){
      xoce_ui_draw_content_icon(ctx,XOCE_ICON_MUSIC,GPoint(x+size/2,y+size/2),size,prv_accent_color());
      return;
    }
    graphics_context_set_stroke_color(ctx,prv_accent_color());graphics_context_set_stroke_width(ctx,2);
    graphics_draw_round_rect(ctx,GRect(x,y,size,size),3);
    for(int line=1;line<=2;++line)
      graphics_draw_line(ctx,GPoint(x+size/4,y+size*line/3),GPoint(x+size*3/4,y+size*line/3));
    return;
  }
  uint8_t ink=0;bool monochrome=true;
  for(unsigned i=0;i<PAV_PALETTE_BYTES;++i)if(activity->palette[i]&0xc0) {
    if(ink&&ink!=activity->palette[i])monochrome=false;
    ink=activity->palette[i];
  }
  const GRect fitted=xoce_ui_fit_image(GRect(x,y,size,size),activity->width,activity->height);
  const int width=fitted.size.w,height=fitted.size.h;
  const int left=fitted.origin.x,top=fitted.origin.y;
  const unsigned stride=(activity->width+1)/2;
  for(int row=0;row<height;++row) {
    int start=0;uint8_t previous=0;
    for(int column=0;column<=width;++column) {
      uint8_t color=0;
      if(column<width) {
        const unsigned sx=column*activity->width/width,sy=row*activity->height/height;
        const uint8_t pair=activity->pixels[sy*stride+sx/2];
        color=activity->palette[sx%2?pair&15:pair>>4];
        if(!(color&0xc0))color=0;
        else if(monochrome&&activity->presentation!=PAV_PRESENTATION_MEDIA)color=s_text_color.argb;
      }
      if(color!=previous) {
        if(previous&0xc0) {
          graphics_context_set_fill_color(ctx,(GColor){.argb=previous});
          graphics_fill_rect(ctx,GRect(left+start,top+row,column-start,1),0,GCornerNone);
        }
        previous=color;start=column;
      }
    }
  }
}
static void prv_activity_symbol(GContext *ctx,unsigned symbol,unsigned direction,int x,int y,int size) {
  XoceUiIcon icon=XOCE_ICON_GENERIC;
  if(direction) {
    icon=direction==PAV_DIRECTION_STRAIGHT?XOCE_ICON_DIRECTION_STRAIGHT:
        direction==PAV_DIRECTION_UTURN?XOCE_ICON_DIRECTION_UTURN:
        direction==PAV_DIRECTION_LEFT?XOCE_ICON_DIRECTION_LEFT:XOCE_ICON_DIRECTION_RIGHT;
  } else if(symbol==PAV_SYMBOL_NAVIGATION)icon=XOCE_ICON_NAVIGATION;
  else if(symbol==PAV_SYMBOL_TIMER)icon=XOCE_ICON_TIMER;
  else if(symbol==PAV_SYMBOL_MEDIA)icon=XOCE_ICON_MUSIC;
  xoce_ui_draw_content_icon(ctx,icon,GPoint(x+size/2,y+size/2),size,prv_accent_color());
}
static void prv_paint_media(GContext *ctx,const PavCard *card,const ActivityLayout *layout,int x,int y){
  for(int i=0;i<layout->main.count;++i)prv_text(ctx,layout->main.text[i],layout->point,
      x+layout->left,y+layout->main_baseline[i],layout->width,s_text_color,GTextAlignmentLeft);
  for(int i=0;i<layout->footer.count;++i)prv_text(ctx,layout->footer.text[i],layout->footer_point,
      x+layout->footer_left,y+layout->footer_baseline[i],layout->footer_width,prv_muted_text(1),GTextAlignmentLeft);
  if(layout->icon_size>0)prv_draw_activity_image(ctx,card,x+layout->icon_left,y+layout->icon_top,layout->icon_size);
}
static void prv_draw_activity(GContext *ctx,const PavCard *card,int y) {
  const uint32_t now=(uint32_t)time(NULL);ActivityPlan *plan=&s_native->activity_plan;
  prv_prepare_activity(card,now,plan);const ActivityLayout *layout=&plan->layout;
  if(!layout->main.count)return;
  // The rail uses the existing gutter above the primary; neither a solo
  // activity nor a pair needs to move to make room for it.
  if(prv_decorations()&&!s_layout_active&&!s_peek_transition&&y==-86&&
      (prv_reading_home_configured(0)||prv_reading_home_configured(1))) {
    const int bottom=y+layout->top;
    // Measure the chord at the screen position, not the context layer's
    // local coordinate (the latter would be near the Round top edge).
    const GRect band=prv_dock_rule_band(layout->top);
    graphics_context_set_fill_color(ctx,prv_decoration_ink(prv_muted_text(.58f)));
    graphics_fill_rect(ctx,GRect(band.origin.x,bottom,band.size.w,1),0,GCornerNone);
  }
  const int x=s_slide_active?prv_round(FACE_WIDTH*(1-s_slide_amount)):0;
  if(layout->media){
    MediaTransition *motion=&s_native->media_motion;
    if(s_slide_active&&media_paint_visible(&motion->outgoing,now,s_phone_connected))
      prv_paint_media(ctx,&motion->outgoing.card,&motion->outgoing.layout,
          media_outgoing_x(&motion->outgoing,s_slide_amount),y);
    else prv_end_media_slide();
    prv_paint_media(ctx,card,layout,x,y);
    if(s_app_focused)media_paint_capture(&motion->latest,card,layout,x);
    goto secondary;
  }
  prv_clear_media_motion();
  for(int i=0;i<layout->main.count;++i) {
    if(layout->vector)prv_vector(ctx,layout->main.text[i],x+layout->left,
        y+layout->main_baseline[i],layout->point,s_text_color);
    else if(plan->numeric) {
      const int width=card->directions[0]?layout->content_width-40:layout->content_width,center=layout->content_left+layout->content_width/2+(card->directions[0]?20:0);
      prv_draw_number(ctx,&plan->number,x+center,y+layout->main_baseline[i],layout->point,
          dynamic_unit_point(s_type,layout->point),width,true);
    } else prv_text(ctx,layout->main.text[i],layout->point,x+layout->left,
        y+layout->main_baseline[i],layout->width,s_text_color,GTextAlignmentLeft);
  }
  if(card->main.type==PAV_VALUE&&card->directions[0]) {
    const MusicTextMetrics ink=prv_activity_value_measure(NULL,layout->main.text[0],layout->point);
    prv_activity_symbol(ctx,0,card->directions[0],x+10,
        y+layout->main_baseline[0]+(ink.descent-ink.ascent-32)/2,32);
  }
  if(layout->role_baseline)prv_text(ctx,plan->role,s_type.secondary,x+layout->content_left,y+layout->role_baseline,layout->content_width,
      prv_muted_text(1),GTextAlignmentLeft);
  for(int i=0;i<layout->support.count;++i)prv_text(ctx,layout->support.text[i],layout->support_point,x+layout->content_left,
      y+layout->support_baseline[i],layout->content_width,s_text_color,GTextAlignmentLeft);
  for(int i=0;i<layout->footer.count;++i)prv_text(ctx,layout->footer.text[i],layout->footer_point,
      x+layout->footer_left,y+layout->footer_baseline[i],layout->footer_width,
      prv_muted_text(1),GTextAlignmentLeft);
  if(layout->icon_size>0&&(layout->media||((card->flags&PAV_HAS_IMAGE)&&layout->footer.count)))
    prv_draw_activity_image(ctx,card,x+layout->icon_left,y+layout->icon_top,layout->icon_size);
  else if(layout->icon_size>0&&!layout->media&&layout->footer.count)prv_activity_symbol(ctx,card->identity_symbol,0,
      x+layout->icon_left,y+layout->icon_top,layout->icon_size);
  if(layout->meter) {
    graphics_context_set_stroke_color(ctx,prv_muted_text(1));graphics_draw_rect(ctx,GRect(x+layout->content_left,y+layout->meter_top,layout->content_width,4));
    graphics_context_set_fill_color(ctx,prv_accent_color());
    const int fill=((uint32_t)card->meter*(layout->content_width-2)+32767u)/65535u;
    if(fill)graphics_fill_rect(ctx,GRect(x+layout->content_left+1,y+layout->meter_top+1,fill,2),0,GCornerNone);
  }
 secondary:
  if(layout->secondary&&plan->alternate) {
    const int top=y+layout->secondary_top+SECONDARY_DROP;
    const int left_edge=plan->secondary_left,right_edge=left_edge+plan->secondary_width;
    if(prv_decorations()){
      const int rule_width=plan->secondary_width>108?108:plan->secondary_width;
      const int rule_y=top-2-SECONDARY_DROP/2,rule_left=(FACE_WIDTH-rule_width)/2;
      graphics_context_set_stroke_color(ctx,prv_decoration_ink(prv_muted_text(.58f)));
      graphics_context_set_stroke_width(ctx,1);
      graphics_draw_line(ctx,GPoint(rule_left,rule_y),GPoint(rule_left+rule_width-1,rule_y));
    }
    const PavCard *other=plan->alternate;const unsigned selected=other->compact_item?1:0;
    const bool bitmap=(other->flags&PAV_HAS_IMAGE)&&other->presentation!=PAV_PRESENTATION_MEDIA&&!other->directions[selected];
    const bool glyph=bitmap||other->directions[selected]||other->identity_symbol;
    const int icon_size=ACTIVITY_SECONDARY_ICON,left=left_edge+(glyph?icon_size+6:0),icon_top=top+(layout->secondary_height-icon_size)/2;
    if(bitmap)prv_draw_activity_image(ctx,other,left_edge,icon_top,icon_size);
    else if(glyph)prv_activity_symbol(ctx,other->identity_symbol,other->directions[selected],left_edge,icon_top,icon_size);
    prv_text(ctx,plan->secondary,plan->secondary_point,left,y+layout->secondary_baseline+SECONDARY_DROP,right_edge-left,
        prv_muted_text(1),GTextAlignmentLeft);
  }
}
static void prv_suspend_presentation(void) {
  if(s_presentation_timer){app_timer_cancel(s_presentation_timer);s_presentation_timer=NULL;}
  s_native->navigation.pending=false;
}
static void prv_presentation_refresh(void *context) {
  (void)context;s_presentation_timer=NULL;
  if(!s_phone_connected||!s_transport_ready){prv_suspend_presentation();return;}
  if(!s_app_focused)return;
  const PavCard *card=prv_primary_activity();
  const WatchPose pose=prv_unfitted_pose();
  const ActivityPlan *plan=&s_native->activity_plan;
  const uint32_t now=(uint32_t)time(NULL);
  // A heartbeat confirms the last actual draw only while its exact plan is
  // still current. Expiry, motion, locale and clocks fall back to a new draw.
  if(card&&plan->cache.drawn&&!s_peek_transition&&pose.peek<0.01f&&!s_layout_active&&!s_slide_active&&
      watch_context_visibility(pose)>=0.999f&&
      activity_plan_current(&plan->cache,card,reading_language(i18n_get_system_locale()),now,s_phone_connected))
    prv_note_presentation(card,true);
  else if(s_context_layer)prv_dirty(s_context_layer);
}
static void prv_note_presentation(const PavCard *card,bool stable) {
  if(!s_phone_connected||!s_transport_ready){prv_suspend_presentation();return;}
  uint8_t primary=ACTIVITY_NAV_ABSENT,secondary=ACTIVITY_NAV_ABSENT;uint32_t expiry=0;
  const uint32_t now=(uint32_t)time(NULL);
  ActivityPlan *plan=&s_native->activity_plan;
  if(stable&&card&&plan->layout.main.count) {
    primary=(uint8_t)(card-s_activities.snapshot.items);expiry=card->source_valid_until;
    const PavDatum *items[]={&card->main,&card->support};
    for(unsigned i=0;i<2;++i)if(items[i]->type&&items[i]->valid_until&&items[i]->valid_until<expiry)
      expiry=items[i]->valid_until;
    if(plan->layout.secondary&&plan->alternate) {
      secondary=(uint8_t)(plan->alternate-s_activities.snapshot.items);
      if(plan->alternate->source_valid_until<expiry)expiry=plan->alternate->source_valid_until;
      const PavDatum *datum=activity_compact_datum(plan->alternate);
      if(datum->valid_until&&datum->valid_until<expiry)expiry=datum->valid_until;
    }
  }
  if(activity_navigation_update(&s_native->navigation,s_session.token,
      s_activities.snapshot.view_sequence,primary,secondary,0,expiry,now)) {
    if(s_presentation_timer){app_timer_cancel(s_presentation_timer);s_presentation_timer=NULL;}
    prv_send_presentation();
  }
  if(primary!=ACTIVITY_NAV_ABSENT&&!s_presentation_timer)
    s_presentation_timer=app_timer_register(ACTIVITY_NAV_REFRESH_SECONDS*1000,prv_presentation_refresh,NULL);
}
static void prv_draw_context(Layer *layer,GContext *ctx) {
  (void)layer;const WatchPose p=prv_unfitted_pose();
  const float reveal=watch_smooth((watch_context_visibility(p)-0.72f)/0.28f);
  const int y=-86+prv_round(22*(1-reveal)+65*watch_clamp(p.peek));
  const PavCard *activity=prv_primary_activity();
  GColor background,text;prv_lower_palette(true,&background,&text);
  if(activity)prv_draw_activity(ctx,activity,y);
  else memset(&s_native->activity_plan,0,sizeof(s_native->activity_plan));
  s_background_color=background;s_text_color=text;
  const bool stable=s_app_focused&&!s_peek_transition&&p.peek<0.01f&&
      reveal>=0.99f&&!s_layout_active&&!s_slide_active;
  s_native->activity_plan.cache.drawn=stable&&activity&&s_native->activity_plan.layout.main.count;
  if(s_app_focused)prv_note_presentation(activity,stable);
}
static void prv_update_clock(void) {
  const time_t now=time(NULL);struct tm *current=localtime(&now);if(!current)return;
  s_use_12_hour=watch_clock_uses_12(s_clock_format,clock_is_24h_style());
  const char *day=prv_get_localized_day(i18n_get_system_locale(),(unsigned)current->tm_wday);
  strftime(s_time_buffer,sizeof(s_time_buffer),s_use_12_hour?"%I:%M":"%H:%M",current);
  if(s_use_12_hour&&s_time_buffer[0]=='0')memmove(s_time_buffer,s_time_buffer+1,strlen(s_time_buffer));
  watch_layout_abbreviate(day,s_weekday_buffer,sizeof(s_weekday_buffer),3);
  const unsigned day_number=(unsigned)current->tm_mday,month=(unsigned)current->tm_mon+1;
  if(day_number<1||day_number>31||month<1||month>12)return;
  if(s_native->display.value[DISPLAY_DATE]==DISPLAY_DATE_MONTH_DAY)
    snprintf(s_numeric_date_buffer,sizeof(s_numeric_date_buffer),"%u/%u",month,day_number);
  else
    snprintf(s_numeric_date_buffer,sizeof(s_numeric_date_buffer),"%u.%u.",day_number,month);
  snprintf(s_compact_date_buffer,sizeof(s_compact_date_buffer),"%s · %s",s_weekday_buffer,s_numeric_date_buffer);
  if(s_background_layer)prv_dirty(s_background_layer);
  // Minute/date changes need the background only. Repaint a static activity
  // only when its actual plan, locale, expiry or geometry has changed.
  const PavCard *activity=prv_primary_activity();
  const WatchPose target=prv_full_pose();
  if(!s_pose_ready||s_layout_active||s_slide_active||
      memcmp(&target,&s_pose_target,sizeof(target))||
      (activity&&(s_native->activity_plan.layout.top!=prv_activity_top()||
          !activity_plan_current(&s_native->activity_plan.cache,activity,
          reading_language(i18n_get_system_locale()),(uint32_t)now,s_phone_connected))))
    prv_apply_unobstructed_layout();
}

// A settings preview asks for the OS clock style, independently of this
// face's explicit override. If the normal request owns the outbox, its packet
// already carries the style; otherwise finish the query after that callback.
static void prv_send_clock_format(void) {
  if(!s_format_reply_pending||!s_transport_ready)return;
  DictionaryIterator *iterator;
  if(app_message_outbox_begin(&iterator)!=APP_MSG_OK)return;
  dict_write_uint8(iterator,MESSAGE_KEY_CLOCK_FORMAT,clock_is_24h_style()?24:12);
  s_outbox_format_only=true;s_format_reply_pending=false;
  if(app_message_outbox_send()!=APP_MSG_OK)s_outbox_format_only=false;
}

static void prv_send_presentation(void) {
  if(!s_transport_ready||!s_phone_connected||!s_native->navigation.pending||
      s_native->navigation.session!=s_session.token||
      s_native->navigation.view!=s_activities.snapshot.view_sequence)return;
  DictionaryIterator *iterator=NULL;
  if(app_message_outbox_begin(&iterator)!=APP_MSG_OK||!iterator)return;
  uint8_t bytes[ACTIVITY_NAV_BYTES];activity_navigation_encode(&s_native->navigation,bytes);
  dict_write_data(iterator,MESSAGE_KEY_ACTIVITY_PRESENTED,bytes,sizeof(bytes));
  s_outbox_presentation=true;s_native->navigation.pending=false;
  if(app_message_outbox_send()!=APP_MSG_OK) {
    s_outbox_presentation=false;s_native->navigation.pending=true;
  }
}
static void prv_request_complications(bool force_baseline) {
  if(!s_transport_ready||(!force_baseline&&!s_phone_connected))return;
  DictionaryIterator *iterator;
  const AppMessageResult result = app_message_outbox_begin(&iterator);
  if (result != APP_MSG_OK || iterator == NULL) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Could not begin complication request: %d", result);
    return;
  }
  dict_write_uint8(iterator, MESSAGE_KEY_REQUEST_COMPLICATIONS, 1);
  if(force_baseline||s_session.rebaseline||s_session.awaiting_baseline)
    dict_write_uint32(iterator,MESSAGE_KEY_REQUEST_CONTEXT,dynamic_context_request_marker(&s_session));
  if(force_baseline||!s_activities.last_sequence)
    dict_write_uint32(iterator,MESSAGE_KEY_REQUEST_ACTIVITIES,s_session.token);
  dict_write_uint8(iterator, MESSAGE_KEY_CLOCK_FORMAT, clock_is_24h_style()?24:12);
  s_outbox_format_only=false;
  const AppMessageResult sent = app_message_outbox_send();
  if (sent != APP_MSG_OK) {
    dynamic_context_request_failed(&s_session);
    APP_LOG(APP_LOG_LEVEL_WARNING, "Complication request failed: %d", sent);
  } else { s_format_reply_pending=false;wfc_readings_request_accepted(&s_core, time(NULL)); }
}

static void prv_startup_request(void *context) {
  s_startup_timer = NULL;
  prv_request_complications(true);
}

static void prv_phone_connection_changed(bool connected) {
  if (!wfc_readings_connection_changed(&s_core, connected)) { return; }
  s_plain_live_readings=false;prv_suspend_presentation();
  dynamic_context_session_reset(&s_session,&s_context,connected);
  if(connected)prv_display_reply(&s_native->display,DISPLAY_APPLIED,DISPLAY_HELLO);
  // Native public timers retain their original deadline as unconfirmed while
  // disconnected. Reconnect creates a new generation before accepting packets.
  pav_state_set_connected(&s_activities,connected);
  if(connected)pav_state_set_session(&s_activities,s_session.token);
  prv_private_clear();
  s_seen_burst=0;
  s_private_rebaseline=false;
  if(s_background_layer)prv_dirty(s_background_layer);
  prv_schedule_context_expiry(false);
  prv_apply_unobstructed_layout();
  if (connected&&s_transport_ready) {
    persist_write_int(PERSIST_KEY_CONTEXT_SESSION, (int32_t)s_session.token);
    if (s_startup_timer != NULL) { app_timer_cancel(s_startup_timer); }
    s_startup_timer = app_timer_register(1000, prv_startup_request, NULL);
  }
}

static void prv_battery_changed(BatteryChargeState charge) {
  const bool changed=prv_watch_battery_warning(s_battery)!=prv_watch_battery_warning(charge);
  s_battery=charge;
  if(changed&&s_show_status)prv_dirty(s_background_layer);
}

static void prv_tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  const bool request_due = wfc_readings_tick(&s_core, time(NULL));
  prv_update_clock();
  prv_apply_colors();
  // Refresh readings without rebinding healthy independent activity/context
  // sources. A missing baseline still gets the original recovery fields.
  if(request_due)prv_request_complications(false);
  prv_schedule_context_expiry(true);
}


static void prv_unobstructed_area_will_change(GRect final_area,void *context) {
  (void)context;s_peek_transition=true;
  s_native->activity_plan.cache.drawn=false;
  const int current_height=layer_get_unobstructed_bounds(s_window_layer).size.h;
  prv_cancel_motion();
  prv_activity_reset();
  if(final_area.size.h>=current_height) s_pose=s_pose_target=prv_full_pose();
  prv_sync_layers();
}
static void prv_unobstructed_area_change(AnimationProgress progress,void *context) {
  (void)progress;(void)context;prv_sync_layers();
}
static void prv_unobstructed_area_did_change(void *context) {
  (void)context;s_peek_transition=false;s_pose=s_pose_target=prv_full_pose();prv_apply_unobstructed_layout();
  prv_sync_layers();
}
static void prv_apply_colors(void) {
  const bool night=s_native->display.value[DISPLAY_MODE]==DISPLAY_QUIET?quiet_time_is_active():s_native->display.value[DISPLAY_MANUAL]!=0;
  const GColor *palette=night?s_night_colors:s_day_colors;
  const uint32_t decoration=s_native->display.value[night?DISPLAY_DECORATION_NIGHT:DISPLAY_DECORATION_DAY];
  const bool decoration_changed=decoration!=s_decoration_rgb;
  s_decoration_rgb=decoration;
  GColor lower_background=GColorFromHEX(s_native->display.value[night?DISPLAY_LOWER_NIGHT_BG:DISPLAY_LOWER_DAY_BG]);
  GColor lower_text=GColorFromHEX(s_native->display.value[night?DISPLAY_LOWER_NIGHT_TEXT:DISPLAY_LOWER_DAY_TEXT]);
  const bool lower_changed=lower_background.argb!=s_lower_background.argb||lower_text.argb!=s_lower_text.argb;
  s_lower_background=lower_background;s_lower_text=lower_text;
  if(s_background_color.argb==palette[0].argb&&s_text_color.argb==palette[1].argb&&
      s_accent_color.argb==palette[2].argb&&!lower_changed){
    if(decoration_changed)prv_sync_layers();
    return;
  }
  s_background_color=palette[0];s_text_color=palette[1];s_accent_color=palette[2];
  if(s_window)window_set_background_color(s_window,s_background_color);
  prv_sync_layers();
}

static void prv_send_display(void){
  if(!s_transport_ready||!s_phone_connected||!s_native->display_pending||s_native->display_attempts>=3)return;
  DictionaryIterator *out;if(app_message_outbox_begin(&out)!=APP_MSG_OK)return;
  ++s_native->display_attempts;
  dict_write_data(out,MESSAGE_KEY_DISPLAY_PREFERENCES_RESULT,s_native->display_reply,s_native->display_reply_size);
  s_native->outbox_display=true;s_native->display_pending=false;s_native->display_flight=s_native->display_generation;
  if(app_message_outbox_send()!=APP_MSG_OK){s_native->outbox_display=false;s_native->display_pending=true;}
}
static void prv_display_reply(const DisplayPreferences *v,uint8_t status,uint8_t flags){
  if(flags==DISPLAY_HELLO)s_native->display_reply_size=DISPLAY_BYTES;
  if(s_native->display_reply_size==DISPLAY_LEGACY_BYTES)display_encode_legacy(v,status,flags,s_native->display_reply);
  else if(s_native->display_reply_size==DISPLAY_V2_BYTES)display_encode_v2(v,status,flags,s_native->display_reply);
  else if(s_native->display_reply_size==DISPLAY_V3_BYTES)display_encode_v3(v,status,flags,s_native->display_reply);
  else if(s_native->display_reply_size==DISPLAY_V4_BYTES)display_encode_v4(v,status,flags,s_native->display_reply);
  else if(s_native->display_reply_size==DISPLAY_V5_BYTES)display_encode_v5(v,status,flags,s_native->display_reply);
  else if(s_native->display_reply_size==DISPLAY_V6_BYTES)display_encode_v6(v,status,flags,s_native->display_reply);
  else {
    s_native->display_reply_size=DISPLAY_BYTES;
    display_encode(v,status,flags,s_native->display_reply);
  }
  ++s_native->display_generation;
  s_native->display_attempts=0;s_native->display_pending=true;prv_send_display();
}
static void prv_display_apply(const DisplayPreferences *v){
  s_native->display=*v;
  s_native->activity_shelf_top=0;
  if(prv_pebble_preset()!=FONT_LECO){
    free(s_classic_leco);s_classic_leco=NULL;s_classic_leco_attempted=false;
  }
  s_split=v->value[DISPLAY_SPLIT];s_rows=v->value[DISPLAY_ROWS]==1;s_grid=v->value[DISPLAY_ROWS]==2;s_hide_titles=v->value[DISPLAY_HIDE_TITLES];s_shake=v->value[DISPLAY_SHAKE];
  if(!s_shake)s_reading_page=0;
  prv_sync_gesture();
  for(unsigned i=0;i<3;++i){s_day_colors[i]=GColorFromHEX(v->value[i]);s_night_colors[i]=GColorFromHEX(v->value[3+i]);}
  s_clock_format=(uint8_t)v->value[DISPLAY_CLOCK];s_show_status=v->value[DISPLAY_STATUS];s_animations_enabled=v->value[DISPLAY_ANIMATIONS];s_vibration=(uint8_t)v->value[DISPLAY_VIBRATION];
  s_night_enabled=v->value[DISPLAY_MODE]==DISPLAY_QUIET;
  const DynamicType type=dynamic_type(xoce_ui_effective_text_size(v->value[DISPLAY_TEXT_SIZE],s_system_text_size));
  if(memcmp(&type,&s_type,sizeof(type))){prv_clear_media_motion();s_native->activity_plan.cache.valid=false;s_native->activity_plan.cache.drawn=false;}
  s_type=type;
}
static uint8_t prv_reading_mask(void){uint8_t mask=0;for(unsigned i=0;i<COMPLICATION_SLOT_COUNT;++i)if(complication_is_selected(&s_complications.slots[i]))mask|=(1u<<i);return mask;}
static void prv_shake(AccelAxisType axis,int32_t direction){
 (void)axis;(void)direction;const uint32_t now=prv_millis();
 if(!s_shake||!reading_page_gesture(now,s_gesture_at,s_gesture_seen,s_app_focused,s_peek_transition||prv_unfitted_pose().peek>0))return;
 s_gesture_seen=true;s_gesture_at=now;unsigned next=reading_page_next(prv_reading_mask(),s_reading_page);
 if(next==s_reading_page)return;
 s_reading_page=next;
 s_native->activity_plan.cache.valid=false;s_native->activity_plan.cache.drawn=false;
 prv_apply_unobstructed_layout();prv_sync_layers();
}
static void prv_sync_gesture(void){
 bool enabled=s_shake&&s_window;
 if(enabled&&!s_gesture_subscribed){accel_tap_service_subscribe(prv_shake);s_gesture_subscribed=true;}
 else if(!enabled&&s_gesture_subscribed){accel_tap_service_unsubscribe();s_gesture_subscribed=false;s_gesture_seen=false;}
}
static void prv_focus_will_change(bool focused) {
  if(!focused) {
    s_app_focused=false;s_native->activity_plan.cache.drawn=false;
    prv_cancel_motion();s_pose=s_pose_target;
    if(s_activity_timer){app_timer_cancel(s_activity_timer);s_activity_timer=NULL;}
    if(s_presentation_timer){app_timer_cancel(s_presentation_timer);s_presentation_timer=NULL;}
  }
}
static void prv_focus_did_change(bool focused) {
  if(focused) {
    // Reconcile expiry, identity and geometry without replaying an incoming
    // transition for content that changed beneath a system window. Refresh
    // clock/palette before the first visible paint after a minute boundary.
    s_app_focused=false;
    prv_schedule_context_expiry(true);prv_apply_unobstructed_layout();
    s_app_focused=true;
    prv_update_clock();prv_apply_colors();
    prv_sync_layers();prv_activity_clock_schedule();
  }
}

static uint32_t prv_context_request_value(const Tuple *marker) {
  if (marker == NULL || (marker->type != TUPLE_INT && marker->type != TUPLE_UINT)) { return 0; }
  uint32_t value = 0;
  if (marker->length == 1) {
    if (marker->type == TUPLE_INT && marker->value->int8 < 0) { return 0; }
    value = marker->value->uint8;
  } else if (marker->length == 2) {
    if (marker->type == TUPLE_INT && marker->value->int16 < 0) { return 0; }
    value = marker->value->uint16;
  } else if (marker->length == 4) {
    if (marker->type == TUPLE_INT && marker->value->int32 < 0) { return 0; }
    value = marker->value->uint32;
  }
  return value <= CONTEXT_MAX_SESSION_TOKEN ? value : 0;
}

static void prv_send_font(void) {
  if(!s_transport_ready || !s_phone_connected || !s_font_pending)return;
  DictionaryIterator *out;
  if(app_message_outbox_begin(&out)!=APP_MSG_OK)return;
  dict_write_data(out,MESSAGE_KEY_FONT_RESULT,s_font_reply,sizeof(s_font_reply));
  if(app_message_outbox_send()==APP_MSG_OK) {
    s_font_pending=false;
    s_outbox_font=true;
  }
}

static void prv_font_stage_expired(void *context) {
  (void)context;
  s_font_stage_timer=NULL;
  font_store_discard_staged();
}

// Display writes and layout can both need substantial stack space. Finish the
// verified write in its own frame before laying out the active view.
static __attribute__((noinline)) void prv_receive_display(DictionaryIterator *iterator,
    bool *layout_changed,bool *clock_changed,bool *background_changed) {
  DisplayPreferences next=s_native->display;
  Tuple *request=dict_find(iterator,MESSAGE_KEY_DISPLAY_PREFERENCES);uint8_t status=0,flags=0;
  if(prv_context_request_value(request)==1){
    prv_display_reply(&s_native->display,DISPLAY_APPLIED,DISPLAY_HELLO);
    return;
  }
  bool valid=false;
  if(request)valid=request->type==TUPLE_BYTE_ARRAY&&display_decode(request->value->data,request->length,&next,&status,&flags)&&next.revision&&!status&&!flags;
  else {
    static const uint32_t *const keys[]={&MESSAGE_KEY_BACKGROUND_COLOR,&MESSAGE_KEY_TEXT_COLOR,&MESSAGE_KEY_ACCENT_COLOR,&MESSAGE_KEY_NIGHT_BACKGROUND_COLOR,&MESSAGE_KEY_NIGHT_TEXT_COLOR,&MESSAGE_KEY_NIGHT_ACCENT_COLOR,&MESSAGE_KEY_CLOCK_FORMAT,&MESSAGE_KEY_SHOW_STATUS,&MESSAGE_KEY_ANIMATIONS,&MESSAGE_KEY_NOTIFICATION_VIBRATION,&MESSAGE_KEY_TEXT_SIZE,&MESSAGE_KEY_APPEARANCE_MODE,&MESSAGE_KEY_MANUAL_APPEARANCE};
    for(unsigned i=0;i<DISPLAY_LEGACY_FIELDS;++i){uint32_t value;if(!native_setting_value(dict_find(iterator,*keys[i]),&value))continue;
      DisplayPreferences candidate=next;candidate.value[i]=value;if(display_valid(&candidate))next=candidate;
    }
    uint32_t value;
    if(!dict_find(iterator,MESSAGE_KEY_CLOCK_FORMAT)&&native_setting_value(dict_find(iterator,MESSAGE_KEY_USE_12_HOUR),&value)&&value<=1)next.value[DISPLAY_CLOCK]=value?12:24;
    if(!dict_find(iterator,MESSAGE_KEY_APPEARANCE_MODE)&&native_setting_value(dict_find(iterator,MESSAGE_KEY_NIGHT_PALETTE),&value)&&value<=1)next.value[DISPLAY_MODE]=value?DISPLAY_QUIET:DISPLAY_EXPLICIT;
    valid=memcmp(&next,&s_native->display,sizeof(next))!=0;
  }
  uint32_t format;
  if(native_setting_value(dict_find(iterator,MESSAGE_KEY_CLOCK_FORMAT),&format)&&format==WATCH_CLOCK_QUERY){s_format_reply_pending=true;prv_send_clock_format();}
  if(valid&&request&&request->length==DISPLAY_LEGACY_BYTES){for(unsigned i=DISPLAY_LEGACY_FIELDS;i<DISPLAY_FIELDS;++i)next.value[i]=s_native->display.value[i];}
  if(valid&&request&&request->length<DISPLAY_V3_BYTES)
    memcpy(next.value+DISPLAY_FONTS,s_native->display.value+DISPLAY_FONTS,FONT_ROLES*sizeof(uint32_t));
  if(valid&&request&&request->length<DISPLAY_V4_BYTES)next.value[DISPLAY_DATE]=s_native->display.value[DISPLAY_DATE];
  if(valid&&request&&request->length<DISPLAY_V5_BYTES)next.value[DISPLAY_DECORATIONS]=s_native->display.value[DISPLAY_DECORATIONS];
  if(valid&&request&&request->length<DISPLAY_BYTES)next.value[DISPLAY_BLACK_CORNERS]=s_native->display.value[DISPLAY_BLACK_CORNERS];
  if(valid&&request&&request->length<DISPLAY_V6_BYTES){
    next.value[DISPLAY_DECORATION_DAY]=s_native->display.value[DISPLAY_DECORATION_DAY];
    next.value[DISPLAY_DECORATION_NIGHT]=s_native->display.value[DISPLAY_DECORATION_NIGHT];
  }
  if(valid){
    s_native->display_reply_size=request?request->length:DISPLAY_BYTES;
    if(font_store_ready(next.value+DISPLAY_FONTS,next.revision)&&display_save(&next)){
      const bool font_changed=memcmp(next.value+DISPLAY_FONTS,s_native->display.value+DISPLAY_FONTS,FONT_ROLES*sizeof(uint32_t))!=0;
      if(request&&request->length>=DISPLAY_V3_BYTES){
        font_store_apply(next.value+DISPLAY_FONTS);
        if(s_font_stage_timer){app_timer_cancel(s_font_stage_timer);s_font_stage_timer=NULL;}
      }
      if(font_changed){
        prv_clear_media_motion();
        s_native->activity_plan.cache.valid=false;
        s_native->activity_plan.cache.drawn=false;
        *layout_changed=true;
      }
      *layout_changed|=memcmp(next.value+DISPLAY_SPLIT,s_native->display.value+DISPLAY_SPLIT,(DISPLAY_V2_FIELDS-DISPLAY_SPLIT)*sizeof(uint32_t))!=0;
      *background_changed=true;
      *clock_changed=next.value[DISPLAY_CLOCK]!=s_native->display.value[DISPLAY_CLOCK]||
          next.value[DISPLAY_DATE]!=s_native->display.value[DISPLAY_DATE];
      *layout_changed|=next.value[DISPLAY_TEXT_SIZE]!=s_native->display.value[DISPLAY_TEXT_SIZE]||next.value[DISPLAY_ANIMATIONS]!=s_native->display.value[DISPLAY_ANIMATIONS];
      if(*layout_changed){activity_navigation_update(&s_native->navigation,s_session.token,s_activities.snapshot.view_sequence,ACTIVITY_NAV_ABSENT,ACTIVITY_NAV_ABSENT,0,0,(uint32_t)time(NULL));}
      prv_display_apply(&next);
#ifdef PBL_PLATFORM_EMERY
      prv_sync_bezel();
#endif
      prv_display_reply(&next,DISPLAY_APPLIED,request?0:DISPLAY_HELLO);
    }else if(request)prv_display_reply(&next,DISPLAY_SAVE_FAILED,0);
  }
}

static void prv_inbox_received(DictionaryIterator *iterator, void *context) {
  const Tuple *rain=dict_find(iterator,MESSAGE_KEY_HOURLY_RAIN_DATA);
  if(rain) {
    HourlyRain candidate;
    if(rain->type==TUPLE_BYTE_ARRAY&&
        rain_decode(&candidate,rain->value->data,rain->length,(uint32_t)time(NULL))&&
        memcmp(&candidate,&s_hourly_rain,sizeof(candidate))) {
      s_hourly_rain=candidate;
      prv_dirty(s_background_layer);
    }
    return;
  }

  Tuple *font=dict_find(iterator,MESSAGE_KEY_FONT_DATA);
  if(font && font->type==TUPLE_BYTE_ARRAY &&
      font_store_receive(font->value->data,font->length,s_font_reply)) {
    if(s_font_stage_timer)app_timer_cancel(s_font_stage_timer);
    s_font_stage_timer=app_timer_register(60000,prv_font_stage_expired,NULL);
    s_font_pending=true;
    prv_send_font();
    return;
  }
  bool layout_changed=false,clock_changed=false,background_changed=false;
  Tuple *activity_data=dict_find(iterator,MESSAGE_KEY_ACTIVITY_DATA);
  const uint32_t activity_request=prv_context_request_value(dict_find(iterator,MESSAGE_KEY_REQUEST_ACTIVITIES));
  if(!activity_data&&activity_request==1) {
    if(s_startup_timer)app_timer_cancel(s_startup_timer);
    s_startup_timer=app_timer_register(100,prv_startup_request,NULL);
  }
  if(prv_context_request_value(dict_find(iterator,MESSAGE_KEY_REQUEST_PRESENTATION))==1&&s_context_layer) {
    s_native->navigation.reported_at=0;prv_dirty(s_context_layer);
  }
  if(activity_data) {
    layout_changed=true;
    pav_state_receive(&s_activities,activity_data->type==TUPLE_BYTE_ARRAY?activity_data->value->data:NULL,
        activity_data->type==TUPLE_BYTE_ARRAY?activity_data->length:0,(uint32_t)time(NULL));
    memset(&s_native->activity_plan,0,sizeof(s_native->activity_plan));
    prv_schedule_context_expiry(false);
  }
  Tuple *context_data = dict_find(iterator, MESSAGE_KEY_CONTEXT_DATA);
  const uint32_t marker_value = prv_context_request_value(dict_find(iterator, MESSAGE_KEY_REQUEST_CONTEXT));
  if (context_data == NULL && marker_value == 1) {
    layout_changed=true;
    // PKJS may become ready after the first native request was acknowledged.
    // A new phone process starts a fresh event sequence and native session.
    dynamic_context_session_reset(&s_session,&s_context,true);pav_state_set_session(&s_activities,s_session.token);
    s_plain_live_readings=false;prv_suspend_presentation();
    persist_write_int(PERSIST_KEY_CONTEXT_SESSION,(int32_t)s_session.token);
    s_seen_burst=0;
    prv_private_clear();s_private_rebaseline=true;
    if (s_startup_timer != NULL) { app_timer_cancel(s_startup_timer); }
    s_startup_timer = app_timer_register(100, prv_startup_request, NULL);
  }
  if (context_data != NULL) {
    const WfcPhoneStatus previous=s_context;
    const bool bytes = context_data->type == TUPLE_BYTE_ARRAY;
    const bool accepted=dynamic_context_receive(&s_session,&s_context,s_phone_connected, bytes ? context_data->value->data : NULL,
        bytes ? context_data->length : 0, marker_value);
    if(accepted && marker_value==s_session.token)s_private_rebaseline=false;
    if(!accepted){prv_private_clear();layout_changed=true;}
    const time_t status_now=time(NULL);
    const bool warning=wfc_phone_status_fresh(&s_context,status_now);
    background_changed|=s_show_status&&
        (previous.ready!=warning||wfc_phone_status_fresh(&previous,status_now)!=warning);
    ContextEffects effects;
    const Tuple *state=dict_find(iterator,MESSAGE_KEY_CONTEXT_STATE);
    const bool valid=accepted&&state&&state->type==TUPLE_BYTE_ARRAY&&
        context_effects_read(state->value->data,state->length,&effects)&&
        effects.session==s_session.token;
    if(valid&&!s_session.awaiting_baseline&&!s_private_rebaseline&&
        context_effects_alert(&effects,s_session.token,(uint32_t)time(NULL),
            &s_seen_burst,s_vibration,quiet_time_is_active())) {
      if(s_vibration==1)vibes_short_pulse();else vibes_double_pulse();
    }
    prv_schedule_context_expiry(false);
  }
  Tuple *data = dict_find(iterator, MESSAGE_KEY_COMPLICATION_DATA);
  if (data != NULL) {
    const bool bytes=data->type==TUPLE_BYTE_ARRAY;
    const uint8_t *input=bytes?data->value->data:NULL;
    const size_t length=bytes?data->length:0;
    const time_t now=time(NULL);
    if(!prv_plain_reading_replay(input,length,now)) {
      background_changed=true;layout_changed=true;
      s_native->activity_plan.cache.valid=false;
      s_reading_cache_write_failed=false;
      s_native->activity_shelf_top=0;
      const bool valid=wfc_readings_receive(&s_core,input,length,now);
      s_plain_live_readings=valid&&!s_reading_cache_write_failed&&length==s_core.complication_packet_length&&
          !memcmp(input,s_core.complication_packet,length);
      if(valid) {
        prv_remove_legacy_data();
        if(s_shake&&!reading_page_present(prv_reading_mask(),s_reading_page))s_reading_page=reading_page_next(prv_reading_mask(),s_reading_page);
      }
    }
  }
  prv_receive_display(iterator,&layout_changed,&clock_changed,&background_changed);
  if(clock_changed)prv_update_clock();
  else if(layout_changed)prv_apply_unobstructed_layout();
  if(background_changed&&s_background_layer)prv_dirty(s_background_layer);
  prv_apply_colors();
}

static void prv_inbox_dropped(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_WARNING, "Complication message dropped: %d", reason);
}
static void prv_outbox_failed(DictionaryIterator *iterator, AppMessageResult reason, void *context) {
  if(s_outbox_font){s_outbox_font=false;prv_send_display();prv_send_clock_format();prv_send_presentation();return;}
  if(s_native->outbox_display){s_native->outbox_display=false;if(s_native->display_flight==s_native->display_generation)s_native->display_pending=true;prv_send_display();prv_send_clock_format();prv_send_presentation();prv_send_font();return;}
  if(s_outbox_presentation){s_outbox_presentation=false;s_native->navigation.pending=true;prv_send_display();prv_send_font();return;}
  if(s_outbox_format_only){s_outbox_format_only=false;prv_send_display();prv_send_presentation();prv_send_font();return;}
  dynamic_context_request_failed(&s_session);
  APP_LOG(APP_LOG_LEVEL_WARNING, "Complication request failed: %d", reason);
  prv_send_display();prv_send_clock_format();prv_send_font();
}
static void prv_outbox_sent(DictionaryIterator *iterator, void *context) {
  if(s_outbox_font){s_outbox_font=false;prv_send_font();prv_send_display();prv_send_clock_format();prv_send_presentation();return;}
  if(s_native->outbox_display){s_native->outbox_display=false;prv_send_display();prv_send_clock_format();prv_send_presentation();prv_send_font();return;}
  if(s_outbox_presentation)s_outbox_presentation=false;
  else if(s_outbox_format_only)s_outbox_format_only=false;
  else dynamic_context_request_acknowledged(&s_session);
  prv_send_display();prv_send_clock_format();prv_send_presentation();prv_send_font();
}


#ifdef PBL_PLATFORM_EMERY
static void prv_draw_bezel(Layer *layer,GContext *ctx) {
  // 22 px circle sampled at pixel centres, grouped into equal-width runs.
  static const uint8_t runs[][3]={{0,17,1}, {1,14,1}, {2,12,1}, {3,10,1}, {4,9,1}, {5,7,1}, {6,6,1}, {7,5,2}, {9,4,1}, {10,3,2}, {12,2,2}, {14,1,3}};
  const GSize size=layer_get_bounds(layer).size;
  graphics_context_set_fill_color(ctx,GColorBlack);
  for(unsigned i=0;i<sizeof(runs)/sizeof(runs[0]);++i){
    const int y=runs[i][0],w=runs[i][1],h=runs[i][2];
    graphics_fill_rect(ctx,GRect(0,y,w,h),0,GCornerNone);
    graphics_fill_rect(ctx,GRect(size.w-w,y,w,h),0,GCornerNone);
    graphics_fill_rect(ctx,GRect(0,size.h-y-h,w,h),0,GCornerNone);
    graphics_fill_rect(ctx,GRect(size.w-w,size.h-y-h,w,h),0,GCornerNone);
  }
}

static void prv_sync_bezel(void) {
  if(!s_window_layer)return;
  if(s_native->display.value[DISPLAY_BLACK_CORNERS]){
    if(s_bezel_layer)return;
    s_bezel_layer=layer_create(layer_get_bounds(s_window_layer));
    if(!s_bezel_layer)return;
    layer_set_update_proc(s_bezel_layer,prv_draw_bezel);
    layer_add_child(s_window_layer,s_bezel_layer);
  } else if(s_bezel_layer){
    layer_destroy(s_bezel_layer);s_bezel_layer=NULL;
  }
}
#endif

static void prv_window_load(Window *window) {
  prv_sync_gesture();
  window_set_background_color(window,s_background_color);
  s_window_layer=window_get_root_layer(window);
  const GRect bounds=layer_get_bounds(s_window_layer);
  s_background_layer=layer_create(bounds);
  layer_set_update_proc(s_background_layer,prv_draw_background);
  layer_add_child(s_window_layer,s_background_layer);
  s_context_layer=layer_create(GRect(0,86,FACE_WIDTH,0));
  layer_set_clips(s_context_layer,true);layer_set_update_proc(s_context_layer,prv_draw_context);
  layer_add_child(s_window_layer,s_context_layer);
#ifdef PBL_PLATFORM_EMERY
  prv_sync_bezel();
#endif
  prv_update_clock();
  const UnobstructedAreaHandlers handlers={.will_change=prv_unobstructed_area_will_change,
    .change=prv_unobstructed_area_change,.did_change=prv_unobstructed_area_did_change};
  unobstructed_area_service_subscribe(handlers,NULL);
}
static void prv_window_unload(Window *window) {
  (void)window;unobstructed_area_service_unsubscribe();prv_cancel_motion();prv_private_clear();
#ifdef PBL_PLATFORM_EMERY
  if(s_bezel_layer)layer_destroy(s_bezel_layer);
  s_bezel_layer=NULL;
#endif
  layer_destroy(s_context_layer);layer_destroy(s_background_layer);
  s_context_layer=NULL;s_background_layer=NULL;s_window_layer=NULL;
  free(s_classic_leco);s_classic_leco=NULL;s_classic_leco_attempted=false;
  prv_release_body_fonts();
}
/* Keep initialization scratch off the event-loop stack. */
__attribute__((noinline))
static bool prv_init(void) {
  const unsigned preferred=preferred_content_size();s_system_text_size=preferred;
  s_type=dynamic_type(xoce_ui_effective_text_size(0,preferred));
  APP_LOG(APP_LOG_LEVEL_INFO,"Text OS=%u date=%d body=%d secondary=%d",preferred,s_type.date,s_type.body,s_type.secondary);
  s_native=calloc(1,sizeof(*s_native));
  if(!s_native)return false;
  s_clock_path.points=s_clock_path_points;
  s_background_color=GColorWhite;s_text_color=GColorBlack;s_accent_color=GColorFromHEX(0x55AAFF);
  s_animations_enabled=true;s_show_status=true;
  const WfcConfig core_config={.storage={.size=prv_storage_size,.read=prv_storage_read,
    .write=prv_storage_write,.remove=prv_storage_remove},.cache_first_key=PERSIST_KEY_COMPLICATION_FIRST};
  wfc_readings_init(&s_core,&core_config,connection_service_peek_pebble_app_connection());
  dynamic_context_session_init(&s_session,persist_exists(PERSIST_KEY_CONTEXT_SESSION)?
      (uint32_t)persist_read_int(PERSIST_KEY_CONTEXT_SESSION):0);
  pav_state_init(&s_activities,s_session.token,s_phone_connected);
  persist_write_int(PERSIST_KEY_CONTEXT_SESSION,(int32_t)s_session.token);
  s_battery=battery_state_service_peek();
  DisplayPreferences saved;display_load(&saved);
  font_store_load();font_store_apply(saved.value+DISPLAY_FONTS);
  prv_display_apply(&saved);
  persist_delete(PERSIST_KEY_TEXT_SHADOW);persist_delete(PERSIST_KEY_LARGE_TEXT);
  persist_delete(PERSIST_KEY_LAYOUT_STYLE);wfc_readings_load_cache(&s_core,time(NULL));
  prv_apply_colors();
  s_window=window_create();
  if(!s_window){font_store_release_runtime_cache();memset(s_native,0,sizeof(*s_native));free(s_native);s_native=NULL;return false;}
  window_set_background_color(s_window,s_background_color);
  window_set_window_handlers(s_window,(WindowHandlers){.load=prv_window_load,.unload=prv_window_unload});
  app_message_register_inbox_received(prv_inbox_received);app_message_register_inbox_dropped(prv_inbox_dropped);
  app_message_register_outbox_failed(prv_outbox_failed);app_message_register_outbox_sent(prv_outbox_sent);
  app_focus_service_subscribe_handlers((AppFocusHandlers){.will_focus=prv_focus_will_change,
      .did_focus=prv_focus_did_change});
  // Size the reply for the complete settings payload and its dictionary header.
  const AppMessageResult messaging=app_message_open(NATIVE_INBOX_BYTES,dict_calc_buffer_size(1,(uint32_t)DISPLAY_BYTES));
  s_transport_ready=messaging==APP_MSG_OK;
  if(!s_transport_ready)APP_LOG(APP_LOG_LEVEL_WARNING,"AppMessage unavailable: %d",messaging);
  tick_timer_service_subscribe(MINUTE_UNIT,prv_tick_handler);
  window_stack_push(s_window,false);
  font_store_start_runtime_cache();
  prv_display_reply(&s_native->display,DISPLAY_APPLIED,DISPLAY_HELLO);
  APP_LOG(APP_LOG_LEVEL_INFO,"Native state %lu bytes; free heap %lu",
      (unsigned long)sizeof(*s_native),(unsigned long)heap_bytes_free());
  connection_service_subscribe((ConnectionHandlers){.pebble_app_connection_handler=prv_phone_connection_changed});
  battery_state_service_subscribe(prv_battery_changed);
  if(s_transport_ready)s_startup_timer=app_timer_register(1000,prv_startup_request,NULL);
  return true;
}
static void prv_deinit(void) {
  if(s_gesture_subscribed)accel_tap_service_unsubscribe();
  if(!s_native)return;
  if(s_font_stage_timer)app_timer_cancel(s_font_stage_timer);
  if(s_startup_timer)app_timer_cancel(s_startup_timer);
  if(s_context_timer)app_timer_cancel(s_context_timer);
  if(s_activity_timer)app_timer_cancel(s_activity_timer);
  if(s_presentation_timer)app_timer_cancel(s_presentation_timer);
  prv_cancel_motion();prv_private_clear();memset(&s_context,0,sizeof(s_context));
  battery_state_service_unsubscribe();connection_service_unsubscribe();tick_timer_service_unsubscribe();
  app_focus_service_unsubscribe();
  app_message_deregister_callbacks();window_destroy(s_window);s_window=NULL;
  font_store_release_runtime_cache();
  memset(s_native,0,sizeof(*s_native));free(s_native);s_native=NULL;
}
int main(void) {if(!prv_init())return 0;app_event_loop();prv_deinit();return 0;}
