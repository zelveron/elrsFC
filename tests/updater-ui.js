// SPDX-License-Identifier: GPL-3.0-only
// Run the offline UI through intercepted responses. No network, USB or flash writes.
const {chromium}=require('playwright'),fs=require('node:fs'),assert=require('node:assert/strict');
(async()=>{
 const b=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined,headless:true});
 const url='http://127.0.0.1:37541',posts=[],errors=[];
 try{
 const p=await b.newPage();p.setDefaultTimeout(5600);
 p.on('dialog',d=>d.accept());p.on('pageerror',e=>errors.push(e.message));
 await p.route('**/*',async route=>{
  const req=route.request(),path=req.url().split('#')[0];
  if(path===url+'/')return route.fulfill({contentType:'text/html',body:fs.readFileSync('dashboard/index.html')});
  if(req.headers()['x-r1-session']==='fixture'){
   if(path===url+'/builds')return route.fulfill({json:JSON.parse(fs.readFileSync('firmware/images.json'))});
   if(path===url+'/install'&&req.method()==='POST'){
    posts.push([req.postData(),req.headers()['origin']]);
    return route.fulfill({json:{message:'Test verification complete.'}})
   }
  }
  return route.abort()
 });
 await p.goto(url+'/#update=fixture');
 await p.click('#demo');await p.waitForFunction(()=>!!last);
 await p.evaluate(()=>{
  const f={...last,ms:70000,state:'WIFI',arm:'SAFE',gate:'LOCK',link:0,mode:'NONE',request:'NONE',
    pending:0,reason:'NO_LINK',ch:Array(12).fill(0)};
  let emit,timer;window.ops=[];
  const device={getInfo:()=>({usbVendorId:0x303a,usbProductId:0x1001}),
   async open(){
    ops.push('opened');
    device.readable=new ReadableStream({start(c){emit=t=>c.enqueue(new TextEncoder().encode(t+'\n'))}});
    device.writable=new WritableStream({write(v){
      if(new TextDecoder().decode(v).trim()==='config')emit('# CONFIG '+f.cfg.join(','))
    }});
    emit('R1 v3 RF=A9B7 WIFI fix=10 hdr=OK');
    timer=setInterval(()=>{f.ms+=100;emit(JSON.stringify(f))},100)
   },async close(){clearInterval(timer);ops.push('closed')}};
   Object.defineProperty(navigator,'serial',{value:{requestPort:async()=>device,getPorts:async()=>[device]}})
 });
 await p.click('#demo');await p.click('#connect');await p.waitForFunction(()=>canSave());
 await p.click('[data-tab="updater"]');assert.equal(await p.locator('#buildList option').count(),4);
 await p.click('#install');assert.match(await p.textContent('#updateStatus'),/Check USB-only/);
 await p.check('#usbSafe');await p.selectOption('#buildList','4-CE');await p.click('#install');
 assert.match(await p.textContent('#updateStatus'),/installed ELRS major/);assert.equal(posts.length,0);
 await p.selectOption('#buildList','3-ISM');await p.click('#install');
 await p.waitForFunction(()=>$('updateStatus').textContent.includes('reconnected and locked'));
 assert.deepEqual(await p.evaluate(()=>ops),['opened','closed','opened']);
 assert.deepEqual(posts,[['3-ISM',url]]);assert.deepEqual(errors,[]);
 console.log('PASS browser installer readiness, wrong major, selection, release, session, reconnect and gate check')
 }finally{await b.close()}
})().catch(e=>{console.error(e);process.exitCode=1})
