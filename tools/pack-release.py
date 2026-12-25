# SPDX-License-Identifier: GPL-3.0-only
"""Stage the existing project inventory, new sources and checked binaries only."""
from pathlib import Path
from zipfile import ZipFile,ZIP_DEFLATED
import hashlib,json,os,subprocess,sys
root=Path(__file__).resolve().parents[1]
os.chdir(root)
dist=Path('dist')
prior=dist/'MiniR1-Fix6.zip'
final=dist/'MiniR1-Fix10.zip'
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
if sha(prior)!='19e113b4088881924bbbe158954aaa48b4594cdfe3a68cd6203a4189ed028406':
    raise ValueError('Original Fix 6 project archive required.')
with ZipFile(prior) as baseline:
    files={n for n in baseline.namelist() if not n.endswith('/')}
files.update(['docs/fix10.md','docs/fix10-tests.md','docs/Fix10-Servo-Test.png',
    'dashboard/servo-test.html','dashboard/servo-test.js','tests/servo10.cpp','tests/servo-ui.js',
    'tests/servo-lock.py','tests/bench10.py','console.py','Open-MiniR1.cmd','docs/fix9.md','docs/fix9-tests.md',
    'docs/Fix9-PCB.png','docs/Fix9-HIL.png','sim/controller.cpp','sim/controller.wasm',
    'tools/host-win.py','tools/build-win.py','tools/package-win.py','tools/pack-release.py',
    'tests/advanced.cpp','tests/bench9.py','tests/hil.js','tests/hil_port.py',
    'tests/lab.js','tests/replay-hil.js','tests/update_console.py','tests/updater-ui.js'])
for v in ('3.6.3','4.1.0'):
    p='sources/ExpressLRS-'+v+'/src/src/'
    files.update(p+x for x in ['R1ServoTest.h','R1Estimate.h','R1Lab.h','R1Nav.h','R1NavTask.h','R1Sim.h'])
for n in ('assemble.py','console.in.html','lab.html','lab.js','nav.html',
          'navigation.js','simulator.js','start.js','updater.js'):
    files.add('dashboard/'+n)
meta=json.loads(Path('firmware/images.json').read_bytes())
for v in meta.values():
    f=Path('firmware')/v['file']
    if sha(f)!=v['sha256'] or f.stat().st_size!=v['length']:raise ValueError('Image mismatch: '+str(f))
if sha(dist/'MiniR1-USB.html')!=sha(Path('MiniR1-USB.html')):raise ValueError('USB copy differs.')
for name in files:
    p=Path(name)
    p.resolve(strict=True).relative_to(root)
    if p.is_symlink() or not p.is_file() or '..' in p.parts or p.is_absolute():raise ValueError(name)
    if p.suffix.lower() in ['.pem','.key','.log','.pyc','.elf']:raise ValueError(name)
subprocess.run([sys.executable,'-B','dashboard/embed.py','--check'],check=True)
staging=dist/'MiniR1-Fix10.build.zip'
with ZipFile(staging,'w',compression=ZIP_DEFLATED,compresslevel=7) as out:
    for n in sorted(files):out.write(n,n)
with ZipFile(staging) as z:
    if z.testzip() is not None or set(z.namelist())!=files:raise ValueError('Archive check failed.')
    for n in files:
        if z.read(n)!=Path(n).read_bytes():raise ValueError('Unexpected content: '+n)
subprocess.run([sys.executable,'-B',str(staging),'check'],check=True)
os.replace(staging,final)
names=['MiniR1-Fix'+n+'.zip' for n in ['4','5','6','9','10']]+['MiniR1-USB.exe','MiniR1-USB.html']
manifest=''.join(sha(dist/n)+'  '+n+'\n' for n in names if (dist/n).is_file())
(dist/'SHA256SUMS').write_bytes(manifest.encode('ascii'))
print('Verified',final,len(files),'members',final.stat().st_size,'bytes',sha(final))
