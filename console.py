# SPDX-License-Identifier: GPL-3.0-only
"""Loopback-only, session-authorized Mini R1 application updater."""
from http.server import BaseHTTPRequestHandler, HTTPServer
import hashlib, json, secrets, webbrowser, time, os
import mini
from mini import require, ROOT

def region_info(b,key):
    def md(a,z=None):return hashlib.md5(b[a:z]).hexdigest()
    return dict(build='current',key=key,end=len(b),boot=md(0,0x8000),table=md(0x8000,0x9000),ota=md(0xe000,0x10000),app=md(0x10000))

def check_locked(p,major,version=None):
    d=mini.serial.Serial(port=None,baudrate=115200,timeout=.25)
    d.dtr=False;d.rts=False;d.port=p.device
    with d:
        until=time.monotonic()+5
        seen=0
        while time.monotonic()<until:
            line=mini.status_line(mini.clean(d.readline(2500)))
            if not line:continue
            require(line.startswith('R1 v'+major+' RF=A9B7 ') and ' SAFE ' in line and ' LOCK ' in line
                and 'trip=0 ' in line and 'auto=0 ' in line and 'saved=0 ' in line
                and any(' '+s+' ' in line for s in ('BIND','WAIT','WIFI')),'Expected locked, healthy Mini R1 without standalone or active RC.')
            if version:require('fix='+version+' ' in line,'Wrong running version.')
            seen+=1
            if seen>=2:return line
    raise RuntimeError('No two confirmed locked status messages.')

def upgrade(key):
    meta=mini.images()
    require(key in meta,'Unknown build.')
    previous=json.loads((ROOT/'firmware/previous.json').read_text())
    image=None
    for k,m in meta.items():
        b=(ROOT/'firmware'/m['file']).read_bytes()
        require(hashlib.sha256(b).hexdigest()==m['sha256'],'Image changed.')
        previous[b[0x100b0:0x100d0].hex()]=region_info(b,k)
        if k==key:image=b
    p,=mini.port_info()
    ident=mini.identify(p)
    print(check_locked(p,key[0]),flush=True)
    time.sleep(.25)
    dev,_=mini.getrom(p.device,'usb_reset')
    writing=False
    try:
        installed=mini.identify_old(dev,previous)
        require(installed['key']==key,'Use the installed radio version and region.')
        dest=region_info(image,key)
        require(all(dest[k]==installed[k] for k in ('boot','table','ota')),'Loader, partition or OTA mismatch.')
        if installed['build']!='current':
            writing=True
            mini.write(dev,image,preserve=True)
            writing=False
            result='Application verified byte for byte.'
        else:result='Identical application verified. No write needed.'
    finally:
        try:
            if not writing:dev.hard_reset()
        finally:dev._port.close()
    time.sleep(1.5)
    for _ in range(25):
        match=[q for q in mini.port_info() if mini.match_board(ident,q,p.device)]
        if len(match)==1:break
        time.sleep(.4)
    require(len(match)==1,'Board not rediscovered.')
    print(check_locked(match[0],key[0],'10'),flush=True)
    return result

class Handler(BaseHTTPRequestHandler):
    def reply(self,code,obj):
        data=obj if isinstance(obj,bytes) else json.dumps(obj).encode()
        self.send_response(code)
        self.send_header('Content-Type','text/html; charset=utf-8' if isinstance(obj,bytes) else 'application/json')
        self.send_header('X-Frame-Options','DENY')
        self.send_header('Content-Security-Policy',"default-src 'none'; connect-src 'self'; style-src 'unsafe-inline'; script-src 'unsafe-inline' 'wasm-unsafe-eval'; img-src data: blob:; frame-ancestors 'none'")
        self.send_header('Cache-Control','no-store')
        self.send_header('Content-Length',str(len(data)));self.end_headers();self.wfile.write(data)
    def allowed(self):
        return self.headers.get('Host')==self.server.addr and secrets.compare_digest(self.headers.get('X-R1-Session',''),self.server.token)
    def do_GET(self):
        if self.path=='/' and self.headers.get('Host')==self.server.addr:
            return self.reply(200,(ROOT/'dashboard/index.html').read_bytes())
        if self.path=='/builds' and self.allowed():return self.reply(200,mini.images())
        self.reply(403,{'error':'Session required.'})
    def do_POST(self):
        if self.path!='/install' or not self.allowed() or self.headers.get('Origin')!='http://'+self.server.addr or self.headers.get('Content-Length') not in ('4','5'):
            return self.reply(403,{'error':'Invalid session.'})
        try:result=upgrade(self.rfile.read(int(self.headers['Content-Length'])).decode('ascii'))
        except Exception as ex:return self.reply(400,{'error':str(ex)})
        self.reply(200,{'message':result})

if __name__=='__main__':
    mini.images()
    with HTTPServer(('127.0.0.1',0),Handler) as server:
        server.addr='127.0.0.1:'+str(server.server_port);server.token=secrets.token_urlsafe(32)
        print('Mini R1 local updater. Close this window to stop after the update.')
        url='http://'+server.addr+'/#update='+server.token
        if not webbrowser.open(url):print(url)
        try:server.serve_forever()
        except KeyboardInterrupt:pass
