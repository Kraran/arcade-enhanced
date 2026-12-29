"""The panel in 3D, rendered by Blender (pip install bpy).
Options: scale=1 spp=64 crop=x0,y0,x1,y1 out=file light=1
mode=bare  without what moves (living.py): needles, tapes, digits, the balls' drawing
mode=lit   only what lights up on the panel, all at once
mode=wires only the wires in front of the balls, on nothing
mode=left, right, below, above: only a low light from there (left: for the right half)"""
import bpy, math, random, sys, os
HERE=os.getcwd()
from layout import *
random.seed(4)
arg=lambda k,d: next((a.split('=')[1] for a in sys.argv if a.startswith(k+'=')),d)
SC=float(arg('scale','1')); SPP=int(arg('spp','64')); CROP=arg('crop',''); OUT=arg('out',HERE+'/render.png'); MODE=arg('mode','')
bpy.ops.wm.read_factory_settings(use_empty=True)
s=bpy.context.scene; U=.01
P=lambda x,y,z=0:((x-W/2)*U,(H/2-y)*U,z*U)
def img(n,cs='sRGB'):
    i=bpy.data.images.load(f'{HERE}/{n}.png'); i.colorspace_settings.name=cs; return i
SUN={'left':(1,0),'right':(-1,0),'below':(0,1),'above':(0,-1)}.get(MODE); LIT=MODE=='lit'
DEC,EMI,BALL=img('decal_nu' if MODE else 'decal'),img({'':'emit','lit':'emit_lit'}.get(MODE,'emit_nu')),img('ball')
def mat(name,col,rough=.5,metal=0,decal=False,emit=False,bump=0,coat=0,wear=0):
    m=bpy.data.materials.new(name); m.use_nodes=True; n=m.node_tree; b=n.nodes['Principled BSDF']; N=n.nodes.new; L=n.links.new
    b.inputs['Roughness'].default_value=rough; b.inputs['Metallic'].default_value=metal; b.inputs['Coat Weight'].default_value=coat; b.inputs['Coat Roughness'].default_value=.08
    c=N('ShaderNodeRGB'); c.outputs[0].default_value=(*col,1); out=c.outputs[0]
    geo=N('ShaderNodeNewGeometry')
    if wear:
        no=N('ShaderNodeTexNoise'); no.inputs['Scale'].default_value=.35; no.inputs['Detail'].default_value=9; no.inputs['Roughness'].default_value=.62; L(geo.outputs['Position'],no.inputs['Vector'])
        mr=N('ShaderNodeMapRange'); mr.inputs[1].default_value=.3; mr.inputs[2].default_value=.7; mr.inputs[3].default_value=1-wear; mr.inputs[4].default_value=1+wear; L(no.outputs[0],mr.inputs[0])
        mx=N('ShaderNodeVectorMath'); mx.operation='SCALE'; L(out,mx.inputs[0]); L(mr.outputs[0],mx.inputs['Scale']); out=mx.outputs[0]
    if decal or emit:
        mp=N('ShaderNodeMapping'); mp.inputs['Location'].default_value=(.5,.5,0); mp.inputs['Scale'].default_value=(1/(W*U),1/(H*U),0); L(geo.outputs['Position'],mp.inputs[0])
    if decal:
        t=N('ShaderNodeTexImage'); t.image=DEC; t.extension='CLIP'; L(mp.outputs[0],t.inputs[0])
        mx=N('ShaderNodeMix'); mx.data_type='RGBA'; L(t.outputs[1],mx.inputs[0]); L(out,mx.inputs[6]); L(t.outputs[0],mx.inputs[7]); out=mx.outputs[2]
    if emit:
        t=N('ShaderNodeTexImage'); t.image=EMI; t.extension='CLIP'; L(mp.outputs[0],t.inputs[0])
        mm=N('ShaderNodeVectorMath'); mm.operation='SCALE'; L(t.outputs[0],mm.inputs[0]); L(t.outputs[1],mm.inputs['Scale']); L(mm.outputs[0],b.inputs['Emission Color']); b.inputs['Emission Strength'].default_value=0 if SUN else emit
    L(out,b.inputs['Base Color'])
    if bump:
        no=N('ShaderNodeTexNoise'); no.inputs['Scale'].default_value=9; no.inputs['Detail'].default_value=3; L(geo.outputs['Position'],no.inputs['Vector'])
        bu=N('ShaderNodeBump'); bu.inputs['Strength'].default_value=bump; bu.inputs['Distance'].default_value=.02; L(no.outputs[0],bu.inputs['Height']); L(bu.outputs[0],b.inputs['Normal'])
    return m
