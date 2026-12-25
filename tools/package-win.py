# SPDX-License-Identifier: GPL-3.0-only
"""Combine checked app binaries with matching, unmodified Fix 6 board metadata."""
from pathlib import Path
import json,zipfile,os,hashlib,re,gzip,sys,subprocess
tmp=Path(os.environ['R1_SDK'])
old=zipfile.ZipFile('dist/MiniR1-Fix6.zip')
previous=json.loads(Path('firmware/previous.json').read_bytes())
def tag(data):return data[0x100b0:0x100d0].hex()
def remember(b,build):
    def md(a,z=None):return hashlib.md5(b[a:z]).hexdigest()
    previous[tag(b)]=dict(key=key,build=build,end=len(b),boot=md(0,0x8000),table=md(0x8000,0x9000),ota=md(0xe000,0x10000),app=md(0x10000))
meta=json.loads(Path('firmware/images.json').read_text())
src=Path('dashboard/index.html').read_bytes()
page=re.sub(rb'<script id="usb-only">.*?</script>\n',b'',src,flags=re.S)
for key,item in json.loads(old.read('firmware/images.json')).items():
    name='firmware/'+item['file']
    b=old.read(name)
    assert hashlib.sha256(b).hexdigest()==item['sha256']
    remember(b,'Fix6')
    prior=Path(name).read_bytes()
    assert hashlib.sha256(prior).hexdigest()==meta[key]['sha256']
    v=item['version'];d=tmp/('bench10-'+v+key[2:])
    app=(d/'firmware.bin').read_bytes()
    assert app[:1]==b'\xe9' and app[0xb0:0xd0]==hashlib.sha256((d/'firmware.elf').read_bytes()).digest()
    assert app[-32:]==hashlib.sha256(app[:-32]).digest()
    assert b'fix=10 hdr=OK' in app and gzip.compress(page,mtime=0) in app
    assert b[0x10002:0x10004]==app[2:4]
    if tag(prior)!=app[0xb0:0xd0].hex() and tag(prior)!=tag(b):remember(prior,'Fix9' if b'fix=9 hdr=OK' in prior else 'Fix10-bench')
    env='UART' if key.endswith('ISM') else 'CE'
    folder=tmp/('out10-'+v)/'build'/('Unified_ESP32S3_2400_RX_via_'+env)
    folder.mkdir(parents=True,exist_ok=True)
    for fn,content in [('bootloader',b[:0x8000]),('partitions',b[0x8000:0x9000]),('boot_app0',b[0xe000:0x10000]),('firmware',app+b[-2704:])]:
        (folder/(fn+'.bin')).write_bytes(content)
Path('firmware/previous.json').write_bytes((json.dumps(previous,indent=2)+'\n').encode())
subprocess.run([sys.executable,'-B','makeimages.py','.',str(tmp/'out10-')],check=True)
