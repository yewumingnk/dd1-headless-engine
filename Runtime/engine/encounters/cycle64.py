"""Base-only campaign adapter. No choice of enemy, seed or encounter is accepted by submit."""
from pathlib import Path
import sys,hashlib
ROOT64=Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT64.parent/'management'))
from cycle61 import *
from bridge import Bridge
import estate55
HERE=ROOT64
MATERIAL=HERE.parent/'rules/规则'
RULES64=read(HERE/'special.json')
BINARY=Path(__file__).resolve().parent.parent/'app/bin/Battle.exe'
STAMP=key([RULEHASH,sha(BINARY),sha(HERE/'special.json'),sha(HERE/'cycle64.py'),sha(HERE/'bridge.py')])
def engine():
 need(sha(estate55.PACK)==RULES64['parent'],'parent')
 return estate55.DriverEngine(estate55.PACK,True,BINARY)
groups={}
for f in RULES64['formations']:
 area=f['source'].split('/')[1]
 if area not in ('crypts','weald','cove','warrens'):continue
 pool=area+'.'+f['source'].split('.')[-3]
 if f['label']=='summon_mash_shambler' or '.conditional.'in f['source']:
  groups.setdefault(pool,[]).append(f)
def eligible(f,light,used,capacity,history):
 v=f['condition']
 if history.count(f['id'])>=int(v['limit'][0]):return False
 if 'darkness_range'in v:
  lo,hi=map(int,v['darkness_range']);return lo*100<=light<=hi*100
 lo,hi=map(float,v['inventory_valid_item_percent_range'])
 return capacity>0 and lo*capacity<=used<=hi*capacity
class Cycle(Bridge,Cycle):
 def deploy(self):
  super().deploy()
  self.history[-1]['special64']={}
 def scene64(self,uid):
  if uid in SCENES:return SCENES[uid]
  f=next(x for x in groups[self.road.g['pool']] if x['id']==uid)
  return dict(id=uid,mission=dict(pool=self.road.g['pool'],origin=dict(uid=uid,types=f['names'])))
 def event_menu(self):
  if self.queue[0]['kind']=='summon' and self.queue[0]['prop']=='summon_mash_shambler' and self.altar():
   return [['battle']]
  return super().event_menu()
 def altar(self):
  return next((f for f in groups.get(self.road.g['pool'],[])if f['label']=='summon_mash_shambler'),None)
 def resolve_event(self,op,*args):
  e=self.queue[0]
  if e['kind']!='summon' or op!='battle':return super().resolve_event(op,*args)
  need(e['prop']=='summon_mash_shambler' and e['pos']==self.road.pos and self.altar(),'altar')
  self.queue.pop(0)
  self.queue64(self.altar(),'altar')
  self.combat()
 def queue64(self,f,why):
  need(not self.night and self.phase=='field','pending')
  self.night=dict(scene=f['id'],uid=f['id'],cause=why)
  self.record('special_source',f['id'],why,self.road.pos)
  if f['names'][0].startswith('shambler_'):self.torch(-self.light())
 def surprise(self):
  if self.night and self.night['cause']in ('altar','roaming'):
   return 'heroes' if self.scene64(self.night['uid'])['mission']['origin']['types'][0].startswith('shambler_') else 'none'
  return super().surprise()
 def arrived(self):
  r=self.road;p=r.pos
  checks=self.history[-1]['special64']
  if not self.night and not self.queue and not r.pending and not r.g['cells'][p][2] and p not in r.g['doors'] and p not in r.g['contents'] and p not in checks:
   checks[p]=''
   for f in groups.get(r.g['pool'],[]):
    if f['label'] or not eligible(f,self.light(),len(self.shelf),self.limit,list(checks.values())):continue
    if stream(self.draw,'conditional/'+str(p)+'/'+f['id']).random()<float(f['condition']['chance'][0]):
     checks[p]=f['id'];self.queue64(f,'roaming');return
  return super().arrived()
 def submit(self,session,revision,action):
  with self.lock:
   need(session==self.session and type(revision)is int and revision==len(self.tape),'stale')
   menu=self.available();need(type(action)is list and action in menu and encode(action)==encode(menu[menu.index(action)]),'illegal')
   try:self.apply(action,menu.index(action));return self.observe()
   except Exception:
    other=type(self)(self.c,self.seed,self.session);other.replay(self.tape[:revision])
    lock=self.lock;self.__dict__.clear();self.__dict__.update(other.__dict__);self.lock=lock;self.t.game=self
    raise
 def checkpoint(self):
  with self.lock:
   x=dict(version=64,rules=STAMP,session=self.session,seed=self.seed,tape=deepcopy(self.tape),digest=self.digest())
   return dict(body=x,sha=key(x))
 @classmethod
 def resume(cls,c,doc):
  x=doc['body'];need(doc['sha']==key(x)and x['version']==64 and x['rules']==STAMP,'damaged save')
  game=cls(c,x['seed'],x['session']);game.replay(x['tape']);need(game.digest()==x['digest'],'state mismatch')
  return game