PAINT=mat('paint',(.14,.18,.207),.5,decal=True,bump=.35,wear=.10)
FRAMEM=mat('frame',(.040,.047,.053),.45,decal=True,bump=.35,wear=.12)
DARK=mat('dark',(.018,.020,.022),.38,decal=True,bump=.15)
FACE=mat('face',(.012,.013,.014),.45,decal=True,emit=1.0)
GLASSF=mat('pane',(.0,.0,.0),.3,emit=1.0,coat=.25)
LAMPF=mat('lampface',(.004,.004,.004),.5,emit=1.0); LAMPF.node_tree.nodes['Principled BSDF'].inputs['Specular IOR Level'].default_value=.12; FACE.node_tree.nodes['Principled BSDF'].inputs['Specular IOR Level'].default_value=.25
KEY=mat('key',(.06,.068,.075),.42,decal=True,bump=.1)
BLACK=mat('black',(.012,.012,.013),.32)
STEEL=mat('steel',(.62,.62,.60),.26,1); SCREW=mat('screw',(.30,.32,.33),.36,1)
KNOB=mat('knob',(.045,.052,.058),.4); WHITE=mat('white',(.75,.75,.72),.5); BLUE=mat('blue',(.015,.07,.33),.12,coat=1); RED=mat('red',(.30,.012,.01),.2,coat=1)
if LIT: q=BLUE.node_tree.nodes['Principled BSDF']; q.inputs['Emission Color'].default_value=(.10,.38,1,1); q.inputs['Emission Strength'].default_value=2.2
def add(o,m): s.collection.objects.link(o); o.data.materials.append(m); return o
def rrect(x,y,w,h,r,n=10):
    r=max(.1,min(r,w/2,h/2)); p=[]
    for cx,cy,a in((x+w-r,y+r,-90),(x+w-r,y+h-r,0),(x+r,y+h-r,90),(x+r,y+r,180)):
        for i in range(n+1): q=math.radians(a+90*i/n); p.append((cx+r*math.cos(q),cy+r*math.sin(q)))
    return p
def ngon(cx,cy,r,n,rot=0): return [(cx+r*math.cos(rot+2*math.pi*i/n),cy+r*math.sin(rot+2*math.pi*i/n)) for i in range(n)]
def plate(outs,z0,z1,m,bev=3,seg=3):
    """A filled shape (first outline) with holes (the others), between two heights."""
    c=bpy.data.curves.new('p','CURVE'); c.dimensions='2D'; c.fill_mode='BOTH'; c.extrude=max(0,(z1-z0)/2-bev)*U; c.bevel_depth=bev*U; c.bevel_resolution=seg; c.offset=-bev*U
    for o in outs:
        sp=c.splines.new('POLY'); sp.points.add(len(o)-1); sp.use_cyclic_u=True
        for q,(x,y) in zip(sp.points,o): X,Y,_=P(x,y); q.co=(X,Y,0,1)
    ob=add(bpy.data.objects.new('p',c),m); ob.location=(0,0,(z0+z1)/2*U); return ob
def rot(x,y,prof,m,z=0,seg=48,tilt=0,az=0,smooth=True):
    """A turned part: profile [(radius,height)], tilted by degrees towards azimuth."""
    me=bpy.data.meshes.new('r'); v=[];f=[]
    for r,h in prof:
        for i in range(seg): a=2*math.pi*i/seg; v.append((r*U*math.cos(a),r*U*math.sin(a),h*U))
    for j in range(len(prof)-1):
        for i in range(seg): k=(i+1)%seg; f.append((j*seg+i,j*seg+k,(j+1)*seg+k,(j+1)*seg+i))
    f.append(tuple(range((len(prof)-1)*seg,len(prof)*seg)))
    me.from_pydata(v,[],f); me.update()
    o=add(bpy.data.objects.new('r',me),m); o.location=P(x,y,z); o.rotation_euler=(math.radians(-tilt),0,math.radians(az))
    if smooth:
        me.polygons.foreach_set('use_smooth',[True]*len(me.polygons)); me.set_sharp_from_angle(angle=math.radians(35))
    return o
