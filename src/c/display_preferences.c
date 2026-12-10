#include <pebble.h>
#include <string.h>
#include "display_preferences.h"
#define DISPLAY_STORAGE_KEY 78
#define DISPLAY_V2_STORAGE_KEY 79
#define DISPLAY_V3_FIRST_KEY 80
#define DISPLAY_V3_SECOND_KEY 81
#define DISPLAY_V3_ACTIVE_KEY 82
#define DISPLAY_V4_FIRST_KEY 83
#define DISPLAY_V4_SECOND_KEY 84
#define DISPLAY_V4_ACTIVE_KEY 85
static const uint8_t legacy_keys[10]={2,3,70,75,76,77,72,19,71,73};
static uint32_t get32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void put32(uint8_t *p,uint32_t value){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(value>>(i*8));}
bool display_valid(const DisplayPreferences *v){
 if(!v)return false;
 for(unsigned i=17;i<DISPLAY_V2_FIELDS;++i)if(v->value[i]>0xffffff)return false;
 for(unsigned i=13;i<17;++i)if(v->value[i]>(i==DISPLAY_ROWS?2u:1u))return false;
 for(unsigned i=0;i<6;++i)if(v->value[i]>0xffffff)return false;
 return v->value[DISPLAY_DATE]<=DISPLAY_DATE_MONTH_DAY&&font_choices_valid(v->value+DISPLAY_FONTS)&&(v->value[6]==0||v->value[6]==12||v->value[6]==24)&&v->value[7]<=1&&v->value[8]<=1&&v->value[9]<=2&&v->value[10]<=3&&v->value[11]<=2&&v->value[12]<=1;
}
void display_encode(const DisplayPreferences *v,uint8_t status,uint8_t flags,uint8_t bytes[DISPLAY_BYTES]){
 bytes[0]=4;bytes[1]=DISPLAY_FIELDS;bytes[2]=status;bytes[3]=flags;put32(bytes+4,v->revision);
 for(unsigned i=0;i<DISPLAY_FIELDS;++i)put32(bytes+8+i*4,v->value[i]);
}
bool display_decode(const uint8_t *bytes,size_t size,DisplayPreferences *v,uint8_t *status,uint8_t *flags){
 const bool legacy=size==DISPLAY_LEGACY_BYTES&&bytes&&bytes[0]==1&&bytes[1]==DISPLAY_LEGACY_FIELDS;
 const bool v2=size==DISPLAY_V2_BYTES&&bytes&&bytes[0]==2&&bytes[1]==DISPLAY_V2_FIELDS;
 const bool v3=size==DISPLAY_V3_BYTES&&bytes&&bytes[0]==3&&bytes[1]==DISPLAY_V3_FIELDS;
 if(!bytes||(!legacy&&!v2&&!v3&&(size!=DISPLAY_BYTES||bytes[0]!=4||bytes[1]!=DISPLAY_FIELDS))||bytes[2]>1||bytes[3]>1)return false;
 DisplayPreferences result={0};result.revision=get32(bytes+4);
 for(unsigned i=0;i<bytes[1];++i)result.value[i]=get32(bytes+8+i*4);
 if(legacy){result.value[DISPLAY_LOWER_DAY_BG]=result.value[DISPLAY_DAY_TEXT];result.value[DISPLAY_LOWER_DAY_TEXT]=result.value[DISPLAY_DAY_BG];
 result.value[DISPLAY_LOWER_NIGHT_BG]=result.value[DISPLAY_NIGHT_TEXT];result.value[DISPLAY_LOWER_NIGHT_TEXT]=result.value[DISPLAY_NIGHT_BG];}
 if(!display_valid(&result))return false;
 *v=result;if(status)*status=bytes[2];if(flags)*flags=bytes[3];return true;
}
void display_load(DisplayPreferences *v){
 *v=(DisplayPreferences){.value={0xffffff,0,0x55aaff,0,0xffffff,0x55aaff,0,1,1,0,0,DISPLAY_FOLLOW,0,0,0,0,0,0,0xffffff,0xffffff,0}};
 for(unsigned i=0;i<10;++i)if(persist_exists(legacy_keys[i])){
  v->value[DISPLAY_MODE]=DISPLAY_EXPLICIT;
  const uint32_t old=(i==7||i==8)?persist_read_bool(legacy_keys[i]):(uint32_t)persist_read_int(legacy_keys[i]);
  DisplayPreferences candidate=*v;candidate.value[i]=old;if(display_valid(&candidate))*v=candidate;
 }
 if(!persist_exists(72)&&persist_exists(7))v->value[6]=persist_read_bool(7)?12:24;
 if(persist_exists(74))v->value[DISPLAY_MODE]=persist_read_bool(74)?DISPLAY_QUIET:DISPLAY_EXPLICIT;
 v->value[DISPLAY_LOWER_DAY_BG]=v->value[DISPLAY_DAY_TEXT];v->value[DISPLAY_LOWER_DAY_TEXT]=v->value[DISPLAY_DAY_BG];
 v->value[DISPLAY_LOWER_NIGHT_BG]=v->value[DISPLAY_NIGHT_TEXT];v->value[DISPLAY_LOWER_NIGHT_TEXT]=v->value[DISPLAY_NIGHT_BG];
 uint8_t bytes[DISPLAY_BYTES],status,flags;DisplayPreferences stored;
 const int32_t active4=persist_read_int(DISPLAY_V4_ACTIVE_KEY),active3=persist_read_int(DISPLAY_V3_ACTIVE_KEY);
 if((active4==DISPLAY_V4_FIRST_KEY||active4==DISPLAY_V4_SECOND_KEY)&&
     persist_read_data(active4,bytes,sizeof(bytes))==DISPLAY_BYTES&&
     display_decode(bytes,DISPLAY_BYTES,&stored,&status,&flags)&&!status&&!flags){
   *v=stored;
   // A previous font-capable build may have written a newer snapshot after
   // downgrade. Import its font and visual choices, but keep the saved date.
   if((active3==DISPLAY_V3_FIRST_KEY||active3==DISPLAY_V3_SECOND_KEY)&&
      persist_read_data(active3,bytes,DISPLAY_V3_BYTES)==DISPLAY_V3_BYTES&&
      display_decode(bytes,DISPLAY_V3_BYTES,&stored,&status,&flags)&&!status&&!flags&&
      (int32_t)(stored.revision-v->revision)>0){
     stored.value[DISPLAY_DATE]=v->value[DISPLAY_DATE];*v=stored;
   }
   return;
 }
 if((active3==DISPLAY_V3_FIRST_KEY||active3==DISPLAY_V3_SECOND_KEY)&&
     persist_read_data(active3,bytes,DISPLAY_V3_BYTES)==DISPLAY_V3_BYTES&&
     display_decode(bytes,DISPLAY_V3_BYTES,&stored,&status,&flags)&&!status&&!flags){
   *v=stored;
   return;
 }
 for(uint32_t key=DISPLAY_STORAGE_KEY;key<=DISPLAY_V2_STORAGE_KEY;++key){
   const int size=persist_get_size(key);
   if((size==DISPLAY_LEGACY_BYTES||size==DISPLAY_V2_BYTES)&&
       persist_read_data(key,bytes,(size_t)size)==size&&
       display_decode(bytes,(size_t)size,&stored,&status,&flags)&&!status&&!flags)*v=stored;
 }
}
bool display_save(const DisplayPreferences *v){
 if(!display_valid(v))return false;
 uint8_t bytes[DISPLAY_BYTES],check[DISPLAY_BYTES];display_encode(v,0,0,bytes);
 const int32_t active=persist_read_int(DISPLAY_V4_ACTIVE_KEY);
 const bool has_active=active==DISPLAY_V4_FIRST_KEY||active==DISPLAY_V4_SECOND_KEY;
 const bool same=has_active&&persist_read_data(active,check,sizeof(check))==DISPLAY_BYTES&&
     !memcmp(bytes,check,sizeof(bytes));
 if(!same){
   const uint32_t next=active==DISPLAY_V4_FIRST_KEY?DISPLAY_V4_SECOND_KEY:DISPLAY_V4_FIRST_KEY;
   // The previous display and its fonts still own the active slot until the
   // complete replacement has been persisted, read back, and committed.
   if(persist_write_data(next,bytes,sizeof(bytes))!=DISPLAY_BYTES||
       persist_read_data(next,check,sizeof(check))!=DISPLAY_BYTES||memcmp(bytes,check,sizeof(bytes))||
       persist_write_int(DISPLAY_V4_ACTIVE_KEY,(int32_t)next)!=(int)sizeof(int32_t))return false;
 }
 // Maintain a verified v3 mirror so the shipped font editor remains
 // functional if the beta is removed. A failed mirror never wins over v4.
 display_encode_v3(v,0,0,bytes);
 const int32_t active3=persist_read_int(DISPLAY_V3_ACTIVE_KEY);
 if((active3!=DISPLAY_V3_FIRST_KEY&&active3!=DISPLAY_V3_SECOND_KEY)||
    persist_read_data(active3,check,DISPLAY_V3_BYTES)!=DISPLAY_V3_BYTES||
    memcmp(bytes,check,DISPLAY_V3_BYTES)){
   const uint32_t next3=active3==DISPLAY_V3_FIRST_KEY?DISPLAY_V3_SECOND_KEY:DISPLAY_V3_FIRST_KEY;
   if(persist_write_data(next3,bytes,DISPLAY_V3_BYTES)==DISPLAY_V3_BYTES&&
      persist_read_data(next3,check,DISPLAY_V3_BYTES)==DISPLAY_V3_BYTES&&!memcmp(bytes,check,DISPLAY_V3_BYTES))
     (void)persist_write_int(DISPLAY_V3_ACTIVE_KEY,(int32_t)next3);
 }
 uint8_t v2[DISPLAY_V2_BYTES];display_encode_v2(v,0,0,v2);
 if(persist_read_data(DISPLAY_V2_STORAGE_KEY,check,sizeof(v2))!=DISPLAY_V2_BYTES||memcmp(v2,check,sizeof(v2)))
   (void)persist_write_data(DISPLAY_V2_STORAGE_KEY,v2,sizeof(v2));
 uint8_t legacy[DISPLAY_LEGACY_BYTES];display_encode_legacy(v,0,0,legacy);
 if(persist_read_data(DISPLAY_STORAGE_KEY,check,sizeof(legacy))!=(int)sizeof(legacy)||memcmp(legacy,check,sizeof(legacy)))
   (void)persist_write_data(DISPLAY_STORAGE_KEY,legacy,sizeof(legacy));
 // The verified snapshot owns all native choices; retain earlier builds' mirrors.
 for(unsigned i=0;i<10;++i){
  const bool boolean=i==7||i==8;const uint32_t old=boolean?persist_read_bool(legacy_keys[i]):(uint32_t)persist_read_int(legacy_keys[i]);
  if(persist_exists(legacy_keys[i])&&old==v->value[i])continue;
  if(boolean)persist_write_bool(legacy_keys[i],v->value[i]);else persist_write_int(legacy_keys[i],(int32_t)v->value[i]);
 }
 const bool night=v->value[DISPLAY_MODE]==DISPLAY_QUIET;
 if(!persist_exists(74)||persist_read_bool(74)!=night)persist_write_bool(74,night);
 return true;
}

