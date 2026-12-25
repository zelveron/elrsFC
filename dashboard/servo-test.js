// SPDX-License-Identifier: GPL-3.0-only
// One heartbeat per new telemetry frame. The board enforces its own expiry,
// pulse bounds, ARM inhibit and motor isolation independently of the page.
let stSession=null,stSweep=null,stMapKey='',stValues=Array(6).fill(0),stMessage='',stPending=false;
const stCauses=['','Stopped','USB heartbeat expired','Receiver state changed or data expired','Interlock or conflicting command','Stale or invalid command','Check CH5, idle throttle and Manual','Two-minute limit reached','Motor pin check failed'];
function stMotor(c,i){return i===2||(i===4&&c[29]===3)}
function stMotorList(c){return range(0,6).filter(i=>stMotor(c,i)).map(i=>'J'+header(c,i)).join(' + ')}
function stSurfaceList(c){return range(0,6).filter(i=>header(c,i)&&!stMotor(c,i))}
function stUs(c,i,value){
 const travel=Math.round(5*c[(value<0?52:58)+i]*c[64+i]/100);
 return 1400+c[46+i]+Math.sign(value)*Math.round(Math.abs(value)*travel/1000)
}
function stRemote(s){return s?.st?.[1]===1||s?.st?.[1]===2}
function stBlock(s,session=false){
 if(source!=='usb'||!port||!s||!ready)return 'Connect the board over USB to test physical servos.';
 if(s.build!==10||!Array.isArray(s.st)||!s.st[0])return 'Install Fix 10 on the board first.';
 if(performance.now()-stamp>330)return 'Waiting for fresh USB data.';
 if(document.hidden||active!=='servoTest')return 'Keep Servo Test visible.';
 if(saving||dirty||labDirty||s.pending||problem(s.cfg)||saved.join()!==s.cfg.join())return 'Apply or discard edits and restart if required.';
 if(s.hil||sim||ram||s.auto||s.saved||s.trip)return 'End simulation, clear stored PWM permission and check faults before testing.';
 if(s.state==='WIFI'||s.state==='AP_START')return 'Setup mode locks the outputs. With servo power off, tap SW2 and start before the 60 s Wi-Fi timeout.';
 if(s.cal!==500||!['OK','HOLD'].includes(s.imu)||s.att.slice(0,2).some(a=>Math.abs(a)>=10))return 'Wait for calibration and keep the board level within 10°.';
 if(s.arm==='ARM'||(!session&&(s.gate!=='LOCK'||stRemote(s))))return 'Disarm and confirm that the gate is locked.';
 const tx=$('stInput').value==='1';
 if(tx){
  if(!s.link||s.state!=='RC'||s.mode!=='MAN'||s.ch[4]<900||s.ch[4]>=1193)return 'Connect ELRS, select Manual and keep CH5 low.';
  let throttle=s.ch[s.cfg[2]-1];if(!throttle||(s.cfg[15]?3000-throttle:throttle)>1040)return 'Keep throttle at the configured idle endpoint.';
  if(s.cfg[30]&&!s.ch[s.cfg[31]-1])return 'Wait for the mapped flap channel.';
 }else if(s.link||!['WAIT','BIND'].includes(s.state))return 'Switch off the transmitter for sliders, or choose Live ELRS.';
 if(!$('stConfirm').checked)return 'Check the safety box after preparing the bench.';
 return ''
}
function stResetMotion(){stValues.fill(0);stSweep=null}
function stEnd(reason,notify=true){
 const owned=!!stSession;
 stSession=null;stResetMotion();$('stConfirm').checked=false;stMessage=reason||'';
 if(notify&&source==='usb'&&port&&(owned||stRemote(last)))send('ststop').catch(()=>{});
 if(active==='servoTest')stDraw(last)
}
function stClear(){$('stLimit').value='250';$('stInput').value='0';stSession=null;stMapKey='';stMessage='';stResetMotion();$('stConfirm').checked=false}
function stBegin(){
 if(stSession||stBlock(last))return;
 stMessage='';stResetMotion();
 let a=stSession={id:last.st[0],mode:+$('stInput').value,limit:+$('stLimit').value,t:performance.now(),stamp:last.ms,seen:false};
 stDraw(last);
 send('stbegin '+[a.id,a.stamp,a.mode].join(',')).catch(()=>{if(stSession===a)stEnd('USB start failed.')})
}
function stSet(i,v){
 if(!stSession||stSession.mode||last?.st?.[1]!==2)return;
 if(stSweep)stValues[stSweep.i]=0;
 stSweep=null;
 stValues[i]=clamp(Math.round(v),-stSession.limit,stSession.limit);stDraw(last)
}
function stCycle(i){
 if(!stSession||stSession.mode||last?.st?.[1]!==2)return;
 let cancel=stSweep?.i===i;stResetMotion();
 if(!cancel)stSweep={i,t:performance.now(),ms:+$('stRate').value*1000};
 stDraw(last)
}
function stFrame(s){
 const a=stSession;
 if(!a)return;
 const why=stBlock(s,true);
 if(why||s.st[0]!==a.id||Number($('stInput').value)!==a.mode)return stEnd(why||stCauses[s.st?.[2]]||'Session changed.',stRemote(s));
 if(!stRemote(s)){
  if(a.seen||performance.now()-a.t>550)stEnd('No active session confirmed.');
  return
 }
 if(s.st[3]!==a.mode||!['TEST','LOCK'].includes(s.gate))return stEnd('Unexpected output state.');
 a.seen=true;
 if(s.ms===a.stamp||stPending)return;
 a.stamp=s.ms;
 if(stSweep){
  let q=((performance.now()-stSweep.t)%stSweep.ms)/stSweep.ms;
  stValues[stSweep.i]=Math.round(a.limit*(q<.25?4*q:q<.75?2-4*q:4*q-4));
 }
 const values=a.mode||s.st[1]!==2?Array(6).fill(0):stValues;
 stPending=true;
 send('stset '+[a.id,a.stamp,...values].join(',')).catch(()=>{if(stSession===a)stEnd('USB write failed.')}).finally(()=>{stPending=false})
}
function stDraw(s){
 if(active!=='servoTest')return;
 const isUsb=source==='usb'&&s?.build===10&&s?.st;
 const c=s?.cfg||cfg,a=stSession,tx=$('stInput').value==='1',live=!!isUsb&&stRemote(s),running=!!a&&live&&s.st[1]===2&&s.gate==='TEST'&&s.st[0]===a.id;
 const locked=!!a||live,canMove=running&&!tx,limit=tx?1000:+$('stLimit').value;
 const labels=names(c),indices=stSurfaceList(c),key=c.join()+','+limit;
 if(key!==stMapKey){
  stMapKey=key;
  $('stCards').innerHTML=indices.map(i=>'<article><div class="title"><div class="stActions"><span class="stChip">J'+header(c,i)+'</span><b>'+esc(labels[i])+'</b></div><span class="stRead" id="stRead'+i+'">—</span></div>'+
   '<div class="stRail"><input type="range" aria-label="'+esc(labels[i])+' target" min="-'+limit+'" max="'+limit+'" step="1" value="0" id="stSlide'+i+'" disabled><div class="stRange"><span>'+stUs(c,i,-limit)+'</span><span>'+stUs(c,i,0)+' µs</span><span>'+stUs(c,i,limit)+'</span></div></div><div class="stTrack"><b id="stMark'+i+'"></b></div><small id="stNow'+i+'"></small>'+
   '<div class="stKeys"><button disabled id="stMin'+i+'">Min</button><button disabled id="stMid'+i+'">Center</button><button disabled id="stMax'+i+'">Max</button><button disabled id="stSweep'+i+'">Sweep</button></div></article>').join('');
  for(let i of indices){
   $('stSlide'+i).oninput=e=>stSet(i,+e.target.value);
   $('stMin'+i).onclick=()=>stSet(i,-limit);$('stMid'+i).onclick=()=>stSet(i,0);$('stMax'+i).onclick=()=>stSet(i,limit);
   $('stSweep'+i).onclick=()=>stCycle(i)
  }
 }
 text('stGate',!isUsb?'Preview only':live?(running?'Servo outputs on':s.gate==='TEST'?'Test active':'Checking interlocks'):a?'Starting…':s.gate==='LOCK'?'Outputs locked':'Gate '+s.gate);
 text('stSafety',stMotorList(c)+(isUsb&&s.st[1]?' · No PWM':isUsb?' · Reserved':' · Preview'));
 text('stMap',isUsb?'Running map · '+indices.length+' surfaces':'Preview · No motion');
 text('stSetupText',tx?'Use Manual with CH5 low and throttle idle. The sticks drive the saved mixer at full configured travel. Keep the board level.':'Transmitter off. Start at 25% and check for binding before using 100% for endpoints. Sliders command each physical servo independently.');
 for(let k of ['stInput','stLimit','stConfirm'])$(k).disabled=locked;
 $('stRate').disabled=!!stSweep;$('stLimitLabel').hidden=$('stRateLabel').hidden=tx;
 $('stAll').disabled=!canMove;$('stHalt').disabled=!locked;
 $('stStart').disabled=!!locked||!!stBlock(s);
 text('stTime',a?Math.max(0,120-Math.floor((performance.now()-a.t)/1000))+' s remaining':isUsb&&!s.st[1]&&!s.packets&&['WAIT','BIND'].includes(s.state)&&s.ms<60000?Math.ceil((60000-s.ms)/1000)+' s before Wi-Fi':'2 min maximum');
 text('stReason',a?(running?'Testing · Esc or Stop cuts all signal outputs.':'Keep the board still while the interlocks are checked.'):
  live?'Test active. Press Stop before restarting.':[stMessage||stCauses[s?.st?.[2]]||'',stBlock(s)].filter(Boolean).join(' · ')||'Ready. Enabling will center all assigned surfaces.');
 for(const i of indices){
  const mid=stUs(c,i,0),us=running?s.out[i]:mid;
  const sign=us>mid?1:-1,span=Math.abs(stUs(c,i,sign*limit)-mid);
  const fraction=clamp((us-mid)/Math.max(1,span),-1,1);
  const slider=$('stSlide'+i);
  slider.disabled=!canMove;let v=tx?Math.round(fraction*limit):stValues[i];if(+slider.value!==v)slider.value=v;
  for(let k of ['stMin','stMid','stMax','stSweep'])$(k+i).disabled=!canMove;
  text('stRead'+i,running?us+' µs':'—');
  $('stMark'+i).style.left=(50+50*fraction)+'%';
  text('stNow'+i,running?(tx?'Live mixer':('Target '+stUs(c,i,v)+' µs'))+' · '+(us-mid>=0?'+':'')+(us-mid)+' µs from center':'No test pulse');
  text('stSweep'+i,stSweep?.i===i?'End sweep':'Sweep');$('stSweep'+i).classList.toggle('selected',stSweep?.i===i)
 }
}
function stInit(){
 $('stStart').onclick=stBegin;
 $('stAll').onclick=()=>{stResetMotion();stDraw(last)};
 $('stHalt').onclick=()=>stEnd('Stop requested.');
 for(let k of ['stInput','stLimit','stConfirm'])$(k).onchange=()=>{stMessage='';stResetMotion();stDraw(last)};
 const abort=()=>{if(stSession)stEnd('Test stopped. Recheck the bench to restart.')};
 window.addEventListener('blur',abort);window.addEventListener('pagehide',abort);
 document.addEventListener('visibilitychange',()=>{if(document.hidden)abort()});
 document.addEventListener('keydown',e=>{if(e.key==='Escape'&&active==='servoTest'&&(stSession||stRemote(last))){e.preventDefault();stEnd('Stop requested.')}});
 setInterval(()=>{if(stSession&&(!last||performance.now()-stamp>330||performance.now()-stSession.t>120000))abort()},65)
}
