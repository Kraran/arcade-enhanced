"""The panel's printing (decal.html), its lit parts (emit.html), the ball of the
attitude indicators and the lit lamps, as pages that shot.py photographs.
With "nu": what the living bezel needs (living.py): the same without what moves
(decal_nu, emit_nu), what lights up (emit_lit), and the pieces it draws (pieces)."""
import math, base64, html, sys
from layout import *
NU='nu' in sys.argv
D=[];E=[];LIT=[];PC=[]
F="font-family='Liberation Sans' font-weight='700'"
WHT='#e9ecea'
def t(L,x,y,s,size=17,a='middle',c=WHT,tl=None,rot=0,ls=.6):
    ls_=s.split('\n')
    for k,q in enumerate(ls_):
        yy=y+size*.36+(k-(len(ls_)-1)/2)*size*1.02
        ex=f" textLength='{tl}' lengthAdjust='spacingAndGlyphs'" if tl else f" letter-spacing='{ls}'"
        r=f" transform='rotate({rot} {x} {y})'" if rot else ''
        L.append(f"<text x='{x:.1f}' y='{yy:.1f}' font-size='{size}' {F} text-anchor='{a}' fill='{c}'{ex}{r}>{html.escape(q)}</text>")
def ln(L,x1,y1,x2,y2,w=3,c=WHT): L.append(f"<path d='M{x1:.1f} {y1:.1f}L{x2:.1f} {y2:.1f}' stroke='{c}' stroke-width='{w}'/>")
def rc(L,x,y,w,h,c,r=0,st='',o=1): L.append(f"<rect x='{x}' y='{y}' width='{w}' height='{h}' rx='{r}' fill='{c}' {st} opacity='{o}'/>")
def hazard(x,y,w,h,b,id):
    D.append(f"<path fill='url(#hz)' fill-rule='evenodd' d='M{x} {y}h{w}v{h}h{-w}z M{x+b} {y+b}v{h-2*b}h{w-2*b}v{-(h-2*b)}z'/>")
SEG={'0':'abcdef','1':'bc','2':'abged','3':'abgcd','4':'fgbc','5':'afgcd','6':'afgedc','7':'abc','8':'abcdefg','9':'abcdfg','+':'P','-':'g',' ':''}
def seg(L,x,y,h,s,c,glow=True):
    w=h*.52;k=h*.115;sl=.10
    def P(px,py): return f"{x+px+(h-py)*sl:.1f} {y+py:.1f}"
    out=[]
    for ch in s:
        if ch==':':
            for py in (h*.3,h*.7): out.append(f"<circle cx='{x+(h-py)*sl+k:.1f}' cy='{y+py:.1f}' r='{k*.75}' fill='{c}'/>")
            x+=h*.24;continue
        g=k*.75
        S={'a':((g,0),(w-g,0)),'b':((w,g),(w,h/2-g)),'c':((w,h/2+g),(w,h-g)),'d':((g,h),(w-g,h)),'e':((0,h/2+g),(0,h-g)),'f':((0,g),(0,h/2-g)),'g':((g,h/2),(w-g,h/2)),'v':((w/2,h*.28),(w/2,h*.72))}
        for q in {'P':'gv'}.get(SEG[ch],SEG[ch]):
            a,b=S[q]; out.append(f"<path d='M{P(*a)}L{P(*b)}' stroke='{c}' stroke-width='{k}' stroke-linecap='butt'/>")
        x+=w+h*.24
    if glow: L.append(f"<g filter='url(#gl)' opacity='.55'>{''.join(out)}</g>")
    L.append(''.join(out))
# window
WE=PC if NU else E
img=base64.b64encode(open('moon.png','rb').read()).decode()
pts=' '.join(f'{x},{y}' for x,y in WIN)
PW=(110,70); PX=(0,600) # the window's lines: their place on the bezel, in pieces.png
if not NU: E.append(f"<clipPath id='w'><polygon points='{pts}' stroke='#000' stroke-width='60'/></clipPath><g clip-path='url(#w)'><image x='70' y='100' width='1040' height='775' preserveAspectRatio='none' opacity='.8' href='data:image/png;base64,{img}'/>")
if NU: # the lines alone, cut as the pane is
    cp=' '.join(f'{x:.1f},{y:.1f}' for x,y in rpoly(grow(-9),40))
    WE.append(f"<clipPath id='w'><polygon points='{cp}'/></clipPath><g transform='translate({PX[0]-PW[0]} {PX[1]-PW[1]})'><g clip-path='url(#w)'>")
