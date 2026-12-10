#include <assert.h>
#include "../src/c/hourly_rain.h"
static void put(uint8_t *b,uint32_t n) {
  for(unsigned i=0;i<4;i++) b[i]=(uint8_t)(n>>(8*i));
}
static void rain_label_picks_current_or_next(void) {
  RainGlance view={.chance={45,70,100}};
  assert(rain_glance_pick(&view)==0);
  view=(RainGlance){.chance={0,65,90}};
  assert(rain_glance_pick(&view)==1);
  view=(RainGlance){.chance={RAIN_UNKNOWN,14,18}};
  assert(rain_glance_pick(&view)==2);
  view=(RainGlance){.chance={0,RAIN_UNKNOWN,RAIN_UNKNOWN}};
  assert(rain_glance_pick(&view)==0);
  view=(RainGlance){.chance={RAIN_UNKNOWN,RAIN_UNKNOWN,RAIN_UNKNOWN}};
  assert(rain_glance_pick(&view)==RAIN_VISIBLE);
}
int main(void) {
  rain_label_picks_current_or_next();
  const uint32_t base=1796121000, ends=base+7200;
  uint8_t bytes[RAIN_FRAME]={1,0,0,0,0,0,0,0,0,0,38,255,100,25};
  put(bytes+1,base);put(bytes+5,ends);
  HourlyRain stock={0};RainGlance view;
  assert(rain_decode(&stock,bytes,sizeof(bytes),base+1));
  assert(rain_glance(&stock,base+3599,&view));
  assert(view.chance[0]==0&&view.chance[1]==38&&view.chance[2]==RAIN_UNKNOWN);
  assert(view.starts[0]==base&&view.starts[1]==base+3600);
  assert(rain_glance(&stock,base+3600,&view));
  assert(view.chance[0]==38&&view.chance[1]==RAIN_UNKNOWN&&view.chance[2]==100);
  assert(!rain_glance(&stock,ends,&view));
  assert(!rain_glance(&stock,base-1,&view));
  assert(!rain_decode(&stock,bytes,sizeof(bytes)-1,base+1));
  bytes[10]=101;
  assert(!rain_decode(&stock,bytes,sizeof(bytes),base+1));
  assert(rain_decode(&stock,bytes,1,base+1));
  assert(!rain_glance(&stock,base+1,&view));
  return 0;
}
