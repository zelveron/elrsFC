# SPDX-License-Identifier: GPL-3.0-only
import unittest,sys,json
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import console

class UpdateConsole(unittest.TestCase):
    def test_session_and_origin(self):
        # Exercise actual HTTP parsing, response status, session and origin
        # guards using memory streams so no TCP connection or USB write occurs.
        from io import BytesIO
        from types import SimpleNamespace
        server=SimpleNamespace(addr='127.0.0.1:29200',token='test-session')
        class MemoryHandler(console.Handler):
            def setup(self):
                self.rfile=BytesIO(self.request);self.wfile=BytesIO()
            def finish(self):pass
            def log_message(self,*a):pass
        def request(method,path,headers=None,body=None):
            data=(body or '').encode('utf8')
            headers={'Host':server.addr,'Content-Length':str(len(data)),**(headers or {})}
            req=method+' '+path+' HTTP/1.0\r\n'+''.join(k+': '+v+'\r\n' for k,v in headers.items())+'\r\n'
            h=MemoryHandler(req.encode()+data,('127.0.0.1',1000),server)
            head,payload=h.wfile.getvalue().split(b'\r\n\r\n',1)
            return int(head.split()[1]),payload
        with patch.object(console,'upgrade',return_value='verified') as install:
                self.assertEqual(request('GET','/')[0],200)
                self.assertEqual(request('GET','/builds')[0],403)
                h={'X-R1-Session':server.token}
                self.assertEqual(len(json.loads(request('GET','/builds',h)[1])),4)
                self.assertEqual(request('POST','/install',h,'3-ISM')[0],403)
                h['Origin']='https://example.org'
                self.assertEqual(request('POST','/install',h,'3-ISM')[0],403)
                h['Origin']='http://'+server.addr
                self.assertEqual(request('POST','/install',h,'long invalid')[0],403)
                self.assertEqual(request('POST','/install',h,'3-ISM')[0],200)
                install.assert_called_once_with('3-ISM')
    def test_wrong_major_or_region(self):
        b=console.mini.images()
        with patch.object(console.mini,'port_info',return_value=[]) as check:
            self.assertRaisesRegex(RuntimeError,'Unknown build',console.upgrade,'other')
            check.assert_not_called()
        self.assertEqual(len(b),4)
if __name__=='__main__':unittest.main(verbosity=2)
