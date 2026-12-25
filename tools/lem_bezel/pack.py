"""The bezel with its transparent opening, the lit lamps, the .lay view and the PC's zip."""
import sys, zipfile, shutil, pathlib
from PIL import Image, ImageDraw
from layout import *
REPO=str(pathlib.Path(__file__).resolve().parents[2]/'artwork/llander')+'/'
im=Image.open(sys.argv[1]).convert('RGB')
x,y,w,h=GAME; S=4
m=Image.new('L',(200*S,200*S),255); ImageDraw.Draw(m).rounded_rectangle((0,0,400*S,400*S),44*S,fill=0); m=m.resize((200,200),Image.LANCZOS)
a=Image.new('L',(W,H),255); a.paste(0,(x,y,x+w,y+h))
for q,(px,py) in ((m,(x,y)),(m.transpose(0),(x+w-200,y)),(m.transpose(1),(x,y+h-200)),(m.transpose(2+1),(x+w-200,y+h-200))): a.paste(q,(px,py))
im.paste((0,0,0),(x+44,y+44,x+w-44,y+h-44)); im.putalpha(a); im.save(REPO+'llander_bezel_21x9.png')
NM=['instructions','training','cadet','prime','command']
for i,n in enumerate(NM): shutil.copy(f'lamp{i}.png',REPO+f'light_{n}.png')
el='\t<!-- The lunar module\'s instrument panel, 21:9 (tools/lem_bezel): the mission\n\t     lamps stand in their rack, on the right of the game. -->\n\t<element name="bezel_21x9">\n\t\t<image file="llander_bezel_21x9.png" />\n\t</element>\n'
for n in NM: el+=f'\t<element name="light_{n}" defstate="0">\n\t\t<image file="light_{n}.png" state="1" />\n\t</element>\n'
v=f'\n\t<view name="Lunar_Module_21:9">\n\t\t<screen index="0">\n\t\t\t<bounds x="{x}" y="{y}" width="{w}" height="{h}" />\n\t\t</screen>\n\t\t<bezel element="bezel_21x9">\n\t\t\t<bounds x="0" y="0" width="{W}" height="{H}" />\n\t\t</bezel>\n'
for i,n in enumerate(NM): v+=f'\t\t<bezel name="lamp{i}" element="light_{n}">\n\t\t\t<bounds x="{LCX-LW//2-60}" y="{LAMP_Y[i]-LH//2-60}" width="{LW+120}" height="{LH+120}" />\n\t\t</bezel>\n'
v+='\t</view>\n'
def patch(t):
    if 'bezel_21x9' in t: return t
    i=t.index('>',t.index('<mamelayout'))+1; t=t[:i]+'\n'+el+t[i:]
    j=t.index('<view name="Upright_Artwork_Wide">'); k=t.rfind('-->',0,j); c=t.rfind('<!--',0,j)
    p=c if k>0 and t[k+3:j].strip()=='' else j; p=t.rfind('\n',0,p)+1
    return (t[:p]+v.lstrip('\n')+t[p:]).replace('"Upright_Artwork_Wide"','"Upright_Artwork_16:9"')
t=open(REPO+'default.lay').read(); open(REPO+'default.lay','w').write(patch(t))
if len(sys.argv)>3: # the player's own MAME zip, completed: pack.py render.png llander.zip out.zip
    src=zipfile.ZipFile(sys.argv[2]); o=zipfile.ZipFile(sys.argv[3],'w',zipfile.ZIP_DEFLATED)
    for n in src.namelist():
        d=src.read(n); o.writestr(n,patch(d.decode('utf-8','surrogateescape')).encode('utf-8','surrogateescape') if n.endswith('.lay') else d)
    for n in ['llander_bezel_21x9.png']+[f'light_{q}.png' for q in NM]: o.write(REPO+n,n,zipfile.ZIP_STORED)
    o.close()
