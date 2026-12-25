# SPDX-License-Identifier: GPL-3.0-only
from pathlib import Path
import base64,json,re,subprocess,sys
d=Path(__file__).resolve().parent
def read(name):return (d/name).read_text(encoding='utf8')
board=read('../docs/board.svg')
board='<svg viewBox="45 155 990 570" font-family="Segoe UI,sans-serif">'+board[board.index('<rect x="54" y="162"'):board.index('<text x="1047"')]
board=re.sub(r'[\x00-\x08\x0b-\x1f]','',board)
for i in range(8):
    y=338.4+45.72*i
    board+=f'<g style="cursor:pointer"><rect id="pad{i+1}" x="875" y="{y-19}" rx="8" width="133" height="38" stroke-width="3"/><text x="941" y="{y+7}" pointer-events="none" fill="white" font-size="22" text-anchor="middle">J{i+1}</text></g>'
board=board.replace('J12   DISPLAY','J12   MAG I²C')+'</svg>'
html=read('console.in.html')
page=read('servo-test.html')+read('lab.html').replace('<!--NAV_PANEL-->',read('nav.html')).replace('<div id="extra"','<p class="hint" id="accValues"></p><div id="extra"')
scripts='\n'.join(read(x+'.js') for x in ('lab','simulator','navigation','updater','servo-test','start'))
scripts=scripts.replace("'__BOARD_SVG__'",json.dumps(board)).replace('__WASM__',base64.b64encode((d.parent/'sim/controller.wasm').read_bytes()).decode())
html=html.replace('<!--LAB_HTML-->',page).replace('/*LAB_JS*/',scripts)
(d/'index.html').write_bytes(html.encode())
subprocess.run([sys.executable,'-B',str(d/'embed.py')],check=True)
