#include <assert.h>
#include "../src/c/split_layout.h"
#include "../src/c/decoration_layout.h"

int main(void) {
  /* Whichever layout/font produced these bounds, both clear gaps differ by
   * at most one native row. No fixed offset can provide this for all gaps. */
  for(int clock=0;clock<228;++clock)for(int reading=clock;reading<=228;++reading){
    const int boundary=split_boundary(clock,reading,228);
    const int upper=boundary-clock,lower=reading-boundary;
    assert(upper>=0&&lower>=0&&upper-lower>=-1&&upper-lower<=1);
  }
  assert(split_boundary(112,146,228)==129);
  assert(split_boundary(85,104,260)==95);
  assert(split_boundary(110,160,260)==135);
  assert(split_boundary(95,94,228)==94);
  assert(split_boundary(-20,-10,228)==0);
  assert(split_boundary(280,300,260)==260);
  /* The same pose yields the same rail across different ink bounds
   * whenever the common anchor fits. Tight gaps still receive a safe rail. */
  for(int header=126;header<=138;++header)for(int first=145;first<=155;++first)
    assert(decoration_rail_y(header,first,228,141)==141);
  assert(decoration_rail_y(141,144,228,141)==142);
  assert(decoration_rail_y(141,143,228,141)==142);
  assert(decoration_rail_y(141,142,228,141)==-1);
  assert(decoration_rail_y(140,228,228,141)==-1);
  for(int h=100;h<=260;h+=4)for(int a=75;a<h;++a)for(int b=a+2;b<h;++b){
    const int rail=decoration_rail_y(a,b,h,140);
    assert(rail>a&&rail<b);
  }
  return 0;
}
