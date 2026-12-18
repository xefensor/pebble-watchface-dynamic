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
#define DISPLAY_V5_FIRST_KEY 86
#define DISPLAY_V5_SECOND_KEY 87
#define DISPLAY_V5_ACTIVE_KEY 88
#define DISPLAY_V6_FIRST_KEY 89
#define DISPLAY_V6_SECOND_KEY 90
#define DISPLAY_V6_ACTIVE_KEY 91
#define DISPLAY_V7_FIRST_KEY 92
#define DISPLAY_V7_SECOND_KEY 93
#define DISPLAY_V7_ACTIVE_KEY 94
static const uint8_t legacy_keys[10]={2,3,70,75,76,77,72,19,71,73};
static uint32_t get32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void put32(uint8_t *p,uint32_t value){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(value>>(i*8));}
bool display_valid(const DisplayPreferences *v){
 if(!v)return false;
 for(unsigned i=17;i<DISPLAY_V2_FIELDS;++i)if(v->value[i]>0xffffff)return false;
 for(unsigned i=13;i<17;++i)if(v->value[i]>(i==DISPLAY_ROWS?2u:1u))return false;
 for(unsigned i=0;i<6;++i)if(v->value[i]>0xffffff)return false;
 return v->value[DISPLAY_BLACK_CORNERS]<=1&&v->value[DISPLAY_DECORATION_DAY]<=DISPLAY_DECORATION_AUTO&&v->value[DISPLAY_DECORATION_NIGHT]<=DISPLAY_DECORATION_AUTO&&v->value[DISPLAY_DECORATIONS]<=1&&v->value[DISPLAY_DATE]<=DISPLAY_DATE_MONTH_DAY&&font_choices_valid(v->value+DISPLAY_FONTS)&&(v->value[6]==0||v->value[6]==12||v->value[6]==24)&&v->value[7]<=1&&v->value[8]<=1&&v->value[9]<=2&&v->value[10]<=3&&v->value[11]<=2&&v->value[12]<=1;
}
void display_encode(const DisplayPreferences *v,uint8_t status,uint8_t flags,uint8_t bytes[DISPLAY_BYTES]){
 bytes[0]=7;bytes[1]=DISPLAY_FIELDS;bytes[2]=status;bytes[3]=flags;put32(bytes+4,v->revision);
 for(unsigned i=0;i<DISPLAY_FIELDS;++i)put32(bytes+8+i*4,v->value[i]);
}
bool display_decode(const uint8_t *bytes,size_t size,DisplayPreferences *v,uint8_t *status,uint8_t *flags){
 const bool legacy=size==DISPLAY_LEGACY_BYTES&&bytes&&bytes[0]==1&&bytes[1]==DISPLAY_LEGACY_FIELDS;
 const bool v2=size==DISPLAY_V2_BYTES&&bytes&&bytes[0]==2&&bytes[1]==DISPLAY_V2_FIELDS;
 const bool v3=size==DISPLAY_V3_BYTES&&bytes&&bytes[0]==3&&bytes[1]==DISPLAY_V3_FIELDS;
 const bool v4=size==DISPLAY_V4_BYTES&&bytes&&bytes[0]==4&&bytes[1]==DISPLAY_V4_FIELDS;
 const bool v5=size==DISPLAY_V5_BYTES&&bytes&&bytes[0]==5&&bytes[1]==DISPLAY_V5_FIELDS;
 const bool v6=size==DISPLAY_V6_BYTES&&bytes&&bytes[0]==6&&bytes[1]==DISPLAY_V6_FIELDS;
 if(!bytes||(!legacy&&!v2&&!v3&&!v4&&!v5&&!v6&&(size!=DISPLAY_BYTES||bytes[0]!=7||bytes[1]!=DISPLAY_FIELDS))||bytes[2]>1||bytes[3]>1)return false;
 DisplayPreferences result={0};result.revision=get32(bytes+4);result.value[DISPLAY_DECORATIONS]=1;
 result.value[DISPLAY_DECORATION_DAY]=result.value[DISPLAY_DECORATION_NIGHT]=DISPLAY_DECORATION_AUTO;
 for(unsigned i=0;i<bytes[1];++i)result.value[i]=get32(bytes+8+i*4);
 if(legacy){result.value[DISPLAY_LOWER_DAY_BG]=result.value[DISPLAY_DAY_TEXT];result.value[DISPLAY_LOWER_DAY_TEXT]=result.value[DISPLAY_DAY_BG];
 result.value[DISPLAY_LOWER_NIGHT_BG]=result.value[DISPLAY_NIGHT_TEXT];result.value[DISPLAY_LOWER_NIGHT_TEXT]=result.value[DISPLAY_NIGHT_BG];}
 if(!display_valid(&result))return false;
 *v=result;if(status)*status=bytes[2];if(flags)*flags=bytes[3];return true;
}
typedef struct { uint8_t first,second,active,bytes,fields; } DisplaySlot;
static const DisplaySlot slots[]={
 {DISPLAY_V7_FIRST_KEY,DISPLAY_V7_SECOND_KEY,DISPLAY_V7_ACTIVE_KEY,DISPLAY_BYTES,DISPLAY_FIELDS},
 {DISPLAY_V6_FIRST_KEY,DISPLAY_V6_SECOND_KEY,DISPLAY_V6_ACTIVE_KEY,DISPLAY_V6_BYTES,DISPLAY_V6_FIELDS},
 {DISPLAY_V5_FIRST_KEY,DISPLAY_V5_SECOND_KEY,DISPLAY_V5_ACTIVE_KEY,DISPLAY_V5_BYTES,DISPLAY_V5_FIELDS},
 {DISPLAY_V4_FIRST_KEY,DISPLAY_V4_SECOND_KEY,DISPLAY_V4_ACTIVE_KEY,DISPLAY_V4_BYTES,DISPLAY_V4_FIELDS},
 {DISPLAY_V3_FIRST_KEY,DISPLAY_V3_SECOND_KEY,DISPLAY_V3_ACTIVE_KEY,DISPLAY_V3_BYTES,DISPLAY_V3_FIELDS}
};
static bool display_slot_write(const DisplaySlot *slot,const uint8_t *bytes,uint8_t *check){
 const int32_t active=persist_read_int(slot->active);
 if((active==slot->first||active==slot->second)&&persist_read_data(active,check,slot->bytes)==slot->bytes&&
    !memcmp(bytes,check,slot->bytes))return true;
 const uint32_t next=active==slot->first?slot->second:slot->first;
 return persist_write_data(next,bytes,slot->bytes)==slot->bytes&&
     persist_read_data(next,check,slot->bytes)==slot->bytes&&!memcmp(bytes,check,slot->bytes)&&
     persist_write_int(slot->active,(int32_t)next)==(int)sizeof(int32_t);
}
void display_load(DisplayPreferences *v){
 *v=(DisplayPreferences){.value={0xffffff,0,0x55aaff,0,0xffffff,0x55aaff,0,1,1,0,0,DISPLAY_EXPLICIT,0,0,0,0,0,0,0xffffff,0xffffff,0}};
 for(unsigned i=0;i<10;++i)if(persist_exists(legacy_keys[i])){
  const uint32_t old=(i==7||i==8)?persist_read_bool(legacy_keys[i]):(uint32_t)persist_read_int(legacy_keys[i]);
  DisplayPreferences candidate=*v;candidate.value[i]=old;if(display_valid(&candidate))*v=candidate;
 }
 if(!persist_exists(72)&&persist_exists(7))v->value[6]=persist_read_bool(7)?12:24;
 if(persist_read_bool(74))v->value[11]=DISPLAY_QUIET;
 v->value[DISPLAY_LOWER_DAY_BG]=v->value[DISPLAY_DAY_TEXT];v->value[DISPLAY_LOWER_DAY_TEXT]=v->value[DISPLAY_DAY_BG];
 v->value[DISPLAY_LOWER_NIGHT_BG]=v->value[DISPLAY_NIGHT_TEXT];v->value[DISPLAY_LOWER_NIGHT_TEXT]=v->value[DISPLAY_NIGHT_BG];
 v->value[DISPLAY_DECORATIONS]=1;
 v->value[DISPLAY_DECORATION_DAY]=v->value[DISPLAY_DECORATION_NIGHT]=DISPLAY_DECORATION_AUTO;
 uint8_t bytes[DISPLAY_BYTES],status,flags;DisplayPreferences stored;
 bool loaded=false;
 for(unsigned i=0;i<sizeof(slots)/sizeof(slots[0]);++i){
   const DisplaySlot *slot=&slots[i];
   const int32_t active=persist_read_int(slot->active);
   if((active!=slot->first&&active!=slot->second)||
      persist_read_data(active,bytes,slot->bytes)!=slot->bytes||
      !display_decode(bytes,slot->bytes,&stored,&status,&flags)||status||flags)continue;
   if(loaded&&(int32_t)(stored.revision-v->revision)<=0)continue;
   // A newer save on an older app changes only the fields it knew.
   for(unsigned field=slot->fields;field<DISPLAY_FIELDS;++field)stored.value[field]=v->value[field];
   *v=stored;loaded=true;
 }
 if(loaded)return;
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
 // The active snapshot changes only after the new bytes are verified.
 if(!display_slot_write(&slots[0],bytes,check))return false;
 // Older formats keep verified mirrors but cannot invalidate the native save.
 display_encode_v6(v,0,0,bytes);(void)display_slot_write(&slots[1],bytes,check);
 display_encode_v5(v,0,0,bytes);(void)display_slot_write(&slots[2],bytes,check);
 display_encode_v4(v,0,0,bytes);(void)display_slot_write(&slots[3],bytes,check);
 display_encode_v3(v,0,0,bytes);(void)display_slot_write(&slots[4],bytes,check);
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


void display_encode_v4(const DisplayPreferences *v,uint8_t status,uint8_t flags,uint8_t bytes[DISPLAY_V4_BYTES]){
 bytes[0]=4;bytes[1]=DISPLAY_V4_FIELDS;bytes[2]=status;bytes[3]=flags;put32(bytes+4,v->revision);
 for(unsigned i=0;i<DISPLAY_V4_FIELDS;++i)put32(bytes+8+i*4,v->value[i]);
}

void display_encode_v5(const DisplayPreferences *v,uint8_t status,uint8_t flags,uint8_t bytes[DISPLAY_V5_BYTES]){
 bytes[0]=5;bytes[1]=DISPLAY_V5_FIELDS;bytes[2]=status;bytes[3]=flags;put32(bytes+4,v->revision);
 for(unsigned i=0;i<DISPLAY_V5_FIELDS;++i)put32(bytes+8+i*4,v->value[i]);
}

void display_encode_v6(const DisplayPreferences *v,uint8_t status,uint8_t flags,uint8_t bytes[DISPLAY_V6_BYTES]){
 bytes[0]=6;bytes[1]=DISPLAY_V6_FIELDS;bytes[2]=status;bytes[3]=flags;put32(bytes+4,v->revision);
 for(unsigned i=0;i<DISPLAY_V6_FIELDS;++i)put32(bytes+8+i*4,v->value[i]);
}
