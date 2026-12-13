#pragma once

#include <stdio.h>
#include "music_layout.h"
#include <pebble-activities/pebble-activity-view.h>

/* The host has two positions, not two different source contracts. */
enum { ACTIVITY_SECONDARY_TOP=106, ACTIVITY_SECONDARY_LEFT=42,
       ACTIVITY_SECONDARY_WIDTH=148, ACTIVITY_SECONDARY_ICON=18, ACTIVITY_SECONDARY_HEIGHT=26,
       ACTIVITY_CONTENT_TOP=106, ACTIVITY_EXPANDED_TOP=86, ACTIVITY_CONTENT_BOTTOM=216 };

static inline const char *activity_identity(const PavCard *card) {
  return pav_caption(card);
}
/* Playback state belongs beside the media context, without replacing the song
 * title or changing the existing cover/artist footer composition. Put it first
 * so a long artist or an absent/expired artist cannot hide the paused state. */
static inline const char *activity_media_footer(const PavCard *card,uint32_t now,
    bool connected,const char *paused,char *buffer,size_t capacity) {
  const char *artist=pav_datum_visible(card,&card->support,now,connected)?
      pav_text(card,&card->support):"";
  if(card->source_state!=PAV_PAUSED)return artist;
  watch_layout_copy_utf8(paused,buffer,capacity);
  const size_t length=strlen(buffer);
  if(artist[0]&&length+4<capacity) {
    watch_layout_copy_utf8(" · ",buffer+length,capacity-length);
    watch_layout_copy_utf8(artist,buffer+strlen(buffer),capacity-strlen(buffer));
  }
  return buffer;
}
static inline const char *activity_role(const PavCard *card,const PavDatum *datum) {
  const char *label=pav_label(card,datum);
  return strcmp(label,activity_identity(card))?label:"";
}
static inline bool activity_is_result(const PavCard *card) {
  return card->source_state==PAV_COMPLETED||card->source_state==PAV_CANCELLED;
}
/* A formatted score/pace is one value, not a decimal followed by a guessed
 * unit. Ambiguous or exotic suffixes use the complete body-font fallback. */
static inline bool activity_simple_unit(const char *unit) {
  const unsigned char first=(unsigned char)unit[0];
  if(first&&!((first>='a'&&first<='z')||(first>='A'&&first<='Z')||
      first=='%'||first=='/'||(first==0xc2&&(unsigned char)unit[1]==0xb0)))return false;
  for(const unsigned char *at=(const unsigned char *)unit;*at;++at)
    if((*at>='0'&&*at<='9')||*at==':'||*at=='+'||*at=='-')return false;
  return true;
}
static inline const PavDatum *activity_compact_datum(const PavCard *card) {
  return card->compact_item?&card->support:&card->main;
}
static inline bool activity_datum_changes(const PavCard *card,const PavDatum *datum,
                                           uint32_t now,bool connected) {
  if(!datum||datum->type!=PAV_CLOCK)return false;
  // The clock reader already checks the datum's visibility and lifetime.
  const PavClockValue clock=pav_clock_value(card,datum,now,connected);
  return clock.running&&((datum->flags&PAV_ELAPSED)||clock.seconds);
}
static inline bool activity_view_needs_tick(const PavCard *card,bool support_visible,
    const PavCard *alternate,bool summary_visible,uint32_t now,bool connected) {
  return activity_datum_changes(card,&card->main,now,connected)||
      (support_visible&&activity_datum_changes(card,&card->support,now,connected))||
      (summary_visible&&alternate&&activity_datum_changes(alternate,
          activity_compact_datum(alternate),now,connected));
}

typedef struct {int left,width,bottom,footer_left,footer_width,paired_left,paired_width;} ActivityGeometry;
typedef struct {
  int content_left,content_width,icon_left;
  MusicLines main,support,footer;
  int main_baseline[MUSIC_MAX_LINES],support_baseline[MUSIC_MAX_LINES];
  int footer_baseline[MUSIC_MAX_LINES];
  int top,point,left,width,role_baseline,footer_left,footer_width,footer_point,support_point;
  int icon_top,icon_size,meter_top,secondary_top,secondary_baseline,secondary_height;
  bool vector,scalar,secondary,meter,media;
} ActivityLayout;

/* Center visible glyph ink, not the point-size box, next to a fixed icon. */
static inline int activity_centered_baseline(int top,int height,MusicTextMetrics ink) {
  return top+(height+ink.ascent-ink.descent)/2;
}

/* Optional identity may ellipsize; it must not make a required state/value lose
 * its final unit just to reserve the ellipsis. Only the last explicit line grows. */
static inline void activity_footer_optional(char *caption,size_t capacity,const char *value,
    int point,int width,MusicMeasure measure,void *context) {
  if(!value||!value[0])return;
  const char *line=strrchr(caption,'\n');line=line?line+1:caption;
  if(line[0]&&measure(context,line,point).width+measure(context," · …",point).width>width)return;
  const size_t length=strlen(caption);
  if(!length){watch_layout_copy_utf8(value,caption,capacity);return;}
  if(length+4>=capacity)return;
  watch_layout_copy_utf8(" · ",caption+length,capacity-length);
  watch_layout_copy_utf8(value,caption+strlen(caption),capacity-strlen(caption));
}

