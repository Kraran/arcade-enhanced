"""The five mission cases, redrawn sharp from the cabinet's (same words, places, colours)."""
import base64, io, html, pathlib
from PIL import Image, ImageFilter
ART=str(pathlib.Path(__file__).resolve().parents[2]/'artwork/llander')+'/'
def _lem(on):
    im=Image.open(ART+('lunaron_v.png' if on else 'lunaroff_v.png')).convert('RGB').crop((48,283,116,339))
    im=im.resize((68*8,56*8),Image.LANCZOS).filter(ImageFilter.UnsharpMask(9,120,2))
    b=io.BytesIO(); im.save(b,'PNG'); return base64.b64encode(b.getvalue()).decode()
_L={k:_lem(k) for k in (False,True)}
# text: x, y in the case, anchor, width (None = natural)
M=lambda ti,ls,x,tw,ws:[(ti,82-15,12.9,'middle',tw)]+[(s,x-15,y,'start',w) for s,y,w in zip(ls,(23.3,32.2,41.2),ws)]
TX=[[('INSTRUCTIONS',67,13,'middle',61.5),('Select game then push start',11,33,'start',109.5),('Land on any flat surface',11,43.3,'start',94.5),
 ('Crash',69.7,53.3,'end',23),('-',76.5,53.3,'middle',None),('5 points',117.6,53.3,'end',31.5),
 ('Hard Landing',69.7,63.4,'end',52.5),('-',76.5,63.4,'middle',None),('15 points',117.6,63.4,'end',36.5),
 ('Good Landing',69.7,73.5,'end',55),('-',76.5,73.5,'middle',None),('50 points',117.6,73.5,'end',36.5),
 ('Blinking sites multiply score',11,93.6,'start',111),('If mission looks hopeless –',11,103.8,'start',106.5),('press abort',15.7,112.8,'start',44.5)],
 M('TRAINING MISSION',('Light Gravity','Friction From Atmosphere','Controlled Rotation'),32.3,76,(50.5,103,76)),
 M('CADET MISSION',('Moderate Gravity','No Friction','Controlled Rotation'),41.3,65,(67,43,76)),
 M('PRIME MISSION',('Strong Gravity','No Friction','Controlled Rotation'),41.3,62.5,(57,43,76)),
 M('COMMAND MISSION',('Moderate Gravity','No Friction','Rotational Momentum'),41.3,80.5,(67,43,86))]
def case(i,on,x,y,s):
    c='#ffffff' if on else '#8f8f8f'; red='#ff1212' if on else '#9c0d0d'
    o=[f"<g transform='translate({x} {y}) scale({s})'><rect width='134' height='126' rx='8' fill='#030304'/>"]
    if on: o.append("<radialGradient id='pg'><stop offset='0' stop-color='#5d3a62'/><stop offset='.5' stop-color='#3a2340'/><stop offset='1' stop-color='#0a060c'/></radialGradient><rect x='3' y='3' width='128' height='120' rx='6' fill='url(#pg)'/>")
    if i: o.append(f"<image x='33' y='55' width='68' height='56' style='mix-blend-mode:lighten' href='data:image/png;base64,{_L[on]}'/>")
    o.append(f"<rect x='2.7' y='2.7' width='128.6' height='120.6' rx='6' fill='none' stroke='{red}' stroke-width='2'/>")
    for t,tx,ty,a,w in TX[i]:
        l=f" textLength='{w}' lengthAdjust='spacingAndGlyphs'" if w else ''
        o.append(f"<text x='{tx}' y='{ty+3.1}' font-family='Liberation Sans' font-weight='700' font-size='8.7' text-anchor='{a}' fill='{c}'{l}>{html.escape(t)}</text>")
    return ''.join(o)+'</g>'
