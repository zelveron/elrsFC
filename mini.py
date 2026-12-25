# SPDX-License-Identifier: GPL-3.0-only
"""Offline USB commissioning for elrsFC Mini R1. No network, shell, sudo or telemetry."""
import argparse, hashlib, io, json, os, select, sys, time, re
from pathlib import Path
from types import SimpleNamespace
ROOT=Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT/'vendor'))
import serial
from serial.tools import list_ports
import esptool
SIZE=8*1024*1024
POLICY='Use only the Mini R1. Leave the antenna on. Disconnect the flight battery, ESC, motor and servos. USB power only.'
def require(ok,reason):
    if not ok: raise RuntimeError(reason)
def digest(data):return hashlib.sha256(data).hexdigest()
def images():
    d=ROOT/'firmware'
    meta=json.loads((d/'images.json').read_text())
    require(set(meta)=={'3-ISM','4-ISM','3-CE','4-CE'},'Unexpected firmware list')
    for key,entry in meta.items():
        data=(d/entry['file']).read_bytes()
        require(len(data)==entry['length'] and digest(data)==entry['sha256'],key+' failed integrity check')
        require(0x10000<len(data)<=0x340000 and len(data)%4==0,'Image length error')
        for i in (0,0x10000):
            require(data[i]==0xe9 and data[i+12:i+14]==b'\x09\0','Expected ESP32-S3 images')
        require(b'R1-FIX10' in data and b'fix=10 hdr=OK cfg=BUILTIN' in data and b'STOP-flash-early' in data,'Missing Fix 10 application')
        require(all(mark in data for mark in (b'Araw=',b'Graw=',b'# WHY',b'X_TILT',b'Z_LOW',b'A_g=',b'G_dps=',b'elrsfc-fix9')),'Missing Fix 10 diagnostics')
        require(all(k in data for k in (b'/api/config',b'/api/live',b'MiniR1-%06lX',b'X-MiniR1',b'ACRO',b'stbegin ',b'stset ',b'ststop')), 'Missing Fix 10 console')
        require((b'ISM2G4' if key.endswith('ISM') else b'CE_LBT') in data,'Wrong radio domain')
        layout=json.loads(data[-2048:].rstrip(b'\x00'))
        require([layout.get('radio_'+s) for s in 'sck mosi miso nss busy dio1 rst'.split()]==[12,13,14,15,16,17,18],'Wrong U2 map')
        require(b'elrsFC Mini R1 bench '+entry['version'].encode() in data[-2704:],'Missing board name')
    return meta
def port_info():
    return [p for p in list_ports.comports() if (p.vid,p.pid)==(0x303a,0x1001)]
def select_port(asked=None):
    ports=port_info()
    if asked: ports=[p for p in ports if p.device==asked]
    if not ports:
        for p in list_ports.comports():
            if p.vid:print('Other USB port:',p.device, p.description)
        raise RuntimeError('No Espressif 303a:1001 serial device. Use a data cable and the SW1/SW2 sequence. Check lsusb and /dev/ttyACM*')
    require(len(ports)==1,'Multiple ESP devices. Unplug other boards or specify --port /dev/ttyACM0')
    port=ports[0].device
    require(os.name=='nt' or os.access(port,os.R_OK|os.W_OK),'No permission for '+port+'. On Ubuntu check membership with id -nG and the serial port group with ls -l '+port+'. See README.md.')
    return port
def getrom(port,connect_mode='no_reset',rom_only=False):
    print('Connecting to',port)
    chip=esptool.detect_chip(port=port,baud=115200,connect_mode=connect_mode,connect_attempts=3)
    try:
        require(chip.CHIP_NAME=='ESP32-S3','Expected ESP32-S3. No write attempted.')
        require(not chip.secure_download_mode,'Secure download mode. No write attempted.')
        require(not chip.get_secure_boot_enabled() and not chip.get_flash_encryption_enabled(),'Secure boot or encryption enabled. No write attempted.')
        require(chip.get_pkg_version()==0 and chip.get_flash_cap()==1,'Expected QFN56 with 8 MB embedded flash. Stop and check U1.')
        mac=bytes(chip.read_mac()).hex()
        print(chip.get_chip_description(),', '.join(chip.get_chip_features()),'ID ending',mac[-4:])
        if rom_only:return chip,mac
        dev=chip if chip.IS_STUB else chip.run_stub()
        size=esptool.detect_flash_size(dev)
        require(size=='8MB','SPI flash reports '+str(size)+'. Expected 8 MB.')
        dev.flash_set_parameters(SIZE)
        return dev,mac
    except BaseException:
        chip._port.close()
        raise
