"""Mini R1 PCB2 R1B. Rebuild artwork and verification files from the original PCB2 production inputs.
Run Python 3.10+ with reportlab, e.g. python build_r1b.py PATH_TO_ORIGINAL_PCB2 EMPTY_OUTPUT_FOLDER
Fail closed on other production inputs. Only the two legend files are modified in the Gerber archive.
"""
import math,re,zipfile,pathlib,collections,sys,hashlib,csv,json,io,os,statistics
from pathlib import Path
if not __debug__: raise RuntimeError("Run without Python -O so all engineering checks execute.")
source=Path(sys.argv[1])
b=source
out=Path(sys.argv[2]).resolve()
out.mkdir(exist_ok=True,parents=True)
if any(out.iterdir()) or out.with_name("MiniR1-PCB2-R1B-JLCPCB.zip").exists(): raise SystemExit("Use an empty directory with no preceding release ZIP beside it.")
def sha(d):return hashlib.sha256(d).hexdigest()
inputs={'JLCPCB_BOM.csv': '5e027d86b1175a6269e969e008f4805033343e37999373d02ceb05de3a4d7a6f', 'JLCPCB_CPL.csv': '201253beecd2a3d678fa4c9fee544a7d2f7b0b783dd9d28de11e726af4aae519', 'JLCPCB_Gerbers_R1.zip': '4d010c4cd0895099e0fa3dd37087c74292e725d72312389c56f8662d27400649'}
for name,key in inputs.items():assert sha((b/name).read_bytes())==key,name
z=zipfile.ZipFile(b/'JLCPCB_Gerbers_R1.zip')
def getkey(key):
 names=[n for n in z.namelist() if key in n]
 assert len(names)==1
 return names[0]
def lines(key):return z.read(getkey(key)).decode().splitlines()
def table(path):return list(csv.reader((b/path).read_text(encoding='utf-8-sig').splitlines()))[1:]
bom={}; cpl={}
for txt,ref,ft,code in table("JLCPCB_BOM.csv"):
 for r in ref.split(','):
  assert r not in bom
  bom[r]=(txt,ft,code)
for r,x,y,side,ang in table("JLCPCB_CPL.csv"):
 assert r not in cpl and side=="Top"
 cpl[r]=(float(x[:-2]),float(y[:-2]),side,int(float(ang)))
def parsecu(key):
 pads=collections.defaultdict(dict);allpads=[]
 apt={};ref=net=''
 for l in lines(key):
  m=re.match(r'%ADD(\d+)(\w+),([\d\.\-X]+)\*',l)
  if m:
   a,t,d=m.groups()
   f=list(map(float,d.split('X')))
   if t=='RoundRect':
    f=[(max(f[1:-1:2])-min(f[1:-1:2]))+2*f[0],(max(f[2:-1:2])-min(f[2:-1:2]))+2*f[0]]
   if len(f)==1:f*=2
   apt[a]=(*f[:2],t)
  if re.fullmatch(r'D\d+\*',l):ap=l[1:-1]
  if l.startswith('%TO.P,'):ref,pad=l[6:-2].split(',')[:2]
  if l.startswith('%TO.N,'):net=l[6:-2]
  if l.startswith('%TD'):ref=net=''
  m=re.match(r'X(-?\d+)Y(-?\d+)D03',l)
  if ref and m:
   x,y=(int(k)/1e6 for k in m.groups())
   pads[ref][pad]=(x,y,net,ap)
   allpads.append((ref,pad,x,y,net,apt[ap]))
 return pads,allpads
pads,top= parsecu("F_Cu");back,bot=parsecu("B_Cu")
assert len(bom)==len(cpl)==len(pads)==126 and set(pads)==set(bom)==set(cpl)
assert set(back)-set(cpl)=={'U2'}
pads['U2']=back['U2']
def mask(key):
 a=[]
 for l in lines(key):
  if l=='G36*':p=[]
  if l=='G37*':
   assert p[0]==p[-1]
   a.append(p)
  m=re.fullmatch(r'X(-?\d+)Y(-?\d+)D0([12])\*',l)
  if m:p.append(complex(int(m[1]),int(m[2]))/1e6)
 return a
masks=[mask('F_Mask'),mask('B_Mask')]
def vectors(lines):
 a=[];d={'10':.15}
 for l in lines:
  if l.startswith('%ADD'):
   m=re.fullmatch(r'%ADD(\d+)C,([\d.]+)\*%',l)
   d[m[1]]=float(m[2])
  elif l.startswith('D'):dia=d[l[1:-1]]
  elif l.startswith(('X','Y')):
   m=re.fullmatch(r'X(-?\d+)Y(-?\d+)D0([12])\*',l)
   q=complex(int(m[1]),int(m[2]))/1000000
   if m[3]=='1':a.append((p,q,dia))
   p=q
 return a
silks=['F_Silkscreen','B_Silkscreen']
old=[vectors(lines(s)) for s in silks]
drills=[]
for key in ('-PTH.drl','-NPTH.drl'):
 dt={}
 for l in lines(key):
  if l.startswith("T") and "C" in l:dt[l.split("C")[0]]=float(l.split("C")[1])
  elif l.startswith("T"):d=dt[l]
  elif l.startswith("X"):
   t=[complex(float(x),float(y)) for x,y in re.findall(r'X([\d.]+)Y([\d.]+)',l)]
   drills.append((t[0],t[-1],d))
def refkey(r):return re.sub(r'\d+','',r),int(re.search(r'\d+',r)[0])
def pt(r,n=1):return complex(*pads[r][str(n)][:2])
def cen(r):return complex(*cpl[r][:2]) if r!='U2' else complex(17.5,16.5)
def xy(p):return p.real,p.imag
def adj(p,i):return 54-p.conjugate() if i else p
def rect(z,w,h):return [z+complex(t*w/2,u*h/2) for t,u in [(-1,-1),(1,-1),(1,1),(-1,1),(-1,-1)]]
def body(r):
 p=cen(r)
 if r=='U2':return rect(complex(12,16.5),24,15)
 if r=='J15':return rect(complex(16,2.6),9.1,7.5)
 if r.startswith('J'):
  pp=[pt(r,n) for n in pads[r]]
  return rect(p,2.54+max(t.real for t in pp)-min(t.real for t in pp),2.54+max(t.imag for t in pp)-min(t.imag for t in pp))
 size={'U1':(7,7),'U3':(3,2.5),'U4':(2,2),'U5':(2,2),'U6':(4.4,6.5),'U7':(2,2),'U8':(2.95,1.65),'U9':(1.65,2.95),'U10':(1.65,2.95),'C28':(3.5,2.8),'C33':(3.5,2.8),'Y1':(2.5,3.2),'Q1':(1.4,3),'D1':(1.4,3),'D2':(4.6,2.85),'D3':(1.8,2.85),'D4':(1.8,2.85),'AE1':(3.2,1.6),'L8':(3,3)}
 if r in size:return rect(p,*size[r])
 t=bom[r][1]
 w,h=(3.9,3) if r.startswith("SW") else (1.6,.8) if r.startswith("D") else (2,1.25) if '0805' in t else (.6,.3) if '0201' in t else (1,.5)
 return rect(p,*((h,w) if cpl[r][3]%180 else (w,h)))
def box(p):
 return min(z.real for z in p),min(z.imag for z in p),max(z.real for z in p),max(z.imag for z in p)