def tube(pts,r,m,cyc=False):
    c=bpy.data.curves.new('t','CURVE'); c.dimensions='3D'; c.bevel_depth=r*U; c.bevel_resolution=4; c.use_fill_caps=True
    sp=c.splines.new('POLY'); sp.points.add(len(pts)-1); sp.use_cyclic_u=cyc; 
    for q,p in zip(sp.points,pts): q.co=(*P(*p),1)
    sp.use_smooth=True
    return add(bpy.data.objects.new('t',c),m)
# ---- the back wall
plate([rrect(-50,-50,W+100,H+100,1)],-190,-170,BLACK,1)
Z=0; TH=34     # face of the panels, thickness
def holes_in(p):
    x,y,w,h=p; o=[]
    for a in M:
        if x<a[0]<x+w and y<a[1]<y+h: o.append(rrect(a[0]+4,a[1]+4,a[2]-8,a[3]-8,8))
    for cx,cy,r in FDAI:
        if x<cx<x+w and y<cy<y+h: o.append(ngon(cx,cy,r*.9,64))
    for cx,cy,r in XPTR:
        if x<cx<x+w and y<cy<y+h: o.append(rrect(cx-r+2,cy-r+2,2*r-4,2*r-4,8))
    for a in TIMERS:
        if x<a[0]<x+w and y<a[1]<y+h: o.append(rrect(*a[:4],8))
    return o
for p in PLATES:
    h=holes_in(p)
    if p is P0: h.append(rpoly(WIN,46))
    if p is R2: h.append(rrect(EL[0]+4,EL[1]+4,EL[2]-8,EL[3]-8,8))
    plate([rrect(*p,16)]+h,-TH,Z,PAINT,5)
# window: a thick raised frame, its rubber seal, then the pane far behind
WF=mat('wframe',(.17,.20,.215),.42,bump=.3,wear=.08)
plate([rpoly(grow(46),84),rpoly(grow(4),50)],-6,26,WF,9,5)
plate([rpoly(grow(10),54),rpoly(grow(-9),40)],-60,8,BLACK,5,4)
q=[grow(46),grow(4)]
o=rpoly(grow(25),66,4); per=[0]
for i in range(len(o)): per.append(per[-1]+math.dist(o[i],o[(i+1)%len(o)]))
NB=34
for k in range(NB):
    d=per[-1]*k/NB
    for i in range(len(o)):
        if per[i]<=d<per[i+1]: u=(d-per[i])/(per[i+1]-per[i]); a,b=o[i],o[(i+1)%len(o)]; rot(a[0]+(b[0]-a[0])*u,a[1]+(b[1]-a[1])*u,[(9,0),(9,3),(6,6),(0.1,6.5)],SCREW,26,20)
plate([rpoly(grow(30),60)],-74,-70,GLASSF,1)
# game: deep dark frame, stepped lip
x,y,w,h=FRAME; gx,gy,gw,gh=GAME
plate([rrect(x,y,w,h,22),rrect(gx-34,gy-34,gw+68,gh+68,74)],-TH,10,FRAMEM,7,4)
plate([rrect(gx-46,gy-46,gw+92,gh+92,80),rrect(gx-10,gy-10,gw+20,gh+20,52)],-60,2,BLACK,10,5)
plate([rrect(gx-26,gy-26,gw+52,gh+52,60),rrect(gx,gy,gw,gh,44)],-90,-26,DARK,7,4)
# ---- mission lamps: a rack of five deep cases
x,y,w,h=LAMPS
lh=[rrect(LCX-LW/2-7,ly-LH/2-7,LW+14,LH+14,28) for ly in LAMP_Y]
plate([rrect(x,y,w,h,20)]+lh,-TH,12,FRAMEM,6,4)
for ly in LAMP_Y:
    plate([rrect(LCX-LW/2-17,ly-LH/2-17,LW+34,LH+34,34),rrect(LCX-LW/2-1,ly-LH/2-1,LW+2,LH+2,23)],-20,20,SCREW,6,4)
    plate([rrect(LCX-LW/2-6,ly-LH/2-6,LW+12,LH+12,20)],-14,-8,LAMPF,1)
