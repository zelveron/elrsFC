# SPDX-License-Identifier: GPL-3.0-only
"""Allow python3 MiniR1-Fix10.zip to run directly on Ubuntu, including ARM64."""
import os, sys, zipfile, tempfile, runpy
from pathlib import Path
sys.dont_write_bytecode=True
def launch(root):
    sys.path.insert(0,str(root/'vendor'))
    sys.path.insert(0,str(root))
    runpy.run_path(str(root/'mini.py'),run_name='__main__')
if zipfile.is_zipfile(sys.argv[0]):
    path=Path(sys.argv[0]).resolve()
    with tempfile.TemporaryDirectory(prefix='mini-r1-') as folder:
        with zipfile.ZipFile(path) as z:
            for item in z.namelist():
                if item in ('mini.py','README.md','COMMANDS.md') or item.startswith(('vendor/','firmware/')):
                    z.extract(item,folder)
        launch(Path(folder))
else:
    launch(Path(__file__).resolve().parent)
