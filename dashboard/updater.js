function updaterInit(){
 const status=t=>text('updateStatus',t);
 if(location.hostname!=='127.0.0.1'||!location.hash.startsWith('#update=')){
  status('Viewer mode. Open the full kit with Open-MiniR1.cmd for updates.');return
 }
 const key=location.hash.slice(8),headers={'X-R1-Session':key};
 const get=async(path,opt={})=>{let r=await fetch(path,{...opt,headers,cache:'no-store'});let x=await r.json();if(!r.ok)throw Error(x.error);return x};
 get('/builds').then(data=>{
  $('buildList').innerHTML=Object.entries(data).map(([k,v])=>'<option value="'+esc(k)+'">Fix 10 • '+esc(v.version)+' • '+esc(k.split('-')[1])+'</option>').join('');
  $('install').disabled=false;status('Connect using Web Serial. Only matching verified applications can be installed.')
 }).catch(e=>status(e.message));
 $('install').onclick=async()=>{
  if(!$('usbSafe').checked||!canSave()||source!=='usb'||!port||dirty||labDirty||last.pending)return status('Check USB-only safety, connect, lock, and apply or discard pending changes.');
  const id=$('buildList').value,old=port;
  if(+id[0]!==last.elrs)return status('Select the installed ELRS major version.');
  if(!confirm('Install the checked '+id+' application only? Keep USB connected throughout.'))return;
  if(!canSave()||old!==port)return status('Connection changed. Try again.');
  $('install').disabled=true;$('usbSafe').checked=false;
  try{
   status('Closing monitor…');await disconnect();
   for(let i=0;i<50&&port;i++)await new Promise(r=>setTimeout(r,100));
   if(port)throw Error('Close the serial monitor first.');
   status('Checking board, loader, partition table and previous application. Writing and comparing all application bytes…');
   let result=await get('/install',{method:'POST',body:id});status(result.message+' Reconnecting…');
   for(let i=0;i<25;i++){
    let connected=(await navigator.serial.getPorts()).filter(p=>p.getInfo().usbVendorId===0x303a&&p.getInfo().usbProductId===0x1001);
    if(connected.length===1){openUsb(connected[0]);break}
    await new Promise(r=>setTimeout(r,300))
   }
   for(let i=0;i<50&&!fresh();i++)await new Promise(r=>setTimeout(r,200));
   status(result.message+(fresh()&&last.build===10&&last.gate==='LOCK'?' Fix 10 reconnected and locked.':' Click Connect USB to verify the new status.'))
  }catch(e){status('Update stopped. '+e.message+' Keep actuator power disconnected.')}
  finally{$('install').disabled=false}
 }
}
