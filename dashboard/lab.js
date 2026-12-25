// SPDX-License-Identifier: GPL-3.0-only
const factory=[0,0,0,1000,1000,1000,0,0,100,100,100,180,0,0,0,0,0,0,0,0];
let extras=factory.slice(),runningExtras=null,poses={},samplesFFT=[],fftRate=250,fftLabel='',cmp=[null,null],selectedPort=1,reqTune=0,labDirty=false;
function labClear(){
 runningExtras=null;reqTune=0;poses={};extras=factory.slice();labDirty=false;samplesFFT=[];navClear();
 if($('extra')){showTune();text('labResult','Connect a Fix 10 board to read tuning.');text('fftNote','');text('resultAcc','');$('fftPlot').width=0}
 if(sim?.hil)stopRun('USB closed');
}
function labLine(line){
 if(line.startsWith('# HIL ')){hilReply(line.slice(6).split(',').map(Number));return true}
 if(line.startsWith('# LAB_ERROR ')){text('labResult',line.slice(2));if(sim?.hil)stopRun(line);return true}
 if(line.startsWith('# TUNING ')||line.startsWith('# TUNED ')){
  let a=line.split(' ')[2].split(',').map(Number);
  if(a.length!==20||!a.every(Number.isInteger))return true;
  if(line.startsWith('# TUNED ')){text('labResult',a.join()===extras.join()?'Verified in storage. Restart to apply.':'Readback mismatch. Reconnect.');return true}
  runningExtras=a;if(!labDirty){extras=a.slice();showTune();text('labResult','Active values read over USB.')}return true
 }
 if(line.startsWith('# FFT_BUSY')){text('fftNote',line.slice(2));return true}
 if(line.startsWith('# FFT ')){
  let [off,elapsed,worst,...data]=line.slice(6).split(',').map(Number);
  if(!off)samplesFFT=[];
  if(off!==samplesFFT.length||data.length!==48||!data.every(Number.isFinite)){text('fftNote','USB gap. Repeat capture.');return true}
  while(data.length)samplesFFT.push(data.splice(0,6));
  text('fftNote',samplesFFT.length+' / 256 samples');
  if(samplesFFT.length===256){
   fftRate=255e6/elapsed;fftLabel='USB • '+fftRate.toFixed(2)+' Hz • max gap '+worst+' µs';
   if(worst>6000 || Math.abs(fftRate-250)>5){samplesFFT=[];text('fftNote','Irregular sample timing. Repeat capture.');return true}
   drawFFT()
  }return true
 }
 return false
}
function labReady(){return source==='usb'&&fresh()&&[9,10].includes(last.build)&&!last.st?.[1]&&last.gate==='LOCK'&&!last.trip&&last.arm==='SAFE'&&!last.link&&!last.auto}
function drawBoard(s){
 let draft=$('mapMode').selectedIndex||!s,c=draft?cfg:s.cfg;
 let i=range(0,6).find(j=>header(c,j)===selectedPort),n=names(c);
 for(let j=1;j<=8;j++){
  let k=n.findIndex((v,l)=>header(c,l)===j),fill=k<0?'#26384a':k===2||k===4&&c[29]===3?'#ad6632':'#197762';
  $('pad'+j).setAttribute('fill',fill);$('pad'+j).setAttribute('stroke',j===selectedPort?'#f7fafc':'none');
  $('port'+j).classList.toggle('sel',j===selectedPort);$('port'+j).style.background=fill
 }
 details('connector',[['J'+selectedPort+' · '+(draft?'draft':'active'),n[i]||'Unassigned'],['ESP32 GPIO',[21,5,6,7,8,9,10,11][selectedPort-1]],['Calculated / gate',(!draft&&i!=null?s.out[i]+' µs':'—')+' / '+(s?.gate||'offline')]])
 let lq=s?.link?s.lq:0;
 const checks=[['IMU',s?.cal===500&&['OK','HOLD'].includes(s.imu)],['Nose learned',!!s?.axis[0]],['Control frames',!!s?.link],['Link quality ≥ 80%',lq>=80],['Valid map / applied',!!s&&!problem(c)&&!s.pending&&!dirty],['Disarmed / gate locked',s?.arm==='SAFE'&&s.gate==='LOCK'&&!s.trip],['Barometer',!!s?.bar],['Onboard magnetometer',!!s?.mag],['M80Q position',!!s?.gps?.[0]],['Calibrated external compass',s?.qmc?.[3]>=0]];
 $('checkList').innerHTML=checks.map(([k,v])=>'<div class="detail">'+k+'<b class="'+(v?'good':'warn')+'">'+(!s?'—':v?'OK':'CHECK')+'</b></div>').join('');
 let m=s?.perf;
 details('timing',m?[['Rate • last 250 ticks',m[8]?(250e6/m[8]).toFixed(2)+' Hz':'Starting'],['Work • mean / peak',m[1]+' / '+m[2]+' µs'],['Longest interval',m[3]+' µs'],['Gaps > 6 ms / work ≥ 4 ms',m[4]+' / '+m[5]],['Minimum stack / free heap',m[6]+' / '+m[7]+' B'],['Ticks since boot',m[0]]]:[['Timing','Waiting for Fix 10']]);
 chart('lqPlot',trend.map(x=>x.link?[x.lq,x.rssi]:[null,null]),100);
 let drop=trend.slice(-20).some(x=>x.link&&x.lq>lq+15);
 text('linkHint',!s?.link?'No live receiver':(drop||lq<80?'Degrading • ':'')+'LQ '+lq+'% / RSSI '+s.rssi+' dBm / SNR '+s.snr+' dB')
}
let trend=[],priorTab='',lastFrame=null;
const faceNames=['+X','−X','+Y','−Y','+Z','−Z'];
function showTune(){
 $('extra').innerHTML=['Roll gain %','Pitch gain %','Yaw gain %','Blend ms','Twin yaw mix %'].map((name,i)=>'<label>'+name+'<input id="ext'+i+'" type="number" min="'+(i<3?20:0)+'" max="'+(i<3?180:i===3?600:30)+'" value="'+extras[8+i]+'"></label>').join('');
 for(let j=0;j<5;j++)$('ext'+j).oninput=e=>{extras[8+j]=e.target.valueAsNumber;labDirty=true};
 text('trimResult','Roll '+(extras[6]/100).toFixed(2)+'° · pitch '+(extras[7]/100).toFixed(2)+'°');
 $('magAngle').value=extras[19];text('accValues','Bias '+extras.slice(0,3).join(' / ')+' mg · spans '+extras.slice(3,6).join(' / ')+' mg');
 faceNames.forEach((n,j)=>text('face'+j,n+(poses[j]?' ✓':'')))
}
function steady(){
 let a=trend.slice(-12);
 if(!labReady()||a.length!==12||a.at(-1).ms-a[0].ms>1700||a.some((s,i)=>!s.raw||s.sampleAge>30||s.cal!==500||s.gate!=='LOCK'||s.link||Math.hypot(...s.raw.slice(3))>98||i&&s.ms<=a[i-1].ms))throw Error('Need 12 fresh, still, locked USB frames.');
 let avg=range(0,3).map(i=>a.reduce((sum,s)=>sum+s.raw[i],0)/12/4096);
 if(a.some(s=>avg.some((x,i)=>Math.abs(s.raw[i]/4096-x)>.025)))throw Error('Motion detected. Hold still.');
 return avg
}
function calibrateFace(j){
 try{
  let a=steady(),k=j>>1;
  if(a[k]*(j%2?-1:1)<.8||a.some((x,i)=>i!==k&&Math.abs(x)>.16))throw Error('Wrong face or too much tilt.');
  poses[j]=a[k];showTune();text('resultAcc',faceNames[j]+' captured · '+a[k].toFixed(4)+' g')
 }catch(e){text('resultAcc',e.message)}
}
function solveFaces(){
 if(Object.keys(poses).length!==6)return text('resultAcc','Capture all six signed axes.');
 let b=range(0,3).map(i=>Math.round(500*(poses[2*i]+poses[2*i+1]))),g=range(0,3).map(i=>Math.round(500*(poses[2*i]-poses[2*i+1])));
 if(b.some(x=>Math.abs(x)>150)||g.some(x=>x<800||x>1200))return text('resultAcc','Scale or bias exceeds limits.');
 extras.splice(0,8,...b,...g,0,0);labDirty=true;showTune();text('resultAcc','Draft calculated. Save and restart before level trim.')
}
function fftValues(a){
 const n=a.length,mean=a.reduce((s,x)=>s+x,0)/n,r=a.map((x,i)=>(x-mean)*(.5-.5*Math.cos(2*Math.PI*i/(n-1)))),im=a.map(()=>0);
 for(let i=1,j=0;i<n;i++){let k=n>>1;while(j&k){j^=k;k>>=1}j^=k;if(i<j)[r[i],r[j]]=[r[j],r[i]]}
 for(let q=2;q<=n;q*=2)for(let b=0;b<n;b+=q)for(let j=0;j<q/2;j++){
  let i=b+j,k=i+q/2,t=-2*Math.PI*j/q,c=Math.cos(t),s=Math.sin(t),x=r[k]*c-im[k]*s,y=r[k]*s+im[k]*c;
  r[k]=r[i]-x;im[k]=im[i]-y;r[i]+=x;im[i]+=y
 }
 return r.slice(0,n/2+1).map((x,i)=>(!i||i===n/2?2:4)*Math.hypot(x,im[i])/(n-1))
}
function drawFFT(){
 if(samplesFFT.length!==256)return;
 let j=$('fftAxis').selectedIndex,v=fftValues(samplesFFT.map(a=>a[j]/(j<3?4096:32.768))),m=Math.max(...v.slice(1)),i=v.indexOf(m,1);
 let [g,w,h]=canvas('fftPlot');g.fillStyle='#adc3db';g.font='11px Consolas';
 for(let k=0;k<=4;k++){let x=12+(w-45)*k/4;g.fillText((fftRate*k/8).toFixed(0),x,h-7);g.fillStyle='#294155';g.fillRect(x,8,1,h-32);g.fillStyle='#adc3db'}
 v.forEach((x,k)=>{g.fillStyle=k===i?'#ffbd77':'#5cd6b8';let y=(h-36)*x/(m||1);g.fillRect(12+k*(w-45)/128,h-25-y,Math.max(1,(w-45)/128-.5),y)});
 text('fftNote',fftLabel+' · peak '+(i*fftRate/256).toFixed(2)+' Hz · '+m.toFixed(4)+(j<3?' g':' °/s'))
}
function analysisView(){
 let i=$('pidAxis').selectedIndex,rows=[trend,simTrace,log][$('pidSource').selectedIndex];
 let p=rows.slice(-400).map(x=>x.mode==='ACRO'&&x.demand&&x.arm==='ARM'?[x.demand[i],x.att[2+i]]:[null,null]),valid=p.filter(a=>a.every(Number.isFinite));
 chart('pidPlot',p,10);text('pidNote',valid.length?'RMS error '+Math.sqrt(valid.reduce((s,[a,b])=>s+(a-b)**2,0)/valid.length).toFixed(2)+' °/s · '+valid.length+' samples':'Waiting for armed Acro samples');
}
function overlayLogs(){
 if(!cmp.every(Boolean))return;
 let idx=$('metric').selectedIndex,max=Math.max(...cmp.map(a=>a.at(-1).ms-a[0].ms)),at=[0,0];
 let rows=range(0,480).map(k=>cmp.map((a,i)=>{
  let t=a[0].ms+max*k/479;
  if(t>a.at(-1).ms)return null;
  while(at[i]+1<a.length&&a[at[i]+1].ms<=t)at[i]++;
  return a[at[i]].att[idx]
 }));chart('comparePlot',rows,1);
 text('compareResult','0 – '+(max/1000).toFixed(2)+' s · '+cmp.map((a,i)=>'AB'[i]+' peak '+a.reduce((m,s)=>Math.max(m,Math.abs(s.att[idx])),0).toFixed(2)).join(' / '))
}
function compareCfg(){
 let options=[cfg,saved,...profileList().map(x=>x.cfg)],a=options[$('profA').selectedIndex],b=options[$('profB').selectedIndex];
 if(problem(a)||problem(b))return;
 let namesList=['Roll input','Pitch input','Throttle input','Yaw input','Switch channel','Low mode','Mid mode','High mode',...['Port','Pilot reverse','Feedback reverse'].flatMap(x=>names(a).slice(0,5).map(n=>x+' · '+n)),'Max bank','Max pitch','Roll rate','Pitch rate','Yaw rate','Gain','Airframe','Flap port','Flap channel','Flap reverse','Differential','Nose','Timeout','Telemetry',...axes.flatMap(x=>['P','I','D'].map(k=>x+' '+k)),...['Trim','Negative travel','Positive travel','Scale'].flatMap(x=>names(a).map(n=>x+' · '+n)),'Secondary pilot','Secondary correction'];
 const val=(c,i)=>i>=5&&i<=7?modes[c[i]]:i===29?airnames[c[i]]:i>=46&&i<52?c[i]-100+' µs':i>=52&&i<64?c[i]*5+' µs':c[i];
 let rows=a.map((x,i)=>x===b[i]?null:[namesList[i],val(a,i),val(b,i)]).filter(Boolean);
 $('profileDiff').innerHTML=rows.length?table(['Setting','A','B'],rows):'<p>Identical aircraft maps</p>'
}