/* All wrapping starts at byte zero. The last available line ellipsizes; no
 * continuation state or timer exists. A bounded plan is reused by draw/ticks. */
static inline void activity_layout_build_in(const char *main,const char *role,
    const char *support,const char *footer,bool media,bool vector,bool scalar,
    bool secondary,bool image,bool meter,bool footer_symbol,int footer_point,int support_point,int top,MusicMeasure measure,
    MusicMeasure scalar_measure,void *context,ActivityLayout *out,
    int body_point,int secondary_point,int secondary_height,ActivityGeometry geometry) {
  bool compact_media=false;
layout_again:
  memset(out,0,sizeof(*out));out->top=top;out->media=media;out->secondary=secondary;
  out->vector=vector;out->scalar=scalar;out->left=geometry.left;out->width=geometry.width;
  const bool paired_band=secondary&&geometry.paired_width>0;
  const int footer_left=paired_band?geometry.paired_left:geometry.footer_left;
  const int footer_width=paired_band?geometry.paired_width:geometry.footer_width;
  out->content_left=geometry.left;out->content_width=geometry.width;out->icon_left=footer_left;
  out->secondary_height=secondary_height;
  int content_top=top+4;out->support_point=support_point;
  out->secondary_top=geometry.bottom-secondary_height;
  out->secondary_baseline=activity_centered_baseline(out->secondary_top,secondary_height,
      measure(context,"Ag",secondary_point));
  /* The artwork home exists before bytes arrive, so metadata never reflows
   * merely because an image finishes loading. With a secondary activity,
   * give the song title first claim on the space, ahead of the cover. */
  (void)image;
  out->icon_size=footer_symbol?(media?(compact_media?22:secondary?28:40):28):0;
  out->footer_left=footer_left+(out->icon_size?8+out->icon_size:0);
  out->footer_width=footer_left+footer_width-out->footer_left;out->footer_point=footer_point;
  const int footer_lines=media?(compact_media?1:2):footer_symbol?(strchr(footer,'\n')?2:1):
      strchr(footer,'\n')||measure(context,footer,footer_point).width>out->footer_width?MUSIC_MAX_LINES:1;
  music_wrap(footer,out->footer_point,out->footer_width,footer_lines,media,measure,context,&out->footer);
  const int footer_height=music_line_offsets(&out->footer,out->footer_point,
      measure,context,out->footer_baseline);
  /* Music bottom-aligns both elements and reserves all artist ink, including
   * Large accents. Other activities retain their centered 28px composition. */
  const int footer_box=media?(footer_height>out->icon_size?footer_height:out->icon_size):
      out->footer.count?(out->footer.count>1?footer_height+6:
      footer_height+4>28?footer_height+4:28):out->icon_size;
  int icon_offset=footer_box-out->icon_size,text_offset=footer_box-footer_height;
  if(!media){icon_offset/=2;text_offset/=2;}
  const int footer_bottom=secondary?out->secondary_top-4:geometry.bottom;

  out->icon_top=footer_bottom-footer_box+icon_offset;
  for(int i=0;i<out->footer.count;++i)
    out->footer_baseline[i]+=footer_bottom-footer_box+text_offset;
  const int footer_top=footer_bottom-footer_box;
  const int limit=footer_top-(footer_top<footer_bottom?8:0);
  if(content_top>=limit){
    if(media&&!compact_media){compact_media=true;goto layout_again;}
    if(secondary){secondary=false;compact_media=false;goto layout_again;}
    return;
  }
  if(media) {
    out->point=body_point;
    for(int count=secondary&&top>=ACTIVITY_CONTENT_TOP?2:3;count>=1;--count) {
      music_wrap(main,body_point,geometry.width,count,false,measure,context,&out->main);
      const int height=music_line_offsets(&out->main,body_point,measure,context,out->main_baseline);
      if(content_top+height<=limit) {
        for(int i=0;i<out->main.count;++i)out->main_baseline[i]+=limit-height;
        return;
      }
    }
    // Give the optional artwork and artist footer a compact arrangement
    // before dropping the second activity. Only drop it if the primary
    // still can't paint a title. Keep this independent of artwork arrival.
    if(!compact_media){compact_media=true;goto layout_again;}
    if(secondary){secondary=false;compact_media=false;goto layout_again;}
    out->main.count=0;return;
  }
  if(role[0]){
    const MusicTextMetrics ink=measure(context,role,secondary_point);
    out->role_baseline=content_top+ink.ascent;
    content_top+=ink.ascent+ink.descent+4;
  }
  int support_height=0;
  if(support[0]) {
    music_wrap(support,support_point,geometry.width,secondary||vector||scalar?1:2,false,measure,context,&out->support);
    support_height=music_line_offsets(&out->support,support_point,measure,context,out->support_baseline)+4;
  }
  int main_limit=limit-support_height-(meter?8:0);
  // Height and baseline need the same ink metrics; don't rescan the run.
  const MusicTextMetrics body_ink=(!vector&&!scalar&&secondary&&out->support.count)?
      measure(context,main,body_point):(MusicTextMetrics){0};
  if(secondary&&out->support.count&&main_limit-content_top<(vector||scalar?26:
      body_ink.ascent+body_ink.descent)) {
    secondary=false;goto layout_again;
  }
  if(main_limit-content_top<18){out->support.count=0;support_height=0;main_limit=limit-(meter?8:0);}
  int main_bottom=content_top;
  if(vector||scalar) {
    const int points[]={64,56,48,40,32,26,20,16,14};
    MusicTextMetrics value={0},without_support={0};
    int fallback_point=0,compact_width=0;
    const unsigned first=secondary&&top>=ACTIVITY_CONTENT_TOP?1:0;
    const int height=main_limit-content_top;
    const int fallback_height=limit-(meter?8:0)-content_top;
    bool fits=false;
    for(unsigned i=first;i<sizeof(points)/sizeof(points[0]);++i) {
      out->point=points[i];value=scalar_measure(context,main,out->point);
      if(out->point==32)compact_width=value.width;
      const int ink_height=value.ascent+value.descent;
      if(value.width<=0||value.width>geometry.width)continue;
      if(ink_height<=height){fits=true;break;}
      // Remember the first size that would fit if the supporting line
      // yielded. Both passes use the same text and the same metrics.
      if(out->support.count&&!fallback_point&&ink_height<=fallback_height){
        fallback_point=out->point;without_support=value;
      }
    }
    if(!fits){
      if(out->support.count)out->support.count=0;
      if(!fallback_point){
        if(secondary){secondary=false;goto layout_again;}
        out->main.count=0;out->secondary=false;return;
      }
      out->point=fallback_point;value=without_support;
    }
    // A selected point below 32 means 32 was already probed in this pass.
    if(secondary&&out->point<32&&compact_width<=geometry.width) {
      secondary=false;goto layout_again;
    }
    watch_layout_copy_utf8(main,out->main.text[0],MUSIC_TEXT_BYTES);
    out->main.count=1;out->main.complete=true;
    out->main_baseline[0]=content_top+value.ascent;
    if(vector)out->left=geometry.left+(geometry.width-value.width)/2;
    main_bottom=out->main_baseline[0]+value.descent;
  } else {
    out->point=body_point;
    for(int count=secondary&&top>=ACTIVITY_CONTENT_TOP?2:3;count>=1;--count) {
      music_wrap(main,body_point,geometry.width,count,false,measure,context,&out->main);
      const int height=music_line_offsets(&out->main,body_point,measure,context,out->main_baseline);
      if(content_top+height<=main_limit) {
        for(int i=0;i<out->main.count;++i)out->main_baseline[i]+=content_top;
        main_bottom=content_top+height;break;
      }
      out->main.count=0;
    }
    if(!out->main.count){
      if(secondary){secondary=false;goto layout_again;}
      out->secondary=false;return;
    }
  }
  if(out->support.count) {
    for(int i=0;i<out->support.count;++i)out->support_baseline[i]+=main_bottom+4;
    // support_height includes final line descent and the 4px gap above it.
    main_bottom+=support_height;
  }
  out->meter=meter&&main_bottom+8<=limit;
  /* Pack the primary block and its own footer ahead of the optional
   * secondary shelf. The shelf still drops out before required content. */
  const int shift=limit-main_bottom-(out->meter?8:0);
  for(int i=0;i<out->main.count;++i)out->main_baseline[i]+=shift;
  for(int i=0;i<out->support.count;++i)out->support_baseline[i]+=shift;
  if(out->role_baseline)out->role_baseline+=shift;
  out->meter_top=main_bottom+4+shift;
}

