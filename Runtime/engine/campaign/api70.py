"""Single-writer host. Host chooses the operation. Public clients never submit state."""
import re,msvcrt
from cycle70 import *
def serve(g,path):
 token=uuid.uuid4().hex
 def emit(o):
  o['session']=token;print(encode(o),flush=True)
 emit(g.observe())
 for line in sys.stdin:
  try:
   m=json.loads(line)
   if m==dict(op='observe'):emit(g.observe());continue
   need(type(m)==dict and set(m)=={'session','revision','action'} and m['session']==token,'foreign')
   result=g.submit(g.session,m['revision'],m['action'])
  except (ValueError,TypeError,KeyError,OverflowError):
   print('{"error":"rejected"}',flush=True);continue
  g.persist(path);emit(result)