def readback(dev,n,address=0):
    def progress(done,total):
        if done%262144==0 or done==total:print('\rReading %d / %d KiB'%(done//1024,total//1024),end='',flush=True)
    data=dev.read_flash(address,n,progress)
    print()
    require(len(data)==n,'Incomplete read')
    return data
def restore_data(path,mac):
    p=Path(path).expanduser()
    data=p.read_bytes()
    require(p.name.startswith(mac+'-') and len(data)==SIZE and digest(data)==p.with_suffix('.sha256').read_text().strip(),'Restore requires an intact 8 MB backup from this chip with its original name and .sha256 file')
    return data
def identify_old(dev,previous):
    # Only the first 256 app bytes are downloaded. The RAM stub calculates
    # checksums for specific regions on the ESP. No flash dump or disk copy.
    header=dev.read_flash(0x10000,256)
    require(len(header)==256 and header[0]==0xe9,'Missing valid app header at 0x10000. No write.')
    tag=header[0xb0:0xd0].hex()
    entry=previous.get(tag)
    require(entry is not None,'Unknown ELF '+tag[:16]+'. Stopped before writing. Use flash for a new installation.')
    for name,addr,n in [('boot',0,0x8000),('table',0x8000,0x1000),('ota',0xe000,0x2000),('app',0x10000,entry['end']-0x10000)]:
        require(dev.flash_md5sum(addr,n)==entry[name],name+' region differs from prior release. No write.')
    print('Matched',entry['build'],entry['key'],'ELF',tag[:16])
    return entry
def repair(dev,meta):
    previous=json.loads((ROOT/'firmware/previous.json').read_text())
    # Permit an update check on a board already running this release.
    for key,image in meta.items():
        data=(ROOT/'firmware'/image['file']).read_bytes()
        def region(start,end=None):return hashlib.md5(data[start:end]).hexdigest()
        previous[data[0x100b0:0x100d0].hex()]=dict(build='current',key=key,end=len(data),
            boot=region(0,0x8000),table=region(0x8000,0x9000),ota=region(0xe000,0x10000),app=region(0x10000))
    entry=identify_old(dev,previous)
    if entry['build']=='current':
        print('This exact build is already installed. No flash write.')
        return None
    key=entry['key']
    data=(ROOT/'firmware'/meta[key]['file']).read_bytes()
    require(hashlib.md5(data[:0x8000]).hexdigest()==entry['boot'],'Different loader. No write.')
    require(hashlib.md5(data[0x8000:0x9000]).hexdigest()==entry['table'],'Partition change refused. No write.')
    print('Updating the application only. No backup will be created.')
    print('Keep USB connected. Partition table, NVS, OTA selection and filesystem are outside the write ranges.')
    if input('Type R1 to install Fix 10 on this board, or press Enter to cancel: ').strip()!='R1':
        print('Cancelled. No flash write.');return None
    write(dev,data,preserve=True)
    return key
def write(dev,data,preserve=False):
    parts=[(0x10000,data[0x10000:])] if preserve else [(0,data)]
    files=[]
    for addr,region in parts:
        blob=io.BytesIO(region);blob.name='MiniR1-%x.bin'%addr
        files.append((addr,blob))
    args=SimpleNamespace(addr_filename=files,force=False,no_stub=False,encrypt=False,encrypt_files=None,
        ignore_flash_encryption_efuse_setting=False,erase_all=False,chip='esp32s3',flash_mode='keep',
        flash_freq='keep',flash_size='keep',compress=True,no_compress=False)
    dev.WRITE_FLASH_ATTEMPTS=1
    esptool.write_flash(dev,args)
    if len(data)==SIZE:
        # A restore is the only operation which writes a full flash image.
        # esptool already verified it. Confirm with a device-side checksum.
        require(dev.flash_md5sum(0,SIZE)==hashlib.md5(data).hexdigest(),'Restore verification failed.')
        print('Restore checksum verified.');return
    print('Verifying only the written regions...')
    for addr,region in parts:
        require(readback(dev,len(region),addr)==region,'Readback mismatch. Keep power to servos and motor disconnected. Do not run the board.')
    print('Byte comparison passed.')
class StartupSerial(serial.Serial):
    """Keep the Linux tty input that was queued before we opened it."""
    def _reset_input_buffer(self):
        if self.is_open:super()._reset_input_buffer()

def identify(p):
    return (getattr(p,'serial_number',None),getattr(p,'location',None))
def match_board(ident,p,original):
    sn,loc=ident
    pn,pl=identify(p)
    if sn and pn:return sn==pn
    if loc and pl:return loc==pl
    return p.device==original and not (sn or loc)
def clean(raw):
    # Never send arbitrary terminal control sequences from a USB device to stdout.
    return ''.join(chr(b) if 32<=b<=126 else '.' for b in raw.rstrip(b'\r\n'))[:470]
def status_line(line):
    # A reset or reconnect can put a ROM fragment before the first R1 report.
    m=re.search(r'R1 v[34] RF=[0-9a-fA-F]{4} (?:WAIT|BIND|RF_FAIL|MISMATCH|RC|WIFI|AP_START) ',line)
    if m and ' IMU=' in line[m.start():] and ' OUT=' in line[m.start():] and ' trip=' in line[m.start():]:
        return line[m.start():]
    return ''
def classify(transcript,opened,received,drops):
    t=transcript.lower()
    if 'a115c7498a0dfd38' in t and '420085f5' in t:
        return 'Original R1 serial startup crash confirmed. Disconnect USB and use the repair command.'
    if 'brownout' in t:
        return 'POWER — brownout reported. Check the USB supply, cable and 3.3 V rail before another write.'
    if any(x in t for x in ['guru meditation','backtrace:', 'assert failed','watchdog','abort()','panic','rst:0x8 ','rst:0xc ','-wdt']):
        return 'RESET — possible crash or watchdog. Keep the first error and backtrace.'
    if any(x in t for x in ['invalid header','invalid segment','flash read err','hash of data','no bootable app','image at 0x']):
        return 'FLASH BOOT ERROR — save the boot messages. Keep the original backup.'
    if 'stage=' in t:
        return 'STARTUP — send the last stage and reset lines. Do not reflash repeatedly.'
    if any(x in t for x in ['waiting for download','download(usb','download_boot','download(usb/uart','download mode']):
        return 'DOWNLOAD MODE — release SW1, tap only SW2, then reopen the monitor.'
    if not opened:return 'NO PORT — no access to the same board. Check the USB cable and close other terminals.'
    if drops>=2:return 'USB RECONNECTS — repeated USB drops. Check power and the earliest boot messages.'
    if not received:return 'SILENT — no data reached the terminal. Note the blue D6 and green D7 LED behavior.'
    return 'NO STATUS — USB data arrived without a complete R1 report. Keep the first boot lines.'

def wait_app(port,expected=None,identity=None,limit=32):
    print('R1 USB monitor · normal boot · no flash writes. Keep SW1 released.')
    print('USB and antenna only. Keep the board still. Close other serial tools.')
    start=time.monotonic()
    handle=None
    previous=port
    drops=total=opened=printed=reports=0
    evidence=''
    pending=bytearray()
    prompted=False
    last_error=''
    sent=False
    good=False
    laststage=''
    first_report=0
    current_release=None
    try:
        while time.monotonic()-start<limit:
            now=time.monotonic()
            if not prompted and now-start>=6 and not reports and not laststage:
                print('No live report yet. Tap SW2 (RESET) ONCE now. Leave SW1 released. Waiting for USB to return...',flush=True)
                prompted=True
            try:
                if handle is None:
                    try:ports=port_info()
                    except (ValueError,TypeError,OSError):time.sleep(.1);continue
                    if identity is None:
                        choices=[p for p in ports if p.device==port]
                    else:
                        choices=[p for p in ports if match_board(identity,p,port)]
                    require(len(choices)<=1,'More than one matching Espressif device. Disconnect other boards.')
                    if not choices:
                        time.sleep(.12);continue
                    p=choices[0]
                    if identity is None:identity=identify(p)
                    h=StartupSerial(port=None,baudrate=115200,timeout=.12,write_timeout=.35,exclusive=True)
                    h.dtr=False;h.rts=False;h.port=p.device;h.open()
                    handle=h;opened+=1;sent=False;last_error='';reports=0;pending.clear()
                    previous=p.device;attached=time.monotonic()
                    if opened<=8:print('Listening on',previous,'at 115200',flush=True)
                if not sent and time.monotonic()-attached>1.4 and not reports:
                    # When USB was opened late an old HWCDC queue can stall.
                    # 'off' is the R1 session lock. Never send any enable commands.
                    sent=True
                    print('Requesting output lock (off).',flush=True)
                    try:handle.write(b'off\n')
                    except serial.SerialTimeoutException:print('USB write timed out. Continuing to listen.')
                chunk=handle.read(1)
                if not chunk:continue
                more=min(handle.in_waiting,2048)
                if more:chunk+=handle.read(more)
                total+=len(chunk);pending.extend(chunk)
                while b'\n' in pending or len(pending)>768:
                    end=pending.find(b'\n')+1 or 768
                    line=clean(pending[:end]);del pending[:end]
                    if not line:continue
                    valid=status_line(line)
                    if valid:
                        # The OS may still have the old app's final frames queued.
                        release=(valid[:5], ' fix=10 ' in valid)
                        if current_release!=release:
                            current_release=release
                            reports=0
                        if reports==0:first_report=time.monotonic()
                        reports+=1
                        if reports==1:print(valid,flush=True)
                        # Discard old buffered data. Demand a continuing stream.
                        if reports>=2 and time.monotonic()-first_report>.42:
                            if expected:
                                require(valid.startswith('R1 v'+expected+' '),'Unexpected application major version')
                                require(' fix=10 ' in valid,'Unexpected firmware revision. Check the boot selection and send the first status line.')
                            print('LIVE on',previous,flush=True)
                            if 'fix=10 ' in valid:print('Fix 10 running. Keep LOCK. Type why before cal to preserve the current evidence. Open the dashboard for live sensors. Use wifi after the 60 s setup delay.')
                            else:print('A previous app is running. Fix 10 has not been confirmed.')
                            print(valid,flush=True)
                            good=True
                            return handle
                    else:
                        evidence=(evidence+'\n'+line)[-10000:]
                        if 'stage=' in line:laststage=line
                        if printed<45 or ('stage=' in line and printed<70) or 'stage=STOP-' in line:
                            print('USB>',line,flush=True);printed+=1
                            if printed==45:print('Limiting repeated boot output.')
                        if 'stage=STOP-' in line:
                            raise RuntimeError('The application stopped with outputs disabled. Send the STOP line. Do not reflash again.')
            except (serial.SerialException,OSError) as exc:
                if handle:
                    drops+=1
                    if drops<=8:print('USB disconnected. Looking for the same board...',flush=True)
                    try:handle.close()
                    except (serial.SerialException,OSError):pass
                    handle=None
                if str(exc)!=last_error and drops<=8:
                    last_error=str(exc)
                    print('Port:',last_error,flush=True)
                time.sleep(.15)
        if pending:
            tail=clean(pending);print('USB fragment>',tail);evidence+='\n'+tail
        print('Summary — opens=%d  drops=%d  bytes=%d  last port=%s'%(opened,drops,total,previous))
        if laststage:print('Last startup message:',laststage)
        if reports:print('Only a short burst of R1 data arrived. No sustained stream.')
        raise RuntimeError(classify(evidence,opened,total,drops))
    finally:
        if handle and not good:
            try:handle.close()
            except (OSError,serial.SerialException):pass

LIMITS={
    'GYRO':'gyro magnitude above 3 deg/s',
    'NORM':'acceleration magnitude outside 0.92 to 1.08 g',
    'Z_LOW':'absolute Z below 0.96 g',
    'X_TILT':'absolute X above 0.10 g',
    'Y_TILT':'absolute Y above 0.10 g',
    'GAP':'more than 20000 us between usable samples',
}
def print_limits():
    for name,desc in LIMITS.items(): print(' ',name,'=',desc)
def explain(line):
    if line.startswith('# WHY '):
        fields=dict(re.findall(r'(\w+)=(\d+)',line))
        codes=[k for k in LIMITS if int(fields.get(k,0))>0]
        if not codes:print('No failed calibration checks recorded in this run. Check cal, IMU and sample progress.')
        for k in codes:print(' ',k,'x'+fields[k],'-',LIMITS[k])
        if fields.get('cal')=='500':print('Calibration completed. Any failure counts shown are historical.')
    elif line.startswith('# BREAK '):
        print('This sample reset a streak. before gives its previous length. gate lists every failed check.')
    elif line.startswith('# REJECT '):
        print('This sample failed while the streak was already zero.')
    elif line.startswith('# SKIP '):
        print('An invalid reading was excluded. A long interruption can lead to GAP on the next usable sample.')
    elif line.startswith('# I2C '):
        print('Hex device IDs only. SKIP = untested, LOW = idle line held low, NA = no complete ID read. Expect MAG=40 BAR=50.')
def input_ready():
    if os.name=='nt':
        import msvcrt
        return msvcrt.kbhit()
    return bool(select.select([sys.stdin],[],[],0)[0])
def monitor(port,expected=None,identity=None):
    dev=wait_app(port,expected,identity)
    print('Commands: raw | why | wifi | webcheck | quiet | normal | bind | cal | i2c | nose | rev1 | rev2 | rev4 | servo | pwm | off | savebench | forget | quit')
    print('Start with LOCK. R should increase right-wing-down, P should increase nose-up. Type help for details.')
    print('RAW defaults to 1 Hz. Araw/Graw are signed counts, A_g is in g, G_dps in degrees/s. Axis order is X,Y,Z.')
    print('Type why to see which checks failed, then press Enter. Use i2c with the transmitter off and LOCK.')
    last=0
    latest=time.monotonic()
    try:
        while True:
            if time.monotonic()-latest>4:
                raise RuntimeError('R1 stream stalled. Disconnect servo power. Reopen monitor for boot messages.')
            if input_ready():
                cmd=sys.stdin.readline()
                latest=time.monotonic()
                if not cmd or cmd.strip() in ('q','quit','exit'):break
                cmd=cmd.strip()
                if cmd=='help':
                    print('raw = 4 Hz sensor view, normal = 1 Hz, quiet = status only. Sampling continues in every view.')
                    print('why = counts and last failure snapshots. BREAK ended a good streak. REJECT blocked a start. SKIP was ignored.')
                    print('Before cal save the report. cal clears history and restarts calibration. 500 consecutive good readings are required.')
                    print_limits()
                    print('i2c checks chip IDs with outputs locked and transmitter off. Expect MAG=40 BAR=50. SKIP means untested.')
                    print('Hold level through cal=500. Use bind when WAIT, then Bind in the ExpressLRS Lua tool. Use standard 150 Hz. Defaults are AETR, CH5 arm and CH6 mode.')
                    print('With outputs locked, hold the aircraft nose 30-50 degrees up with no bank, send nose, then return to level. Check signs before testing.')
                    print('servo enables mapped surfaces and holds throttle at 1000 us. pwm enables mapped throttle. Both require READY, MAN, learned axes and level. off locks the pins.')
                    print('SERVO and LOCK show the calculated OUT values. The physical pins follow the stated gate restrictions. off locks this session. forget clears the persistent setting. savebench opts into independent bench PWM on subsequent boots.')
                elif cmd in ('why','wifi','webcheck','raw','normal','quiet','bind','cal','i2c','nose','rev1','rev2','rev4','servo','pwm','off','savebench','forget'):
                    if cmd in ('servo','pwm'):
                        prompt='Propeller removed and motor and ESC disconnected? '+('The mapped throttle output will output throttle PWM. ' if cmd=='pwm' else 'The mapped throttle output will stay at 1000 us. ')
                        if input(prompt+'Type BENCH to continue: ').strip()!='BENCH':
                            latest=time.monotonic();continue
                        dev.reset_input_buffer();latest=time.monotonic()
                    if cmd=='savebench':
                        print('This enables standalone PWM including throttle after the next power cycle. Disconnect motor and ESC.')
                        if input('Verified axes, control signs and loss of signal? Type SAVE BENCH to continue: ').strip()!='SAVE BENCH':
                            latest=time.monotonic();continue
                        dev.reset_input_buffer();latest=time.monotonic()
                    dev.write((cmd+'\n').encode())
                elif cmd:print('Unknown command. Type help.')
            result=clean(dev.readline(512))
            if status_line(result):latest=time.monotonic()
            if result.startswith('# '):
                print(result,flush=True)
                explain(result)
            elif result.startswith('R1 ') and time.monotonic()-last>=.96:
                print(result);last=time.monotonic()
    finally:
        if dev.is_open:
            try:
                dev.write(b'off\n')
                deadline=time.monotonic()+1.2
                while time.monotonic()<deadline:
                    r=dev.readline(512)
                    if b'Pins locked' in r: print('Output lock reported.');break
                else: print('Lock unconfirmed. Disconnect servo power.')
            except (serial.SerialException,OSError):print('USB disconnected. Lock unconfirmed. Disconnect servo power.')
            finally:dev.close()
def choose(meta):
    print('Match the transmitter ExpressLRS Lua firmware, not the EdgeTX version. Use the same regional setting.')
    for i,key in enumerate(('3-ISM','3-CE','4-ISM','4-CE'),1):
        print(' %d   %s   %s'%(i,meta[key]['version'],'ISM2G4' if key.endswith('ISM') else 'CE_LBT'))
    sel=input('Choose 1-4, or Enter to cancel: ').strip()
    if sel not in ('1','2','3','4'):return None
    return ('3-ISM','3-CE','4-ISM','4-CE')[int(sel)-1]
def main():
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action',nargs='?',default='monitor',choices=['update','repair','boot','flash','probe','monitor','restore','check','guide','commands'])
    parser.add_argument('--manual-boot',action='store_true',help='connect to an existing bootloader without a USB reset')
    parser.add_argument('--port',help='select one native Espressif port')
    parser.add_argument('--backup',help='path to the .bin for restore')
    args=parser.parse_args()
    if args.action=='commands':print((ROOT/'COMMANDS.md').read_text(encoding='utf-8'));return
    if args.action=='guide':print((ROOT/'README.md').read_text(encoding='utf-8'));return
    print('elrsFC   /   MINI R1    •    Fix 10    •    fixed-wing bench build')
    meta=images()
    if args.action=='check':
        print('All four image checks passed. No device opened.');return
    if args.action=='monitor':
        if not port_info():raise RuntimeError('No Espressif USB device. Release SW1 and tap only SW2. Reconnect USB if necessary.')
        monitor(select_port(args.port));return
    print(POLICY)
    if args.action=='restore':require(args.backup,'Use restore --backup /path/to/original.bin')
    key=None
    if args.action=='flash':
        key=choose(meta)
        if not key:return
    if args.manual_boot:
        print('Use an existing bootloader, or hold SW1, tap SW2 and release SW1.')
    else:
        print('Close all serial monitors and disconnect the dashboard. USB will reset the receiver.')
    if input('Confirm propeller removed, USB and antenna only. Enter to continue or q to cancel: ').strip():return
    port=select_port(args.port)
    before=next((identify(p) for p in port_info() if p.device==port),None)
    mode='no_reset' if args.manual_boot else 'usb_reset'
    try:
        dev,mac=getrom(port,mode,rom_only=args.action=='boot')
    except Exception:
        if not args.manual_boot:print('If USB boot failed, hold SW1, tap SW2, release SW1 and retry with --manual-boot.')
        raise
    try:
        if args.action=='boot':
            print('Download mode ready. No flash written. Run update --manual-boot or probe to restart.')
            return
        elif args.action=='probe':
            print('Device check passed. No flash written.')
        elif args.action in ('repair','update'):
            key=repair(dev,meta)
        else:
            data=restore_data(args.backup,mac) if args.action=='restore' else (ROOT/'firmware'/meta[key]['file']).read_bytes()
            print('Selected',key or 'full restore','on',port)
            print('This replaces firmware and settings without creating a backup. Confirm the Mini R1 is selected.')
            if input('Type R1 to proceed, otherwise Enter cancels: ').strip()=='R1':
                write(dev,data)
            else:
                print('Cancelled. No flash write.')
                key=None
        print('Restarting via USB...')
        try:dev.hard_reset()
        except Exception:print('Tap SW2 once to boot the board.')
    finally:dev._port.close()
    if key:
        time.sleep(.25);monitor(port,key[0],before)
if __name__=='__main__':
    if hasattr(sys.stdout,'reconfigure'):sys.stdout.reconfigure(errors='replace')
    try: main()
    except (KeyboardInterrupt,EOFError):print('\nStopped. Keep propulsion disconnected. If interrupted during a write, leave propulsion disconnected and repeat in BOOT mode using flash.');sys.exit(1)
    except Exception as e:print('\nStopped:',str(e));sys.exit(1)
