function labInit(){
 $('pcb').innerHTML='__BOARD_SVG__';
 $('ports').innerHTML=range(1,8).map(j=>'<button id="port'+j+'">J'+j+'</button>').join('');
 for(let j=1;j<=8;j++)$('pad'+j).onclick=$('port'+j).onclick=()=>{selectedPort=j;drawBoard(last)};
 $('mapMode').onchange=()=>drawBoard(last);
 $('faces').innerHTML=faceNames.map((n,j)=>'<button id="face'+j+'">'+n+'</button>').join('');
 faceNames.forEach((n,j)=>$('face'+j).onclick=()=>calibrateFace(j));
 $('wipeFaces').onclick=()=>{poses={};showTune();text('resultAcc','')};$('solve').onclick=solveFaces;
 $('trimIt').onclick=()=>{
  try{
   steady();if(!last.axis[0]||!runningExtras||extras.slice(0,6).join()!==runningExtras.slice(0,6).join())throw Error('Check nose and apply calibration first.');
   let trims=[0,1].map(i=>runningExtras[6+i]+Math.round(100*trend.slice(-12).reduce((s,x)=>s+x.att[i],0)/12));
   if(trims.some(x=>Math.abs(x)>800))throw Error('Trim beyond 8°. Check orientation.');
   extras.splice(6,2,...trims);labDirty=true;showTune();text('resultAcc','Level measured. Save and restart.')
  }catch(e){text('resultAcc',e.message)}
 };
 $('trimZero').onclick=()=>{extras[6]=extras[7]=0;labDirty=true;showTune()};
 $('defaultsLab').onclick=()=>{extras=factory.slice();labDirty=true;showTune()};
 $('reread').onclick=()=>{if(labReady()){labDirty=false;send('tuning')}};
 $('saveLab').onclick=async()=>{
  if(!labReady()||!runningExtras)return text('labResult','Connect a locked Fix 10 board over USB with radio off.');
  if(!extras.every(Number.isInteger)||all('#extra input').some(x=>!x.checkValidity()))return text('labResult','Check numeric input limits.');
  if(!confirm('Store calibration and tuning? Outputs will stay locked until reset.'))return;
  text('labResult','Waiting for readback…');await send('tune9 '+extras.join(','))
 };
 $('fftAxis').innerHTML=['Accel X','Accel Y','Accel Z','Gyro X','Gyro Y','Gyro Z'].map(x=>'<option>'+x+'</option>').join('');
 $('fftAxis').onchange=drawFFT;
 $('testFFT').onclick=()=>{samplesFFT=range(0,256).map(i=>Array(6).fill(100*Math.sin(Math.PI*i/4)));fftRate=250;fftLabel='Synthetic reference';drawFFT()};
 $('getFFT').onclick=()=>{if(!labReady())return text('fftNote','Use USB with outputs locked, radio off and IMU ready.');text('fftNote','Capturing…');send('spectrum')};
 ['runA','runB'].forEach((id,i)=>inputFile(id,32000000,x=>{
  if(x.format!=='R1-log6'||!Array.isArray(x.frames)||!x.frames.length||x.frames.length>18000||!x.frames.every((f,k)=>validRow(f)&&f.att.length>=5&&(!k||f.ms>=x.frames[k-1].ms)))throw Error('Check blackbox format and timestamps');
  cmp[i]=x.frames;overlayLogs()
 }));
 $('metric').onchange=overlayLogs;$('pidAxis').onchange=$('pidSource').onchange=analysisView;
 $('compareProfiles').onclick=compareCfg;
 simInit();navInit();updaterInit();showTune()
}
function labRender(s){
 let changed=priorTab!==active;priorTab=active;
 if(!s){trend=[];lastFrame=null;latestFix=null}
 if(s&&lastFrame!==s){
  if(lastFrame&&s.ms<lastFrame.ms)trend=[];
  trend.push(s);if(trend.length>400)trend.shift();lastFrame=s;
  if([9,10].includes(s.build)&&source==='usb'&&!runningExtras&&(!reqTune||performance.now()-reqTune>3000)){reqTune=performance.now();send('tuning').catch(()=>{})}
  navTrack(s)
 }
 if(active==='board')drawBoard(s);
 if(active==='calib'){
  text('gravity',s?.raw?s.raw.slice(0,3).map((v,i)=>'XYZ'[i]+' '+(v/4096).toFixed(3)+' g').join('   '):'Waiting for raw IMU');
  text('filterInfo',s?.hz?'Adaptive gyro cutoff '+s.hz+' Hz':'Filter requires Fix 10');
  $('saveLab').disabled=!labReady()||!runningExtras
 }
 if(active==='analysis'){
  if(changed){
   $('profA').innerHTML=$('profB').innerHTML=['Draft','Saved on board',...profileList().map(x=>x.name)].map(x=>'<option>'+esc(x)+'</option>').join('');
   $('profB').selectedIndex=1;compareCfg();drawFFT();overlayLogs()
  }analysisView()
 }
 if(active==='navLab')drawNav();
 if(active==='simulator'&&!sim)aircraftView('simPlane',cfg,0,0);
}
