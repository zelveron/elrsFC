# SPDX-License-Identifier: GPL-3.0-only
"""Linux pseudo-terminal tests for offline R1 USB commissioning."""
import os,sys,io,contextlib,unittest,threading,time,pty,select,termios
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import mini as m
LINE=(b'R1 v3 RF=A9B7 BIND N=0 age=99999 IMU=47/OK cal=500 samples=560 MAG=40 BAR=50 axis=0,1 R=0.1 P=0.1 '
      b'CH=880,880,880,880,880,880 MAN SAFE OUT=1500,1500,1000,1500 LOCK rev=1,1,1 trip=0 saved=0 auto=0\n')
class Port:
    def __init__(self):
        self.master,self.slave=pty.openpty()
        self.info=SimpleNamespace(serial_number='same',location='1-2:1.0',device=os.ttyname(self.slave))
    def close(self):
        for fd in (self.master,self.slave):
            try:os.close(fd)
            except OSError:pass
    def stream(self):
        for n in range(4):
            os.write(self.master,LINE[:35]);time.sleep(.02)
            os.write(self.master,LINE[35:]);time.sleep(.18)
class TestMonitor(unittest.TestCase):
    def setUp(self):
        self.a=Port();self.b=Port()
        self.ports=[self.a.info]
        self.log=io.StringIO()
    def tearDown(self):
        self.a.close();self.b.close()
    def runport(self,fn,duration=2.5):
        worker=threading.Thread(target=fn)
        with patch.object(m,'port_info',side_effect=lambda:self.ports),contextlib.redirect_stdout(self.log):
            worker.start()
            try:
                with m.wait_app(self.a.info.device,limit=duration) as device:
                    return device.port
            finally:worker.join()
    def test_queued_boot_no_flush_and_live(self):
        os.write(self.a.master,b'ESP-ROM:esp32s3\n')
        def send():
            time.sleep(.08)
            os.write(self.a.master,b'\x1b[2Jfragment')
            self.a.stream()
        self.assertEqual(self.runport(send),self.a.info.device)
        self.assertIn('ESP-ROM:esp32s3',self.log.getvalue())
        self.assertNotIn('\x1b',self.log.getvalue())
        self.assertIn('LIVE',self.log.getvalue())
    def test_renumber(self):
        def send():
            time.sleep(.15)
            self.ports=[self.b.info]
            os.close(self.a.master);self.a.master=-1
            time.sleep(.4)
            self.b.stream()
        self.assertEqual(self.runport(send),self.b.info.device)
        self.assertIn('USB disconnected',self.log.getvalue())
    def test_safe_wake(self):
        buf=[]
        def send():
            if select.select([self.a.master],[],[],2)[0]:
                buf.append(os.read(self.a.master,300))
                os.write(self.a.master,b'# Pins locked for this session\n')
                self.a.stream()
        self.runport(send,3.2)
        self.assertEqual(buf,[b'off\n'])
    def test_no_data(self):
        with self.assertRaisesRegex(RuntimeError,'SILENT'): self.runport(lambda:None,.35)
    def test_no_stale_burst(self):
        def send():
            time.sleep(.075)
            os.write(self.a.master,LINE*4)
        with self.assertRaisesRegex(RuntimeError,'NO STATUS'): self.runport(send,.85)
    def test_panics_and_boot(self):
        for msg,result in [(b'Guru Meditation Error: test','RESET'),(b'ESP-ROM waiting for download','DOWNLOAD MODE'),
              (b'# R1-USB2 v3 stage=radio reset=power prev=unknown ms=700','STARTUP'),
              (b'Brownout detector was triggered','POWER'),(b'invalid header: 0xffffffff','FLASH BOOT ERROR')]:
            def send():
                time.sleep(.05)
                os.write(self.a.master,msg+b'\n')
            with self.assertRaisesRegex(RuntimeError,result):self.runport(send,.3)
            self.assertIn(msg.decode(),self.log.getvalue())
    def test_log_limit_and_stop(self):
        def send():
            time.sleep(.05)
            os.write(self.a.master,b"load:0x123\n"*100+b"# R1-FIX3 v3 stage=STOP-flash-imu reset=power prev=unknown\n")
        with self.assertRaisesRegex(RuntimeError,'outputs disabled'):self.runport(send,.8)
        self.assertEqual(self.log.getvalue().count("Limiting repeated boot output"),1)
        self.assertIn("STOP-flash-imu",self.log.getvalue())
    def test_crash_log(self):
        self.assertIn("startup crash",m.classify("Backtrace: 0x420085f5:0x3fcebbf0 0x42009d09:0x3fcebc10 0x420216dd:0x3fcebc50\nELF file SHA256: a115c7498a0dfd38",1,6303,0))
    def test_cli_default_monitor(self):
        with patch.object(m,'port_info',return_value=self.ports),patch.object(m,'getrom',side_effect=AssertionError),patch.object(m,'monitor') as mon,patch.object(sys,'argv',['mini']),contextlib.redirect_stdout(self.log):
            m.main();mon.assert_called_once_with(self.a.info.device)
    def test_wrong_board(self):
        self.b.info.serial_number='different'
        self.assertFalse(m.match_board(m.identify(self.a.info),self.b.info,self.a.info.device))
    def test_raw_why_and_i2c(self):
        class Stream:
            def __init__(self):
                self.is_open=True
                self.sent=[]
                self.lines=[]
            def write(self,b):
                self.sent.append(b)
                self.lines.append({
                  b'why\n':b'# WHY ms=1065 imu=READY cal=9/500 best=312 resets=1 rejects=2 GYRO=1 NORM=0 Z_LOW=0 X_TILT=0 Y_TILT=0 GAP=1\n',
                  b'raw\n':b'# RAW ms=1234 Araw=0,0,4096 Graw=-123,0,0\n',
                  b'quiet\n':b'# RAW paused\n',
                  b'normal\n':b'# RAW 1 Hz\n',
                  b'i2c\n':b'# I2C OK idle SDA=1 SCL=1 MAG=40 BAR=50 0x76=50 0x77=NA\n',
                  b'off\n':b'# Pins locked for this session\n'}[b])
            def readline(self,n):return self.lines.pop(0) if self.lines else LINE
            def close(self):self.is_open=False
        dev=Stream()
        commands='raw\nwhy\nnormal\nquiet\ni2c\nquit\n'
        with patch.object(m,'wait_app',return_value=dev),patch.object(m.select,'select',return_value=([1],[],[])),patch.object(m.sys,'stdin',io.StringIO(commands)),contextlib.redirect_stdout(self.log):
            m.monitor('mock')
        self.assertEqual(dev.sent,[b'raw\n',b'why\n',b'normal\n',b'quiet\n',b'i2c\n',b'off\n'])
        for msg in ('Araw=0,0,4096','GYRO x1','GAP x1','BAR=50','Output lock reported'):
            self.assertIn(msg,self.log.getvalue())
        self.assertNotIn('X_TILT x',self.log.getvalue())
        self.assertFalse(dev.is_open)
    def test_revision(self):
        with contextlib.redirect_stdout(self.log):
            for version in [3,4,5,6,9,10]:
                def send():
                    time.sleep(.08)
                    for _ in range(4):
                        os.write(self.a.master,LINE[:-1]+(' fix=%s hdr=OK cfg=BUILTIN\n'%version).encode())
                        time.sleep(.18)
                with patch.object(m,'port_info',return_value=self.ports):
                    worker=threading.Thread(target=send)
                    worker.start()
                    try:
                        if version!=10:
                            with self.assertRaisesRegex(RuntimeError,'Unexpected firmware revision'):
                                m.wait_app(self.a.info.device,'3',limit=1.8)
                        else:
                            with m.wait_app(self.a.info.device,'3',limit=1.8) as h:self.assertTrue(h.is_open)
                    finally:worker.join()
    def test_accept_4(self):
        self.assertTrue(m.status_line(LINE.decode().replace('v3','v4').replace('BIND','RF_FAIL')))
        self.assertFalse(m.status_line('R1 v3 RF=A9B7 WAIT N=0'))
if __name__=='__main__':unittest.main(verbosity=2)
