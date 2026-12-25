from pathlib import Path as P
import subprocess as sp,os,sys,shlex,concurrent.futures,hashlib
tmp=P(os.environ['R1_SDK']).resolve()
root=P.cwd();os.chdir(tmp)
sdkroot=P('esp32-2.0.17')
sdk=sdkroot/'tools/sdk/esp32s3'
core=sdkroot/'cores/esp32'
xt=next((P(os.environ['LOCALAPPDATA'])/'Arduino15/packages/esp32/tools/xtensa-esp32s3-elf-gcc').glob('*/bin'))
env={**os.environ,'PATH':str(xt)+';'+os.environ['PATH']}
p={x.split('=',1)[0]:x.split('=',1)[1] for x in (sdkroot/'platform.txt').read_text().splitlines() if '=' in x}
def flags(k):
    return p['compiler.'+k+'.esp32s3'].replace('{compiler.sdk.path}',sdk.as_posix()).replace('"-I','-I').replace('" ',' ').replace('"','').split()
def tool(name,args):
    return sp.run([str(xt/('xtensa-esp32s3-elf-'+name+'.exe')),*args],capture_output=True,env=env,executable=str(xt/('xtensa-esp32s3-elf-'+name+'.exe')))
def writeargs(file,args):
    file.write_text('\n'.join(str(x).replace('\\','/').replace('"','\\"') for x in args))
def build(v,domain):
    base=root/('sources/ExpressLRS-'+v+'/src')
    out=tmp/("bench10-"+v+domain)
    out.mkdir(exist_ok=True)
    libs=[d for d in (base/'lib').iterdir() if d.is_dir() and d.name not in 'SX127xDriver LR1121Driver FSKRadioLib'.split()]
    dirs=[d/'src' if (d/'src').is_dir() else d for d in libs]
    adirs=[sdkroot/'libraries'/d/'src' for d in 'SPI Wire WiFi Preferences FS SPIFFS LittleFS Update DNSServer ESPmDNS WiFiClientSecure EEPROM HTTPClient'.split()]
    headers=[core,sdkroot/'variants/esp32s3',base/'include',base/'vendor/mavlink',base/'src',*dirs,*adirs]
    common=flags('cpreprocessor.flags')
    common=[a if not a.startswith(('-DMBEDTLS_CONFIG_FILE','-DIDF_VER')) else a.split('=')[0]+'="'+a.split('=')[1]+'"' for a in common]
    common += ['-I'+d.as_posix() for d in headers+[sdk/'dio_qspi/include']]
    common += '-Os -g0 -DF_CPU=240000000L -DARDUINO=10819 -DARDUINO_ESP32S3_DEV -DARDUINO_ARCH_ESP32 -DARDUINO_PARTITION_default_8MB -DESP32 -DCORE_DEBUG_LEVEL=0 -DARDUINO_RUNNING_CORE=1 -DARDUINO_EVENT_RUNNING_CORE=1 -DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=0 -DARDUINO_USB_MSC_ON_BOOT=0 -DARDUINO_USB_DFU_ON_BOOT=0 -DCONFIG_DISABLE_HAL_LOCKS=1 -DCONFIG_TCPIP_LWIP=1 -DBEARSSL_SSL_BASIC'.split()
    common+=['-DARDUINO_BOARD="ESP32S3_DEV"','-DARDUINO_VARIANT="esp32s3"']
    def asc(s):return ','.join(str(ord(x)) for x in s)
    appflags=['-DR1_MAJOR='+v[0],'-DLATEST_COMMIT='+asc('82d06d6'),'-DLATEST_VERSION='+asc(v+'-R1-Fix10'),'-DTARGET_NAME=UNIFIED_ESP32S3_2400_RX','-DPLATFORM_ESP32=1','-DPLATFORM_ESP32_S3=1','-DTARGET_RX=1','-DRADIO_SX128X=1','-DLOCK_ON_FIRST_CONNECTION','-DRCVR_UART_BAUD=420000','-include','stdint.h','-include','target/Unified_ESP_RX.h']
    if domain=='CE':appflags+=['-DRegulatory_Domain_EU_CE_2400']
    objs=[]
    jobs=[]
    for isapp,folders in [(True,[base/'src',*dirs]),(False,[core,*adirs])]:
        for kind in ('cpp','c','S'):
            opts=flags(kind+'.flags')+common+(appflags if isapp else [])
            rsp=out/(('app' if isapp else 'core')+kind+'.rsp')
            writeargs(rsp,opts)
            for d in folders:
                for f in sorted(d.rglob('*.'+kind,case_sensitive=True)):
                    if f.name.startswith(('test','tx_','ESP8266','STM32')) or any(x in f.parts for x in ['tests','examples','test','tx-crsf','SCREEN','tx-serial','BLE','Backpack','BUZZER','DAC','GSENSOR','POWER_DETECT','VTX']):continue
                    obj=out/(d.name+'_'+f.name+'.o')
                    if obj in objs:raise ValueError(obj)
                    objs.append(obj)
                    deps=[f,*list((base/'src').glob('R1*'))] if f.name in ('R1Board.cpp','rx_main.cpp','devWIFI.cpp','options.cpp') else [f]
                    if obj.exists() and obj.stat().st_mtime>max(e.stat().st_mtime for e in deps) and not os.getenv('R1_CLEAN'):continue
                    jobs.append((kind,rsp,f,obj))
    def compile(j):
        kind,rsp,f,obj=j
        extra=['-include','crsf_protocol.h'] if f.name=='MAVLink.cpp' and v[0]=='4' else []
        r=tool('g++' if kind=='cpp' else 'gcc',['@'+str(rsp),*extra,f,'-o',obj])
        if r.returncode:
            print(f,r.stderr.decode(errors='ignore')[-1600:],flush=True)
            return False
        return True
    print(v,domain,'compiling',len(jobs),flush=True)
    with concurrent.futures.ThreadPoolExecutor(6) as ex:
        if not all(list(ex.map(compile,jobs))):return False
    elf=out/'firmware.elf'
    rsp=out/'link.rsp'
    writeargs(rsp,['-L'+(sdk/k).as_posix() for k in ['lib','ld','dio_qspi']]+flags('c.elf.flags')+['-Wl,--start-group',*objs,*flags('c.elf.libs'),'-Wl,--end-group','-Wl,-EL','-o',elf])
    r=tool('g++',['@'+str(rsp)])
    if r.returncode:print(r.stderr.decode(errors='ignore')[-4000:]);return False
    print(tool('size',[elf]).stdout.decode())
    sp.run([sys.executable,'-B','-m','esptool','--chip','esp32s3','elf2image','--flash_mode','dio','--flash_freq','80m','--flash_size','8MB','--elf-sha256-offset','0xb0','-o',str(out/'firmware.bin'),str(elf)],env={**env,'PYTHONPATH':str(root/'vendor')},check=True)
    print('OK',v,domain,flush=True)
    return True
for spec in sys.argv[1:]:
    if not build('4.1.0' if spec[0]=='4' else '3.6.3',spec[1:]):sys.exit(1)
