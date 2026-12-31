"""Rebuild the original two-glyph Kizami Caps face using fontTools."""
from pathlib import Path
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
font=FontBuilder(1600,isTTF=True)
names=['.notdef','upper','lower']
font.setupGlyphOrder(names)
font.setupCharacterMap({0xF8E0:'upper',0xF8E1:'lower'})
glyphs={}
for name in names:
    pen=TTGlyphPen(None)
    if name!='.notdef':
        # Extend only the outer edge into the adjoining row. Keep the
        # midpoint and advance unchanged so the diagonal keeps its pitch.
        lo,hi=(500,1650) if name=='upper' else (-550,500)
        pen.moveTo((0,lo))
        for pt in [(0,hi),(1000,hi),(1000,lo)]: pen.lineTo(pt)
        pen.closePath()
    glyphs[name]=pen.glyph()
font.setupGlyf(glyphs)
font.setupHorizontalMetrics({n:(1000,0) for n in names})
font.setupHorizontalHeader(ascent=1500,descent=-400)
font.setupNameTable(dict(familyName='Kizami Caps',styleName='Regular',
    fullName='Kizami Caps Regular',psName='KizamiCaps-Regular',
    uniqueFontIdentifier='Kizami Caps 011e',version='Version 1.0'))
font.setupOS2(sTypoAscender=1500,sTypoDescender=-400,usWinAscent=1500,usWinDescent=400)
font.setupPost(isFixedPitch=1)
font.setupMaxp()
font.save(Path(__file__).resolve().parents[1]/'assets'/'caps.ttf')
