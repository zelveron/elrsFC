// SPDX-License-Identifier: GPL-3.0-only
// Exercise the actual offline page parser and settings checks without a browser.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const page = fs.readFileSync('dashboard/index.html','utf8');
const script=page.split('<script>')[1].split('</script>')[0];
new vm.Script(script);
const ctx=vm.createContext({location:{hostname:''},document:{querySelectorAll:()=>[],getElementById:()=>({}),addEventListener(){}}});
vm.runInContext(script.split('function init(){')[0]+
    '\nthis.defaults=DEFAULTS;this.parse=parseLegacy;this.validateMap=problem;',ctx);
const c=ctx.defaults;
assert.equal(ctx.validateMap(c),'');
assert.equal(c.length,72);
for(const [idx,bad] of [[0,2],[4,5],[4,13],[5,3],[6,0],[10,1],[12,4],[20,1],[24,31],[25,29],[28,151],[29,1],[30,1],[32,2],[33,81],[34,5],[35,151],[36,2],[37,201],[38,101],[39,31],[46,201],[48,101],[58,101],[64,0],[71,2]]){
    const copy=c.slice();copy[idx]=bad;assert(ctx.validateMap(copy));
}
ctx.parse('# RAW ms=1297000 age_ms=0 dt_us=3999 Araw=-887,-3564,1878 Graw=7,-6,4 gate=DONE cal=500 resets=21 rejects=347');
const sample=ctx.parse('R1 v3 RF=A9B7 BIND N=0 age=99999 IMU=47/OK cal=500 samples=324133 MAG=SKIP BAR=SKIP axis=0,1 R=-62.2 P=-12.4 CH=880,880,880,880,880,880 MAN SAFE OUT=1500,1500,1000,1500 LOCK rev=1,1,1 trip=0 saved=0 auto=0 fix=4 hdr=OK cfg=BUILTIN i2c=SKIP ms=1297160');
assert.equal(sample.att[0],-62.2);
assert.equal(sample.raw[3],7);
assert.equal(sample.out[2],1000);
assert.equal(sample.ch.length,0);
assert.equal(sample.link,false);
assert.equal(ctx.validateMap(sample.cfg),'');
assert.equal(ctx.parse('R1 v3 truncated'),null);
console.log('PASS dashboard syntax, validation and legacy status/raw telemetry');
if(process.argv[2]){
 const frame=JSON.parse(fs.readFileSync(process.argv[2],'utf8'));
 assert.equal(frame.r1,6);assert.equal(ctx.validateMap(frame.cfg),'');
 assert.equal(frame.ch.length,12);assert.equal(frame.out.length,6);
 assert.equal(frame.gate,'LOCK');assert.equal(frame.raw.length,6);
 const h=ctx.points(frame);assert(h.acc && h.gyr);
 if(frame.bar)assert.equal(h.bar[0],frame.bar[2]);
 console.log('PASS Fix 6 JSON and chart conversion');
}

async function testResetAndSave(){
 const boot=vm.createContext({onBoard:true});
 vm.runInContext(page.split('<script id="usb-only">')[1].split('</script>')[0],boot);
 const calls=[];
 const device={setSignals:async s=>calls.push([+s.dataTerminalReady,+s.requestToSend])};
 const safe={gate:'LOCK',arm:'SAFE',state:'WIFI'};
 assert(boot.resetAllowed(safe,20));
 for(const s of [{gate:'SERVO'},{arm:'ARM'},{state:'RC'},{auto:1},{trip:1},{link:1}])assert(!boot.resetAllowed({...safe,...s},20));
 assert(!boot.resetAllowed(safe,1500));
 await boot.usbReset(device,true,async()=>{});
 assert.deepEqual(calls,[[0,0],[1,0],[1,1],[0,1],[0,0]]);
 calls.length=0;
 await boot.usbReset(device,false,async()=>{});
 assert.deepEqual(calls,[[0,0],[0,1],[0,0]]);
 console.log('PASS USB boot guard, download and normal reset signals');
}
testResetAndSave().catch(err=>{console.error(err);process.exitCode=1});