def near(b,q,v):return max(b[0]-q[2],q[0]-b[2],b[1]-q[3],q[1]-b[3])<v
def dist(c,a,b):
 v=b-a
 return abs(c-a-v*min(1,max(0,((c-a)/v).real))) if v else abs(c-a)
def cross(a,b):return a.real*b.imag-a.imag*b.real
def dd(a,b,p,q):
 v,w=b-a,q-p
 if abs(cross(v,w))>1e-13 and cross(v,p-a)*cross(v,q-a)<=0 and cross(w,a-p)*cross(w,b-p)<=0:return 0.
 return min(dist(a,p,q),dist(b,p,q),dist(p,a,b),dist(q,a,b))
def inside(p,poly):
 return sum((a.imag>p.imag)!=(b.imag>p.imag) and (a.real+(b.real-a.real)*(p.imag-a.imag)/(b.imag-a.imag)>p.real) for a,b in zip(poly,poly[1:]))%2
def dst(a,b,poly):
 if inside(a,poly) or inside(b,poly):return 0
 return min(dd(a,b,p,q) for p,q in zip(poly,poly[1:]))


# Coordinates in millimetres, with X right and Y up as in original KiCad production data.
# Bottom lettering uses local reading coordinates, then reflects X into common Gerber space.
additions=[{},{}]
def add(side,tag,ss):
 assert tag not in additions[side]
 def snap(p):return complex(round(p.real,6),round(p.imag,6))
 additions[side][tag]=[(snap(adj(a,side)),snap(adj(b,side)),d) for a,b,d in ss]
def tri(r,x,y,size=.48):
 side=int(r=='U2')
 a=complex(x,y)
 v=pt(r)-a; v/=abs(v)
 b=a-size*v
 w=v*1j*size*.56
 # Rounded, filled arrow. Apex points directly at the indexed pad.
 ss=[(a,b-w+k*.25*w,.16) for k in range(9)]
 add(side,r+' pin1',[(adj(p,side),adj(q,side),d) for p,q,d in ss])
def bar(r,x,y,dx,dy,d=.21):
 z=complex(x,y);u=complex(dx,dy)/2
 add(0,r+' K',[(z-u,z+u,d)])
def plus(r,x,y,size=.76):
 z=complex(x,y);v=size/2
 add(0,r+' plus',[(z-v,z+v,.18),(z-v*1j,z+v*1j,.18)])
