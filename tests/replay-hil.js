// SPDX-License-Identifier: GPL-3.0-only
// Compare the complete protocol of a captured USB run against the WASM build.
const assert=require('node:assert/strict'),fs=require('node:fs');
let capture=JSON.parse(fs.readFileSync(process.argv[2],'utf8'));
const instance=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync('sim/controller.wasm'))).exports;
instance._initialize();
capture.rows[0].cfg.forEach((v,i)=>instance.put(i+100,v));
if(capture.tuning)capture.tuning.forEach((v,i)=>instance.put(i+200,v));
assert.equal(capture.series.length,capture.hil.length);
let peak=0,delta=0;
capture.series.forEach((packet,k)=>{
 packet.forEach((v,j)=>instance.put(j,v));
 assert.equal(instance.step(),1);
 let physical=capture.hil[k];assert.equal(physical[0],k);
 for(let j=0;j<13;j++){
  let diff=Math.abs(instance.get(j)-physical[j+1]);
  if(j===6||j===7)assert.equal(diff,0);
  if(j<6)peak=Math.max(peak,diff);
  if(diff)delta++;
  assert(diff<=1,'frame '+k+' item '+j+' difference '+diff)
 }
});
console.log('PASS',capture.hil.length,'USB virtual controller replies. Peak pulse difference',peak,'us. Differing scalar values',delta);

