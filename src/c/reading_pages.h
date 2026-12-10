#pragma once
#include <stdbool.h>
#include <stdint.h>
static inline unsigned reading_page_slot(unsigned page,unsigned home){return page*2+home;}
static inline bool reading_page_present(uint8_t slots,unsigned page){return page<3&&(slots&(3u<<(page*2)));}
static inline unsigned reading_page_next(uint8_t slots,unsigned current){for(unsigned n=1;n<=3;++n){unsigned page=(current+n)%3;if(reading_page_present(slots,page))return page;}return current;}
/* Compact markers track only populated pages, so sparse slots never display a
 * stop the gesture cannot reach. A lone or unselected page keeps the keyline. */
typedef struct { uint8_t count,active; } ReadingPageMarks;
static inline ReadingPageMarks reading_page_marks(uint8_t slots,unsigned selected){
  ReadingPageMarks marks={0,3};
  for(unsigned page=0;page<3;++page){
    if(!reading_page_present(slots,page))continue;
    if(page==selected)marks.active=marks.count;
    ++marks.count;
  }
  if(marks.count<2||marks.active>=marks.count)return (ReadingPageMarks){0,0};
  return marks;
}
static inline bool reading_page_gesture(uint32_t now,uint32_t previous,bool seen,bool focused,bool peek){return focused&&!peek&&(!seen||(uint32_t)(now-previous)>=1000u);}