# landing point designator, engraved on the pane
g="stroke='#d9e6ea' stroke-width='2.4' fill='none' opacity='.62'"
WE.append(f"<path {g} d='M880 90V690'/>")
for i in range(0,14):
    y=130+i*42; l=26 if i%2==0 else 14
    WE.append(f"<path {g} d='M{880-l} {y}H{880+l}'/>")
    if i%2==0: t(WE,880+48,y,str(i*5),20,c='#aab6ba')
for i in range(-6,0):
    if i: WE.append(f"<path {g} d='M{880+i*46} {372}v{24 if i%2==0 else 12}'/>")
WE.append(f"<path {g} d='M600 384H906'/></g>")
if NU: WE.append('</g>')
# breakers
for y,n,ls in BREAK:
    ln(D,BX0-34,y-39,BX0+(n-1)*BDX+34,y-39,2)
    for i in range(n): t(D,BX0+i*BDX,y-53,ls[i],14.5,ls=0)
t(D,84,412,'CIRCUIT\nBREAKERS',17,'start')
# x pointer
for x,y,r in XPTR:
    t(D,x,y-r-28,'X-POINTER',18); 
    rc(D,x-r,y-r,2*r,2*r,'#d9dcd4')
    for i in range(-8,9):
        l=16 if i%4==0 else 9
        ln(D,x+i*10.5,y+r-6,x+i*10.5,y+r-6-l,2,'#222'); ln(D,x-r+6,y+i*10.5,x-r+6+l,y+i*10.5,2,'#222')
    if not NU: ln(D,x+8,y-r,x+8,y+r,4,'#111'); ln(D,x-r,y-5,x+r,y-5,4,'#111')
t(D,CONTACT[0],CONTACT[1]-38,'LUNAR CONTACT',14.5)
for x,y,w,h,ti,v in TIMERS:
    t(D,x+w/2,y-20,ti,16); rc(D,x,y,w,h,'#060807'); 
    if not NU: seg(E,x+(18 if len(v)==6 else 34),y+16,h-32,v,'#86f2b0')
# meters
for x,y,w,h,ti,a,b,sc,(va,vb) in M:
    t(D,x+w/2,y-20,ti,17 if len(ti)<11 else 18)
    rc(D,x,y,w,h,'#0a0b0c'); X=x+w/2; y0,y1=y+46,y+h-24
    if ti.startswith('ALT /'):
        # two moving tapes
        for k,(cx,vals,lab) in enumerate(((x+62,['1400','1200','1000','800','600'],a),(x+w-58,['20','10','0','10','20'],'RATE'))):
            rc(D,cx-42,y0,84,y1-y0,'#e2e3dc' if k==0 else '#15181a')
            t(D,cx,y+26,lab,16)
            if NU: continue
            c='#14171a' if k==0 else '#e6e8e4'
            for i in range(25):
                yy=y0+12+i*(y1-y0-24)/24; ln(D,cx+(-42 if k else 42),yy,cx+(-42+(20 if i%6==0 else 11) if k else 42-(20 if i%6==0 else 11)),yy,2.4,c)
            for i,v in enumerate(vals): t(D,cx+(12 if k else -10),y0+22+i*(y1-y0-44)/4,v,19,c=c)
        if not NU: ln(D,x+10,(y0+y1)/2,x+w-10,(y0+y1)/2,3.5,'#f08a24')
        continue
    n=(len(sc)-1)*5
    if vb is None:
        rc(D,X-2,y0,26,y1-y0,'#e2e3dc')
        for i in range(n+1): 
            yy=y0+i*(y1-y0)/n; ln(D,X-(20 if i%5==0 else 12),yy,X-4,yy,2)
        for i,s in enumerate(sc): t(D,X-34,y0+i*(y1-y0)/(len(sc)-1),s,18)
        yy=y1-(y1-y0)*va
        if not NU: D.append(f"<path d='M{X-2} {yy}l30 -11v22z' fill='#f08a24'/>")
        continue
    t(D,x+30,y+22,a,16); t(D,x+w-30,y+22,b,16)
    for sx,v in ((-1,va),(1,vb)):
        rc(D,X+sx*36-7,y0,14,y1-y0,'#e2e3dc')
        yy=y1-(y1-y0)*v
        if not NU: rc(D,X+sx*36-7,yy,14,y1-yy,'#15181a'); D.append(f"<path d='M{X+sx*28} {yy}l{sx*24} -8v16z' fill='#f08a24'/>")
        for i in range(n+1):
            yy=y0+i*(y1-y0)/n; ln(D,X+sx*27,yy,X+sx*(17 if i%5==0 else 21),yy,1.8)
        rc(D,X+sx*36-7,y0+(y1-y0)*.2,3,(y1-y0)*.45,'#46b05a')
    for i,s in enumerate(sc): t(D,X,y0+i*(y1-y0)/(len(sc)-1),s,14,ls=0)
