"""Compile the production display codec/store against failing persistence boundaries."""
from pathlib import Path
import os, re, subprocess, tempfile
ROOT=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='dynamic-display-store-') as tmp:
    out=Path(tmp)
    (out/'pebble.h').write_text('''#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
bool persist_exists(uint32_t key); bool persist_read_bool(uint32_t key);
int32_t persist_read_int(uint32_t key); int persist_get_size(uint32_t key);
int persist_read_data(uint32_t key,void *out,size_t size);
int persist_write_data(uint32_t key,const void *data,size_t size);
int persist_write_int(uint32_t key,int32_t value); int persist_write_bool(uint32_t key,bool value);
''')
    source=r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "pebble.h"
#define DISPLAY_TEST_BYTES 132
static uint8_t data[100][DISPLAY_TEST_BYTES];static int sizes[100],writes;static bool fail_write,corrupt_read;
bool persist_exists(uint32_t key){return sizes[key]>0;}
int persist_get_size(uint32_t key){return sizes[key];}
int persist_read_data(uint32_t key,void *out,size_t size){int n=sizes[key];if(n>(int)size)n=(int)size;memcpy(out,data[key],n);if(corrupt_read&&(key==92||key==93)&&n)((uint8_t*)out)[10]^=1;return n;}
int32_t persist_read_int(uint32_t key){int32_t value=0;if(sizes[key]==4)memcpy(&value,data[key],4);return value;}
bool persist_read_bool(uint32_t key){return sizes[key]>0&&data[key][0]!=0;}
int persist_write_data(uint32_t key,const void *value,size_t size){if(fail_write&&(key==92||key==93))return -1;assert(size<=DISPLAY_TEST_BYTES);memcpy(data[key],value,size);sizes[key]=(int)size;++writes;return (int)size;}
int persist_write_int(uint32_t key,int32_t value){return persist_write_data(key,&value,4);}
int persist_write_bool(uint32_t key,bool value){uint8_t b=value;return persist_write_data(key,&b,1);}
#include "display_preferences.c"
int main(void){
 DisplayPreferences value,loaded,decoded;uint8_t bytes[DISPLAY_BYTES],status,flags;
 display_load(&value);assert(value.value[DISPLAY_MODE]==DISPLAY_EXPLICIT&&value.value[DISPLAY_TEXT_SIZE]==0&&value.value[DISPLAY_DECORATIONS]==1&&value.value[DISPLAY_DECORATION_DAY]==DISPLAY_DECORATION_AUTO&&value.value[DISPLAY_DECORATION_NIGHT]==DISPLAY_DECORATION_AUTO&&!value.value[DISPLAY_BLACK_CORNERS]&&value.revision==0);
 persist_write_int(2,0x123456);persist_write_int(3,0x654321);persist_write_int(75,0xabcdef);persist_write_bool(74,true);persist_write_bool(7,true);persist_write_bool(71,false);
 display_load(&value);assert(value.value[0]==0x123456&&value.value[1]==0x654321&&value.value[3]==0xabcdef&&value.value[DISPLAY_MODE]==DISPLAY_QUIET&&value.value[DISPLAY_CLOCK]==12&&!value.value[DISPLAY_ANIMATIONS]);
 value.value[DISPLAY_ROWS]=2;value.value[DISPLAY_FONTS+FONT_CLOCK]=0xf1234567;
 value.value[DISPLAY_DATE]=DISPLAY_DATE_MONTH_DAY;value.value[DISPLAY_DECORATIONS]=0;
 value.value[DISPLAY_DECORATION_DAY]=0;value.value[DISPLAY_DECORATION_NIGHT]=0xaa55ff;
 value.value[DISPLAY_BLACK_CORNERS]=1;
 value.revision=0xffffffff;value.value[DISPLAY_TEXT_SIZE]=3;value.value[DISPLAY_MODE]=DISPLAY_FOLLOW;value.value[DISPLAY_MANUAL]=1;
 display_encode(&value,DISPLAY_APPLIED,DISPLAY_HELLO,bytes);assert(display_decode(bytes,sizeof(bytes),&decoded,&status,&flags));assert(!memcmp(&value,&decoded,sizeof(value))&&!status&&flags==DISPLAY_HELLO);
 uint8_t legacy[DISPLAY_LEGACY_BYTES];display_encode_legacy(&value,0,0,legacy);assert(display_decode(legacy,sizeof(legacy),&decoded,NULL,NULL));assert(decoded.value[DISPLAY_LOWER_DAY_BG]==value.value[DISPLAY_DAY_TEXT]);
 uint8_t v2[DISPLAY_V2_BYTES];display_encode_v2(&value,0,0,v2);assert(display_decode(v2,sizeof(v2),&decoded,NULL,NULL));assert(!decoded.value[DISPLAY_FONTS+FONT_CLOCK]);
 assert(!display_decode(bytes,sizeof(bytes)-1,&decoded,NULL,NULL));bytes[1]=12;assert(!display_decode(bytes,sizeof(bytes),&decoded,NULL,NULL));
 assert(display_save(&value));display_load(&loaded);assert(!memcmp(&value,&loaded,sizeof(value)));assert(!persist_read_bool(74));
 int before=writes;assert(display_save(&value));assert(writes==before);
 uint8_t v3[DISPLAY_V3_BYTES];display_encode_v3(&value,0,0,v3);
 assert(display_decode(v3,sizeof(v3),&decoded,NULL,NULL)&&decoded.value[DISPLAY_DATE]==0&&decoded.value[DISPLAY_FONTS+FONT_CLOCK]==0xf1234567);
 uint8_t v4[DISPLAY_V4_BYTES];display_encode_v4(&value,0,0,v4);
 assert(display_decode(v4,sizeof(v4),&decoded,NULL,NULL)&&decoded.value[DISPLAY_DATE]==1&&decoded.value[DISPLAY_DECORATIONS]==1);
 uint8_t v5[DISPLAY_V5_BYTES];display_encode_v5(&value,0,0,v5);
 assert(display_decode(v5,sizeof(v5),&decoded,NULL,NULL)&&decoded.value[DISPLAY_DECORATION_DAY]==DISPLAY_DECORATION_AUTO&&decoded.value[DISPLAY_DECORATIONS]==0);
 uint8_t v6[DISPLAY_V6_BYTES];display_encode_v6(&value,0,0,v6);
 assert(display_decode(v6,sizeof(v6),&decoded,NULL,NULL)&&decoded.value[DISPLAY_DECORATION_NIGHT]==0xaa55ff&&!decoded.value[DISPLAY_BLACK_CORNERS]);
 display_encode(&value,0,0,bytes);bytes[128]=2;assert(!display_decode(bytes,sizeof(bytes),&decoded,NULL,NULL));
 const int prior_active7=persist_read_int(DISPLAY_V7_ACTIVE_KEY);
 sizes[DISPLAY_V7_ACTIVE_KEY]=0;display_load(&loaded);
 assert(loaded.value[DISPLAY_DECORATION_NIGHT]==0xaa55ff&&!loaded.value[DISPLAY_BLACK_CORNERS]);
 const int prior_active6=persist_read_int(DISPLAY_V6_ACTIVE_KEY);
 sizes[DISPLAY_V6_ACTIVE_KEY]=0;display_load(&loaded);
 assert(loaded.value[DISPLAY_DECORATIONS]==0&&loaded.value[DISPLAY_DECORATION_DAY]==DISPLAY_DECORATION_AUTO);
 const int prior_active5=persist_read_int(DISPLAY_V5_ACTIVE_KEY),prior_active4=persist_read_int(DISPLAY_V4_ACTIVE_KEY);
 sizes[DISPLAY_V5_ACTIVE_KEY]=0;display_load(&loaded);
 assert(loaded.value[DISPLAY_DATE]==1&&loaded.value[DISPLAY_DECORATIONS]==1);
 sizes[DISPLAY_V4_ACTIVE_KEY]=0;display_load(&loaded);
 assert(loaded.value[DISPLAY_DATE]==0&&loaded.value[DISPLAY_DECORATIONS]==1&&loaded.value[DISPLAY_FONTS+FONT_CLOCK]==0xf1234567);
 persist_write_int(DISPLAY_V4_ACTIVE_KEY,prior_active4);
 persist_write_int(DISPLAY_V5_ACTIVE_KEY,prior_active5);
 persist_write_int(DISPLAY_V6_ACTIVE_KEY,prior_active6);
 persist_write_int(DISPLAY_V7_ACTIVE_KEY,prior_active7);
 DisplayPreferences downgraded=value;downgraded.revision=1;downgraded.value[DISPLAY_TEXT_SIZE]=1;
 display_encode_v4(&downgraded,0,0,v4);
 assert(persist_write_data(prior_active4,v4,sizeof(v4))==DISPLAY_V4_BYTES);
 display_load(&loaded);assert(loaded.value[DISPLAY_TEXT_SIZE]==1&&loaded.value[DISPLAY_DECORATIONS]==0&&loaded.value[DISPLAY_DECORATION_DAY]==0&&loaded.value[DISPLAY_DECORATION_NIGHT]==0xaa55ff&&loaded.value[DISPLAY_BLACK_CORNERS]==1);
 display_encode_v4(&value,0,0,v4);persist_write_data(prior_active4,v4,sizeof(v4));
 assert(loaded.value[DISPLAY_FONTS+FONT_CLOCK]==0xf1234567);
 const uint32_t previous_rgb=persist_read_int(2);value.value[0]=0x111122;value.revision=2;fail_write=true;assert(!display_save(&value));assert((uint32_t)persist_read_int(2)==previous_rgb);fail_write=false;
 display_load(&loaded);assert(loaded.value[0]==previous_rgb);corrupt_read=true;assert(!display_save(&value));corrupt_read=false;display_load(&loaded);assert(loaded.value[0]==previous_rgb);
 value.value[0]=0x1000000;assert(!display_save(&value));value.value[0]=0x123456;
 for(unsigned mode=0;mode<=2;++mode)for(unsigned size=0;size<=3;++size){value.value[DISPLAY_MODE]=mode;value.value[DISPLAY_TEXT_SIZE]=size;assert(display_save(&value));display_load(&loaded);assert(!memcmp(&loaded,&value,sizeof(value)));}
 sizes[78]=sizes[79]=sizes[80]=sizes[81]=sizes[83]=sizes[84]=sizes[86]=sizes[87]=sizes[89]=sizes[90]=sizes[92]=sizes[93]=5;display_load(&loaded);assert(loaded.value[0]==0x123456&&loaded.value[3]==0xabcdef&&loaded.value[DISPLAY_MODE]==DISPLAY_EXPLICIT);
 puts("native display: exact RGB migration, codec, all profiles/modes, readback failure, legacy mirrors and relaunch PASS");return 0;
}
'''
    native=(ROOT/'src/c/dynamic.c').read_text()
    def callback(name,return_type='void'):
        match=re.search(r'^static '+return_type+' '+name+r'\([^)]*\)\s*\{',native,re.M);assert match;begin=match.start();brace=native.index('{',begin);end=brace+1;depth=1
        while depth:
            depth+=(native[end]=='{')-(native[end]=='}');end+=1
        return native[begin:end]
    declarations=r'''
