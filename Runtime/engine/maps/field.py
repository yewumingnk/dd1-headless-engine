"""Public policy projection and private event-sourced save. No debug fields in observations."""
from atlas import *
from copy import deepcopy
import sys
def random_spec(line,level,seed,offer=None):return dict(line=line,level=level,seed=seed,offer=offer)
def plan(doc,cmd,seed):
 need(all(cmd[k]==doc[k] for k in ('session','revision','mark')) and cmd['op']=='plan' and doc['phase']=='town' and doc['plan'] is None,'stale plan')
 o=doc['offers'][cmd['arg']];need(o['offer']==cmd['arg'] and o['layout']=='generated' and o['scope']=='base','invalid offer')
 db=rules();length=o['length'];need(1<=length<=len(db['lengths']),'invalid length')
 row,=[x for x in db['layouts'] if (x['size'],x['dungeon_type'],x['quest_type'])==(db['lengths'][length-1],o['region'],o['kind'])]
 need(row['goal_candidates']==o['goal'],'quest mismatch')
 return random_spec(int(row['line']),o['difficulty'],seed,o['offer'])
def construct(spec):
 if 'fixed' in spec:return deepcopy(templates()[spec['fixed']])
 row,=[x for x in rules()['layouts'] if int(x['line'])==spec['line']]
 return generate(row,spec['level'],spec['seed'])
class Field:
 def __init__(self,spec,*,inspect=False):
  self.spec=deepcopy(spec);self.inspect=inspect;self.g=construct(spec)
  self.pos=self.g['entry'];self.seen={self.pos};self.secrets=set();self.unlocked=set()
  self.spent=set();self.pending=None;self.events=[];self.history=[];self.battles=[];self.clock=[];self.bridge=None
  self.trail=[self.pos];self.team=[];self.previous=None;self.mode='walk';self.notice='Entry';self.trigger()
 def __enter__(self):return self
 def __exit__(self,*_):self.close()
 def close(self):
  if self.bridge:self.bridge.close();self.bridge=None
 def trigger(self):
  k=self.pos;ev=self.g['contents'].get(k)
  if k in self.g.get('auto_doors',[]):self.secrets.update(v for v,u in self.g['hidden'].items() if u==k)
  if not ev or k in self.spent:return
  if ev.get('code')==13 and not any(u==k and self.visible(v) for v,u in self.g['hidden'].items()):return
  self.notice=ev.get('native_group',ev['kind']);self.events.append([k,self.notice])
  if not self.inspect and ('encounter' in ev or 'native_group' in ev or 'pending' in ev):
   self.pending=k
   self.mode='encounter' if ev.get('encounter',{}).get('scene') and self.spec.get('offer') else 'unresolved'
   self.notice='Encounter' if self.mode=='encounter' else 'Pending combat binding'
  else:self.spent.add(k)
 def visible(self,k):return k not in self.g['hidden'] or k in self.secrets
 def choices(self):
  if self.mode=='encounter':return ['battle']
  if self.mode!='walk':return []
  def allowed(k):
   gate=self.g['gates'].get(self.pos,{}).get(k,0)
   if gate==2:return self.visible(k) and self.visible(self.pos)
   if gate==1:return self.pos==self.g['entry'] or frozenset((self.pos,k)) in self.unlocked
   return gate==0
  return [k for k in self.g['links'][self.pos] if self.visible(k) and allowed(k)]
 def observe(self):
  g=self.g
  cells={k:v[:] for k,v in g['cells'].items() if self.visible(k)}
  edges=[[a,b] for a in sorted(cells) for b in g['links'][a] if a<b and b in cells]
  return dict(revision=len(self.history),position=self.pos,mode=self.mode,moves=self.choices(),cells=cells,edges=edges,
   visited=sorted(self.seen),events=deepcopy(self.events),message=self.notice,team=deepcopy(self.team))
 def authorize(self,kind,k):
  # Trusted scouting / gate facts only. These are never policy commands.
  if kind=='reveal':
   need(k in self.g['hidden'] and k not in self.secrets,'invalid reveal')
   self.secrets.add(k)
   if self.g['hidden'][k]==self.pos:self.trigger()
  elif kind=='open':
   a,b=k;need(self.g['gates'].get(a,{}).get(b)==1,'invalid gate');self.unlocked.add(frozenset(k))
  else:raise ValueError('invalid grant')
  self.history.append([kind,k])
 def submit(self,revision,choice):
  if type(revision)!=int or revision!=len(self.history) or type(choice)!=int or not 0<=choice<len(self.choices()):raise ValueError('invalid action')
  v=self.choices()[choice]
  if self.mode=='encounter':self.resolve()
  else:
   here=self.pos;g=self.g
   retrace=len(self.trail)>1 and v==self.trail[-2]
   tick=('return_room' if v in self.seen else 'room') if g['cells'][v][2] else 'door' if v in g['doors'] else  'back' if retrace else 'forward'
   if self.bridge:
    try:self.team=self.bridge.walk(tick)
    except Exception:self.rollback();raise
   if retrace:self.trail.pop()
   else:self.trail.append(v)
   self.clock.append(tick);self.previous=here;self.pos=v;self.seen.add(v);self.notice='Visited' if v in self.spent else 'Move'
   self.trigger()
  self.history.append(['act',choice]);return self.observe()
 def rollback(self):
  snap=self.dump();self.close();other=Field.load(snap);self.__dict__.update(other.__dict__)
 def resolve(self):
  need(self.mode=='encounter' and self.pending==self.pos and self.pos not in self.spent,'stale encounter')
  from combat import Combat
  if not self.bridge:self.bridge=Combat(self.spec)
  try:receipt=self.bridge.fight(self.g['contents'][self.pos]['encounter'])
  except Exception:
   # Discard a partially advanced worker. Reconstruct only from committed commands.
   self.rollback();raise
  self.battles.append(dict(cell=self.pos,**receipt));self.team=receipt['team']
  self.spent.add(self.pos);self.pending=None;self.notice=receipt['result'];self.mode='walk' if self.notice=='won' else 'end'
 def dump(self):
  body=dict(schema=1,spec=self.spec,view_only=self.inspect,map=key(self.g),book=rules()['book'],history=self.history,
    battles=self.battles,clock=self.clock,spent=sorted(self.spent),public=self.observe())
  return deepcopy(dict(body=body,digest=key(body)))
 @classmethod
 def load(cls,x):
  b=x['body'];need(x['digest']==key(b) and b['schema']==1 and b['book']==rules()['book'],'save mismatch')
  obj=cls(b['spec'],inspect=b['view_only'])
  try:
   need(b['map']==key(obj.g),'map mismatch')
   for op,k in b['history']:
    if op=='act':obj.submit(len(obj.history),k)
    else:obj.authorize(op,k)
   need(obj.dump()==x,'replay mismatch');return obj
  except Exception:obj.close();raise
def serve(spec):
 # Input consists only of a revision and an action index. Trusted host chooses map and seed.
 with Field(spec) as f:
  print(encode(f.observe()),flush=True)
  for line in sys.stdin:
   try:
    cmd=json.loads(line);need(set(cmd)=={'revision','choice'},'schema')
    response=f.submit(**cmd)
   except (ValueError,TypeError,KeyError,IndexError,StopIteration):response=dict(error='invalid action')
   print(encode(response),flush=True)

