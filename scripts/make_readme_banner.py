"""Build the README banner (docs/images/banner-light.svg and banner-dark.svg).

The wordmark and tagline are glyph outlines from Noto Serif, so the banner looks the same
whatever fonts the viewer has, and the leaf-plus-wordmark lockup centres exactly.

    uv run --no-project --with fonttools python scripts/make_readme_banner.py \
        lib/EpdFont/builtinFonts/source/NotoSerif docs/images
"""
import re
import sys
from fontTools.ttLib import TTFont
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.transformPen import TransformPen

root = sys.argv[1]  # folder with NotoSerif-Regular.ttf and NotoSerif-Italic.ttf
outdir = sys.argv[2]  # where banner-light.svg and banner-dark.svg go

def outline(fontfile, text, size):
    f = TTFont(fontfile); gs = f.getGlyphSet(); cmap = f.getBestCmap(); upm = f['head'].unitsPerEm
    s = size / upm; x = 0; pen = SVGPathPen(gs); bp = BoundsPen(gs)
    for ch in text:
        g = cmap[ord(ch)]
        t = (s, 0, 0, -s, x, 0)  # flip y: font units up, SVG down
        gs[g].draw(TransformPen(pen, t)); gs[g].draw(TransformPen(bp, t))
        x += f['hmtx'][g][0] * s
    d = re.sub(r'-?\d+\.\d+', lambda m: ('%.1f' % float(m.group())).rstrip('0').rstrip('.'), pen.getCommands())
    return d, bp.bounds  # (xMin, yMin, xMax, yMax) relative to baseline

W, H = 1280, 340
word, wb = outline(root + '/NotoSerif-Regular.ttf', 'flyleaf', 150)
tag, tb = outline(root + '/NotoSerif-Italic.ttf', 'personal firmware for the reTerminal Sticky', 30)

# Leaf path spans x 20..100, y 6..116 in its 120 box. Make it as tall as the wordmark's ascender-to-descender.
textH = wb[3] - wb[1]
k = textH / 110.0
leafW = 80 * k
gap = 0.28 * leafW
groupW = leafW + gap + (wb[2] - wb[0])
gx = (W - groupW) / 2
top = 64
baseline = top - wb[1]           # put text top at 'top'
leafX = gx - 20 * k; leafY = top - 6 * k
textX = gx + leafW + gap - wb[0]
tagBase = top + textH + 58
tagX = (W - (tb[2] - tb[0])) / 2 - tb[0]

def svg(leaf, ink, accent):
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" role="img" aria-label="Flyleaf: personal firmware for the reTerminal Sticky">
  <g transform="translate({leafX:.2f} {leafY:.2f}) scale({k:.4f})">
    <path d="M60 6 C30 26 20 60 28 84 C36 98 50 100 60 98 Z" fill="{leaf}"/>
    <path d="M60 6 C90 26 100 60 92 84 C84 98 70 100 60 98 Z" fill="none" stroke="{leaf}" stroke-width="7" stroke-linejoin="round"/>
    <path d="M60 6 V116" stroke="{leaf}" stroke-width="7" stroke-linecap="square"/>
  </g>
  <path transform="translate({textX:.2f} {baseline:.2f})" fill="{ink}" d="{word}"/>
  <path transform="translate({tagX:.2f} {tagBase:.2f})" fill="{accent}" d="{tag}"/>
</svg>
'''
open(outdir + '/banner-light.svg', 'w').write(svg('#8b2232', '#1c1a17', '#8b2232'))
open(outdir + '/banner-dark.svg', 'w').write(svg('#e58a98', '#ece6dc', '#e58a98'))
print('group', round(gx,1), round(gx+groupW,1), 'tag', round(tagX+tb[0],1), round(tagX+tb[2],1), 'tagBottom', round(tagBase+tb[3],1))

