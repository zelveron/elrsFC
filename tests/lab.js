// SPDX-License-Identifier: GPL-3.0-only
const {chromium}=require('playwright'),path=require('node:path'),assert=require('node:assert/strict');
(async()=>{
 const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined,headless:true});
 try{
 const p=await browser.newPage({viewport:{width:1400,height:915}}),errors=[];
 p.on('pageerror',e=>{errors.push(String(e));console.error(e.message)});p.setDefaultTimeout(4200);
 await p.goto(require('url').pathToFileURL(path.resolve('dist/MiniR1-USB.html')).href);
 const go=async key=>p.click('[data-tab="'+key+'"]');
 await p.click('#demo');await p.waitForFunction(()=>!!last);
 assert.equal(await p.evaluate(()=>all('[id]').length-new Set(all('[id]').map(x=>x.id)).size),0);
 for(const width of [390,1400]){
  await p.setViewportSize({width,height:915});
  for(const key of ['board','calib','analysis','simulator','navLab','updater']){
   await go(key);assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth+1),key+' overflow '+width);
   if(width===1400&&process.env.R1_SHOTS)await p.screenshot({path:path.join(process.env.R1_SHOTS,key+'.png')})
  }
 }
 await go('board');await p.click('#pad3');assert.match(await p.textContent('#connector'),/Throttle/);
 await go('analysis');await p.click('#testFFT');assert.match(await p.textContent('#fftNote'),/peak 31.25/);
 await go('air');await p.selectOption('#frameForm [data-i="29"]','3');
 assert(await p.evaluate(()=>cfg[12]&&!problem(cfg)));
 await go('analysis');await p.click('#compareProfiles');assert.match(await p.textContent('#profileDiff'),/Airframe/);
 await go('navLab');await p.click('#addWp');assert.equal(await p.evaluate(()=>mission.length),1);
 await go('simulator');await p.selectOption('#simMode',{index:2});await p.fill('#stick0','320');
 await p.click('#startSim');await p.waitForFunction(()=>simTrace.length>62);
 assert(await p.evaluate(()=>simTrace.at(-1).arm==='ARM'&&simTrace.at(-1).demand[0]>0&&simTrace.at(-1).out[4]>1000));
 await p.check('#imuFail');await p.waitForFunction(()=>simTrace.at(-1).reason==='IMU');
 await p.check('#rcFail');await p.waitForFunction(()=>simTrace.at(-1).reason==='NO_LINK');
 assert(await p.evaluate(()=>simTrace.at(-1).out[4]===1000));
 await p.click('#stopSim');await p.uncheck('#imuFail');await p.uncheck('#rcFail');
 await go('air');await p.click('#discard');
 await go('simulator');
 let results=await p.evaluate(()=>{
  let tests=[];
  for(let m of [0,1,2,3,4,5,6,7]){
   $('simMode').selectedIndex=m;$('stick0').value=0;
   let initial=active;active='none';startRun();
   for(let i=0;i<2100&&sim;i++){clearTimeout(simTimer);simStep()}
   const a=simTrace.at(-1);
   tests.push([m,simTrace.length,a?.arm,a?.reason,Math.round(a?.alt),Math.round(a?.x),Math.round(a?.y),$('simMsg').textContent.slice(0,65),simTrace.every(x=>validRow(x)&&Number.isFinite(x.alt))]);stopRun('Finished');active=initial
  }
  return tests
 });
 console.log(results);assert(results.every(row=>row.at(-1)&&row[2]==='ARM'));
 assert(results[5][7].includes('Orbit') && results[6][7].includes('Home') && results[7][7].includes('Ground contact'));
 await go('calib');assert(await p.isDisabled('#saveLab'));
 await p.evaluate(()=>{poses={0:1,1:-1,2:1,3:-1,4:1,5:-1};solveFaces()});
 assert.match(await p.textContent('#resultAcc'),/Draft calculated/);
 await go('navLab');
 assert(await p.evaluate(()=>{let f={...last,gps:[1,412345678,293456789,16,10,272,9,1.2,-1,123456,1,0,22,1,346,1,1],qmc:[123,-456,789,20]};last=f;navTrack(f);drawNav();return $('gpsData').textContent.includes('41.2345678')&&$('compassData').textContent.includes('20.0')}));
 assert(await p.evaluate(()=>{last.qmc=[120,90,-100,17.4,14];drawNav();return $('compassData').textContent.includes('IST8310')}));
 await go('simulator');
 const check=await p.evaluate(()=>{
  const initial=active;active='none';
  Object.defineProperty(navigator,'getGamepads',{value:()=>[{id:'TX16S fixture',axes:[.125,0,-.04,0]}]});
  $('gamepad').checked=true;$('simMode').selectedIndex=2;
  [2,1.55,.21,3,1,1.5,95,.3,1.0,35].forEach((v,i)=>$('dyn'+i).value=v);
  const traces=[];
  for(let k=0;k<2;k++){
   $('sa0').value=k?'-1':'1';$('backward').checked=!!k;startRun();
   for(let i=0;i<118&&sim;i++){clearTimeout(simTimer);simStep()}
   traces.push(simTrace.slice());stopRun('Test');
  }
  $('pidSource').selectedIndex=1;analysisView();active=initial;
  return {roll:traces.map(t=>t.at(-1).demand[0]),data:traces.map(t=>t.slice(-20)),pid:$('pidNote').textContent,pad:$('padInfo').textContent}
 });
 assert(check.roll[0]>0&&check.roll[1]<0);assert.match(check.pid,/RMS error [0-9]/);
 assert.match(check.pad,/TX16S fixture/);
 await go('analysis');
 for(const [i,id] of ['runA','runB'].entries()){
  await p.setInputFiles('#'+id,{name:id+'.json',mimeType:'application/json',buffer:Buffer.from(JSON.stringify({format:'R1-log6',frames:check.data[i]}))})
 }
 await p.waitForFunction(()=>$('compareResult').textContent.includes('B peak'));
 console.log('PASS simulated gamepad axis signs, disturbed flight, PID chart and dual log import');
 assert.deepEqual(errors,[]);
 console.log('PASS six new tabs, two sizes, connector selection, FFT, twin, profile diff, calibration, GPS, compass and virtual flight');
 }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1})
