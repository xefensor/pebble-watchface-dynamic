"""Count actual Dynamic grid dispatches with controlled rendering callbacks."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
native = (root / 'src/c/dynamic.c').read_text()

def source_at(name):
    start = native.index(name)
    end = native.index('\n}', start) + 2
    return native[start:end]

harness = r'''
#include <assert.h>
#include <stdio.h>
#include "reading_grid.h"
enum { FULL_LAYOUT_HEIGHT=228 };
typedef struct { int secondary; } DynamicType;
typedef struct { float row_y,number_size,label_y; } WatchPose;
typedef int GContext;
static DynamicType s_type={26};
static bool s_grid_drawing;
static unsigned s_grid_pair_page,s_reading_page,lookups,fits,painted;
static int s_reading_cell_bottom=FULL_LAYOUT_HEIGHT;
static uint8_t mask;
static uint8_t prv_reading_mask(void){++lookups;return mask;}
static int prv_reading_height(void){return s_reading_cell_bottom;}
static void prv_fit_reading_numbers(WatchPose p){assert(p.number_size==28);++fits;}
static WatchPose prv_reading_pose(WatchPose p,int h,int *bottom){
    assert(h<=FULL_LAYOUT_HEIGHT&&!bottom);prv_fit_reading_numbers(p);p.row_y-=2;return p;
}
'''
harness += source_at('static unsigned prv_reading_index(unsigned home)') + r'''
static void prv_draw_reading(GContext *ctx,unsigned i,const WatchPose *p){
    assert(!ctx&&p->number_size==28);
    assert(prv_reading_index(i)==reading_grid_slot(mask,s_reading_page,painted));
    ++painted;
}
'''
harness += source_at('static void prv_draw_reading_grid(GContext *ctx,WatchPose pose,int height)') + r'''
int main(void){
    // Cover sparse and full slot sets, and rain-on/normal reading heights.
    for(unsigned m=0;m<32;++m)for(unsigned p=0;p<3;++p)for(int h=195;h<=228;h+=33){
        lookups=fits=painted=0;mask=m;s_reading_page=p;
        prv_draw_reading_grid(NULL,(WatchPose){0},h);
        assert(painted==4&&lookups==1);
#ifdef PBL_ROUND
        assert(fits==4);
#else
        assert(fits==2);
#endif
        assert(!s_grid_drawing&&s_type.secondary==26&&s_reading_cell_bottom==228);
        assert(prv_reading_index(0)==p*2&&prv_reading_index(1)==p*2+1&&lookups==1);
    }
    printf("192 production grid cases: one slot-mask scan, %s fits per paint\n",
#ifdef PBL_ROUND
        "four (refit shifted chords)"
#else
        "two (formerly four)"
#endif
    );
}
'''
with tempfile.TemporaryDirectory() as work:
    c = Path(work) / 'grid.c'
    exe = Path(work) / 'grid'
    c.write_text(harness)
    for flags in ([], ['-DPBL_ROUND']):
        subprocess.run([os.environ.get('CC','cc'), '-std=c99', '-Wall', '-Wextra', '-Werror',
                        '-I'+str(root / 'src/c'), *flags, str(c), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
