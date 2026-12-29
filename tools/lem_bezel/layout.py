"""Everything's place, in pixels of the 5120x2160 picture."""
import math
W,H=5120,2160
GAME=(1260,105,2600,1950)
FRAME=(1180,24,2760,2112)
LAMPS=(3962,24,428,2112)          # the rack of mission lamps
LCX=3962+214; LW,LH=372,350; LP=404
LAMP_Y=[1080+(i-2)*LP for i in range(5)]
WIN=[(120,118),(1050,80),(985,742)]  # the commander's window (clear part)
P0=(24,24,1138,806)               # window panel
P1=(24,848,1138,1288)             # panel 1
R0=(4408,24,688,424)              # caution and warning
R1=(4408,466,688,836)            # panel 2
R2=(4408,1320,688,816)            # DSKY
PLATES=[P0,P1,R0,R1,R2]
# FDAI: centre, half width of the octagonal housing
FDAI=[(292,1408,222),(4656,1060,206)]
XPTR=[(170,1010,96)]
# vertical meters: x,y,w,h (outer), title, left label, right label, scale, (a,b) 0..1
M=[(700,902,130,230,'THRUST','CMD','ENG',('10','8','6','4','2','0'),(.62,.60)),
   (842,902,130,230,'TEMP','F','OX',('100','80','60','40','20'),(.55,.52)),
   (984,902,130,230,'PRESS','F','OX',('300','200','100','0'),(.66,.70)),
   (4440,566,136,246,'QUANTITY','OX','FUEL',('95','80','60','40','20','0'),(.34,.33)),
   (4588,566,136,246,'RCS QTY','A','B',('100','80','60','40','20','0'),(.78,.74)),
   (4780,566,136,246,'GLYCOL','T','P',('80','60','40','20','0'),(.45,.6)),
   (4928,566,136,246,'O2 QTY','DES','ASC',('100','80','60','40','20','0'),(.7,.97)),
   (560,1200,212,424,'ALT / ALT RATE','ALT','ALT RATE',None,(.5,.5)),
   (806,1200,112,424,'T/W','','',('6','5','4','3','2','1','0'),(.3,None))]
# toggles: x,y,dir (+1 up),title,top,bottom
T=[(996,1270,1,'GUID CONT','PGNS','AGS'),(996,1440,1,'MODE SEL','LDG RADAR','PGNS'),(996,1610,-1,'RNG/ALT','RNG/RNG RT','ALT/ALT RT'),
   (1096,1270,1,'RATE SCALE','25/SEC','5/SEC'),(1096,1440,1,'ATT MON','PGNS','AGS'),(1096,1610,1,'SHFT/TR','+/- 50','+/- 5'),
   (110,1770,1,'THR CONT','AUTO','MAN'),(230,1770,1,'MAN THROT','CDR','SE'),(350,1770,1,'ATT/TRANSL','4 JETS','2 JETS'),(470,1770,1,'BAL CPL','ON','OFF'),
   (110,1980,-1,'ENG ARM','ASC','DES'),(230,1980,1,'PRPLT TEMP','DES 1','DES 2'),(350,1980,-1,'HE REG 1','OPEN','CLOSE'),(470,1980,1,'HE REG 2','OPEN','CLOSE'),
   (390,1058,1,'X-POINTER','HI MULT','LO MULT'),
   (4948,966,1,'ATT MON','PGNS','AGS'),(5044,966,-1,'RATE/ERR','LDG RDR','CMPTR'),
   (4948,1150,1,'ASC FEED','OPEN','CLOSE'),(5044,1150,1,'X-FEED','OPEN','CLOSE'),
   ]
# rotary selectors: x,y,angle (deg, 0 up, clockwise),title,labels(angle,text)
K=[(660,1992,40,'PRPLNT QTY MON',((-60,'OFF'),(0,'DES 1'),(40,'DES 2'),(85,'ASC'))),
   (930,1992,-30,'TEMP/PRESS MON',((-70,'ASC'),(-30,'DES 1'),(20,'DES 2'),(70,'SUPCRIT')))]
ABORT=(700,1700,370,150)
CONTACT=(390,902)                  # the blue contact light
TIMERS=[(462,930,214,70,'MISSION TIMER','102:45'),(462,1050,214,70,'EVENT TIMER','12:32')]
BREAK=[(508,5,('AC BUS A','AC BUS B','LDG RDR','ATT IND','GASTA')),(620,7,('MSN TMR','X-PTR','ALT','RCS A','RCS B','QUAD 1','QUAD 2')),(732,8,('ENG ARM','DECA','ABORT','ATCA','AEA','ASA','LGC','DSKY'))]
BX0,BDX=82,88
CW=(4440,86,620,300,4,6)
DSKY=(4440,1352,624,752)
KEYS=[['VERB','NOUN'],['+','-','0'],['7','4','1'],['8','5','2'],['9','6','3'],['CLR','PRO','KEY\nREL'],['ENTR','RSET']]
KS=78;KP=86
def keys():
    x0=DSKY[0]+DSKY[2]/2-3*KP; y0=DSKY[1]+534
    for i,c in enumerate(KEYS):
        off=KP/2 if len(c)==2 else 0
        for j,t in enumerate(c): yield x0+i*KP,y0+off+j*KP,t
