let mission=[],gpsTrack=[],home=null,compassCal=null,latestFix=null,plotScale=1,gpsCounter=-1;
function navClear(){gpsTrack=[];home=null;latestFix=null;compassCal=null;gpsCounter=-1}
function offset(p,q){
 const x=((q[1]-p[1]+540)%360)-180;
 return [111195*x*Math.cos((q[0]+p[0])*rad/2),111195*(q[0]-p[0])]
}
function navTrack(s){
 if(compassCal&&s.qmc&&compassCal.chip!==s.qmc[4]){compassCal=null;text('magMsg','Sensor changed. Start calibration again.')}
 if(compassCal&&s.qmc&&labReady()){
  for(let j=0;j<3;j++){compassCal.lo[j]=Math.min(compassCal.lo[j],s.qmc[j]);compassCal.hi[j]=Math.max(compassCal.hi[j],s.qmc[j])}
  text('magMsg',++compassCal.n+' samples • span '+compassCal.hi.map((x,i)=>x-compassCal.lo[i]).join(' / '))
 }
 let g=s.gps;
 latestFix=g?.[0]?[g[1]/1e7,g[2]/1e7,g[3],s.ms,g[4],g[5]]:null;
 if(latestFix&&g[12]!==gpsCounter){gpsTrack.push(latestFix);gpsCounter=g[12];if(gpsTrack.length>10000)gpsTrack.shift()}
}
function radius(){return clamp(+$('fence').value||600,50,5000)}
function drawNav(){
 let s=last,g=s?.gps,p=latestFix,virt=$('plotMode').selectedIndex===1,q=s?.qmc;
 let base=home||gpsTrack[0],points=virt?(sim?.path||[]):base?gpsTrack.map(v=>offset(base,v)):[];
 let where=virt?(sim?[sim.x,sim.y]:null):p&&home?offset(home,p):null;
 text('navStatus',!g?'No telemetry':!g[15]?'UART unavailable':!g[14]?'No bytes':!p?'No fresh fix':'Position valid');
 details('gpsData',[['Protocol',g?['Waiting','NMEA • GGA/RMC','UBX • NAV-PVT'][g[10]]:'—'],['Latitude / longitude',p?p[0].toFixed(7)+' / '+p[1].toFixed(7):'—'],['MSL altitude',p?g[3].toFixed(1)+' m':'—'],['Speed / track',p?g[4]+' m/s · '+(g[5]>=0?g[5]+'°':'—'):'—'],['Satellites / HDOP',p?g[6]+' / '+(g[7]>0?g[7]:'—'):'—'],['Horizontal accuracy',p&&g[8]>=0?g[8]+' m':'—'],['UTC',p&&g[9]!==999999?String(g[9]).padStart(6,'0').match(/../g).join(':'):'—'],['Serial bytes / messages / errors',g?[g[14],g[12],g[13]].join(' / '):'—'],['Last position age',g?.[12]?g[11]+' ms':'—']]);
 details('compassData',[['Detected sensor',q?(q[4]===14?'IST8310 (0x0E)':'QMC5883L (0x0D)'):'Waiting'],['External field',q?q.slice(0,3).join(' / ')+(q[4]===14?' scaled counts':' counts'):'No fresh sample'],['Magnetic heading',q?.[3]>=0?q[3].toFixed(1)+'°':'Unavailable'],['Calibration',runningExtras?.[16]?'Saved':'Not confirmed']]);
 let d=where?Math.hypot(...where):null;
 details('homeData',[['Distance / bearing to home',where?d.toFixed(1)+' m / '+(d>1?(Math.atan2(-where[0],-where[1])/rad+360).toFixed(1)%360+'°':'—'):'—'],['Height relative to home',where?(virt?sim.h:p[2]-home[2]).toFixed(1)+' m':'—'],['Fence',where?d>radius()?'OUTSIDE':'Inside':'No reference']]);
 text('navHint',virt?'Local metres • origin is simulation home':home?'Local metres • USB session home':p?'Track relative to first fix. Mark home to set reference.':'Awaiting valid position. Simulation is available offline.');
 $('markHome').disabled=virt||!p||!fresh()||s.arm!=='SAFE'||s.gate!=='LOCK';
 const [ctx,w,h]=canvas('navPlot');if(!w)return;
 const extent=Math.max(radius(),...points.map(a=>Math.hypot(...a)),...mission.map(a=>Math.hypot(a[0],a[1])));
 plotScale=Math.min(w,h)*.44/Math.max(10,extent);
 const X=x=>w/2+x*plotScale,Y=y=>h/2-y*plotScale;
 ctx.lineWidth=1;ctx.strokeStyle='#254054';ctx.beginPath();
 for(let i=-10;i<=10;i++){ctx.moveTo(w/2+30*i,0);ctx.lineTo(w/2+30*i,h);ctx.moveTo(0,h/2+30*i);ctx.lineTo(w,h/2+30*i)}ctx.stroke();
 ctx.strokeStyle='#537795';ctx.beginPath();ctx.arc(w/2,h/2,radius()*plotScale,0,2*Math.PI);ctx.stroke();
 ctx.fillStyle='#91afc9';ctx.fillText('N ↑',12,20);ctx.fillText('Grid '+Math.round(30/plotScale)+' m',12,h-12);
 function path(list,color){ctx.lineWidth=2;ctx.strokeStyle=color;ctx.beginPath();for(let [x,y] of list)ctx.lineTo(X(x),Y(y));ctx.stroke()}
 function dot(x,y,name,color){ctx.fillStyle=color;ctx.beginPath();ctx.arc(X(x),Y(y),4,0,2*Math.PI);ctx.fill();ctx.fillText(name,X(x)+7,Y(y)-5)}
 path([[0,0],...mission],'#638dbe');path(points,'#69e3bc');dot(0,0,virt||home?'H':'Origin','#ffd28d');
 mission.forEach(([x,y],j)=>dot(x,y,String(j+1),'#8bc4ff'));
 if(points.length){let a=points.at(-1);dot(...a,where?'Now':'Last','#61e3bd')}
 $('waypointList').innerHTML=table(['WP','East','North','Alt','Leg'],mission.map(([x,y,z],i)=>{let [ex,ny]=mission[i-1]||[0,0];return [i+1,x,y,z,Math.round(Math.hypot(x-ex,y-ny))+' m']}));
 let leg=mission.reduce((v,[x,y],i)=>v+Math.hypot(x-(mission[i-1]?.[0]||0),y-(mission[i-1]?.[1]||0)),0);
 text('routeNote',mission.length+' points · '+Math.round(leg)+' m outbound'+(mission.some(([x,y])=>Math.hypot(x,y)>radius())?' • Outside fence. Adjust route.':''))
}
function navInit(){
 $('magAngle').oninput=e=>{extras[19]=e.target.valueAsNumber;labDirty=true};
 $('magStart').onclick=()=>{if(!labReady()||!last.qmc)return text('magMsg','Need fresh compass samples and locked USB.');compassCal={chip:last.qmc[4],n:0,lo:Array(3).fill(Infinity),hi:Array(3).fill(-Infinity)}};
 $('magFinish').onclick=()=>{
  let a=compassCal;if(!a||a.n<80)return text('magMsg','Rotate through at least 80 fresh frames.');
  let spans=a.hi.map((v,i)=>Math.round((v-a.lo[i])/2));
  if(Math.min(...spans)<200||Math.max(...spans)>8000||Math.max(...spans)>2.5*Math.min(...spans))return text('magMsg','Insufficient coverage or magnetic interference.');
  extras.splice(13,6,...a.hi.map((v,i)=>Math.round((v+a.lo[i])/2)),...spans);compassCal=null;labDirty=true;text('magMsg','Calibration draft ready. Use Save & verify under Calibration.')
 };
 $('markHome').onclick=()=>{if(latestFix&&fresh()&&last.gate==='LOCK'&&last.arm==='SAFE'){home=latestFix.slice();drawNav()}};
 $('trackOut').onclick=()=>objectFile('MiniR1-track.json',{home,fields:['latitude','longitude','MSL_m','time_ms','mps','track_deg'],track:gpsTrack});
 $('clearTrack').onclick=()=>{navClear();drawNav()};
 $('plotMode').onchange=$('fence').onchange=drawNav;
 function validPt(a){return Array.isArray(a)&&a.length===3&&a.every(Number.isFinite)&&Math.hypot(a[0],a[1])<=5000&&a[2]>=10&&a[2]<=300}
 function add(x,y){let pt=[Math.round(x),Math.round(y),+$('wpAlt').value];if(!validPt(pt)||mission.length>=24)return message('Up to 24 points within 5 km and 10–300 m altitude.','warn');mission.push(pt);drawNav()}
 $('addWp').onclick=()=>add($('east').valueAsNumber,$('north').valueAsNumber);
 $('undoWp').onclick=()=>{mission.pop();drawNav()};
 $('navPlot').onclick=e=>{let r=e.target.getBoundingClientRect();add((e.clientX-r.left-r.width/2)/plotScale,(r.height/2-e.clientY+r.top)/plotScale)};
 $('planOut').onclick=()=>objectFile('MiniR1-route.json',{format:'R1-local-1',mission,fence:radius()});
 inputFile('planIn',20000,o=>{if(o.format!=='R1-local-1'||!Array.isArray(o.mission)||o.mission.length>24||!o.mission.every(validPt)||!Number.isFinite(o.fence)||o.fence<50||o.fence>5000)throw Error('Invalid route file');mission=o.mission;$('fence').value=o.fence;drawNav()})
}
// Virtual pilot only. Never called by the live receiver or by a servo task.
function simGuide(s,m){
 let dx=-s.x,dy=-s.y,goal=40,turn,landing=m===7;
 if(Math.hypot(dx,dy)>radius()){m=5;landing=false;s.stage='Fence return'}
 else s.stage='Home';
 if(m===6){
  if(!s.plan.length)return null;
  if(s.wp<s.plan.length){
   let [x,y,z]=s.plan[s.wp];dx+=x;dy+=y;goal=z;s.stage='Waypoint '+(s.wp+1);
   if(Math.hypot(dx,dy)<28)s.wp++
  }else m=5
 }
 turn=Math.atan2(dx,dy);
 if(m===5){
  let d=Math.hypot(dx,dy);
  if(d<145){turn+=Math.PI/2-Math.atan((d-85)/45);s.stage='Orbit'}
 }
 if(landing){
  if(s.y>35&&s.h>1||Math.abs(s.x)>40&&s.y>-90)s.abort=true;
  if(s.abort){s.stage='Go around';goal=55;turn=0}
  else{turn=Math.atan2(-s.x,Math.max(45,-s.y));goal=Math.max(-2,(-s.y-24)*.095);s.flare=s.flare||s.h<1.65;s.stage=s.flare?'Flare':'Final approach'}
 }
 let error=Math.atan2(Math.sin(turn-s.course),Math.cos(turn-s.course))/rad;
 let bank=clamp(error*1.3,-s.c[23],s.c[23]),pitch=clamp(3+(goal-s.h)*.95-s.gamma*.55,-9,12);
 let power=clamp(440+(16-s.speed)*75+(goal-s.h)*13,0,940);
 if(landing&&!s.abort){pitch=clamp(-2+(goal-s.h)*1.35-.3*s.gamma,-8,8);power=clamp(230+(14-s.speed)*75,0,680);if(s.flare){pitch=clamp(2.15-.28*s.gamma+(14-s.speed)*.33,1,6);power=0;bank=0}}
 return [bank*1000/s.c[23],clamp(pitch/s.c[24],-1,1)*1000,0,power]
}
