from shapely.geometry import box,Point,LineString,Polygon
from shapely import STRtree
import glob,re,collections,math,csv
H=set((round(float(x)*1000000),round(float(y)*1000000)) for x,y in re.findall(r'^X([0-9.]+)Y([0-9.]+)',open(glob.glob('board/*-PTH.drl')[0]).read(),re.M))
par={}
def find(x):
 if x not in par:par[x]=x
 while par[x]!=x:par[x]=par[par[x]];x=par[x]
 return x
def join(x,y):par[find(x)]=find(y)
pads=collections.defaultdict(list)
holes=collections.defaultdict(set)
lengths=collections.defaultdict(float)
lanes=collections.defaultdict(set)
for ger in sorted(glob.glob('board/*_Cu.g*')):
 L=ger.split('-')[1].split('_')[0]; print(L)
 seq=[];net=pin=pt=None;region=False;ap={};shapes=[];nets=[];links=[];anns=[]
 for line in open(ger):
  if line.startswith('G36'):region=True;seq=[]
  if line.startswith('G37'):
    region=False
    if net and len(seq)>2:
     shapes.append(Polygon(seq).buffer(0));nets.append(net);anns.append('region')
  if line.startswith('%TO.P,'):pin='.'.join(line[6:].split('*')[0].split(',')[:2])
  if line.startswith('%TO.N,'):net=line[6:].split('*')[0]
  if line.startswith('%TD*'):net=pin=None
  if (m:=re.match(r'%ADD(\d+)([A-Za-z]+),([^*]+)',line)):ap[m[1]]=(m[2],list(map(float,m[3].split('X'))))
  if (m:=re.match(r'D(\d+)\*',line)):typ,dim=ap[m[1]]
  m=re.match('X(\\d+)Y(\\d+)D0(\\d)',line)
  if not m:continue
  a,b,act=map(int,m.groups());x=a/1e6;y=b/1e6;p=(x,y)
  if region:seq.append(p);continue
  assert net
  idx=(L,len(shapes))
  if act==3:
   if pin:pads[net].append((pin,idx))
   if typ=='C':shape=Point(x,y).buffer(dim[0]/2)
   elif typ=='RoundRect':
    r,w,h=dim[0],abs(dim[1]),abs(dim[2]);shape=box(x-w,y-h,x+w,y+h).buffer(r)
   elif typ=='R':
    w,h=dim[0]/2,dim[1]/2;shape=box(x-w,y-h,x+w,y+h)
   elif typ=='O':
    w,h=dim[0]/2,dim[1]/2;shape=LineString([(x,y-h+w),(x,y+h-w)]).buffer(w)
   else:raise Exception(typ)
   shapes.append(shape);nets.append(net);anns.append(pin or 'via')
   if any((round(a/1000)*1000+i,round(b/1000)*1000+j) in H for i in (0,-1000,1000) for j in (0,-1000,1000)):
    key=(net,round(x,5),round(y,5))
    join(idx,key);holes[net].add(key)
   pin=None
  if act==1:
   assert typ=='C'
   shapes.append(LineString([pt,p]).buffer(dim[0]/2));nets.append(net);anns.append('trace')
   lengths[net]+=math.dist(pt,p);lanes[net].add(L)
  pt=p
 tree=STRtree(shapes)
 for i,j in zip(*tree.query(shapes,predicate='intersects')):
  if i>=j:continue
  if nets[i]==nets[j]:join((L,i),(L,j))
  else:print('OVERLAP',L,nets[i],nets[j],anns[i],anns[j],shapes[i].intersection(shapes[j]).area)
with open('routing-check.csv','w') as out:
 w=csv.writer(out);w.writerow(('Net','Distinct pins','Connected pad groups','Trace layers','Cumulative line length mm','Pad groups'))
 for name,pp in sorted(pads.items()):
  if name.startswith('unconnected'):continue
  comp=collections.defaultdict(set)
  for pin,p in pp:comp[find(p)].add(pin)
  v=' | '.join(' '.join(sorted(pins)) for pins in comp.values())
  n=len(set([pin for pin,p in pp]))
  if len(comp)>1:print(name,v[:190])
  w.writerow((name,n,len(comp),','.join(sorted(lanes[name])),round(lengths[name],3),v))