for i in range(6):
    yy=1080+(i-2.5)*LP
    if 0<i<5:
        for xx in (x+24,x+w-24): SCREWS.append((xx,yy))
for xx in (x+24,x+w-24):
    for yy in (y+24,y+h-24): SCREWS.append((xx,yy))
# ---- fasteners
for (a,b) in SCREWS:
    z=10 if FRAME[0]<a<FRAME[0]+FRAME[2] else 12 if LAMPS[0]<a<LAMPS[0]+LAMPS[2] else 0
    rot(a,b,[(15,0),(15,1.5),(13,3)],BLACK,z,32); rot(a,b,[(12,2),(12,5),(10,7),(.1,7.6)],SCREW,z,32)
    o=plate([rrect(-9.5,-1.6,19,3.2,1)],0,1,BLACK,.2,1); o.location=P(a,b,z+7.4); 
    for sp in o.data.splines:
        for q in sp.points: q.co.x+=W/2*U; q.co.y-=H/2*U
    o.rotation_euler=(0,0,random.random()*3.1)
# ---- meters, timers, pointers: black bezels around sunken faces
def bezel(x,y,w,h,b=11,z=12,r=12,dep=-13,face=FACE):
    plate([rrect(x-b,y-b,w+2*b,h+2*b,r+b),rrect(x+2,y+2,w-4,h-4,r)],-10,z,DARK,5,4)
    plate([rrect(x-2,y-2,w+4,h+4,6)],dep-4,dep,face,1)
for a in M: bezel(*a[:4])
for a in TIMERS: bezel(*a[:4],b=9,z=12,dep=-14)
for cx,cy,r in XPTR: bezel(cx-r,cy-r,2*r,2*r,b=13,dep=-18)
# ---- attitude indicators
bm=bpy.data.materials.new('ball'); bm.use_nodes=True; nt=bm.node_tree; b=nt.nodes['Principled BSDF']; ti=nt.nodes.new('ShaderNodeTexImage'); ti.image=BALL; (b.inputs['Base Color'].__setattr__('default_value',(.95,.95,.95,1)) if MODE else nt.links.new(ti.outputs[0],b.inputs['Base Color'])); b.inputs['Roughness'].default_value=.4; b.inputs['Coat Weight'].default_value=.6; b.inputs['Coat Roughness'].default_value=.05
ORG=mat('orange',(.85,.30,.02),.4); WIRES=[]
for k,(cx,cy,r) in enumerate(FDAI):
    R=r/math.cos(math.pi/8)
    plate([ngon(cx,cy,R*1.03,8,math.pi/8),ngon(cx,cy,r*.985,72)],-10,14,DARK,8,5)
    br=r*.66
    plate([ngon(cx,cy,r,72),ngon(cx,cy,br+4,72)],-12,-8,FACE,1)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=128,ring_count=64,radius=br*U,location=P(cx,cy,-br*.62)); o=bpy.context.object; o.data.materials.append(bm); bpy.ops.object.shade_smooth()
    # equator across the face, pitched and rolled a little
    o.rotation_mode='XYZ'; o.rotation_euler=(math.radians([14,-9][k]),math.radians(0),0)
    from mathutils import Matrix
    o.rotation_euler=(Matrix.Rotation(math.radians([-13,9][k]),3,'Z')@Matrix.Rotation(math.radians([-90+13,-90-9][k]),3,'X')@Matrix.Rotation(math.radians(20+k*30),3,'Z')).to_euler()
    zt=br*.44
    for pts in ([(cx-14,cy-br*.96,zt*.2),(cx-14,cy,zt),(cx-14,cy+br*.96,zt*.2)],[(cx-br*.96,cy+18,zt*.2),(cx,cy+18,zt),(cx+br*.96,cy+18,zt*.2)]):
        a,m_,c=pts; WIRES.append(tube([tuple(a[j]*(1-u)**2+2*u*(1-u)*(2*m_[j]-(a[j]+c[j])/2)+c[j]*u*u for j in range(3)) for u in [i/16 for i in range(17)]],2.4,ORG))
    # fixed aircraft mark
    WIRES.append(tube([(cx-58,cy,zt+8),(cx-20,cy,zt+8),(cx,cy+18,zt+8),(cx+20,cy,zt+8),(cx+58,cy,zt+8)],2.8,STEEL))
