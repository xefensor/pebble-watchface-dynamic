#include <assert.h>
#include "../src/c/activity_presentation.h"
#include "../src/c/generated_body_metrics.h"
#include "../src/c/generated_clock_glyphs.h"

static MusicTextMetrics measure(void *context,const char *text,int point) {
  (void)context;int width=0;
  if(point>32)point=32;
  const unsigned char *cursor=(const unsigned char *)text;
  while(*cursor){const uint32_t code=body_metric_next_codepoint(&cursor);width+=point/(code==' '?4:2);}
  return (MusicTextMetrics){width,body_text_ascent(text,point),body_text_descent(text,point)};
}
static MusicTextMetrics clock_measure(void *context,const char *text,int point) {
  (void)context;int width=0,ascent=0,descent=0;
  for(const unsigned char *at=(const unsigned char *)text;*at;++at) {
    const ClockGlyph *glyph=NULL;
    for(unsigned i=0;i<CLOCK_GLYPH_COUNT;++i)if(clock_glyphs[i].code==*at)glyph=&clock_glyphs[i];
    assert(glyph);width+=glyph->advance;
    if(glyph->y_max>ascent)ascent=glyph->y_max;
    if(-glyph->y_min>descent)descent=-glyph->y_min;
  }
  return (MusicTextMetrics){(width*point+500)/1000,(ascent*point+999)/1000,(descent*point+999)/1000};
}
static void check(ActivityLayout *layout,bool secondary,int top) {
  secondary=layout->secondary;
  if(!layout->main.count)return;
  assert(layout->main.count<=3&&layout->footer.count<=MUSIC_MAX_LINES);
  int bottom=top+4;
  for(int i=0;i<layout->main.count;++i) {
    const MusicTextMetrics m=(layout->vector?clock_measure:measure)(NULL,layout->main.text[i],layout->point);
    assert(m.width<=180);assert(layout->main_baseline[i]-m.ascent>=bottom);
    bottom=layout->main_baseline[i]+m.descent;
  }
  if(layout->role_baseline)assert(layout->role_baseline<layout->main_baseline[0]);
  for(int i=0;i<layout->support.count;++i) {
    assert(layout->support_baseline[i]>=bottom+4);
    bottom=layout->support_baseline[i]+measure(NULL,layout->support.text[i],layout->support_point).descent;
  }
  if(layout->meter) {
    assert(layout->meter_top==bottom+4);
    bottom=layout->meter_top+4;
  }
  const int footer_bottom=secondary?layout->secondary_top-4:216;
  int footer_top=footer_bottom;
  for(int i=0;i<layout->footer.count;++i) {
    const MusicTextMetrics m=measure(NULL,layout->footer.text[i],layout->footer_point);
    assert(layout->footer_baseline[i]-m.ascent>=bottom);
    if(layout->footer_baseline[i]-m.ascent<footer_top)footer_top=layout->footer_baseline[i]-m.ascent;
    assert(layout->footer_baseline[i]+m.descent<=footer_bottom);
    assert(m.width<=layout->footer_width);
  }
  if(layout->media||layout->footer.count)
    if(layout->icon_top<footer_top)footer_top=layout->icon_top;
  assert(bottom==footer_top-(footer_top<footer_bottom?8:0));
  assert(layout->icon_top+layout->icon_size==footer_bottom);
  if(secondary){
    const MusicTextMetrics summary=measure(NULL,"Ag",XOCE_UI_SECONDARY_POINT);
    assert(layout->secondary_top+layout->secondary_height==216);
    assert(layout->secondary_baseline-summary.ascent>=layout->secondary_top);
    assert(layout->secondary_baseline+summary.descent<=216);
    assert(layout->secondary_top>layout->icon_top+layout->icon_size);
  }
}
static void build(const char *main,const char *role,const char *support,const char *footer,
    bool media,bool vector,bool scalar,bool secondary,bool image,bool meter,int top,ActivityLayout *layout) {
  activity_layout_build(main,role,support,footer,media,vector,scalar,secondary,image,meter,true,media?20:24,22,top,
      measure,vector?clock_measure:measure,NULL,layout);check(layout,secondary,top);
  if(role[0]&&!media&&layout->main.count) {
    const MusicTextMetrics ink=(vector?clock_measure:measure)(NULL,layout->main.text[0],layout->point);
    assert(layout->main_baseline[0]-ink.ascent==layout->role_baseline+
        measure(NULL,role,XOCE_UI_SECONDARY_POINT).descent+4);
  }
}
static unsigned role_queries,support_queries,clock_queries;
static MusicTextMetrics counted_body(void *context,const char *text,int point) {
  (void)context;(void)point;
  if(!strcmp(text,"Pace"))++role_queries;
  if(!strcmp(text,"Paused"))++support_queries;
  return (MusicTextMetrics){(int)strlen(text)*4,8,4};
}
static MusicTextMetrics counted_clock(void *context,const char *text,int point) {
  (void)context;(void)text;++clock_queries;
  return (MusicTextMetrics){point*2,24,4};
}
static void check_layout_work(void) {
  ActivityLayout plan;
  const int top=ACTIVITY_CONTENT_TOP;
  ActivityGeometry g={0,70,top+100,0,70,0,0};
  activity_layout_build_in("00:05","Pace","Paused","",false,true,false,false,false,false,false,
      18,18,top,counted_body,counted_clock,NULL,&plan,24,18,26,g);
  assert(plan.main.count==1&&plan.support.count==1&&plan.role_baseline);
  assert(role_queries==1&&support_queries==2);
  assert(plan.main_baseline[0]+4+4==plan.support_baseline[0]-8);
  clock_queries=0;
  g.bottom=top+42;
  activity_layout_build_in("00:05","","Paused","",false,true,false,false,false,false,false,
      18,18,top,counted_body,counted_clock,NULL,&plan,24,18,26,g);
  assert(plan.main.count==1&&plan.point==32&&!plan.support.count);
  // Probe each point just once, even though no size fits with support present.
  assert(clock_queries==9);

  // The secondary row must yield to a primary that fits only on its own.
  // This separately probes clock/scalar point fitting and text wrapping.
  g.bottom=top+54;
  for(unsigned vector=0;vector<=1;++vector){
    activity_layout_build_in("00:05","","","",false,vector,!vector,true,false,false,false,
        18,18,top,counted_body,counted_clock,NULL,&plan,24,18,26,g);
    assert(plan.main.count==1&&!plan.secondary);
    assert(!strcmp(plan.main.text[0],"00:05"));
  }
  g.bottom=top+43;
  activity_layout_build_in("Active","","","",false,false,false,true,false,false,false,
      18,18,top,counted_body,counted_body,NULL,&plan,24,18,26,g);
  assert(plan.main.count==1&&!plan.secondary);
  assert(!strcmp(plan.main.text[0],"Active"));
  // The full artwork footer cannot fit one title line even on its own.
  // Reserve the same compact home before and after the cover is delivered.
  // At this height the regular artwork box would drop the second
  // activity. A compact, stable artwork home fits both title and shelf.
  g.bottom=top+77;
  ActivityLayout tight;
  for(unsigned loaded=0;loaded<=1;++loaded){
    activity_layout_build_in("Track","","","Artist",true,false,false,true,loaded,false,true,
        18,18,top,counted_body,counted_body,NULL,&plan,24,18,26,g);
    assert(plan.main.count==1&&plan.secondary&&plan.icon_size==22);
    assert(plan.footer.count==1&&plan.icon_top+plan.icon_size==plan.secondary_top-4);
    if(loaded)assert(memcmp(&tight,&plan,sizeof(plan))==0);
    tight=plan;
  }
  g.bottom=top+50;
  ActivityLayout pending;
  activity_layout_build_in("Track","","","Artist",true,false,false,true,false,false,true,
      18,18,top,counted_body,counted_body,NULL,&pending,24,18,26,g);
  assert(pending.main.count==1&&pending.point==24&&!pending.secondary);
  assert(pending.icon_size==22&&pending.footer.count==1);
  activity_layout_build_in("Track","","","Artist",true,false,false,true,true,false,true,
      18,18,top,counted_body,counted_body,NULL,&plan,24,18,26,g);
  assert(memcmp(&plan,&pending,sizeof(plan))==0);

}
int main(void) {
  check_layout_work();
  const ActivityGeometry round={12,200,232,44,154,26,202};
  ActivityLayout pair;
  activity_layout_build_in("Track","","","Artist",true,false,false,true,true,false,true,
      20,22,101,measure,measure,NULL,&pair,24,22,26,round);
  assert(pair.secondary&&pair.icon_left==26&&pair.footer_width==202-36);
  activity_layout_build_in("Track","","","Artist",true,false,false,false,true,false,true,
      20,22,101,measure,measure,NULL,&pair,24,22,26,round);
  assert(!pair.secondary&&pair.icon_left==44&&pair.footer_width==154-48);
  // Loading/missing artwork uses precisely the same metadata and title geometry.
  for(unsigned secondary=0;secondary<2;++secondary)for(unsigned artist=0;artist<2;++artist){
    ActivityLayout pending,loaded;
    activity_layout_build("A long song title that wraps across lines","","",artist?"Paused · Artist":"",
        true,false,false,secondary,false,false,true,20,22,ACTIVITY_CONTENT_TOP,
        measure,measure,NULL,&pending);
    activity_layout_build("A long song title that wraps across lines","","",artist?"Paused · Artist":"",
        true,false,false,secondary,true,false,true,20,22,ACTIVITY_CONTENT_TOP,
        measure,measure,NULL,&loaded);
    assert(pending.icon_size==(pending.secondary?28:40)&&pending.main.count&&memcmp(&pending,&loaded,sizeof(pending))==0);
  }
  ActivityLayout layout,alone;
  char protected[128]="5:12 /km";
  const int exact=measure(NULL,protected,24).width;
  activity_footer_optional(protected,sizeof(protected),"A very long optional instance name",24,exact,measure,NULL);
  MusicLines footer;
  music_wrap(protected,24,exact,1,false,measure,NULL,&footer);
  assert(footer.complete&&!strcmp(footer.text[0],"5:12 /km"));
  strcpy(protected,"Paused");
  activity_footer_optional(protected,sizeof(protected),"Tea",24,180,measure,NULL);
  assert(!strcmp(protected,"Paused · Tea"));
  activity_layout_build("02:31","","","Paused\n1111111111111 km",false,true,false,
      true,false,false,false,22,22,ACTIVITY_CONTENT_TOP,measure,clock_measure,NULL,&layout);
  assert(layout.main.count==1&&layout.point>=32&&layout.secondary);
  assert(layout.footer.count==2&&layout.footer.complete&&!layout.icon_size);
  assert(!strcmp(layout.footer.text[0],"Paused")&&!strcmp(layout.footer.text[1],"1111111111111 km"));
  assert(layout.footer_baseline[1]+measure(NULL,layout.footer.text[1],22).descent<=216);
  assert(activity_simple_unit("km")&&activity_simple_unit("mmol/L")&&activity_simple_unit("°C"));
  assert(!activity_simple_unit(":12 /km")&&!activity_simple_unit("–1")&&!activity_simple_unit("e+20"));
  build("00:36","","","Tea",false,true,false,true,false,false,92,&layout);
  assert(layout.main.count==1&&layout.vector&&layout.secondary&&layout.point>=40);
  const MusicTextMetrics caption=measure(NULL,layout.footer.text[0],layout.footer_point);
  const int caption_center2=2*layout.footer_baseline[0]-caption.ascent+caption.descent;
  const int icon_center2=2*layout.icon_top+layout.icon_size;
  assert(caption_center2>=icon_center2-1&&caption_center2<=icon_center2+1);
  assert(layout.footer.count==1&&layout.footer_baseline[0]>layout.main_baseline[0]);
  assert(!strcmp(layout.main.text[0],"00:36"));
  build("00:36","","","Tea",false,true,false,false,false,false,92,&alone);
  assert(alone.point>=layout.point);
  assert(alone.main_baseline[0]+clock_measure(NULL,"00:36",alone.point).descent==
      layout.main_baseline[0]+clock_measure(NULL,"00:36",layout.point).descent+
      layout.secondary_height+4);
  const char *clocks[]={"00:00","59:59","1:14:56","24:00:00","1193046:28:15"};
  for(unsigned i=0;i<sizeof(clocks)/sizeof(clocks[0]);++i){
    build(clocks[i],"","","Timer",false,true,false,true,false,false,92,&layout);
    assert(layout.main.count&&layout.main.complete&&!strcmp(layout.main.text[0],clocks[i]));
  }
  build("08:42","Rest","Elapsed 24:18","Evening run",false,true,false,true,false,false,92,&layout);
  assert(layout.role_baseline&&layout.support.count);
  build("Flower In A Hurricane [from the soundtrack]","","","Justice, Tame Impala",true,false,false,true,true,false,92,&layout);
  assert(layout.media&&layout.point==24&&layout.main.count<=3&&layout.icon_size==28&&layout.footer_left==46);
  assert(layout.footer.count==2&&layout.footer.complete&&layout.footer_point==20);
  assert(!strcmp(layout.footer.text[0],"Justice,")&&!strcmp(layout.footer.text[1],"Tame Impala"));
  assert(!layout.main.complete);
  build("Better Than The Cyberpunk Soundtrack","","","The Midnight",true,false,false,false,true,false,92,&layout);
  assert(layout.main.count==3&&layout.footer_point==20);
  build("Track","","","",true,false,false,false,false,false,92,&layout);
  assert(!layout.footer.count&&layout.footer_left==58);
  build("Petr","","","Messages",false,false,false,true,false,false,92,&alone);
  build("Petr","","I'm downstairs. Ready when you are?","Messages",false,false,false,true,false,false,92,&layout);
  assert(layout.main.count&&layout.support.count&&layout.icon_size==28);
  assert(layout.point==alone.point&&layout.secondary_baseline==alone.secondary_baseline);
  assert(layout.footer_baseline[0]==alone.footer_baseline[0]&&layout.icon_top==alone.icon_top);
  build("68%","","","Offline map",false,false,true,true,false,true,92,&layout);
  assert(layout.main.count&&layout.meter);
  build("Dlouhý název se třemi řádky a diakritikou","","","Acme",false,false,false,true,false,false,92,&layout);
  assert(layout.main.count<=2&&!layout.main.complete);
  build("00:36","","","Tea",false,true,false,false,false,false,130,&layout);
  assert(layout.main.count&&layout.point>=26);
  // The freed reading band is usable content, not extra blank padding.
  build("02:31","","","Tea",false,true,false,true,false,false,ACTIVITY_CONTENT_TOP,&alone);
  build("02:31","","","Tea",false,true,false,true,false,false,ACTIVITY_EXPANDED_TOP,&layout);
  assert(layout.top==ACTIVITY_EXPANDED_TOP&&layout.secondary&&layout.main.complete);
  assert(layout.point>alone.point);
  assert(layout.secondary_baseline==alone.secondary_baseline);
  assert(layout.footer_baseline[0]==alone.footer_baseline[0]);
  assert(ACTIVITY_SECONDARY_ICON+6<=ACTIVITY_SECONDARY_HEIGHT&&ACTIVITY_SECONDARY_TOP==106);
  return 0;
}
