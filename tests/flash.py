# SPDX-License-Identifier: GPL-3.0-only
"""Exercise the packaged Espressif writer against a fake flash endpoint."""
import sys,zlib,hashlib,io,contextlib,tempfile,unittest
from unittest.mock import patch
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import mini as app
class Device:
    CHIP_NAME='ESP32-S3'
    IMAGE_CHIP_ID=9
    FLASH_WRITE_SIZE=16384
    FLASH_SECTOR_SIZE=4096
    BOOTLOADER_FLASH_OFFSET=0
    IS_STUB=True
    secure_download_mode=False
    def __init__(self):
        self.mem=bytearray(b'\xff'*app.SIZE)
        self._port=self;self.reads=[];self.writes=[]
    def close(self):pass
    def get_flash_cap(self):return 1
    def get_pkg_version(self):return 0
    def flash_id(self):return 0x1740c8
    def get_chip_description(self):return 'simulated'
    def get_chip_features(self):return []
    def read_mac(self):return (1,2,3,4,5,6)
    def flash_set_parameters(self,n):assert n==app.SIZE
    def get_secure_boot_enabled(self):return False
    get_encrypted_download_disabled=get_flash_encryption_enabled=get_secure_boot_enabled
    def get_chip_revision(self):return 1
    def flash_defl_begin(self,n,ncomp,address):
        self.writes.append((address,n));self.dec=zlib.decompressobj();self.a=address;self.seq=0
        return (ncomp+self.FLASH_WRITE_SIZE-1)//self.FLASH_WRITE_SIZE
    def flash_defl_block(self,data,seq,timeout=None):
        assert seq==self.seq
        self.seq+=1; d=self.dec.decompress(data)
        self.mem[self.a:self.a+len(d)]=d;self.a+=len(d)
    def flash_md5sum(self,addr,size):
        return hashlib.md5(self.mem[addr:addr+size]).hexdigest()
    def flash_begin(self,n,a):pass
    def flash_defl_finish(self,reboot):assert not reboot
    def read_reg(self,*a,**kwargs):return 0
    def read_flash(self,a,n,fn=None):
        assert n<0x340000,"Attempted a full-chip read"
        self.reads.append((a,n))
        return bytes(self.mem[a:a+n])
    def erase_region(self,a,n):self.mem[a:a+n]=b'\xff'*n
    def hard_reset(self):pass