#include "supporting_type.h"
#include "pebble-xoce-ui/native-type.h"
typedef struct {uint32_t argb;} GColor;
#define GColorFromHEX(value) ((GColor){(value)})
static void prv_clear_media_motion(void){}
static unsigned s_reading_page;static bool s_split,s_rows,s_grid,s_hide_titles,s_shake;
static void prv_sync_gesture(void){}
static GColor s_lower_background,s_lower_text;
static uint32_t s_decoration_rgb;
static GColor s_day_colors[3],s_night_colors[3],s_background_color,s_text_color,s_accent_color;
static struct {DisplayPreferences display;int activity_shelf_top;struct {struct {bool valid,drawn;} cache;} activity_plan;} native_state,*s_native=&native_state;
static unsigned s_system_text_size;static DynamicType s_type;
static void *s_classic_leco;
static bool s_classic_leco_attempted;
static uint8_t s_clock_format,s_vibration;static bool s_show_status,s_animations_enabled,s_night_enabled,quiet;
static void *s_window=(void*)1;static unsigned palette_updates;
static bool quiet_time_is_active(void){return quiet;}
static void window_set_background_color(void *window,GColor color){(void)window;(void)color;++palette_updates;}
static void prv_sync_layers(void){}
'''
    checks=r'''
 for(unsigned choice=0;choice<=3;++choice)for(unsigned os_size=1;os_size<=3;++os_size){
  value.value[DISPLAY_TEXT_SIZE]=choice;s_system_text_size=os_size;
  DynamicType old=s_type;s_native->activity_plan.cache.valid=s_native->activity_plan.cache.drawn=true;
  s_native->activity_shelf_top=100;prv_display_apply(&value);assert(!s_native->activity_shelf_top);
  if(memcmp(&old,&s_type,sizeof(old)))assert(!s_native->activity_plan.cache.valid&&!s_native->activity_plan.cache.drawn);
  DynamicType expected=dynamic_type(choice?choice-1:os_size-1);assert(!memcmp(&s_type,&expected,sizeof(expected)));
 }
 for(unsigned mode=0;mode<=2;++mode)for(unsigned manual=0;manual<=1;++manual)for(unsigned active=0;active<=1;++active){
  value.value[DISPLAY_MODE]=mode;value.value[DISPLAY_MANUAL]=manual;quiet=active;prv_display_apply(&value);prv_apply_colors();
  const bool night=mode==DISPLAY_QUIET?active:manual;
  assert(s_background_color.argb==value.value[night?DISPLAY_NIGHT_BG:DISPLAY_DAY_BG]);
  assert(s_text_color.argb==value.value[night?DISPLAY_NIGHT_TEXT:DISPLAY_DAY_TEXT]);
  assert(s_accent_color.argb==value.value[night?DISPLAY_NIGHT_ACCENT:DISPLAY_DAY_ACCENT]);
  assert(s_decoration_rgb==value.value[night?DISPLAY_DECORATION_NIGHT:DISPLAY_DECORATION_DAY]);
 }
 value.value[DISPLAY_ROWS]=2;prv_display_apply(&value);assert(s_grid&&!s_rows);
 value.value[DISPLAY_ROWS]=1;prv_display_apply(&value);assert(!s_grid&&s_rows);
 value.value[DISPLAY_ROWS]=0;prv_display_apply(&value);assert(!s_grid&&!s_rows);
 value.value[DISPLAY_FONTS+FONT_WATCHFACE]=FONT_GOTHIC;
 value.value[DISPLAY_FONTS+FONT_CLOCK]=FONT_LECO;
 s_classic_leco=malloc(32);assert(s_classic_leco);
 s_classic_leco_attempted=true;
 prv_display_apply(&value);assert(s_classic_leco&&s_classic_leco_attempted);
 value.value[DISPLAY_FONTS+FONT_CLOCK]=FONT_TEKO;
 prv_display_apply(&value);assert(!s_classic_leco&&!s_classic_leco_attempted);
 assert(palette_updates);puts("actual native palette resolver: Manual, Quiet Time, retained Follow fallback and all effective type profiles PASS");
'''
    source=source.replace('int main(void){',declarations+'\n'+callback('prv_pebble_preset','uint32_t')+'\n'+callback('prv_apply_colors')+'\n'+callback('prv_display_apply')+'\nint main(void){')
    source=source.replace(' puts("native display:',checks+'\n puts("native display:',1)
    (out/'test.c').write_text(source)
    subprocess.run([os.environ.get('CC','cc'),'-std=c99','-Wall','-Wextra','-Werror','-I'+str(out),'-I'+str(ROOT/'src/c'),'-I'+str(ROOT/'node_modules'),str(out/'test.c'),'-o',str(out/'test')],check=True)
    subprocess.run([str(out/'test')],check=True)
