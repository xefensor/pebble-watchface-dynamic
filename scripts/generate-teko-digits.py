#!/usr/bin/env python3
"""Build a fixed-weight Teko digit subset for the watch and settings preview."""
from importlib.machinery import SourceFileLoader
from pathlib import Path
import argparse
import hashlib
import json
import re
import tempfile

from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

ROOT = Path(__file__).resolve().parents[1]
FONT = ROOT / 'resources/fonts/Teko-Variable.ttf'
old = SourceFileLoader('clockgen', str(ROOT/'scripts/generate-clock-glyphs.py')).load_module()


def generate():
    with tempfile.TemporaryDirectory() as work:
        source = instantiateVariableFont(TTFont(FONT), {'wght':600}, inplace=True)
        assert source['head'].unitsPerEm == 1000
        old.FONT = Path(work)/'Teko-600.ttf'
        source.save(old.FONT)
        raw, _ = old.build()
    points_block = raw.split('clock_points[CLOCK_POINT_COUNT] = {')[1].split('};')[0]
    points = [tuple(map(int, a)) for a in re.findall(r'\{(-?\d+),(-?\d+)\}', points_block)]
    contour_block = raw.split('clock_contours[CLOCK_CONTOUR_COUNT] = {')[1].split('};')[0]
    contours = [(int(a),int(b),c) for a,b,c in re.findall(r'\{(\d+),(\d+),(true|false)\}',contour_block)]
    glyph_block = raw.split('clock_glyphs[CLOCK_GLYPH_COUNT] = {')[1].split('};')[0]
    glyphs = []
    for line in glyph_block.strip().splitlines():
        a,b,rest=re.fullmatch(r"\{(?:'(.)'|(0x[0-9a-f]+)),(.*)\},",line.strip()).groups()
        glyphs.append((a or chr(int(b,16)),*map(int,rest.split(','))))
    height=next(g[7] for g in glyphs if g[0]=='0')
    scale=700/height
    fixed=max(round(g[1]*scale) for g in glyphs if g[0].isdigit())
    watch_points=points[:]
    js={}
    rows=[]
    for ch,advance,first,n,x0,y0,x1,y1 in glyphs:
        shifted=(fixed-round(advance*scale))//2 if ch.isdigit() else 0
        rings=[]
        ink=[]
        for start,count,_ in contours[first:first+n]:
            dest=[(round(x*scale)+shifted,round(y*scale)) for x,y in points[start:start+count]]
            watch_points[start:start+count]=dest
            rings.append(dest);ink+=dest
        left=min(p[0] for p in ink); right=max(p[0] for p in ink)
        low=min(p[1] for p in ink); high=max(p[1] for p in ink)
        advance=fixed if ch.isdigit() else round(advance*scale)
        rows.append((ch,advance,first,n,left,low,right,high))
        js[ch]={'advance':advance,'top':high,'bottom':low,'rings':rings}
    lines=['// Generated from Teko at weight 600. See resources/fonts/OFL-Teko.txt.',
           '// Source TTF SHA256: '+hashlib.sha256(FONT.read_bytes()).hexdigest(),
           '#pragma once','#include "generated_clock_glyphs.h"',
           'static const ClockPoint teko_points[] = {']
    for i in range(0,len(watch_points),8):
        lines.append('  '+', '.join('{%d,%d}'%p for p in watch_points[i:i+8])+',')
    lines+=['};','static const ClockContour teko_contours[] = {']
    lines+=['  {%d,%d,%s},'%p for p in contours]
    lines+=['};','static const ClockGlyph teko_glyphs[] = {']
    for ch,*a in rows:
        code="'"+ch+"'" if ord(ch)<128 else "0x%04x"%ord(ch)
        lines.append('  {'+code+','+','.join(map(str,a))+'},')
    lines+=['};','']
    max_pts=max(sum(v[1] for v in contours[t:t+n]) for _,_,t,n,*_ in rows)
    max_ct=max(t[3] for t in rows)
    max_ring=max(v[1] for v in contours)
    lines += [f'_Static_assert(CLOCK_GLYPH_MAX_POINTS >= {max_pts}, "Teko raster points");',
              f'_Static_assert(CLOCK_GLYPH_MAX_CONTOURS >= {max_ct}, "Teko raster contours");',
              f'_Static_assert(CLOCK_CONTOUR_MAX_POINTS >= {max_ring}, "Teko fallback polygon");','']
    return {ROOT/'src/c/teko_digits.h':'\n'.join(lines),
            ROOT/'src/pkjs/teko-digits.js':'// Generated with the watch outlines.\nmodule.exports = '+json.dumps(js,separators=(',',':'))+';\n'}


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--check',action='store_true')
    for path,body in generate().items():
        if p.parse_args().check:
            if path.read_text()!=body: raise SystemExit(f'Stale generated file: {path.name}')
        else: path.write_text(body)