static inline void activity_layout_build_type(const char *main,const char *role,
    const char *support,const char *footer,bool media,bool vector,bool scalar,
    bool secondary,bool image,bool meter,bool footer_symbol,int footer_point,int support_point,int top,MusicMeasure measure,
    MusicMeasure scalar_measure,void *context,ActivityLayout *out,
    int body_point,int secondary_point,int secondary_height) {
  const ActivityGeometry geometry={10,180,MUSIC_BOTTOM,10,180,0,0};
  activity_layout_build_in(main,role,support,footer,media,vector,scalar,secondary,image,meter,footer_symbol,footer_point,support_point,top,measure,scalar_measure,context,out,body_point,secondary_point,secondary_height,geometry);
}

/* Existing callers/tests can request the established Medium composition. */
static inline void activity_layout_build(const char *main,const char *role,
    const char *support,const char *footer,bool media,bool vector,bool scalar,
    bool secondary,bool image,bool meter,bool footer_symbol,int footer_point,int support_point,int top,MusicMeasure measure,
    MusicMeasure scalar_measure,void *context,ActivityLayout *out) {
  activity_layout_build_type(main,role,support,footer,media,vector,scalar,secondary,
      image,meter,footer_symbol,footer_point,support_point,top,measure,scalar_measure,
      context,out,XOCE_UI_BODY_POINT,XOCE_UI_SECONDARY_POINT,ACTIVITY_SECONDARY_HEIGHT);
}
