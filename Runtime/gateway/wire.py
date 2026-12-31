from pathlib import Path
import sys,json,uuid,os
ROOT=Path(__file__).resolve().parent.parent
STATE=Path(os.environ.get('DD1_INTERFACE89_STATE',str(ROOT/'state'))).resolve()
class Stream:
 def __init__(self,c):
  from estate55 import BOOK
  responses={s['ref']for s in BOOK['skills']if s.get('response')}
  ask=c.ask;self.batch=[];self.live=False
  def capture(op,**args):
   f=ask(op,**args)
   if self.live and op in ('step','next','clock','reset') and 'state'in f:
    s=f['state']
    for e in f.get('events',[]):
     # Positive projection of visible combat facts. No audit, RNG, rule paths or messages.
     if e['type'] not in 'battle round turn use hit miss crit damage heal dot cure resist move death door stress status retreat end corpse expire skip heart guard guard_end intercept form counter passive hp_loss vacate reinforce'.split():continue
     row={k:e[k] for k in ('n','type','source','target','before','after','ref','actor','guard_iid','iid')if k in e}
     if e['type']=='use' and e.get('ref')in responses:row['response']=True
     if e['type']=='intercept':row.update(requested=e['before'],actual=e['after'])
     row.update(battle=s['battle'],seq=s['seq'],roundEnd=s['round'])
     self.batch.append(row)
   return f
  c.ask=capture
 def start(self):self.live=True;self.batch=[]
 def finish(self,frame):
  self.live=False
  prefix=[frame['session'],frame['revision']]
  frame['presentation']=dict(version=1,batch=prefix,events=[dict(e,key=prefix+[i])for i,e in enumerate(self.batch)],complete=True)
  self.batch=[]
  return frame
def serve(g,path):
 from runtime import encode
 token=uuid.uuid4().hex;stream=Stream(g.c)
 def send(o,delta=False):
  o['session']=token
  print(encode(stream.finish(o) if delta else o),flush=True)
 send(g.observe())
 for line in sys.stdin:
  try:
   m=json.loads(line)
   if m=={'op':'observe'}:send(g.observe());continue
   if type(m)!=dict or set(m)!={'session','revision','action'} or m['session']!=token:raise ValueError()
   stream.start();result=g.submit(g.session,m['revision'],m['action'])
  except (ValueError,TypeError,KeyError,OverflowError):
   stream.live=False;print('{"error":"rejected"}',flush=True);continue
  g.persist(path);send(result,True)
