"""The Moon seen through the commander's window. With "nu": a wider one, on every side,
for the living bezel (living.py), where the lunar module leans and flies: moon_nu.png."""
import os, sys
import bpy, numpy as np, math
NU='nu' in sys.argv
N,S=(2000,150.0) if NU else (900,60.0)
rng=np.random.default_rng(11)
yy,xx=np.mgrid[0:N,0:N]/N*S
h=np.zeros((N,N))
# fractal by FFT
f=np.fft.fftfreq(N)[:,None]**2+np.fft.fftfreq(N)[None]**2
sp=np.where(f>0,1/np.maximum(f,1e-9)**1.02,0)
n=np.fft.ifft2(np.fft.fft2(rng.normal(size=(N,N)))*sp).real; n/=n.std(); h+=n*0.33
def crater(cx,cy,r,d):
    global h
    x0,x1=max(0,int((cx-2.4*r)/S*N)),min(N,int((cx+2.4*r)/S*N)+1); y0,y1=max(0,int((cy-2.4*r)/S*N)),min(N,int((cy+2.4*r)/S*N)+1)
    if x1<=x0 or y1<=y0:return
    q=np.hypot(xx[y0:y1,x0:x1]-cx,yy[y0:y1,x0:x1]-cy)/r
    p=np.where(q<1,(q**2-1)*1.0+0.28*q**4,0.28*np.exp(-((q-1)/0.32)))
    h[y0:y1,x0:x1]+=p*d*r
for _ in range(31000 if NU else 5000):
    r=min(0.07/(rng.random()**0.6),2.8); crater(rng.random()*S,rng.random()*S,r,rng.uniform(.05,.26))
crater(S/2+3,24,4.2,.30); crater(S/2-8,33,2.2,.3)
bpy.ops.wm.read_factory_settings(use_empty=True)
v=np.stack([xx.ravel()-S/2,yy.ravel(),h.ravel()],1)
i=np.arange(N*N).reshape(N,N); q=np.stack([i[:-1,:-1],i[:-1,1:],i[1:,1:],i[1:,:-1]],-1).reshape(-1,4)
m=bpy.data.meshes.new('m'); m.from_pydata(v.tolist(),[],q.tolist()); m.polygons.foreach_set('use_smooth',[True]*len(q))
o=bpy.data.objects.new('m',m); s=bpy.context.scene; s.collection.objects.link(o)
mt=bpy.data.materials.new('r'); mt.use_nodes=True; b=mt.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=(.33,.315,.29,1); b.inputs['Roughness'].default_value=1; b.inputs['Specular IOR Level'].default_value=0
nt=mt.node_tree; no=nt.nodes.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value=9; no.inputs['Detail'].default_value=10
bu=nt.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value=.5; bu.inputs['Distance'].default_value=.12
nt.links.new(no.outputs[0],bu.inputs['Height']); nt.links.new(bu.outputs[0],b.inputs['Normal']); m.materials.append(mt)
l=bpy.data.lights.new('s','SUN'); l.energy=6.5; l.angle=.009; lo=bpy.data.objects.new('s',l); lo.rotation_euler=(math.radians(-70),0,math.radians(48)); s.collection.objects.link(lo)
w=bpy.data.worlds.new('w'); s.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(0,0,0,1)
c=bpy.data.cameras.new('c'); c.angle=math.radians(62); co=bpy.data.objects.new('c',c); co.location=(0,2,9.5); co.rotation_euler=(math.radians(60),0,0); s.collection.objects.link(co); s.camera=co
s.render.engine='CYCLES'; s.cycles.samples=24; s.cycles.use_denoising=True; s.cycles.max_bounces=2
s.render.resolution_x=1100; s.render.resolution_y=820; s.view_settings.view_transform='Standard'; s.render.filepath=os.getcwd()+('/moon_nu.png' if NU else '/moon.png')
if NU: # the same eye: 1500 of the bezel's units a side, around the window's middle
    s.render.resolution_x=s.render.resolution_y=1200; c.angle=2*math.atan(750/865); c.shift_x=128/1500; c.shift_y=174/1500; co.rotation_euler=(math.radians(66),0,0)
bpy.ops.render.render(write_still=True)