# ---- toggles
def toggle(x,y,d):
    rot(x,y,[(25,0),(25,3),(22,5)],SCREW,0,40); rot(x,y,[(20,0),(20,9),(18,11)],STEEL,3,6,smooth=False); rot(x,y,[(14,0),(14,18),(12,20)],STEEL,6,32)
    rot(x,y,[(5.5,0),(6.5,28),(9.5,58),(10.5,66),(9,72),(5,75),(.1,76)],STEEL,18,28,tilt=30*d,az=0)
def guard(x,y):
    for dx in (-37,37): tube([(x+dx,y+40*math.cos(a),4+52*math.sin(a)) for a in [math.pi*i/14 for i in range(15)]],4,STEEL)
for x,y,d,*_ in T: toggle(x,y,d); guard(x,y)
# ---- rotary selectors
for x,y,ang,*_ in K:
    rot(x,y,[(56,0),(56,5),(52,8)],BLACK,0,56); rot(x,y,[(44,0),(44,22),(40,27),(.1,28)],KNOB,6,56)
    o=plate([rrect(W/2-17,H/2-60,34,120,14)],0,30,KNOB,6,4); o.location=P(x,y,44); o.rotation_euler=(0,0,-math.radians(ang))
    o=plate([rrect(W/2-2.5,H/2-55,5,40,2)],0,1.4,WHITE,.3,1); o.location=P(x,y,60); o.rotation_euler=(0,0,-math.radians(ang))
# ---- circuit breakers
for y,n,_ in BREAK:
    for i in range(n):
        x=BX0+i*BDX; rot(x,y,[(25,0),(25,4),(22,7)],SCREW,0,6,smooth=False); rot(x,y,[(17,0),(17,14)],WHITE,5,32); rot(x,y,[(18.5,0),(18.5,24),(15,29),(.1,30)],BLACK,12,36)
# ---- abort buttons, contact light
x,y,w,h=ABORT
plate([ngon(x+92,y+h/2,58,56),ngon(x+92,y+h/2,49,56)],-4,16,SCREW,4,4); plate([ngon(x+92,y+h/2,48,56)],-4,13,mat('abort',(.012,.012,.013),.35,decal=True,coat=.3,emit=LIT and 1.0),5,5)
a=(x+184,y+28,h+4,h-56)
plate([rrect(a[0]-8,a[1]-8,a[2]+16,a[3]+16,14),rrect(a[0],a[1],a[2],a[3],7)],-4,15,SCREW,3,3); plate([rrect(a[0]+1,a[1]+1,a[2]-2,a[3]-2,6)],-4,12,mat('stage',(.01,.09,.27),.3,decal=True,coat=.4,emit=LIT and 1.0),4,4)
def light(x,y,m,r=27): rot(x,y,[(r+8,0),(r+8,8),(r+3,12),(r,12)],SCREW,0,48); rot(x,y,[(r,0),(r,8),(r*.85,16),(r*.5,21),(.1,23)],m,4,48)
light(CONTACT[0],CONTACT[1]+4,BLUE,24)
# ---- caution array: small tiles in a dark tray
x,y,w,h,*_=CW
plate([rrect(x-14,y-14,w+28,h+28,14)],-4,5,BLACK,3)
TILE=mat('tile',(.02,.023,.025),.3,decal=True,coat=.35,emit=LIT and 1.0)
for a,b,c,d,_ in cw(): plate([rrect(a-c/2,b-d/2,c,d,4)],4,11,TILE,2,3)
# ---- DSKY
x,y,w,h=DSKY
DB=mat('dskyb',(.085,.105,.12),.45,decal=True,bump=.3,wear=.08)
xl=[l for l in legends()]
plate([rrect(x,y,w,h,24),rrect(EL[0]+3,EL[1]+3,EL[2]-6,EL[3]-6,8)],-6,22,DB,7,4)
plate([rrect(xl[0][0]-12,xl[0][1]-12,116+110+24,6*58+52+24,10)],20,26,BLACK,3)
LG=mat('leg',(.1,.1,.1),.4,decal=True,emit=LIT and 1.0)
for a,b,c,d,_ in xl: plate([rrect(a,b,c,d,4)],25,30,LG,2,3)
plate([rrect(EL[0]-10,EL[1]-10,EL[2]+20,EL[3]+20,16),rrect(EL[0]+3,EL[1]+3,EL[2]-6,EL[3]-6,8)],18,34,DARK,4,4)
plate([rrect(*EL,4)],2,6,FACE,1)
ks=[k for k in keys()]
plate([rrect(min(k[0] for k in ks)-KS/2-14,min(k[1] for k in ks)-KS/2-14,6*KP+KS+28,2*KP+KS+28,14)],18,25,BLACK,3)
for a,b,_ in ks: plate([rrect(a-KS/2,b-KS/2,KS,KS,9)],24,48,KEY,7,5)
# ---- light and camera
def area(x,y,z,sx,sy,e,c,tx=None,ty=None):
    l=bpy.data.lights.new('a','AREA'); l.shape='RECTANGLE'; l.size=sx*U; l.size_y=sy*U; l.energy=e; l.color=c; o=bpy.data.objects.new('a',l); o.location=P(x,y,z); s.collection.objects.link(o)
    from mathutils import Vector
    d=Vector(P(tx if tx is not None else x,ty if ty is not None else y,0))-o.location; o.rotation_euler=d.to_track_quat('-Z','Y').to_euler()
