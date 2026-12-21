from pathlib import Path
import hashlib,json,struct,sys
base=Path(sys.argv[1]) if len(sys.argv)>1 else Path('.')
dest=base/'firmware'
dest.mkdir(exist_ok=True)
meta={}
for ver in ['3.6.3','4.1.0']:
 for env,domain,flag in [('UART','ISM',b'ISM2G4'),('CE','CE',b'CE_LBT')]:
    root=base/'sources'/('ExpressLRS-'+ver)/'src'
    folder=root/'.pio'/'build'/('Unified_ESP32S3_2400_RX_via_'+env)
    if len(sys.argv)>2:folder=Path(sys.argv[2]+ver)/'build'/folder.name
    app=(folder/'firmware.bin').read_bytes()
    assert flag in app and b'R1 v%d RF=' in app and app[-2704:].startswith(b'elrsFC Mini R1 bench '+ver.encode())
    assert json.loads(app[-2048:].rstrip(b'\x00'))==json.loads((root/'hardware/RX/MiniR1.json').read_text())
    assert struct.unpack_from('<H',app,12)[0]==9
    pt=(folder/'partitions.bin').read_bytes()
    rows=[struct.unpack_from('<HBBII16sI',pt,i) for i in range(0,len(pt),32)]
    tab={x[5].rstrip(b'\0'):(x[3],x[4]) for x in rows if x[0]==0x50aa}
    assert tab[b'nvs']==(0x9000,0x5000) and tab[b'app0']==(0x10000,0x330000) and tab[b'spiffs']==(0x670000,0x180000)
    image=bytearray(b'\xff'*0x10000)
    for off,fn,limit in [(0,'bootloader',0x8000),(0x8000,'partitions',0x9000),(0xe000,'boot_app0',0x10000)]:
        part=(folder/(fn+'.bin')).read_bytes()
        assert off+len(part)<=limit
        image[off:off+len(part)]=part
    image.extend(app)
    assert len(image)%4==0 and len(image)<=0x340000
    key=ver[0]+'-'+domain
    path=dest/('MiniR1-'+ver+'-'+domain+'.bin')
    path.write_bytes(image)
    meta[key]=dict(file=path.name,version=ver,length=len(image),sha256=hashlib.sha256(image).hexdigest())
(dest/'images.json').write_text(json.dumps(meta,indent=2)+'\n')
print((dest/'images.json').read_text())
