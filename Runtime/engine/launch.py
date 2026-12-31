"""Python 3.13 x64 Windows. JSON Lines on stdin/stdout."""
import sys,hashlib,json,runpy
from pathlib import Path
root=Path(__file__).resolve().parent
if not sys.flags.isolated or not sys.flags.no_site or not sys.flags.dont_write_bytecode or not __debug__:raise SystemExit("use python -I -S -B -X utf8 launch.py")
index=json.loads((root/'lock.json').read_bytes())
for k,v in index['files'].items():
 if hashlib.sha256((root/k).read_bytes()).hexdigest()!=v:raise SystemExit('package mismatch '+k)
sys.path.insert(0,str(root/'app'))
runpy.run_module('api71',run_name='__main__')
