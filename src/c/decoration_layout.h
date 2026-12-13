#pragma once

// A rail may use only the space between the last header pixel and the first
// reading pixel. Prefer the pose's fixed anchor; never suppress a rail merely
// because a particular font leaves a different (but still usable) gap.
static inline int decoration_rail_y(int header_bottom,int reading_top,int height,int anchor) {
  if(reading_top>=height||reading_top<=header_bottom+1)return -1;
  const int first=header_bottom+1,last=reading_top-1;
  if(last-first>=2)return anchor<first+1?first+1:anchor>last-1?last-1:anchor;
  return first+(last-first)/2;
}
