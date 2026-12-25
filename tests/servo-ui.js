// SPDX-License-Identifier: GPL-3.0-only
// The browser sees an in-memory serial device only. No hardware writes.
const {chromium}=require('playwright'),assert=require('node:assert/strict'),path=require('node:path');
(async()=>{
 const b=await chromium.launch({headless:true,executablePath:process.env.CHROME_BIN||undefined});
 const p=await b.newPage({viewport:{width:1390,height:930}}),errors=[];
 p.on('pageerror',e=>{errors.push(String(e));console.error(e)});p.setDefaultTimeout(4000);
 try{
  await p.goto(require('url').pathToFileURL(path.resolve('dist/MiniR1-USB.html')).href);
  const go=k=>p.click('[data-tab="'+k+'"]');
  await go('servoTest');assert(await p.isDisabled('#stStart'));
  await p.click('#demo');await p.waitForFunction(()=>last?.r1===6);assert(await p.isDisabled('#stStart'));
  const frame=await p.evaluate(()=>({...last,ms:3000,state:'WAIT',build:10,st:[3571234567,0,0,0],arm:'SAFE',
        gate:'LOCK',link:0,mode:'NONE',request:'NONE',reason:'NO_LINK',att:[0,0,0,0,0],pending:0,hil:0,ch:Array(12).fill(0)}));
  await p.click('#demo');
  await p.evaluate(f=>{
   window.writes=[];window.f=f;
   let push,send=t=>push.enqueue(new TextEncoder().encode(t+'\n')),lastMove=0;
   const device={readable:new ReadableStream({start(c){push=c}}),writable:new WritableStream({write(bytes){
    const s=new TextDecoder().decode(bytes).trim();writes.push(s);
    if(s==='config')send('# CONFIG '+f.cfg.join(','));
    if(s.startsWith('stbegin ')){
     const [id,t,m]=s.substring(8).split(',').map(Number);
     if(id!==f.st[0]||f.ms-t>320)throw Error('start packet');
     f.st=[id,1,0,m];lastMove=t
    }else if(s.startsWith('stset ')){
     const [id,t,...values]=s.substring(6).split(',').map(Number);
     if(id!==f.st[0]||t<=lastMove||f.ms-t>320||values.length!==6||values[2]||(f.cfg[29]===3&&values[4])||
        (f.st[3]&&values.some(Boolean))||values.some(v=>Math.abs(v)>1000))throw Error('position frame');
     lastMove=t;f.st[1]=2;f.gate='TEST';
     f.out=values.map((n,i)=>stMotor(f.cfg,i)?0:stUs(f.cfg,i,n));
     if(f.st[3])f.out[0]=1647
    }else if(s==='ststop'){f.st=[f.st[0]+1,3,1,0];f.gate='LOCK'}
   }}),open:async()=>{
    send('R1 v3 RF=A9B7 WAIT fix=10 hdr=OK');
    window.timer=setInterval(()=>{if(!window.pausedStream){f.ms+=100;send(JSON.stringify(f))}},100)
   },close:async()=>clearInterval(timer)};
   Object.defineProperty(navigator,'serial',{value:{requestPort:async()=>device}})
  },frame);
  await p.click('#connect');await p.waitForFunction(()=>ready&&source==='usb'&&last?.build===10);
  for(const width of [390,1390]){
   await p.setViewportSize({width,height:930});assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth+1))
  }
  assert.equal(await p.locator('#stCards article').count(),3);assert.equal(await p.locator('#stSlide2').count(),0);
  assert(await p.isDisabled('#stStart'));
  const enable=async()=>{await p.check('#stConfirm');await p.click('#stStart');await p.waitForFunction(()=>last.gate==='TEST')};
  const stopped=async()=>p.waitForFunction(()=>last.gate==='LOCK'&&last.st[1]===3&&!stSession);
  await enable();
  await p.click('#stMax0');await p.waitForFunction(()=>last.out[0]===1588);
  await p.click('#stAll');await p.waitForFunction(()=>last.out[0]===1500);
  await p.click('#stSweep1');await p.waitForFunction(()=>last.out[1]>1510);
  if(process.env.R1_SHOTS)await p.screenshot({path:path.join(process.env.R1_SHOTS,'testui.png'),fullPage:true});
  await p.click('#stSweep1');await p.waitForFunction(()=>last.out[1]===1500);
  await p.click('#stHalt');await stopped();await enable();
  await p.keyboard.press('Escape');await stopped();assert(!(await p.isChecked('#stConfirm')));
  await p.selectOption('#stLimit','1000');await enable();await p.click('#stMin1');await p.waitForFunction(()=>last.out[1]===1150);
  await p.fill('#stSlide3','200');await p.waitForFunction(()=>last.out[3]===1570);
  await p.click('#stMid3');await p.waitForFunction(()=>last.out[3]===1500);
  await go('board');await stopped();await go('servoTest');
  await p.evaluate(()=>{f.cfg[29]=3;f.cfg[12]=8;f.cfg[10]=7;send('config')});
  await p.waitForFunction(()=>$('stSafety').textContent.includes('J7 + J8')&&saved[29]===3);
  assert.equal(await p.locator('#stSlide4').count(),0);
  assert(await p.isDisabled('#stStart'));await p.click('#discard');
  await p.selectOption('#stInput','1');
  await p.evaluate(()=>{Object.assign(f,{link:1,mode:'MAN',state:'RC',arm:'SAFE',ch:[1500,1500,1000,1500,988,988,0,0,0,0,0,0]})});
  await p.waitForFunction(()=>last.link===1);await enable();await p.waitForFunction(()=>last.out[0]===1647);
  assert(await p.isDisabled('#stSlide0'));
  await p.evaluate(()=>{f.ch[4]=2012});await stopped();
  await p.evaluate(()=>{f.ch[4]=988});await p.waitForFunction(()=>last.ch[4]===988);
  await enable();await p.evaluate(()=>{window.pausedStream=true});await p.waitForFunction(()=>!stSession&&f.gate==='LOCK');
  await p.evaluate(()=>{window.pausedStream=false});await stopped();
  await enable();await p.evaluate(()=>window.dispatchEvent(new Event('blur')));await stopped();
  await p.evaluate(()=>f.build=9);await p.waitForFunction(()=>last.build===9);assert(await p.isDisabled('#stStart'));
  assert(await p.evaluate(()=>writes.every(s=>/^(stbegin |stset |ststop$|dash$|config$|tuning$)/.test(s))));
  assert.deepEqual(errors,[]);
  console.log('PASS USB bench UI, mobile, sliders, endpoints, sweep, center, Esc, tab exit, twin, live TX, arming, stale stream, blur and Fix 9 guard');
 }catch(e){console.log(await p.evaluate(()=>[$('stReason').textContent,$('stGate').textContent,window.writes?.slice(-4),window.f?.st,window.f?.ms,ready,source,serialLog.slice(-3),last?.build]));throw e}
 finally{await b.close()}
})().catch(e=>{console.error(e);process.exitCode=1})
