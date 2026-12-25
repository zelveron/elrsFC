// SPDX-License-Identifier: GPL-3.0-only
// A test-only Web Serial adapter forwards allowlisted messages to the real board.
// Browser plant -> sensor vector -> locked ESP32 -> six calculated pulses -> plant.
const {chromium}=require('playwright'),path=require('node:path'),assert=require('node:assert/strict');
const child=require('node:child_process'),readline=require('node:readline');
(async()=>{
 const b=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined,headless:true});
 let bridge;
 try{
  const p=await b.newPage({viewport:{width:1420,height:980}});p.setDefaultTimeout(12000);
  const errors=[];p.on('pageerror',e=>errors.push(e.message));p.on('dialog',dlg=>dlg.accept());
  await p.goto(require('url').pathToFileURL(path.resolve('dist/MiniR1-USB.html')).href);
  await p.exposeFunction('toBoard',line=>{if(bridge?.stdin.writable)bridge.stdin.write(line)});
  await p.evaluate(()=>{
   const device={readable:new ReadableStream({start(c){window.pushLine=line=>c.enqueue(new TextEncoder().encode(line+'\n'))}}),
    writable:new WritableStream({write(v){return window.toBoard(new TextDecoder().decode(v))}}),open:async()=>{},close:async()=>{}};
   Object.defineProperty(navigator,'serial',{value:{requestPort:async()=>device}})
  });
  await p.click('#connect');
  bridge=child.spawn(process.env.R1_PYTHON||'python',['-IBu','tests/hil_port.py',process.argv[2]||'3'],{stdio:['pipe','pipe','inherit']});
  const lines=readline.createInterface({input:bridge.stdout});let replies=0;
  lines.on('line',line=>{if(line.startsWith('# HIL '))replies++;p.evaluate(l=>window.pushLine(l),line).catch(()=>{})});
  await p.waitForFunction(()=>ready&&labReady()&&!!runningExtras);
  await p.click('[data-tab="analysis"]');await p.click('#getFFT');await p.waitForFunction(()=>samplesFFT.length===256);
  console.log(await p.textContent('#fftNote'));
  await p.click('[data-tab="simulator"]');await p.selectOption('#engine',{index:1});await p.selectOption('#simMode',{index:2});
  await p.fill('#stick0','180');await p.click('#startSim');
  await p.waitForFunction(()=>simTrace.length>95&&simTrace.at(-1).arm==='ARM');
  await p.fill('#stick0','0');
  await p.waitForFunction(()=>simTrace.length>145);
  if(process.env.R1_SHOTS)await p.screenshot({path:path.join(process.env.R1_SHOTS,'real-hil.png')});
  await p.check('#imuFail');await p.waitForFunction(()=>simTrace.at(-1)?.reason==='IMU');
  await p.check('#rcFail');await p.waitForFunction(()=>simTrace.at(-1)?.reason==='NO_LINK');
  await p.click('#stopSim');
  const final=await p.evaluate(()=>({gate:last.gate,trip:last.trip,locked:last.hil,perf:last.perf,arm:last.arm,
   n:simTrace.length,bank:Math.max(...simTrace.map(f=>f.att[0])),end:simTrace.at(-1).arm}));
  console.log(JSON.stringify(final));assert.equal(final.gate,'LOCK');assert.equal(final.trip,0);assert.equal(final.locked,1);
  assert.equal(final.arm,'SAFE');assert.equal(final.end,'SAFE');assert(final.bank>1);
  assert.deepEqual(errors,[]);
  await p.click('[data-tab="board"]');
  if(process.env.R1_SHOTS)await p.screenshot({path:path.join(process.env.R1_SHOTS,'real-pcb.png'),fullPage:true});
  console.log('PASS live closed loop through USB',replies);
 }finally{if(bridge)bridge.stdin.end();await b.close()}
})().catch(e=>{console.error(e);process.exitCode=1})