# Compact single-stroke lettering. Nominal cap height is 1.00 mm plus round caps.
letters={'0':'10 30 41 47 38 18 07 01 10','1':'06 28 20/00 40','2':'07 18 38 47 46 00 40','3':'08 48 24 34 43 41 30 10 01','4':'30 38 02 42','5':'48 08 04 34 43 41 30 10 01','6':'47 38 18 07 01 10 30 41 43 34 04','7':'08 48 10','8':'10 30 41 43 34 14 03 01 10/14 05 07 18 38 47 45 34','9':'01 10 30 41 47 38 18 07 05 14 44','A':'00 06 28 46 40/03 43','B':'00 08 38 47 45 34 04 34 43 41 30 00','C':'47 38 18 07 01 10 30 41','D':'00 08 28 47 41 20 00','E':'48 08 00 40/04 34','F':'00 08 48/04 34','G':'47 38 18 07 01 10 30 41 44 24','I':'08 48/28 20/00 40','J':'08 48/38 31 20 10 01 02','K':'00 08/48 03/14 40','L':'08 00 40','M':'00 08 24 48 40','N':'00 08 40 48','O':'10 30 41 47 38 18 07 01 10','P':'00 08 38 47 45 34 04','Q':'10 30 41 47 38 18 07 01 10/22 40','R':'00 08 38 47 45 34 04/14 40','S':'47 38 18 07 05 14 34 43 41 30 10 01','T':'08 48/28 20','U':'08 01 10 30 41 48','V':'08 03 20 43 48','W':'08 00 24 40 48','Y':'08 24 48/24 20','X':'08 40/48 00','-':'04 44',' ':'','+':'04 44/26 22'}
def word(t,x,y,rot=0,w=.53,gap=.33,cap=1.0):
 mid=complex(x,y);u=(1j)**(rot//90);ss=[]
 for j,ch in enumerate(t):
  for part in letters[ch].split('/'):
   points=[mid+u*complex((j-(len(t)-1)/2)*(w+gap)+(int(v[0])-2)*w/4,(int(v[1])-4)*.125*cap) for v in part.split()]
   ss.extend((a,b,.15) for a,b in zip(points,points[1:]))
 return ss
def txt(t,x,y,rot=0,side=0,**kw):add(side,'ref '+t,word(t,x,y,rot,**kw))


tri("U1",25.29,21.74,.37)
tri("U2",21.98,8.40,.58)
tri("U3",25.20,12.47,.44)
tri("U4",7.27,28.52,.57)
tri("U5",9.25,8.18,.37)
tri("U6",31.455,9.51,.30)
tri("U7",32.82,19.25,.45)
tri("U8",16.61,13.26,.43)
tri("U9",9.71,10.00,.30)
tri("U10",6.86,13.06,.48)
tri("Q1",25.45,7.75,.42)
tri("Y1",27.83,19.04,.40)
tri("D1",14.94,23.62,.38)
tri("AE1",49.75,26.78,.48)
bar('D2',37.35,23.80,0,.94)
bar('D3',29.9,11.92,1.04,0)
add(0,'D4 K',[(21.46+3.37j,21.655+3.37j,.17),(21.46+3.37j,21.46+4.08j,.17)])
bar('D5',12,23.62,.91,0)
add(0,'D6 K',[(13.33+23.56j,13.19+23.56j,.18),(13.19+23.56j,13.19+24.63j,.18)])
bar('D7',16.28,23.65,.69,0,.17)
plus('C28',40.16,4.71,.71)
plus('C33',40.38,.76,.76)


txt('U4',5.93,27.4)
txt('U5',6.47,5.55)
txt('U1',22.25,23.65)
txt('U3',26.412,13.233,90,cap=1.08)
txt('U6',36,10.85)
txt('U7',34,15.975)
txt('U9',14.35,8.35,90)
txt('U8',15.35,13.75)
txt('U10',6.25,11.495,90)
txt('Q1',25.135,6.735,90,cap=.86)
txt('D1',12.65,22.42,90)
txt('D4',23.96,6.12,90,cap=.86,gap=.56)
txt('D3',33.625,14.3,90)
txt('D2',41.56,26.34)
txt('D5-7',10.76,29.00,w=.49,gap=.312)
txt('AE1',51.6,26.2)
txt('Y1',26.62,17.1,90)
txt('L8',38.475,15.675,90)
txt('L6',8.4,22.125)
txt('L7',37.8,22.345)
txt('J13',3.14,5.54)
txt('J11',31.2,28)
txt('U2',31.775,6.275,0,1)
txt('PCB2 R1B',41.15,28.325,0,1)
txt('J12',16.55,23.575,0,1)
txt('J14',12,25.82,0,1)
txt('J1-J8',5.2,24.45,0,1)
txt('J10',18.475,7.3,0,1)
txt('J9',27.7,7.36,0,1)
txt('J15',37,2,0,1)

add(0,'D3 guide',[(31.10+14.95j,32.70+14.95j,.15)])

txt('C28',42.75,4.7,cap=.86)
txt('C33',42.77,.75,cap=.85)


def check(i):
 mask_boxes=[(box(p),p) for p in masks[i]]
 bodies=[(box(body(r)),body(r),r) for r in (back if i else cpl) if (not i or r=='U2')]
 obstacles=[(box([p,q]),p,q,d/2,'original') for p,q,d in old[i]]+[(box([p,q]),p,q,d/2,'via' if d==.3 else 'drill') for p,q,d in drills]
 minima={}; warnings={}
 def note(tag,what,val,lim):
  if val<lim-1e-6:
   k=(tag,what)
   warnings[k]=round(min(warnings.get(k,100),val),4)
  typ=what.split()[0]
  minima[typ]=min(val,minima.get(typ,1))
 for tag,ss in additions[i].items():
  for p,q,d in ss:
   bb=box([p,q])
   note(tag,'edge',min(bb[0],bb[1],54-bb[2],30-bb[3])-d/2,.25)
   for b,poly in mask_boxes:
    if near(bb,b,.50):note(tag,'mask',dst(p,q,poly)-d/2,.15)
   for b,poly,r in bodies:
    if near(bb,b,.35):note(tag,'body '+r,dst(p,q,poly)-d/2,.04)
   for b,u,v,R,k in obstacles:
    if near(bb,b,.42+R):
     note(tag,k,dd(p,q,u,v)-R-d/2,.03 if k=='via' else .15)
  obstacles.extend((box([p,q]),p,q,d/2,'silk '+tag) for p,q,d in ss)
 print('Side',i,'minimum distances', {k:round(v,4) for k,v in minima.items()},'warnings',warnings)
 return minima,warnings


# Package-coordinate checks. Reconstruct each footprint at library zero, transform by the supplied
# counterclockwise CPL angle and translate. The origin of J15 is the KiCad anchor, not the pad centroid.
def row(n,begin,step):return [begin+step*k for k in range(n)]
def two_sides(n,x,pitch):
 a=row(n,complex(-x,(n-1)*pitch/2),-1j*pitch)
 return a+[-v for v in a]
def ring(n,m,x,y,pitch=.5):
 a=row(n,complex(-x,(n-1)*pitch/2),-1j*pitch)+row(m,complex(-(m-1)*pitch/2,-y),pitch)
 return a+[-v for v in a]
usb={'A1':-3.25,'B12':-3.25,'A4':-2.45,'B9':-2.45,'A5':-1.25,'A6':-.25,'A7':.25,'A8':1.25,'A9':2.45,'B4':2.45,'A12':3.25,'B1':3.25,'B5':1.75,'B6':.75,'B7':-.75,'B8':-1.75}
def pattern(r):
 a=None
 if r=='U1':a=ring(14,14,3.45,3.45,.4)+[0j]
 if r=='U3':a=ring(4,3,1.1625,.9125)
 if r=='U4':a=ring(4,2,.7625,.7625)
 if r=='U5':
  h=ring(3,2,.7625,.7625);a=h[-2:]+h[:-2]
 if r=='U6':a=two_sides(10,2.8625,.65)
 if r=='U7':a=two_sides(4,.95,.5)+[0j]
 if r in ('U8','U9','U10'):a=two_sides(3,1.1375,.95)
 if r in ('Q1','D1'):a=[-.9375+.95j,-.9375-.95j,.9375+0j]
 if r=='Y1':a=[-1.10-.85j,1.10-.85j,1.10+.85j,-1.10+.85j]
 if r=='J15':return {k:complex(v,4.045) for k,v in usb.items()}
 if r=='J14':a=[complex(x,5.08-y*2.54) for y in range(5) for x in [-1.27,1.27]]
 elif r[0]=='J':
  n=4 if r in ('J9','J11','J12') else 3
  a=row(n,1j*(n-1)*1.27,-2.54j)
 if a is None:
  p={'SW1':2.225,'SW2':2.225,'AE1':1.7,'D2':2,'D3':1.65,'D4':1.65,'D5':.7875,'D6':.7875,'D7':.7875,'C28':1.54,'C33':1.54,'L8':1.15}.get(r)
  if p is None:
   pkg=bom[r][1][:6]
   p={'L_0402':.485,'C_0201':.32,'L_0201':.32,'C_0402':.48,'R_0402':.51,'C_0805':.95,'L_0805':1.0625}[pkg]
  a=[-p,p]
 return {str(i+1):v for i,v in enumerate(a)}
def net(r,k):return pads[r][str(k)][2]
err={}
for r,(_,_,_,rot) in cpl.items():
 pred=pattern(r)
 assert set(pred)==set(pads[r])-{'SH'},r
 v=max(abs(cen(r)+p*(1j)**(rot//90)-pt(r,k)) for k,p in pred.items())
 err[r]=v
 assert rot in (0,90,180,270) and v<.000011,(r,v)
assert {(x,y) for r,p,x,y,_,_ in top if r=='J15' and p=='SH'}=={(x,y) for x in (11.68,20.32) for y in (1.2,5.38)}
assert all(any(abs(a-complex(x,4.85))<1e-6 for a,q,d in drills if d!=.30) for x in (13.11,18.89))
for j in range(1,15):
 r='J'+str(j)
 for k in pads[r]:
  assert pt(r,k)==complex(*back[r][k][:2]) and any(abs(a-pt(r,k))<1e-6 and d==1.0 for a,q,d in drills)
# E28 bottom view: mirror board X when looking at the underside. Pad row 1..7 runs right in that view.
u2=row(7,21.31+9j,-1.27)+row(7,13.69+24j,1.27)
assert len(pads['U2'])==14 and all(abs(pt('U2',k)-v)<.000001 for k,v in enumerate(u2,1))
paste={l[6:-2] for l in lines('F_Paste') if l.startswith('%TO.C,')}
assert len(paste)==112 and set(cpl)-paste=={'J'+str(i) for i in range(1,15)} and not paste-set(cpl)
# Electrical landmarks at the orientation-critical pins. A dash below denotes a deliberately open land.
nets={
'U2':'3V3 GND RF_MISO RF_MOSI RF_SCK RF_NSS GND GND RF_RESET RF_BUSY RF_DIO1 - - GND',
'U3':'SENSOR_MISO GND GND IMU_INT 3V3_SENS GND GND 3V3_SENS GND GND GND IMU_CS SENSOR_SCK SENSOR_MOSI',
'U4':'I2C_SCL - 3V3_SENS I2C_SDA MAG_C1 GND - GND 3V3_SENS 3V3_SENS - -',
'U5':'3V3_SENS I2C_SCL GND I2C_SDA GND 3V3_SENS - GND GND 3V3_SENS',
'U6':'SERVO_OE_N PWM1 PWM2 PWM3 PWM4 PWM5 PWM6 PWM7 PWM8 GND SERVO8_BUF SERVO7_BUF SERVO6_BUF SERVO5_BUF SERVO4_BUF SERVO3_BUF SERVO2_BUF SERVO1_BUF SERVO_OE_N 5V_FILTERED',
'U7':'GND VIN_LOGIC VIN_LOGIC GND GND 3V3 BUCK_SW POWER_GOOD GND',
'U8':'USB_DP GND USB_DM USB_DM USB_VBUS USB_DP',
'U9':'USB_CC1 GND USB_CC2 USB_CC2 USB_VBUS USB_CC1',
'U10':'USB_VBUS GND USB_VBUS USB_CT - USB_LIMITED',
'Q1':'SERVO_BASE GND SERVO_OE_N','D1':'GND 3V3 BAT_ADC','Y1':'XTAL_P GND XTAL_N GND',
'D2':'5V_SERVO GND','D3':'VIN_LOGIC 5V_FILTERED','D4':'VIN_LOGIC USB_LIMITED',
'C28':'5V_SERVO GND','C33':'5V_SERVO GND','AE1':'ANT_FEED -','SW1':'BOOT GND','SW2':'EN GND',
'J9':'GND 5V_FILTERED GPS_TX GPS_RX','J10':'GND FC_TX FC_RX','J11':'3V3 SENSOR_SCK SENSOR_MOSI SENSOR_MISO',
'J12':'GND LCD_CS LCD_DC LCD_RESET','J13':'BAT_SENSE_40V GND GND','J14':'5V_SERVO GND '*5}
for j in range(1,9):nets['J'+str(j)]=f'SERVO{j} 5V_SERVO GND'
for j in range(5,8):nets['D'+str(j)]=f'GND LED{j-4}_A'
for r,ns in nets.items():
 assert len(ns.split())==len(pads[r]),r
 for k,sig in enumerate(ns.split(),1):
  assert net(r,k)==sig or (sig=='-' and net(r,k).startswith('unconnected-')),(r,k,sig,net(r,k))
for k,sig in {1:'RF_CHIP',2:'3V3_RF',3:'3V3_RF',4:'EN',5:'BOOT',20:'3V3',25:'USB_DM_MCU',26:'USB_DP_MCU',29:'VDD_SPI',38:'I2C_SDA',39:'I2C_SCL',46:'3V3',53:'XTAL_N',54:'XTAL_P_CHIP',55:'3V3',56:'3V3',57:'GND'}.items():assert net('U1',k)==sig
for k in usb:
 sig={'1':'GND','12':'GND','4':'USB_VBUS','9':'USB_VBUS','5':'USB_CC'+('1' if k[0]=='A' else '2'),'6':'USB_DP','7':'USB_DM','8':None}[k[1:]]
 if sig:assert net('J15',k)==sig
for r in ('U1','U2','U3','U4','U5','U6','U7','U8','U9','U10','D1','Y1','Q1','AE1'):
 ss=additions[int(r=='U2')][r+' pin1']
 apex=ss[0][0];assert min(pads[r],key=lambda k:abs(pt(r,k)-apex))=='1',r
 mid=(ss[0][1]+ss[-1][1])/2
 assert abs(cross(apex-mid,pt(r)-apex))<.00001 and abs(pt(r)-mid)>abs(pt(r)-apex)
for r in ['D2','D3','D4','D5','D6','D7','C28','C33']:
 for a,b,_ in additions[0][r+(' K' if r.startswith('D') else ' plus')]:
  assert all(abs(p-pt(r))<abs(p-pt(r,2)) for p in (a,b)),r
print('All package transformations passed. Maximum top error (mm)',max(err.values()))


audit=out/'Verification';upload=out/'Upload';audit.mkdir(exist_ok=True);upload.mkdir(exist_ok=True)
def csvout(p,head,rows):
 with p.open('w',encoding='utf-8-sig',newline='') as fp:
  writer=csv.writer(fp);writer.writerow(head);writer.writerows(rows)
clearance=[]
for i in range(2):
 mm,fail=check(i)
 assert not fail,fail
 clearance.append(mm)
def legend(i):
 base=z.read(getkey(silks[i]))
 assert base.count(b'M02*')==1 and base.endswith(b'M02*\r\n')
 assert b'%FSLAX46Y46*%' in base and b'%MOMM*%' in base and b'%LPD*%' in base
 radii=sorted(set(d for v in additions[i].values() for p,q,d in v))
 assert min(radii)>=.15
 aps={d:n+10 for n,d in enumerate(radii)}
 assert aps[.15]==10
 more='\r\n'.join(f'%ADD{a}C,{d:.6f}*%' for d,a in aps.items() if a!=10)
 ins=(more+'\r\n').encode('ascii')
 pos=base.index(b'G04 APERTURE END LIST*')
 pre=base[:pos]+ins+base[pos:-6]
 extra=['G04 PCB2 R1B - additional assembly legend in original coordinates*','G01*']
 def xyf(p):return 'X%dY%d'%(round(p.real*1e6),round(p.imag*1e6))
 for tag,strokes in additions[i].items():
  extra.append('G04 '+tag+'*')
  last=None
  for a,q,d in strokes:
   if d!=last:extra.append(f'D{aps[d]}*');last=d
   extra.extend([xyf(a)+'D02*',xyf(q)+'D01*'])
 return pre+('\r\n'.join(extra)+'\r\nM02*\r\n').encode('ascii')
def put(zo,k,v):
 f=zipfile.ZipInfo(k,date_time=(2026,12,25,12,0,0));f.compress_type=zipfile.ZIP_DEFLATED;f.external_attr=0o100644<<16;zo.writestr(f,v)
gout=upload/'MiniR1-PCB2-R1B-Gerbers.zip'
delta={getkey(name):legend(i) for i,name in enumerate(silks)}
with zipfile.ZipFile(gout,'w') as zo:
 for f in z.namelist():put(zo,f,delta.get(f,z.read(f)))
with zipfile.ZipFile(gout) as chk:
 assert chk.testzip() is None and z.namelist()==chk.namelist() and len(chk.namelist())==13
 assert {f for f in z.namelist() if z.read(f)!=chk.read(f)}==set(delta)
 for i,name in enumerate(silks):
  s=chk.read(getkey(name)).decode('ascii').splitlines()
  assert s[-1]=='M02*' and s.count('M02*')==1 and s.count('G04 APERTURE END LIST*')==1
  parsed=vectors(s)
  target=old[i]+[ss for g in additions[i].values() for ss in g]
  assert len(parsed)==len(target)
  for (p,q,d),(a,u,r) in zip(parsed,target):assert max(abs(p-a),abs(q-u),abs(d-r))<1e-8
  print(name,len(old[i]),'old,',len(parsed)-len(old[i]),'new strokes')
 csvout(audit/'Layer-comparison.csv',['File','Change','R1 SHA256','R1B SHA256'],[(k,'LEGEND ONLY' if k in delta else 'IDENTICAL',sha(z.read(k)),sha(chk.read(k))) for k in z.namelist()])
for t in ['BOM','CPL']:
 fn=f'JLCPCB_{t}.csv'
 (upload/f'MiniR1-PCB2-R1B-{t}.csv').write_bytes((source/fn).read_bytes())
 assert sha((upload/f'MiniR1-PCB2-R1B-{t}.csv').read_bytes())==inputs[fn]
def label(p):return '%.5f'%p
def exhibit(p):return [label(p.real),label(p.imag)]
viadata=[]
for i,pcs in enumerate((top,bot)):
 for poly in masks[i]:
  bb=box(poly)
  for a,q,d in drills:
   if d!=.3 or not near(bb,box([a]),.15) or dst(a,a,poly)>=.15-1e-8:continue
   candidates=sorted((abs(a-complex(x,y)),r,k,n) for r,k,x,y,n,ap in pcs if inside(complex(x,y),poly))
   assert candidates
   _,r,k,n=candidates[0]
   viadata.append(['Bottom' if i else 'Top',*exhibit(a),'0.300','Center in opening' if inside(a,poly) else 'Rim overlaps opening',r,k,n])
assert len(viadata)==111
csvout(audit/'Via-review.csv',['Side','Drill X mm','Drill Y mm','Bore mm','Mask intersection','Nearest ref in opening','Nearest pad','Net'],sorted(viadata))
csvout(audit/'Legend-audit.csv',['Side','Addition','Segments','Stroke mm','X min mm','Y min mm','X max mm','Y max mm'],[
 ('Bottom' if i else 'Top',t,len(v),v[0][2],*(round(k,6) for k in box([a for a,b,d in v]+[b for a,b,d in v]))) for i,markers in enumerate(additions) for t,v in markers.items()])


# Order file cross-check. Keep original comments and placements so part matching stays stable.
landmarks={'U1':'Upper right, first pad on top edge. LNA_IN. Exposed pad 57 to GND.',
'U2':'Manual only. Viewed from below with USB down, pad 1 is leftmost on the lower row. Do not populate at JLCPCB.',
'U3':'Upper left. SDO on pad 1. VDDIO at 5 and VDD at 8.',
'U4':'Upper left index dot. SCL at 1, GND at 6 and 8, VDD at 9 and VDDIO at 10.',
'U5':'Upper right corner. Pad 1 is the right pad on the top edge. The round hole is the pressure port.',
'U6':'Upper left. OE at 1, GND at 10 and supply at 20.',
'U7':'Upper left PGND. VIN at 2, SW at 7, PG at 8. Exposed pad 9 to GND.',
'U8':'Upper right. Ground on 2 and VBUS on 5.',
'U9':'Upper left. Ground on 2 and VBUS on 5.',
'U10':'Upper left VIN. GND at 2. VOUT at 6.',
'D1':'Upper left on two-lead side. Series pair. A1 to GND, K2 to 3V3, junction to BAT_ADC.',
'Q1':'Upper left on two-lead side. B at 1, E at 2, C at 3.',
'Y1':'Upper left. Crystal pins 1 and 3. Case grounds 2 and 4.',
'AE1':'Marked face up. Feed mark at left, connected to pad 1. Right terminal NC.',
'D2':'Cathode stripe left on pad 1. Adjacent + and - pair is for J14.',
'D3':'Cathode stripe down toward USB edge.','D4':'Cathode stripe down toward USB edge.',
'C28':'Positive stripe left to pad 1.','C33':'Positive stripe left to pad 1.',
'J15':'Mouth faces out across Y=0. Check both locating pegs and four shield slots. CPL is the footprint anchor.',
'SW1':'BOOT. Two-terminal switch, horizontal contact axis.','SW2':'RST. Two-terminal switch, horizontal contact axis.'}
for j,col in enumerate(['Red','Blue','Green'],5):landmarks[f'D{j}']=col+' LED. Cathode to lower land 1 (GND). Anode to upper land 2.'
for j in range(1,15):
 r='J'+str(j)
 landmarks[r]='Fit vertical header from top. Square land is '+('upper left, odd pins +5 V, even pins GND.' if j==14 else 'leftmost. '+', '.join(net(r,k) for k in pads[r])+'.')
def mode(r):
 return 'Hand fit only' if r=='U2' else 'Through hole' if r not in paste else 'SMT'
def viewpoint(r):return 'Bottom' if r=='U2' else 'Top'
def part(r):return bom[r][0] if r!='U2' else 'E28-2G4M12S'
def marker(r):
 if r in ('C28','C33'):return 'Plus at positive end'
 if r[0]=='D' and r!='D1':return 'Cathode bar or bracket'
 if r.startswith('J'):return 'USB opening' if r=='J15' else 'Square pad 1'
 if r+' pin1' in additions[int(r=='U2')]:return 'Triangle to pad 1'
 return 'Nonpolar'
def instr(r):
 if r in landmarks:return landmarks[r]
 return ('Horizontal' if cpl[r][3]%180==0 else 'Vertical')+' pad axis. Ends electrically interchangeable.'
allrefs=sorted(pads,key=refkey)
rows=[]
for r in allrefs:
 key='A1' if r=='J15' else '1'
 rows.append([r,part(r),bom[r][2] if r in bom else '',viewpoint(r),mode(r),*(exhibit(cen(r)) if r!='U2' else ['','']),cpl[r][3] if r in cpl else '',key,*exhibit(pt(r,key)),net(r,key),marker(r),instr(r),len(pads[r]),f'{err[r]:.6f}' if r in err else 'Manual','Pass','Pending JLCPCB drawing' if r!='U2' else 'Exclude from order'])
csvout(audit/'Placement-audit.csv',['Reference','BOM comment','LCSC','Side','Process','CPL X mm','CPL Y mm','CPL CCW deg','First pad','Pad X mm','Pad Y mm','First pad net','Index','Top view with USB down unless stated','Unique pad IDs','Max pattern error mm','Gerber geometry','Factory confirmation'],rows)
csvout(audit/'Pad-map.csv',['Ref','Pad','Net','Side','X mm','Y mm','Width mm','Height mm','Shape'],[(r,n,netname,layer,label(x),label(y),label(wid),label(hei),kind) for layer,items in (('Top',top),('Bottom',bot)) for r,n,x,y,netname,(wid,hei,kind) in items])
assert len(rows)==127 and len(set(r[0] for r in rows))==127


from reportlab.pdfgen.canvas import Canvas
from reportlab.lib.colors import HexColor as H
def draw(c,i,ox,oy,s):
 def fill(k):c.setFillColor(H(k))
 def pos(p):
  u=adj(p,i)
  return ox+s*u.real,oy+s*u.imag
 def poly(ps,col):
  path=c.beginPath();path.moveTo(*pos(ps[0]))
  for p in ps[1:]:path.lineTo(*pos(p))
  path.close();fill(col);c.drawPath(path,fill=1,stroke=0)
 def seg(a,b,d,k):
  c.setStrokeColor(H(k));c.setLineWidth(s*d);c.line(*pos(a),*pos(b))
 def txt(p,v,col,sz):
  fill(col);c.setFont('Helvetica-Bold',s*sz);x,y=pos(p);c.drawCentredString(x,y-s*sz*.34,v)
 c.saveState();c.setLineCap(1)
 poly(rect(27+15j,54,30),'#123E3B')
 for pp in masks[i]:poly(pp,'#C5B289')
 for a,b,d in drills:seg(a,b+.000001,d,'#062527')
 for a,b,d in old[i]:seg(a,b,d,'#F8FFFE')
 for tag,ss in additions[i].items():
  for a,b,d in ss:seg(a,b,d,'#FCFBF3')
 c.restoreState()


from reportlab.lib.pagesizes import landscape,A3
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
for fname,win,lin in [('A','arial','LiberationSans-Regular'),('B','arialbd','LiberationSans-Bold'),('M','consola','LiberationMono-Regular')]:
 candidates=[Path(os.environ.get('WINDIR','C:/Windows'))/'Fonts'/(win+'.ttf'),Path('/usr/share/fonts/truetype/liberation2')/(lin+'.ttf')]
 path=next((p for p in candidates if p.exists()),None)
 if path:pdfmetrics.registerFont(TTFont(fname,str(path)))
 else:pdfmetrics.registerFont(pdfmetrics.Font(fname,dict(A='Helvetica',B='Helvetica-Bold',M='Courier')[fname],'WinAnsiEncoding'))
W,Ht=landscape(A3)
pdfname='MiniR1-PCB2-R1B-Assembly.pdf'
c=Canvas(str(out/pdfname),pagesize=(W,Ht),invariant=1)
c.setAuthor('Mini R1 hardware');c.setTitle('Mini R1 | PCB2 R1B assembly and placement review')
ink='#102F40';sub='#456375';teal='#036758';paper='#F1F6F7';edge='#C9DADD';gold='#B7430E';sky='#D9E6EC';white='#FFFFFF';blue='#165B9D'
def fill(k):c.setFillColor(H(k))
def line(x,y,X,Y,k=edge,d=1):
 c.setStrokeColor(H(k));c.setLineWidth(d);c.line(x,Ht-y,X,Ht-Y)
def panel(x,y,w,h,col=paper,r=4,s=None):
 fill(col)
 if s:c.setStrokeColor(H(s));c.setLineWidth(.85)
 c.roundRect(x,Ht-y-h,w,h,r,fill=1,stroke=int(s!=None))
def text(x,y,t,sz=11,f='A',co=ink,align='left',maxw=None):
 if maxw:sz=min(sz,sz*maxw/(pdfmetrics.stringWidth(t,f,sz) or 1))
 fill(co);c.setFont(f,sz);{'left':c.drawString,'center':c.drawCentredString,'right':c.drawRightString}[align](x,Ht-y,t)
def heading(n,title,subtitle):
 text(37,32,'MINI R1     /     PCB2      •      R1B     /     ASSEMBLY ENGINEERING',10,'B',teal)
 text(W-37,32,'25 DEC 2026       /       '+str(n).zfill(2)+'  OF  04',10,'B',sub,'right')
 text(37,69,title,27,'B')
 text(37,92,subtitle,12,'A',sub)
 line(37,108,W-37,108)
def footer(t):
 line(37,799,W-37,799)
 text(37,819,t,10,'A',sub,maxw=915)
 text(W-37,819,'R1 COPPER    /    R1B LEGENDS',9,'B',teal,'right')
 c.showPage()
def arrow(p,x,y,n,col=gold):
 path=c.beginPath()
 for idx,(u,v) in enumerate([(x,y),(x-n,y-n*.55),(x-n,y+n*.55)]):
  (path.moveTo if not idx else path.lineTo)(u,Ht-v)
 path.close();fill(col);c.drawPath(path,fill=1,stroke=0)
def anchor(r):
 key='A1' if r=='J15' else '1'
 return pt(r,key)
def boardmap():
 scale=19.55;left=(W-54*scale)/2;topY=141
 def xy2(p):return left+scale*p.real,topY+(30-p.imag)*scale
 panel(left,topY,54*scale,30*scale,'#EFF5F6',0,sub)
 for j in range(0,55,2):
  x,_=xy2(complex(j,30))
  line(x,topY-4,x,topY,sub,.7)
  if j%4==0 or j==54:text(x,topY-9,str(j),9,'M',sub,'center')
 for j in range(0,31,2):
  _,y=xy2(complex(0,j));text(left-10,y+3,str(j),9,'M',sub,'right')
  line(left-5,y,left,y,sub,.7)
 for r,k,x,y,n,(w,h,typ) in top:
  X,Y=xy2(complex(x,y));panel(X-w*scale/2,Y-h*scale/2,w*scale,h*scale,'#C0D3D8',min(3,w*scale/2,h*scale/2))
 for r in allrefs:
  if r=='U2':continue
  x1,y1,x2,y2=box(body(r))
  if x2-x1<y2-y1 and r[0] not in 'J':vertical=True
  else:vertical=False
  if r[0] in 'RCL' and r not in ('C28','C33','L8'):x1,y1,x2,y2=box([z0 for rr,k,x,y,nn,(a,d,shape) in top if rr==r for z0 in rect(complex(x,y),a,d)])
  x,y=xy2(complex(x1,y2));w=(x2-x1)*scale;h=(y2-y1)*scale
  col=teal if r[0] in 'US' else blue if r[0]=='J' else '#764222' if r in landmarks else '#375467'
  panel(x+.35,y+.35,w-.70,h-.70,col,min(2,h*.15,w*.15))
  if r in landmarks:
   ax,ay=xy2(anchor(r))
   ax=max(x+2.75,min(x+w-2.75,ax));ay=max(y+2.75,min(y+h-2.75,ay))
   fill('#FFD384');c.circle(ax,Ht-ay,min(2.4,h*.12,w*.12),fill=1,stroke=0)
  bx,by=x+w*.5,y+h*.5
  sz=min(13.5,(w if vertical else h)*.73,(h if vertical else w)*.87/pdfmetrics.stringWidth(r,'B',1))
  if r.startswith('D') and r in ('D5','D6','D7'):by-=2
  if vertical:
   c.saveState();c.translate(bx,Ht-by);c.rotate(90);fill(white);c.setFont('B',sz);c.drawCentredString(0,-sz*.33,r);c.restoreState()
  else:text(bx,by+sz*.33,r,sz,'B',white,'center')
 text(W/2,772,'USB-C opens toward the lower edge     /     Servo pins are on the right     /     All coordinates in mm',11,'B',teal,'center')
heading(1,'Top assembly   /   126 placements','Component side, USB-C down. Dots identify PCB pad 1 or USB A1. Small component labels span their lands for readability. Use the numbered details for alignment.')
boardmap()
footer('Drawing from the R1 copper and placement file. Body outlines are illustrative. Use the Gerber pads for manufacture. U2 is excluded from the assembly order.')
def pattern_card(r,x,y,w,h,note,short=False):
 p=cen(r);datum=anchor(r);title=part(r)
 panel(x,y,w,h,'#F5F8F9',5,edge)
 text(x+13,y+22,r,14,'B',teal)
 text(x+56,y+22,title,12,'B',ink,maxw=w-125)
 text(x+w-12,y+22,str(cpl[r][3])+'°',11,'M',sub,'right')
 data=[(k,complex(a,b),wh[0],wh[1]) for rr,k,a,b,n,wh in top if rr==r]
 bw=max(abs(v.real-p.real)*2+dx for k,v,dx,dy in data)
 bh=max(abs(v.imag-p.imag)*2+dy for k,v,dx,dy in data)
 height=h-(83 if not short else 67)-(7 if r=="U1" else 0)
 scale=min((w-38)/bw,height/bh)
 cx=x+w/2;cy=y+36+height/2
 panel(cx-bw*scale/2-4,cy-bh*scale/2-4,bw*scale+8,bh*scale+8,white,1,edge)
 for k,v,dx,dy in data:
  a=cx+(v.real-p.real)*scale;b0=cy-(v.imag-p.imag)*scale
  hi=k=='1'
  cw,hh=dx*scale,dy*scale
  panel(a-cw/2,b0-hh/2,cw,hh,gold if hi else sky,min(1.55,cw*.1,hh*.1))
  if r=='U1' and k not in ('1','14','15','28','29','42','43','56','57'):continue
  if r=='U1' and k!='57':
   # The dense QFN uses exterior numbering on its corner leads.
   if k in ('1','14','29','42'):b0+=(-1 if v.imag>p.imag else 1)*(hh/2+7)
   else:a+=(-1 if v.real<p.real else 1)*(cw/2+12)
   text(a,b0+2.3,k,7.4,'B',gold if hi else ink,'center')
  else:
   sz=min(11,hh*.63,cw*.78/pdfmetrics.stringWidth(k,'B',1))
   text(a,b0+sz*.34,k,sz,'B',white if hi else ink,'center')
 text(cx,y+h-(27 if not short else 12),note,10.6,'B',gold,'center',w-18)
 if not short:text(cx,y+h-11,'P1   X %.4f   Y %.4f   mm'%(datum.real,datum.imag),9.6,'M',sub,'center')
heading(2,'Pin 1 and pad numbering','Top view, USB-C down. Orange identifies pad 1. Angles are the original CPL entries. Compare actual package marks and pad numbers with the final SMT drawing.')
details=[('U1','Top right • LNA_IN'),('U3','Top left • SDO'),('U4','Top left • SCL, index dot'),('U5','Top right • VDDIO, right top pad'),('U6','Top left • OE1'),('U7','Top left • PGND'),('U8','Top right • USB_DP'),('U9','Top left • USB_CC1'),('U10','Top left • VIN'),('D1','Top left • A1 to ground'),('Q1','Top left • base'),('Y1','Top left • pins 1 and 3 active')]
cw=(W-74-36)/4
for j,(r,desc) in enumerate(details):pattern_card(r,37+(j%4)*(cw+12),123+(j//4)*222,cw,208,desc)
footer('U5 has a pressure port near the upper right. Align the package using Bosch figure 23. For U4 use the ST top view in figure 10. Avoid mirroring bottom-view diagrams.')


heading(3,'Polarity and manual radio placement','Use PCB pad numbers below. Fit D2–D7 cathodes to land 1, even if supplier pin numbers differ. C28 and C33 have a positive stripe.')
for j,(r,desc) in enumerate([('D2','Cathode left • 5V_SERVO'),('D3','Cathode down • VIN_LOGIC'),('D4','Cathode down • VIN_LOGIC'),('AE1','Marked feed end left • face up'),('D5','Red • cathode down to GND'),('D6','Blue • cathode down to GND'),('D7','Green • cathode down to GND'),('C28','C28 and C33 • positive stripe left')]):
 pattern_card(r,37+(j%4)*(cw+12),123+(j//4)*163,cw,151,desc,True)
assert all(abs(pt('C28',k)-cen('C28')-pt('C33',k)+cen('C33'))<1e-6 for k in [1,2])
line(37,459,W-37,459)
text(37,483,'BOTTOM VIEW   /   USB-C DOWN',10,'B',teal)
# The rear drawing looks at the board from its underside. Only the optional radio occupies this side.
draw(c,1,37,Ht-784,9.57)
for k in [1,7,8,14]:
 point=adj(pt('U2',k),1)
 x=37+9.57*point.real;y=784-9.57*point.imag
 fill('#FFB95E' if k==1 else white);c.circle(x,Ht-y,7.1,stroke=0,fill=1)
 text(x,y+2.9,str(k),8.5,'B',ink,'center')
text(595,488,'U2   /   Leave unpopulated at JLCPCB',19,'B')
text(595,513,'E28-2G4M12S    •    Bottom side    •    Separate manual installation',12,'B',teal)
for i,t in enumerate(['The diagram at left shows the underside with USB-C still at the bottom.',
 'Pin 1 is the leftmost pad in the lower row. It carries 3.3 V.',
 'Pad 7 is at lower right, pad 8 at upper right and pad 14 at upper left.',
 'Check the module part number and pin 1 before any manual installation.',
 'Keep U2 out of the order BOM and CPL. There is no bottom paste layer.']):
 text(595,544+20*i,t,12,'A',sub)
panel(594,649,556,127,paper)
text(609,673,'Connector checks',13,'B')
for j,t in enumerate(['Fit J1–J14 from the top. The square pad identifies pin 1 on each header.',
 'J1–J8 run signal, +5 V, ground from left to right in the top view.',
 'J14 has +5 V on its odd pins and ground on its even pins.',
 'Check the J15 locating holes and four shield slots. The opening faces out.']):
 text(609,695+19*j,t,11.5,'A',sub)
footer('Bottom labels read normally when the board is flipped left to right. The CSV files always use the original Gerber coordinate system.')
heading(4,'Silkscreen and production checks','Artwork preview from the two revised Gerbers. The illustrations show mask openings and drills for alignment. Actual finish and ink appearance may differ.')
for i in range(2):
 x=37+568*i
 text(x,134,('FRONT    /    COMPONENT SIDE','BACK    /    VIEWED FROM BELOW')[i],10,'B',teal)
 draw(c,i,x,Ht-454,10.1)
text(37,482,'Triangle   /   first pin or feed      •      Bar or bracket   /   cathode      •      Capacitor plus sign   /   positive terminal      •      Square header pad   /   pin 1',11,'B',sub)
line(37,501,W-37,501)
text(37,531,'Before releasing the order',17,'B')
text(616,531,'File checks',17,'B')
for j,(title,t1,t2) in enumerate([
 ('01   Upload as a new revision','Use the Gerber ZIP, BOM and CPL in the Upload folder. Confirm 112 SMT parts','and 14 through-hole headers, all on top. Preserve the original layer stack.'),
 ('02   Confirm the via process','Request epoxy-filled and copper-capped vias for all pad intersections.','Have CAM check U5 pad 5, U7 and the USB area before fabrication.'),
 ('03   Select Confirm Parts Placement','Compare the final DFM Analysis against pages 1–3. Approve only after checking','the real pin 1 positions, LED cathodes, positive stripes and antenna feed.')]):
 y=565+74*j;text(37,y,title,12,'B',teal);text(37,y+19,t1,11.6,'A',sub);text(37,y+36,t2,11.6,'A',sub)
for j,(a,v) in enumerate([('Board outline','54 × 30 mm • 4 copper layers'),('Top BOM / CPL alignment','126 of 126 references'),('Minimum new stroke','0.150 mm'),('New ink to mask openings','Front %.4f mm / Back %.4f mm'%(clearance[0]['mask'],clearance[1]['mask'])),('New ink to edge','Front %.3f mm / Back %.3f mm'%(clearance[0]['edge'],clearance[1]['edge'])),('Via bores intersecting openings','109 distinct drill locations'),('Unchanged archive members','11 of 13 • both legends revised')]):
 y=560+29*j;line(616,y+9,W-37,y+9);text(616,y,a,11,'A',sub);text(W-37,y,v,11.3,'B',ink,'right')
footer('Verification covers the supplied files. JLCPCB must confirm its final production orientations and process settings. This revision does not diagnose the earlier board failure.')
c.save()


manual="""Mini R1   /   PCB2 R1B   /   JLCPCB assembly review
25 December 2026

This is a silkscreen revision of the 54 x 30 mm PCB2. The original R1 files stay in place.
Submit as a new revision. Reordering the old job may reuse the old legends.

Files for the order
1. Extract this delivery archive first. Upload only Upload/MiniR1-PCB2-R1B-Gerbers.zip
   as the PCB design. Leave that inner ZIP intact.
2. Use the BOM and CPL CSV files in Upload for TOP assembly. Both match the
   original R1 tables byte for byte. Confirm 46 line items and 126 references,
   including 112 paste-bearing components and 14 top-mounted through-hole
   headers. Confirm through-hole service and J15 shell soldering with JLCPCB.
3. Share MiniR1-PCB2-R1B-Assembly.pdf and the note below with the assembly
   engineer. The Verification files are engineering records, not order inputs.
4. Select Confirm Parts Placement when ordering. Review the final SMT file
   under Order History > DFM Analysis. Stop for clarification if any actual
   package mark, pin number, polarity, side or USB alignment disagrees.
   The preview at checkout is preliminary. No order or approval is included.

Fabrication
* Preserve the R1 four-layer stack and impedance requirements. The original
  job file defines a nominal 1.6 mm ENIG board, green mask, and 0.070 mm
  outer / 0.030 mm inner copper. Ask CAM to confirm the stack and fine-pitch
  capability against the original job before accepting any process change.
* Specify epoxy-filled and copper-capped via-in-pad (POFV) for pad intersections.
  Confirm planar pads with CAM before fabrication. Simple tenting or ink plugging
  is inadequate where solderable lands overlap the bores. Do not move traces,
  vias or pads. The fill is a process selection outside these Gerbers.
* Keep labels clear and legible, especially at U3, U4, U5, U6 and U7.
  Inspect the first unpowered board with magnification and review hidden joints
  before applying power. Retain first-piece photos and the final placement file.

Assembly note to copy
PCB2 R1B. Please return the final SMT production drawing for confirmation.
Use the supplied assembly PDF with USB-C facing DOWN and the servo headers
on the RIGHT in the top view. Pin 1 triangles refer to PCB pad 1. U4 index
dot upper left, U5 pin 1 upper right. D2 cathode left. D3-D7 cathodes down
to PCB pad 1. D4 and D6 use brackets at the lower pad. Follow K/A functions
even if supplier pad numbers differ. C28/C33 positive stripes left. AE1 marked
feed end left, marked face up. Leave U2 empty on the underside. Check J15
pegs, shell slots and overhang. Confirm epoxy-filled and copper-capped
via-in-pad, especially U5 pad 5. Please hold for review if anything differs.

Scope and limits
* The package contains no routing changes. The internal R1 project ID and
  filenames are preserved for registration. The board legend identifies R1B.
* The two legend files retain every original stroke. Added triangle, bar,
  bracket, plus and reference strokes were checked against the actual mask
  polygons, edge, existing ink and drill paths. Body clearance uses nominal
  envelopes. Ink clipping, production tolerances and solder quality require CAM
  and first-article checks. Schematic or photo orientation may differ by rotation.
* Dense reference labels are shown on page 1, including all 88 interchangeable
  R/C/L components. The board prioritizes polarity and IC identification.
  The original grouped BOM comments describe shared parts. J10/J13 use the
  same header as the servos and J11/J12 use the same type as J9. Refer to the
  pad map for signal names.
* CAD angles passed against the original board artwork. They are not feeder
  offsets. JLCPCB may apply different rotations based on its own library.
  No measured factory alignment, power test or diagnosis of prior damage is
  implied. Keep any board that emitted smoke disconnected.
* No native .kicad_pcb layout was present in the source package. R1B is a
  Gerber overlay. A fresh PCB editor export will omit these changes. Use the
  reproduction script only with the exact original inputs.

Verification
* Placement-audit.csv records 126 top references and the manual U2 position.
  The rotation check uses normalized package pad arrays, order coordinates,
  header holes, USB alignment features and electrical pin landmarks. Y1 is
  indexed for repeatability. Ordinary two-terminal passives have a pad axis
  and interchangeable ends. Pad-map.csv retains all component pad flashes,
  including shared USB terminals, shield slots and through holes on both sides.
* Via-review.csv compares 261 nominal 0.30 mm plated via bores with each
  original mask polygon. There are 109 unique XY locations across 111 side
  intersections. The top has 97 center hits and 11 rim overlaps. The bottom
  has 3 center hits. This is a geometry screen, not a defect count. For merged
  openings the nearest numbered pad is given. The prior fill process is unknown.
* Layer-comparison.csv lists original and revised member hashes. Legend-audit.csv
  gives stroke counts, widths and centerline bounds for every added item.
  SHA256SUMS.txt covers the release files except itself. Units are mm.
* To reproduce, use Python 3.10+ with ReportLab. From the original PCB2
  directory run python R1B/Verification/build_r1b.py . NEW_PARENT/EMPTY_FOLDER
  using the three original JLCPCB inputs. Fonts may change PDF bytes by platform.

Engineering references
JLCPCB artwork limits
https://jlcpcb.com/blog/character-design-specifications
JLCPCB placement review
https://jlcpcb.com/help/article/how-to-check-and-confirm-parts-placement-before-assembly
JLCPCB polarity conventions
https://jlcpcb.com/help/article/pcb-assembly-faqs-part-2
JLCPCB via processes
https://jlcpcb.com/blog/five-via-finishes
Espressif ESP32-S3, pin layout
https://documentation.espressif.com/esp32-s3_datasheet_en.pdf
Ebyte E28-2G4M12S, section 3
https://www.f1depo.com/class/INNOVAEditor/assets/E28-2G4M12S_Usermanual_EN_v1.7.pdf
TDK ICM-42688-P, pin-out
https://invensense.tdk.com/wp-content/uploads/2020/04/ds-000347_icm-42688-p-datasheet.pdf
ST LIS2MDL, figures 2 and 10
https://www.st.com/resource/en/datasheet/lis2mdl.pdf
Bosch BMP388, figures 23 and 26
https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bmp388-ds001.pdf
TI pin configurations
https://www.ti.com/lit/ds/symlink/sn74ahct541.pdf
https://www.ti.com/lit/ds/symlink/tps62162.pdf
https://www.ti.com/lit/ds/symlink/tps22918.pdf
ST USBLC6-2SC6
https://www.st.com/resource/en/datasheet/usblc6-2.pdf
Nexperia BAT54S
https://assets.nexperia.com/documents/data-sheet/BAT54S.pdf
JSCJ MMBT3904
https://www.lcsc.com/product-detail/C20526.html
YXC X322540MMB4SI
https://www.lcsc.com/product-detail/C5210647.html
Johanson 2450AT18A100 family, terminal configuration
https://www.johansontechnology.com/datasheets/2450AT18A100/2450AT18A100.pdf
KEMET T520 series, polarity marking
https://content.kemet.com/datasheets/KEM_T2076_T52X-530.pdf
LCSC product records by C-code in the original BOM
https://www.lcsc.com/product-detail/C83329.html
https://www.lcsc.com/product-detail/C8598.html
https://www.lcsc.com/product-detail/C2286.html
https://www.lcsc.com/product-detail/C2288.html
https://www.lcsc.com/product-detail/C12624.html
https://www.lcsc.com/product-detail/C165948.html
"""
(out/'READ-FIRST.txt').write_text(manual,encoding='utf-8')
(audit/'build_r1b.py').write_bytes(Path(__file__).read_bytes())
def files():
 return sorted((p.relative_to(out).as_posix(),p) for p in out.rglob('*') if p.is_file())
(out/'SHA256SUMS.txt').write_text(''.join(sha(p.read_bytes())+'  '+k+'\n' for k,p in files() if k!='SHA256SUMS.txt'),encoding='ascii',newline='\n')
bundle=out.with_name('MiniR1-PCB2-R1B-JLCPCB.zip')
with zipfile.ZipFile(bundle,'w') as dest:
 for k,p in files():put(dest,k,p.read_bytes())
with zipfile.ZipFile(bundle) as dest:
 assert dest.testzip() is None and all(dest.read(k)==p.read_bytes() for k,p in files())
print('Created',bundle,sha(bundle.read_bytes()))