# FDAI faces: rate scales and roll ring; the ball is a real sphere
for cx,cy,r in FDAI:
    t(D,cx,cy-r-20,'FLIGHT DIRECTOR ATTITUDE INDICATOR',13.5)
    D.append(f"<circle cx='{cx}' cy='{cy}' r='{r}' fill='#0d0f10'/>")
    R=r*.71
    for i in range(72):
        a=math.radians(i*5); l=20 if i%6==0 else (13 if i%2==0 else 8)
        ln(D,cx+R*math.sin(a),cy-R*math.cos(a),cx+(R+l)*math.sin(a),cy-(R+l)*math.cos(a),2.4)
    for k,(s,x,y,rr) in enumerate((('ROLL RATE',cx,cy-r*.935,0),('YAW RATE',cx,cy+r*.945,0),('PITCH RATE',cx+r*.945,cy,90))):
        t(D,x,y,s,15,rot=rr)
# toggles
for x,y,d,ti,a,b in T:
    t(D,x,y-85,ti,15.5,ls=0); t(D,x,y-66,a,14,ls=0); t(D,x,y+67,b,14,ls=0)
hazard(48,1866,124,212,15,'e')
# group lines
def group(x1,x2,y,s):
    ww=len(s)*12.2; m=(x1+x2)/2
    D.append(f"<path d='M{x1} {y+14}V{y}H{m-ww/2-10}M{m+ww/2+10} {y}H{x2}V{y+14}' fill='none' stroke='{WHT}' stroke-width='2.4'/>"); t(D,m,y,s,18)
group(56,520,1658,'ENGINE THRUST CONT'); group(190,520,1868-6,'DESCENT HE'); group(560,1130,1882,'PRPLNT / PRESS')
group(4440,5064,506,'PRPLNT / ENVIRONMENT')
# knobs
for x,y,ang,ti,ls_ in K:
    t(D,x,y+92,ti,15.5)
    for a,s in ls_:
        a=math.radians(a); ln(D,x+64*math.sin(a),y-64*math.cos(a),x+74*math.sin(a),y-74*math.cos(a),3); t(D,x+108*math.sin(a),y-86*math.cos(a),s,13,ls=0)
# abort
x,y,w,h=ABORT; hazard(x,y,w,h,16,'a'); 
t(D,x+92,y+h/2,'ABORT',23,c='#f3f3ee')
LIT.append(f"<circle cx='{x+92}' cy='{y+h/2}' r='47' fill='#e0200c'/>"); t(LIT,x+92,y+h/2,'ABORT',23,c='#ffffff')
rc(LIT,x+184,y+28,h+4,h-56,'#d02a10'); t(LIT,x+184+(h+4)/2,y+h/2,'ABORT\nSTAGE',27,c='#ffffff')
rc(D,x+184,y+28,h+4,h-56,'#1f5f93'); t(D,x+184+(h+4)/2,y+h/2,'ABORT\nSTAGE',27,c='#eef4f8')
# caution/warning
t(D,CW[0]+CW[2]*.25,CW[1]-26,'WARNING',21); t(D,CW[0]+CW[2]*.75,CW[1]-26,'CAUTION',21)
for i,(x,y,w,h,s) in enumerate(cw()):
    rc(D,x-w/2,y-h/2,w,h,'#23282b',4)
    lit=None
    rc(LIT,x-w/2,y-h/2,w,h,'#ff3420' if i%4<2 else '#ffa81c',4); t(LIT,x,y,s,17.5,c='#160400',ls=0)
    if lit: rc(E,x-w/2,y-h/2,w,h,lit,4); t(E,x,y,s,17.5,c='#1c1200',ls=0)
    else: t(D,x,y,s,17.5,c='#8d9596',ls=0)
# DSKY
x,y,w,h=DSKY
for (a,b,c,d,s) in legends():
    rc(LIT,a,b,c,d,'#ffb02a' if a>x+100 else '#f4eeda',3); t(LIT,a+c/2,b+d/2,s,16.5,c='#140a00',ls=0)
    rc(D,a,b,c,d,'#cfd2c8' if False else '#5d6460',3); t(D,a+c/2,b+d/2,s,16.5,c='#141616',ls=0)
ex,ey,ew,eh=EL; rc(D,ex,ey,ew,eh,'#070b09',4); G='#7dffb0'
if not NU:
    rc(E,ex+22,ey+16,112,72,'#6fe89d',3); t(E,ex+78,ey+52,'COMP\nACTY',24,c='#08130c')