def cw():
    x,y,w,h,c,r=CW
    t=['ASC PRESS','ASC QTY','CWEA','CABIN','DES REG','DES QTY','ENG GMBL','WATER QTY','ALT','CES AC','CES DC','AGS','LGC','ISS','RCS TCA','RCS A REG','INVERTER','BATTERY','RNDZ RDR','LDG RDR','HEATER','SUIT/FAN','O2 QTY','GLYCOL']
    k=0
    for j in range(r):
        for i in range(c):
            yield x+(i+.5)*w/c,y+(j+.5)*h/r,w/c-8,h/r-7,t[k]; k+=1
def legends():
    x,y=DSKY[0]+36,DSKY[1]+44
    for i,c in enumerate((['UPLINK\nACTY','NO ATT','STBY','KEY REL','OPR ERR','PRIO\nDISP','NO DAP'],['TEMP','GIMBAL\nLOCK','PROG','RESTART','TRACKER','ALT','VEL'])):
        for j,t in enumerate(c): yield x+i*116,y+j*58,110,52,t
EL=(DSKY[0]+290,DSKY[1]+44,300,400)
SCREWS=[]
for (x,y,w,h) in PLATES:
    n=max(1,round(w/380)); m=max(1,round(h/420))
    for i in range(n+1):
        for yy in (y+22,y+h-22): SCREWS.append((x+22+i*(w-44)/n,yy))
    for j in range(1,m):
        for xx in (x+22,x+w-22): SCREWS.append((xx,y+22+j*(h-44)/m))
x,y,w,h=FRAME
for i in range(7):
    for yy in (y+26,y+h-26): SCREWS.append((x+36+i*(w-72)/6,yy))
for j in range(1,6):
    for xx in (x+26,x+w-26): SCREWS.append((xx,y+26+j*(h-52)/6))
# No fastener over a label or a control.
_no=[(200,20,960,60),(160,850,1000,900),(200,2090,1000,2136),(1120,1150,1170,1800),(4600,470,4900,500),(5060,600,5100,1250),(4440,1322,5060,1350),(5060,1400,5100,2050),(4400,1400,4436,2050)]
SCREWS=[(a,b) for a,b in SCREWS if not any(p<=a<=r and q<=b<=t for p,q,r,t in _no)]
# The living bezel (living.py): the parts of the picture drawn again without
# what moves, x0,y0,x1,y1, side by side in one picture.
BARE=[(30,24,1130,1870),(4420,50,5090,1850)]
def grow(k):
    """The window's triangle, each side moved outwards by k."""
    cx=sum(p[0] for p in WIN)/3; cy=sum(p[1] for p in WIN)/3
    n=[];L=[]
    for i in range(3):
        a,b=WIN[i],WIN[(i+1)%3]; dx,dy=b[0]-a[0],b[1]-a[1]; l=math.hypot(dx,dy); nx,ny=dy/l,-dx/l
        if (a[0]-cx)*nx+(a[1]-cy)*ny<0: nx,ny=-nx,-ny
        L.append((nx,ny,nx*a[0]+ny*a[1]+k))
    for i in range(3):
        (a,b,c),(d,e,f)=L[i-1],L[i]; q=a*e-b*d; n.append(((c*e-b*f)/q,(a*f-c*d)/q))
    return n
def rpoly(pts,r,n=14):
    """A polygon with rounded corners."""
    o=[]; k=len(pts)
    for i in range(k):
        a,b,c=pts[i-1],pts[i],pts[(i+1)%k]
        u=[a[0]-b[0],a[1]-b[1]]; v=[c[0]-b[0],c[1]-b[1]]; lu,lv=math.hypot(*u),math.hypot(*v); u=[q/lu for q in u]; v=[q/lv for q in v]
        th=math.acos(u[0]*v[0]+u[1]*v[1]); d=min(r/math.tan(th/2),.45*min(lu,lv)); rr=d*math.tan(th/2)
        bi=[u[0]+v[0],u[1]+v[1]]; lb=math.hypot(*bi); C=[b[q]+bi[q]/lb*rr/math.sin(th/2) for q in(0,1)]
        a0=math.atan2(b[1]+u[1]*d-C[1],b[0]+u[0]*d-C[0]); a1=math.atan2(b[1]+v[1]*d-C[1],b[0]+v[0]*d-C[0]); da=(a1-a0+math.pi)%(2*math.pi)-math.pi
        o+=[(C[0]+rr*math.cos(a0+da*j/n),C[1]+rr*math.sin(a0+da*j/n)) for j in range(n+1)]
    return o
