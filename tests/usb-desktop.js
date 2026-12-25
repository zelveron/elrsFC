// SPDX-License-Identifier: GPL-3.0-only
// Local packaged console with simulated Web Serial and Wi-Fi. No physical device is opened.
const {chromium}=require('playwright'),path=require('node:path'),fs=require('node:fs'),assert=require('node:assert/strict');
const local=require('url').pathToFileURL(path.resolve('dist/MiniR1-USB.html')).href;
const legacy=process.argv[2]&&JSON.parse(fs.readFileSync(process.argv[2],'utf8'));
const errors=[];
(async()=>{
 const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined,headless:true});
 try{
 const p=await browser.newPage({viewport:{width:1400,height:880}});
 p.setDefaultTimeout(4000);
 p.on('pageerror',e=>errors.push(String(e)));
 p.on('dialog',d=>d.accept());
 const goto=async key=>p.click('[data-tab="'+key+'"]');
 await p.goto(local);
 assert.equal(await p.evaluate(()=>problem(DEFAULTS)),'');
 assert.equal(await p.evaluate(()=>all('[id]').length-new Set(all('[id]').map(x=>x.id)).size),0);
 await p.click('#demo');await p.waitForFunction(()=>last?.r1===6);
 await p.waitForFunction(()=>!!document.getElementById('bar').textContent);
 assert(await p.isHidden('#editbar'));
 for(const width of [1400,390]){
  await p.setViewportSize({width,height:870});
  for(const key of ['live','wizard','rx','air','servos','modes','tune','safe','black','system']){
   await goto(key);
   assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth+1),key+' overflow at '+width);
  }
 }
 console.log('PASS 10 desktop and mobile tabs');
 await p.setViewportSize({width:1390,height:890});await goto('air');
 await p.selectOption('#frameForm [data-i="29"]','1');
 assert.equal(await p.evaluate(()=>cfg[9]),0);
 assert(await p.evaluate(()=>!!cfg[12]&&!problem(cfg)));
 await p.fill('#pname','Wing 01');await p.click('#keep');await p.click('#reset');await p.click('#load');
 assert.equal(await p.evaluate(()=>cfg[29]),1);
 await p.click('#discard');await goto('servos');
 await p.selectOption('#routes [data-i="18"]','1');
 assert.deepEqual(await p.evaluate(()=>[cfg[13],cfg[18]]),[0,1]);
 assert(await p.isDisabled('#save'));
 await p.click('#discard');await goto('wizard');
 for(let i=0;i<7;i++)await p.click('#next');
 await goto('black');await p.click('#record');await p.waitForTimeout(460);await p.click('#record');
 assert(await p.evaluate(()=>log.length>=3));await p.click('#play');await p.waitForTimeout(250);await p.click('#rewind');
 const frame=await p.evaluate(()=>({...last,ms:70000,state:'WIFI',arm:'SAFE',gate:'LOCK',link:0,mode:'NONE',request:'NONE',reason:'NO_LINK',ch:Array(12).fill(0)}));
 console.log('PASS wizard, wing routing, independent direction, profile recall, recording and playback');
 await p.click('#demo');await goto('live');
 await p.evaluate(({frame,legacy})=>{
  window.writes=[];window.inject=fn=>fn();
  let ctl,bytes=t=>ctl.enqueue(new TextEncoder().encode(t));
  let actual=legacy||frame;
  window.hw=actual;
  const device={readable:new ReadableStream({start(x){ctl=x}}),writable:new WritableStream({write(v){
   const s=new TextDecoder().decode(v).trim();writes.push(s);
   if(s==='config')bytes('# CONFIG '+actual.cfg.join(',')+'\n');
   if(s.startsWith('set6 '))bytes('# STORED '+s.slice(5)+'\n')
  }}),open:async opts=>{
   window.baud=opts.baudRate;
   bytes('R1 v3 RF=A9B7 WIFI fi');bytes('x=6 hdr=OK\n');
   window.usbTimer=setInterval(()=>{actual.ms+=100;let line=JSON.stringify(actual);bytes(line.slice(0,12));bytes(line.slice(12)+'\n')},100)
  },close:async()=>{clearInterval(usbTimer);window.closedDevice=true}};
  Object.defineProperty(navigator,'serial',{value:{requestPort:async o=>{window.options=o;return device}}})
 },{frame,legacy});
 await p.click('#connect');await p.waitForFunction(()=>ready&&last&&source==='usb');
 assert.equal(await p.evaluate(()=>baud),115200);
 assert.deepEqual(await p.evaluate(()=>options.filters[0]),{usbVendorId:0x303a,usbProductId:0x1001});
 assert(await p.evaluate(()=>writes.includes('dash')&&writes.includes('config')));
 const wizardResult=await p.evaluate(()=>{
   stage=1;tab('wizard');
   const s={...last,link:1,state:'RC',ch:[1500,1500,1000,1500,988,988,0,0,0,0,0,0]};
   const frame=()=>receive({...s,ms:++s.ms,ch:s.ch.slice()});
   frame();$('capture').click();
   for(const j of [1,0,2,3]){s.ch[j]+=400;frame();frame();frame();s.ch[j]-=400;frame()}
   const detected=cfg.slice(0,4);
   $('discard').click();
   tab('black');ram={frames:[],next:null,cfg:last.cfg};
   for(let n=160;n>0;n--)lineIn('# BB '+[n,20000-n*100,10,20,30,40,50,1500,1500,1000,1500,988,988,1500,1500,1000,1500,1500,1500,0,1,12,0].join(','));
   lineIn('# BB END');$('seek').value=80;playback();
   return [detected,log.length,log.every(validRow),log[0].att[0]]
 });
 assert.deepEqual(wizardResult,[[2,1,3,4],160,true,1]);
 console.log('PASS automatic channel detection, RAM transfer and replay');
 await goto('safe');await p.fill('#timeout input','98');await p.click('#save');
 await p.waitForFunction(()=>!saving&&saved[35]===98);
 assert(await p.evaluate(()=>writes.filter(x=>x.startsWith('set6 ')).length===1));
 await p.evaluate(()=>{hw.gate='PWM'});await p.waitForFunction(()=>last.gate==='PWM');await p.fill('#timeout input','99');
 assert(await p.isDisabled('#save'));await p.click('#connect');await p.waitForFunction(()=>window.closedDevice);
 console.log('PASS USB filters, fragmented data, config readback, write guard and disconnect');
 let map=frame.cfg.join(','),posts=0;
 await p.route('http://192.168.4.1/**',async route=>{
  const req=route.request(),pathname=new URL(req.url()).pathname;
  if(pathname==='/')return route.fulfill({contentType:'text/html',body:fs.readFileSync('dashboard/index.html','utf8').split('<script id="usb-only">')[0]+'</body></html>'});
  if(pathname==='/api/live'){frame.ms+=200;return route.fulfill({json:frame})}
  if(pathname==='/api/config'){
   if(req.method()==='POST'){assert.equal(req.headers()['x-minir1'],'6');posts++;map=new URLSearchParams(req.postData()).get('map');return route.fulfill({body:'Saved'})}
   return route.fulfill({body:map})
  }
  await route.abort()
 });
 await p.goto('http://192.168.4.1/');await p.waitForFunction(()=>last&&ready);
 await goto('servos');await p.selectOption('#routes [data-i="8"]','2');
 assert(await p.isDisabled('#save'));await p.selectOption('#routes [data-i="8"]','6');
 await p.click('#save');await p.waitForFunction(()=>!saving&&saved[8]===6);
 assert.equal(posts,1);assert.equal(map.split(',')[8],'6');
 assert.deepEqual(errors,[]);console.log('PASS browser Wi-Fi POST, conflict rejection and readback');
 }finally{await browser.close()}
})().catch(e=>{console.error(e,errors);process.exitCode=1});