void display_encode_legacy(const DisplayPreferences *v,uint8_t status,uint8_t flags,uint8_t bytes[DISPLAY_LEGACY_BYTES]){
 bytes[0]=1;bytes[1]=DISPLAY_LEGACY_FIELDS;bytes[2]=status;bytes[3]=flags;put32(bytes+4,v->revision);
 for(unsigned i=0;i<DISPLAY_LEGACY_FIELDS;++i)put32(bytes+8+i*4,v->value[i]);
}

void display_encode_v2(const DisplayPreferences *v,uint8_t status,uint8_t flags,uint8_t bytes[DISPLAY_V2_BYTES]){
 bytes[0]=2;bytes[1]=DISPLAY_V2_FIELDS;bytes[2]=status;bytes[3]=flags;put32(bytes+4,v->revision);
 for(unsigned i=0;i<DISPLAY_V2_FIELDS;++i)put32(bytes+8+i*4,v->value[i]);
}

void display_encode_v3(const DisplayPreferences *v,uint8_t status,uint8_t flags,uint8_t bytes[DISPLAY_V3_BYTES]){
 bytes[0]=3;bytes[1]=DISPLAY_V3_FIELDS;bytes[2]=status;bytes[3]=flags;put32(bytes+4,v->revision);
 for(unsigned i=0;i<DISPLAY_V3_FIELDS;++i)put32(bytes+8+i*4,v->value[i]);
}