K_=0 if SUN or LIT else float(arg('light','1'))
area(700,-900,1700,1500,700,5200*K_,(1,.96,.90),900,1000)
area(4400,-900,1700,1500,700,5200*K_,(1,.96,.90),4300,1000)
area(2560,3300,1500,4500,500,1500*K_,(.72,.84,1),2560,1300)
w=bpy.data.worlds.new('w'); s.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.5,.6,.72,1); w.node_tree.nodes['Background'].inputs[1].default_value=.16*K_
if SUN:
    from mathutils import Vector
    l=bpy.data.lights.new('s','SUN'); l.energy=float(arg('light','5')); l.angle=.22; o=bpy.data.objects.new('s',l); s.collection.objects.link(o)
    o.rotation_euler=Vector((SUN[0],SUN[1],-.42)).to_track_quat('-Z','Y').to_euler()
c=bpy.data.cameras.new('c'); c.type='ORTHO'; c.ortho_scale=W*U; c.clip_end=200; o=bpy.data.objects.new('c',c); o.location=(0,0,60); s.collection.objects.link(o); s.camera=o
r=s.render; r.engine='CYCLES'; r.resolution_x=W; r.resolution_y=H; r.resolution_percentage=int(100*SC); s.cycles.samples=SPP; s.cycles.use_adaptive_sampling=True; s.cycles.adaptive_threshold=.02; s.cycles.use_denoising=True; s.cycles.max_bounces=5; s.cycles.diffuse_bounces=2; s.cycles.sample_clamp_indirect=3
s.view_settings.view_transform='Standard'; r.film_transparent=MODE=='wires'; r.filepath=OUT; r.image_settings.color_mode='RGBA' if MODE=='wires' else 'RGB'; s.cycles.pixel_filter_type='BLACKMAN_HARRIS'; s.cycles.filter_width=1.3
if MODE: # the wires' shadow stays on the ball
    for o in s.collection.objects:
        if o.type in ('MESH','CURVE') and (o in WIRES)!=(MODE=='wires'): o.visible_camera=False
if CROP:
    a=[float(v) for v in CROP.split(',')]; r.use_border=True; r.use_crop_to_border=True; r.border_min_x=a[0]/W; r.border_max_x=a[2]/W; r.border_max_y=1-a[1]/H; r.border_min_y=1-a[3]/H
bpy.ops.render.render(write_still=True)
