# SPDX-License-Identifier: GPL-3.0-only
from pathlib import Path as P
import subprocess as sp,re,sys,os
tmp=P(os.environ['R1_SDK']).resolve()
zig=next(tmp.glob('zigwork/*/zig.exe'))
out=tmp/'test'
for f in ('Arduino.h','esp_system.h','hal/usb_serial_jtag_ll.h','freertos/queue.h'):
 (out/f).parent.mkdir(exist_ok=True,parents=True);(out/f).touch()
for b in P('sources').glob('*/src/src'):
 print(b,flush=True)
 board=(b/'R1Board.cpp').read_text()
 (out/'servo_commands.inc').write_text(board[board.index('bool isolateMotors('):board.index('void command(')])
 (out/'servo_output.inc').write_text(board[board.index('            drivingTest=surfaceTest.step('):board.index('        }else{\n            out=fc.step')])
 for name,fil,fn in [('sample','R1Board.cpp','bool sample'),('probe','R1Board.cpp','void probeDevices'),('serial_handler','rx-serial/devSerialIO.cpp','void handleSerialIO')]:
  (out/(name+'.inc')).write_text(re.search('^'+fn+r'\(.*?^\}',(b/fil).read_text(),re.S|re.M).group())
 for t in sys.argv[1:] or ['config','advanced','servo10','host','usb','diagnostics','recovery']:
  exe=out/(t+'.exe')
  sp.run([zig,'c++','-std=c++11','-Wall','-Wextra','-Werror','-Wno-absolute-value','-Wno-unused-function','-I'+str(b),'-I'+str(out),'tests/'+t+'.cpp','-o',exe],check=True)
  sp.run([exe],check=True)