class Tests(unittest.TestCase):
    def test_boot_modes(self):
        for action,flags,mode in [('boot',[],'usb_reset'),('probe',[],'usb_reset'),('update',[],'usb_reset'),('repair',['--manual-boot'],'no_reset')]:
            dev=Device()
            image=(app.ROOT/'firmware'/app.images()['3-ISM']['file']).read_bytes()
            dev.mem[:len(image)]=image
            with self.subTest(action=action),patch.object(app,'getrom',return_value=(dev,'id')) as rom,patch.object(app,'select_port',return_value='mock'),patch.object(dev,'hard_reset') as reset,patch('builtins.input',side_effect=['']),patch.object(sys,'argv',['tool',action,*flags]),patch.object(app,'port_info',return_value=[]),contextlib.redirect_stdout(io.StringIO()):
                app.main()
                rom.assert_called_once_with('mock',mode,rom_only=action=='boot')
                self.assertEqual(reset.call_count,0 if action=='boot' else 1)
                self.assertFalse(dev.writes)
    def test_all_images(self):
        for key,j in app.images().items():
            with self.subTest(key=key),contextlib.redirect_stdout(io.StringIO()):
                dev=Device()
                data=(app.ROOT/'firmware'/j['file']).read_bytes()
                app.write(dev,data)
                self.assertEqual(dev.mem[:len(data)],data)
                self.assertIn(b'CE_LBT' if key.endswith('CE') else b'ISM2G4',data)
    def test_restore_existing(self):
        with tempfile.TemporaryDirectory() as path,contextlib.redirect_stdout(io.StringIO()):
            dev=Device();dev.mem[0:128]=bytes(range(128))
            snap=bytes(dev.mem)
            p=Path(path)/'abc-previous.bin';p.write_bytes(snap);p.with_suffix('.sha256').write_text(app.digest(snap))
            self.assertRaises(RuntimeError,app.restore_data,p,'different')
            dev.mem[:10000]=b'a'*10000
            app.write(dev,app.restore_data(p,'abc'))
            self.assertEqual(snap,dev.mem)
            self.assertEqual(dev.reads,[])
            p.write_bytes(b'corrupt')
            self.assertRaises(RuntimeError,app.restore_data,p,'abc')
    def test_compatibility(self):
        for key,val in [('CHIP_NAME','ESP32-C3'),('secure_download_mode',True),('get_flash_cap',lambda:0),('get_secure_boot_enabled',lambda:True),('get_flash_encryption_enabled',lambda:True),('flash_id',lambda:0x1640c8)]:
            dev=Device();setattr(dev,key,val)
            with patch.object(app.esptool,'detect_chip',return_value=dev),contextlib.redirect_stdout(io.StringIO()):
                self.assertRaises(RuntimeError,app.getrom,'test')
    def test_install(self):
        with tempfile.TemporaryDirectory() as path,contextlib.redirect_stdout(io.StringIO()):
            dev=Device();dev.mem[0x670000:0x670005]=b'wrong'
            with patch.object(app.esptool,'detect_chip',return_value=dev),patch.object(app,'select_port',return_value='mock'),patch.object(app.time,'sleep'),patch.object(app,'monitor') as monitor,patch('builtins.input',side_effect=['4','','R1']),patch.object(sys,'argv',['tool','flash']),patch.object(app,'port_info',return_value=[]):
                app.main()
                monitor.assert_called_once_with('mock','4',None)
                self.assertEqual(dev.mem[0x670000:0x670005],b'wrong')
                self.assertEqual(dev.reads,dev.writes)
                self.assertFalse(hasattr(app,'backup'))
    def test_partial_write(self):
        dev=Device()
        data=(app.ROOT/'firmware'/app.images()['3-ISM']['file']).read_bytes()
        dev.mem[0x8000:0x10000]=bytes(range(256))*128
        dev.mem[0x670000:0x670005]=b'SAVED'
        with contextlib.redirect_stdout(io.StringIO()): app.write(dev,data,preserve=True)
        self.assertEqual(dev.mem[:0x8000],bytes([255])*0x8000)
        self.assertEqual(dev.writes,[(65536,len(data)-65536)])
        self.assertEqual(dev.mem[0x10000:len(data)],data[0x10000:])
        self.assertEqual(dev.mem[0x8000:0x10000],bytes(range(256))*128)
        self.assertEqual(dev.mem[0x670000:0x670005],b'SAVED')
    def test_recognition(self):
        data=(app.ROOT/'firmware'/app.images()['3-ISM']['file']).read_bytes()
        dev=Device()
        dev.mem[:len(data)]=data
        tag=data[0x100b0:0x100d0].hex()
        record=dict(build='test',key='3-ISM',end=len(data),boot=dev.flash_md5sum(0,0x8000),table=dev.flash_md5sum(0x8000,0x1000),app=dev.flash_md5sum(0x10000,len(data)-0x10000),ota=dev.flash_md5sum(0xe000,0x2000))
        entries={tag:record}
        with contextlib.redirect_stdout(io.StringIO()):self.assertEqual(app.identify_old(dev,entries),record)
        self.assertEqual(dev.reads,[(65536,256)])
        self.assertRaises(RuntimeError,app.identify_old,dev,{})
        for pos in [0,0x8000,0xe000,0x10000,0x100b0,0x23543,len(data)-1]:
            dev.mem[pos]^=1
            self.assertRaises(RuntimeError,app.identify_old,dev,entries)
            dev.mem[pos]^=1
        self.assertEqual(dev.writes,[])
    def test_corrupt_readback(self):
        dev=Device();dev.read_flash=lambda a,n,fn:b'x'*n
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertRaisesRegex(RuntimeError,'mismatch',app.write,dev,(app.ROOT/'firmware'/app.images()['3-CE']['file']).read_bytes())
    def test_serial_filter(self):
        with patch.object(app,'port_info',return_value=[]),patch.object(app.list_ports,'comports',return_value=[]):
            self.assertRaises(RuntimeError,app.select_port)
        with patch.object(app,'port_info',return_value=[1,2]):
            self.assertRaises(RuntimeError,app.select_port)
if __name__=='__main__':unittest.main(verbosity=2)
