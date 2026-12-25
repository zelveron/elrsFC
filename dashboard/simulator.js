// The host integrates a reduced-order fixed-wing model at 250 Hz.
// A complete virtual packet always covers five 4 ms controller steps.
let sim=null,simTrace=[],wasm=null,simTimer=0,simWait=0;
const controlsSim=['Roll','Pitch','Yaw','Throttle'];
function simInit(){
 $('simMode').innerHTML=[...modes,'Return & orbit','Waypoints','Approach & land'].map(x=>'<option>'+x+'</option>').join('');
 $('dynamics').innerHTML=[['Mass kg',1.6,.2,30],['Span m',1.5,.3,6],['Chord m',.22,.08,1.2],['Wind east m/s',0,-25,25],['Wind north m/s',0,-25,25],['Turbulence m/s',0,0,10],['Servo lag ms',85,10,600],['Sensor noise °/s',0,0,30],['Vibration °/s',0,0,80],['Vibration Hz',40,1,120]].map(([l,v,lo,hi],i)=>'<label>'+l+'<input id="dyn'+i+'" type="number" value="'+v+'" min="'+lo+'" max="'+hi+'" step="any"></label>').join('');
 $('sticksSim').innerHTML=controlsSim.map((n,i)=>'<label>'+n+' <span id="sv'+i+'"></span><input id="stick'+i+'" type="range" min="'+(i===3?0:-1000)+'" max="1000" value="'+(i===3?480:0)+'"><select id="sa'+i+'">'+range(0,8).flatMap(j=>[1,-1].map(k=>'<option value="'+(j+1)*k+'">Axis '+(j+1)+(k===1?' +':' −')+'</option>')).join('')+'</select></label>').join('');
 [1,2,4,3].forEach((n,i)=>$('sa'+i).value=n);
 $('centerSim').onclick=()=>{for(let j=0;j<3;j++)$('stick'+j).value=0};
 $('startSim').onclick=startRun;$('stopSim').onclick=()=>stopRun('Stopped. Hardware runs keep the physical gate locked until reset.');
 $('simLog').onclick=()=>{if(simTrace.length)objectFile('MiniR1-simulation.json',{format:'R1-log6',frames:simTrace})};
 document.addEventListener('visibilitychange',()=>{if(document.hidden&&sim)stopRun('Paused by browser. Restart to rearm the virtual aircraft.')})
}
function stopRun(msg){
 clearTimeout(simTimer);clearTimeout(simWait);sim=null;text('simMsg',msg);text('simState','Stopped');$('startSim').disabled=false
}
function startRun(){
 if(sim)return;
 let hil=$('engine').selectedIndex===1;
 if(hil&&(!labReady()||!runningExtras))return text('simMsg','HIL requires a fresh Fix 10 USB board, locked outputs, radio off and no standalone permission.');
 if(hil&&!confirm('Enter hardware simulation? Keep propulsion disconnected. Hardware outputs remain locked until restart.'))return;
 let c=(hil?last.cfg:cfg).slice();if(problem(c))return text('simMsg',problem(c));
 if(!hil){
  try{
   if(!wasm){wasm=new WebAssembly.Instance(new WebAssembly.Module(Uint8Array.from(atob('__WASM__'),x=>x.charCodeAt(0)))).exports;wasm._initialize()}
   c.forEach((v,i)=>wasm.put(100+i,v));extras.forEach((v,i)=>wasm.put(200+i,v))
  }catch(e){return text('simMsg','Local WebAssembly failed. '+e.message)}
 }
 sim={c,hil,seq:0,x:0,y:-380,h:38,speed:16,course:0,roll:0,pitch:3,gamma:0,p:0,q:0,r:0,servo:[0,0,0],seed:23,wp:0,path:[],plan:mission.map(p=>p.slice()),stage:'Pilot',begin:performance.now()};
 simTrace=[];$('startSim').disabled=true;text('simTitle',airnames[c[29]]);text('backend',hil?'ESP32 • HIL locked':'WASM • SITL');simStep()
}
function noiseSim(s){s.seed=(Math.imul(1664525,s.seed)+1013904223)>>>0;return s.seed/2147483648-1}
function simStep(){
 let s=sim;if(!s)return;
 if(s.hil&&!labReady())return stopRun('HIL stopped. Check USB and gate.');
 const params=range(0,10).map(i=>$('dyn'+i));
 if(params.some(e=>!Number.isFinite(e.valueAsNumber)||!e.checkValidity()))return stopRun('Check aircraft and environment limits.');
 s.env=params.map(e=>e.valueAsNumber);
 let cmd=range(0,4).map(i=>+$('stick'+i).value),pad;
 if($('gamepad').checked){
  pad=Array.from(navigator.getGamepads?.()||[]).find(Boolean);
  if(!pad)return stopRun('Select USB Joystick on the TX16S and move a stick, then restart.');
  cmd=cmd.map((x,i)=>{let a=+$('sa'+i).value,v=pad.axes[Math.abs(a)-1]*Math.sign(a);return Math.round(i===3?500*(1+v):1000*v)});
  if(!cmd.every(Number.isFinite))return stopRun('Choose available TX16S axes.')
 }
 text('padInfo',pad?.id||'Sliders active. Use axis selectors for joystick input.');
 let mode=$('simMode').selectedIndex;
 if(mode>4){
  let guide=simGuide(s,mode);
  if(!guide)return stopRun('Add local waypoints in Navigation, then restart.');
  cmd=guide.map(Math.round);mode=3
 }else s.stage=modes[mode];
 cmd.forEach((v,i)=>text('sv'+i,Math.round(v/10)+'%'));
 let faults=+$('rcFail').checked+2*$('imuFail').checked+4*$('backward').checked;
 let roll=s.roll*rad,pitch=s.pitch*rad;
 const jitter=()=>noiseSim(s)*s.env[7]+s.env[8]*Math.sin(2*Math.PI*s.env[9]*s.seq*.02);
 let v=[s.seq,mode,...cmd,faults,...[Math.sin(pitch),-Math.sin(roll)*Math.cos(pitch),-Math.cos(roll)*Math.cos(pitch)].map(x=>Math.round(1000*x+noiseSim(s)*s.env[7])),
 ...[s.p,s.q,s.r].map(x=>Math.round(10*(x+jitter())))];
 s.current=cmd;s.mode=mode;s.faults=faults;s.sent=performance.now();
 if(s.hil){
  simWait=setTimeout(()=>stopRun('HIL reply timeout. Check the board and restart.'),1500);
  send('hil '+v.join(',')).catch(()=>stopRun('HIL transport error.'))
 }else{
  v.forEach((x,i)=>wasm.put(i,x));
  if(!wasm.step())return stopRun('Controller rejected settings or inputs. Check calibration.');
  simAdvance(range(0,13).map(i=>wasm.get(i)))
 }
}
function hilReply(row){
 if(!sim?.hil||row[0]!==sim.seq||row.length!==14||!row.every(Number.isFinite))return;
 clearTimeout(simWait);simAdvance(row.slice(1))
}
function simAdvance(o){
 const s=sim,c=s.c,dt=.004;
 const [mass,span,chord,we,wn,gust,lag]=s.env,area=span*chord,aspect=span/chord;
 let surface=i=>header(c,i)?(o[i]-1400-c[46+i])/350:0;
 let roll=c[29]===1?surface(0)-surface(4):c[12]&&c[29]!==3?(surface(0)-surface(4))*.5:surface(0);
 let pitch=c[29]===1?surface(0)+surface(4):c[29]===2?surface(1)+surface(3):surface(1);
 let yaw=c[29]===2?surface(1)-surface(3):surface(3);
 if(c[29]===3)yaw+=(o[2]-o[4])*.002;
 let power=((c[29]===3?(o[2]+o[4])*.5:o[2])-1000)/1000;
 for(let k=0;k<5&&s.seq>=51;k++){
  [roll,pitch,yaw].forEach((x,i)=>s.servo[i]+=(x-s.servo[i])*dt/(dt+lag*.001));
  let [a,b,d]=s.servo,V=s.speed,A=(s.pitch-s.gamma)*rad;
  const stall=Math.abs(A)>.26,cl=clamp(.1+4.5*A,-1.18,1.23)*(stall?Math.max(.2,1-2.6*(Math.abs(A)-.26)):1);
  const dyn=.6125*V*V*area,lift=dyn*cl,drag=dyn*(.042+cl*cl/(Math.PI*aspect*.8)+.22*Math.sin(A)**2);
  let gain=clamp(dyn/(mass*30),.06,3),t=noiseSim(s)*gust;
  s.p+=dt*((145*a*1.5/span-s.p)*6*gain+13*t);
  s.q+=dt*((84*b-1.6*(s.pitch-s.gamma-3)-s.q)*5*gain+6*t);
  s.r+=dt*((45*d-s.r)*4*gain+2*t);
  s.roll=(s.roll+dt*s.p+540)%360-180;s.pitch=clamp(s.pitch+dt*s.q,-80,80);
  s.gamma=clamp(s.gamma+dt*(lift*Math.cos(s.roll*rad)/mass-9.81*Math.cos(rad*s.gamma))/(rad*V),-75,75);
  s.speed=clamp(V+dt*(.31*9.81*power-drag/mass-9.81*Math.sin(s.gamma*rad)),3,95);
  s.course+=dt*(lift*Math.sin(s.roll*rad)/mass/V+s.r*rad*.3);
  s.x+=dt*(V*Math.sin(s.course)*Math.cos(s.gamma*rad)+we+t);
  s.y+=dt*(V*Math.cos(s.course)*Math.cos(s.gamma*rad)+wn+t);
  s.h+=dt*V*Math.sin(s.gamma*rad);s.stall=stall;
  if(s.h<=0){s.h=0;break}
 }
 const frame={ms:s.seq*20,att:[o[11]/10,o[12]/10,s.p,s.q,s.r],out:o.slice(0,6),cfg:c,axis:[1,1],ch:s.current.map((x,i)=>i===3?1000+x:1500+x/2),mode:o[7]?'MAN':modeCode[s.mode],arm:o[6]?'ARM':'SAFE',gate:'LOCK',reason:reasons[o[7]],link:!(s.faults&1),imu:s.faults&2?'FAIL':'OK',demand:o.slice(8,11).map(x=>x/10),x:s.x,y:s.y,alt:s.h,airspeed:s.speed};
 simTrace.push(frame);if(simTrace.length>18000)simTrace.shift();
 s.seq++;
 if(s.seq%5===1||!s.h){
  s.path.push([s.x,s.y]);if(s.path.length>2400)s.path.shift();
  if(active==='simulator'){
   aircraftView('simPlane',c,s.roll,s.pitch,frame.out);text('simState',frame.reason!=='OK'?frame.reason:s.seq<52?'Virtual arm dwell':s.stall?'STALL':s.stage);
   details('simStats',[['Virtual time / wall rate',(s.seq*.02).toFixed(2)+' s · '+(s.seq*20/Math.max(1,performance.now()-s.begin)).toFixed(2)+'×'],['Altitude / airspeed',s.h.toFixed(1)+' m · '+s.speed.toFixed(1)+' m/s'],['East / north',Math.round(s.x)+' / '+Math.round(s.y)+' m'],['Angles',s.roll.toFixed(1)+'° / '+s.pitch.toFixed(1)+'°'],['Virtual pulses',frame.out.join(' ')]]);
   chart('simPlot',simTrace.slice(-250).map(v=>v.att.slice(2)),30)
  }
  if(active==='analysis')analysisView();if(active==='navLab')drawNav();
  text('simMsg','Virtual aircraft only • '+s.stage+' • '+(s.hil?'USB lockstep · 5 controller ticks per reply':'C++ controller · 250 Hz simulated time'))
 }
 if(s.h<=0)return stopRun('Ground contact • '+(-s.speed*Math.sin(s.gamma*rad)).toFixed(2)+' m/s descent • '+Math.hypot(s.x,s.y).toFixed(1)+' m from origin. No real outputs.');
 simTimer=setTimeout(simStep,Math.max(0,20-(performance.now()-s.sent)))
}
