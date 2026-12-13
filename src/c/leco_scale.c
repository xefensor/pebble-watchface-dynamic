#include "leco_scale.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

// The nominal 60-point regular firmware face has ~42 px digit ink on these
// devices. Capture its opaque pixels once, before the actual face is drawn.
enum { CELL=43, SAMPLE_H=68, NOMINAL=60, BATCH=4, CACHED_ROWS=49 };
static const char kCharacters[]="0123456789:.-/,+%";
typedef struct {
  uint32_t rows[CACHED_ROWS];
  int8_t top;
  uint8_t width,height;
} LecoGlyph;
struct LecoScale { LecoGlyph glyphs[sizeof(kCharacters)-1]; };
_Static_assert(sizeof(LecoScale)<=3500,"Classic mask cache stays bounded");

static bool sample(const GBitmap *fb,int x,int y,LecoGlyph *out) {
  int left=CELL,right=-1,top=SAMPLE_H,bottom=-1;
  for(int row=0;row<SAMPLE_H;++row){
    const GBitmapDataRowInfo info=gbitmap_get_data_row_info(fb,y+row);
    if(!info.data||x<info.min_x||x+CELL-1>info.max_x)return false;
    for(int col=0;col<CELL;++col)if(info.data[x+col]==GColorBlack.argb){
      if(col<left)left=col;
      if(col>right)right=col;
      if(row<top)top=row;
      bottom=row;
    }
  }
  if(right<left||bottom<top||right-left>=32||bottom-top>=CACHED_ROWS)return false;
  out->width=right-left+1;
  out->height=bottom-top+1;
  out->top=top-NOMINAL;
  for(int row=0;row<out->height;++row){
    const GBitmapDataRowInfo info=gbitmap_get_data_row_info(fb,y+top+row);
    uint32_t mask=0;
    for(unsigned col=0;col<out->width;++col)
      if(info.data[x+left+col]==GColorBlack.argb)mask|=UINT32_C(1)<<col;
    out->rows[row]=mask;
  }
  return true;
}

LecoScale *leco_scale_capture(GContext *ctx,int width,int height) {
  if(width<CELL*BATCH+4||height<SAMPLE_H+4)return NULL;
  LecoScale *cache=calloc(1,sizeof(*cache));
  if(!cache)return NULL;
  const int left=(width-CELL*BATCH)/2,top=(height-SAMPLE_H)/2;
  const GFont font=fonts_get_system_font(FONT_KEY_LECO_60_NUMBERS_AM_PM);
  graphics_context_set_antialiased(ctx,false);
  for(unsigned first=0;first<sizeof(kCharacters)-1;first+=BATCH){
    graphics_context_set_fill_color(ctx,GColorWhite);
    graphics_fill_rect(ctx,GRect(left,top,CELL*BATCH,SAMPLE_H),0,GCornerNone);
    graphics_context_set_text_color(ctx,GColorBlack);
    for(unsigned col=0;col<BATCH&&kCharacters[first+col];++col){
      const char text[]={kCharacters[first+col],0};
      graphics_draw_text(ctx,text,font,GRect(left+col*CELL,top,CELL,SAMPLE_H),
          GTextOverflowModeFill,GTextAlignmentLeft,NULL);
    }
    GBitmap *fb=graphics_capture_frame_buffer(ctx);
    if(!fb){free(cache);return NULL;}
    const GBitmapFormat format=gbitmap_get_format(fb);
    bool valid=format==GBitmapFormat8Bit||format==GBitmapFormat8BitCircular;
    if(valid){
      for(unsigned col=0;col<BATCH&&kCharacters[first+col];++col){
        const unsigned glyph=first+col;
        const bool ok=sample(fb,left+col*CELL,top,&cache->glyphs[glyph]);
        if(glyph<=10&&!ok)valid=false;  // layout can fall back for uncommon units
      }
    }
    graphics_release_frame_buffer(ctx,fb);
    if(!valid){free(cache);return NULL;}
  }
  return cache;
}
static const LecoGlyph *find_glyph(const LecoScale *font,unsigned char ch) {
  const char *found=ch<0x80?strchr(kCharacters,(char)ch):NULL;
  if(!found||!*found)return NULL;
  const LecoGlyph *g=&font->glyphs[found-kCharacters];
  return g->width?g:NULL;
}
static int round_pixel(float number){return (int)(number<0?number-.5f:number+.5f);}
static float stroke_gap(unsigned char ch){return ch==':'?5:3.5f;}
bool leco_scale_measure(const LecoScale *font,const char *text,float point,LecoScaleInk *ink) {
  if(!font||!text||!*text||point<=0)return false;
  int ascent=0,descent=0;
  float width=0;
  const float scale=point/NOMINAL;
  for(const unsigned char *p=(const unsigned char *)text;*p;++p){
    const LecoGlyph *g=find_glyph(font,*p);
    if(!g)return false;
    if(g->top<-ascent)ascent=-g->top;
    if(g->top+g->height>descent)descent=g->top+g->height;
    width+=g->width;
    if(p[1])width+=stroke_gap(*p)+(*p!=':' && p[1]==':'?1.5f:0);
  }
  *ink=(LecoScaleInk){width*scale,(int)ceilf(ascent*scale),(int)ceilf(descent*scale)};
  return true;
}
void leco_scale_draw(GContext *ctx,const LecoScale *font,const char *text,
    float x,float baseline,float point,GColor color) {
  const float scale=point/NOMINAL;
  graphics_context_set_fill_color(ctx,color);
  for(const unsigned char *p=(const unsigned char *)text;*p;++p){
    const LecoGlyph *g=find_glyph(font,*p);
    if(!g)return;
    for(unsigned row=0;row<g->height;){
      const uint32_t bits=g->rows[row];
      unsigned end=row+1;
      while(end<g->height&&g->rows[end]==bits)end++;
      const int y0=round_pixel(baseline+(g->top+(int)row)*scale);
      const int y1=round_pixel(baseline+(g->top+(int)end)*scale);
      if(bits&&y1>y0){
        for(unsigned start=0;start<g->width;){
          if(!(bits&(UINT32_C(1)<<start))){++start;continue;}
          unsigned stop=start+1;
          while(stop<g->width&&(bits&(UINT32_C(1)<<stop)))++stop;
          const int x0=round_pixel(x+start*scale),x1=round_pixel(x+stop*scale);
          if(x1>x0)graphics_fill_rect(ctx,GRect(x0,y0,x1-x0,y1-y0),0,GCornerNone);
          start=stop;
        }
      }
      row=end;
    }
    x+=(g->width+stroke_gap(*p)+(*p!=':'&&p[1]==':'?1.5f:0))*scale;
  }
}
