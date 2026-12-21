import glob,csv,re,collections
pins=collections.defaultdict(list)
for ger in glob.glob('board/*_Cu.g*'):
 comp=net=pin=None
 for line in open(ger):
  if line.startswith('%TO.P,'):comp,pin,*_=line[6:].split('*')[0].split(',')
  if line.startswith('%TO.N,'):net=line[6:].split('*')[0]
  if line.startswith('%TD'):comp=pin=net=None
  if comp and pin and (m:= re.match(r'X(-?\d+)Y(-?\d+)D03',line)):
   pins[comp].append((pin,net,int(m[1])/1e6,int(m[2])/1e6,ger.split('-')[1].split('_')[0]))
   pin=None
with open('pad-map.csv','w') as f:
 out=csv.writer(f)
 out.writerow(['Ref','Pad','Net','X_mm','Y_mm','Layer'])
 for k,v in sorted(pins.items(),key=lambda e:(re.sub('[0-9]','',e[0]),int(re.sub('[^0-9]','',e[0])))):
  out.writerows([[k,*row] for row in v])
  print(k,' '.join(f'{p[0]}={p[1]}' for p in v if p[4]=='F' or k=='U2'))