def cap(x_,y_,s,n):
    rc(E,x_,y_,112,24,'#6fe89d',2); t(E,x_+56,y_+12,s,19,c='#08130c')
    if not NU: seg(E,x_+14,y_+34,50,n,G)
if NU: KEEP,E,(ex,ey)=E,PC,(130,180) # in pieces.png
cap(ex+166,ey+16,'PROG','64'); cap(ex+22,ey+112,'VERB','06'); cap(ex+166,ey+112,'NOUN','64')
for i,s in enumerate(('+16842','-00274','+07500')):
    yy=ey+216+i*64; rc(E,ex+16,yy-8,ew-32,3,'#58c987')
    if not NU: seg(E,ex+24,yy+3,47,s,G)
if NU:
    rc(PC,4,184,112,72,'#6fe89d',3); t(PC,60,220,'COMP\nACTY',24,c='#08130c'); E=KEEP
    for i,ch in enumerate('0123456789+-:'): seg(PC,i*78+20,20,64,ch,G)
    for i in range(10): t(PC,i*40+20,138,str(i),48,c='#ffffff',ls=0)
    for d in ('M428 126l24 -8v16z','M502 126l-24 -8v16z','M528 130l30 -11v22z'): PC.append(f"<path d='{d}' fill='#f08a24'/>")
for a,b,s in keys(): t(D,a,b,s,{1:40}.get(len(s),21),c='#f1f3ee',ls=0)
# lamp rack
t(D,LCX,58-12,'MISSION SELECT',22,ls=2)
sys.path.insert(0,'.')
import lampart
for i in range(5):
    E.append(lampart.case(i,False,LCX-LW/2,LAMP_Y[i]-LH/2,LW/134))
DEF="""<defs><filter id='gl' x='-30%' y='-60%' width='160%' height='220%'><feGaussianBlur stdDeviation='7'/></filter>
<pattern id='hz' width='34' height='34' patternUnits='userSpaceOnUse' patternTransform='rotate(45)'><rect width='34' height='34' fill='#e3b019'/><rect width='17' height='34' fill='#15161a'/></pattern></defs>"""
def page(L,x=0,y=0,w=W,h=H,extra=''): return f"<!doctype html><meta charset='utf-8'><body style='margin:0;background:transparent'><svg xmlns='http://www.w3.org/2000/svg' width='{w}' height='{h}' viewBox='{x} {y} {w} {h}'>{DEF}{extra}{''.join(L)}</svg>"
if NU:
    for n,L in (('decal_nu',D),('emit_nu',E),('emit_lit',LIT)): open(n+'.html','w').write(page(L))
    open('pieces.html','w').write(page(PC,0,0,1024,1300)); sys.exit()
open('decal.html','w').write(page(D)); open('emit.html','w').write(page(E))
P=60
for i in range(5):
    w,h=LW+2*P,LH+2*P
    s=[f"<filter id='halo' x='-40%' y='-40%' width='180%' height='180%'><feGaussianBlur stdDeviation='20'/></filter><rect x='{P-2}' y='{P-2}' width='{LW+4}' height='{LH+4}' rx='26' fill='none' stroke='#ff2a30' stroke-width='22' opacity='.5' filter='url(#halo)'/>",lampart.case(i,True,P,P,LW/134)]
    open(f'lamp{i}.html','w').write(page(s,0,0,w,h))
# the ball of the attitude indicator, equirectangular
B=[]; bw,bh=2048,1024
rc(B,0,0,bw,bh/2,'#d8d9d0'); rc(B,0,bh/2,bw,bh/2,'#1a1d1f')
rc(B,0,0,bw,70,'#b3261e'); rc(B,0,bh-70,bw,70,'#b3261e')
for i in range(36):
    X=i*bw/36; ln(B,X,70,X,bh/2,2.6 if i%3 else 5,'#26292b'); ln(B,X,bh/2,X,bh-70,2.6 if i%3 else 5,'#d5d8d2')
for j in range(-8,9):
    Y=bh/2-j*bh/18
    if j: ln(B,0,Y,bw,Y,2.6 if j%3 else 5,'#26292b' if j>0 else '#d5d8d2')
    for i in range(12):
        if j%3==0 and j: t(B,i*bw/12+bw/36*.5,Y-15,str((j*10)%360),26,c='#26292b' if j>0 else '#d5d8d2')
for i in range(12): t(B,i*bw/12+30,bh/2-20,str(i*3),28,c='#26292b')
ln(B,0,bh/2,bw,bh/2,7,'#e08022')
open('ball.html','w').write(page(B,0,0,bw,bh))
