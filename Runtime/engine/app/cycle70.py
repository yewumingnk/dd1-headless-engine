from start import *
BIN=Path(__file__).resolve().parent.parent/'app/bin/Battle.exe'
def engine(mode='base'):
 need(mode in START['modes'] and sha(estate55.PACK)==RULES64['parent'],'profile')
 name='DD_CAMPAIGN_PROFILE';old=os.environ.get(name);os.environ[name]=mode
 try:
  c=estate55.DriverEngine(estate55.PACK,True,BIN);c.profile=mode;return c
 finally:
  if old is None:os.environ.pop(name)
  else:os.environ[name]=old
STAMP70=key([STAMP66,sha(BIN),*(sha(HERE70/f)for f in ('start.py','package.json'))])
def outcome(mode,week,raids):
 # Only settled raids contribute. Repeated death of a resurrected hero is a new incident.
 cfg=START['modes'][mode]['limit'];policy=START['decision']
 need(policy['comparison']=='inclusive' and policy['deaths']=='raid_history','unknown policy')
 last=raids[-1];total=sum(len(v['dead'])for v in raids)
 facts={'won':bool(last.get('terminal_goal'))}
 for field,value in [('deaths',total),('weeks',week)]:
  facts[field]=bool(cfg[field] and value>=cfg[field])
 hits=[k for k in policy['priority'] if facts[k]]
 if not hits:return None
 won=hits[0]=='won'
 return dict(result='won' if won else 'lost',reason=hits[0],matched=hits,week=week,deaths=total,
             plot=last.get('terminal_goal'),raid=last['id'],mode=mode)
class Cycle(prior.Cycle):
 def __init__(self,c,seed,session=None,mode='base'):
  need(type(seed)==int and 0<=seed<2**31 and mode in START['modes'],'configuration')
  need(c.profile==mode,'engine profile')
  self.mode=mode
  Session.__init__(self,c,fresh(c,mode),seed,session)
  self.profile=START['modes'][mode]
  self.cfg['keep']=dict(self.profile['keep'])
  isolate(self.g,mode);self.g.db['campaign']=self.session
  self.cfg['gear']=[x for x in self.cfg['gear'] if x['id'] in BASE_ITEMS]
  self.base=self.g.save();self.story=dict(done=[],events=[],storage=[],retired=[],ending=None,penalties=[],bonus={},ledger=[])
  self.t=Town(self);self.flags={};self.blocked='';self.stopped=None;self.t.board()
  self.party=['roster/'+str(i) for i in START['party']['heroes']]
  self.enter()
 def enter(self):
  self.selected=ROAD;self.offer=reward(P[ROAD]['rule']);self.context=P[ROAD]['rule']
  self.shelf={};self.tray=[];self.cart={};self.vendor={}
  for v in START['party']['inventory']['items'].values():self.give(ident(v),v['amount'],'initial')
  self.deploy()
 def layout66(self,o):
  s=super().layout66(o)
  if o['plot']==ROAD:s['fixed']=START['modes'][self.mode]['path']+s['fixed'].removesuffix('.dm')
  return s
 def bind66(self,r):
  if self.goal['type']!='tutorial_room':return super().bind66(r)
  g=r.g;g['goals']=[self.goal['data']['room_id']+'/0'];g['needed']=1
  for e in g['contents'].values():
   if e.get('cur') and not e.get('prop'):e['prop']=e['cur']
  super().bind66(r)
  for e in g['contents'].values():
   if 'encounter'in e:e['encounter']['scene']=self.scene64(e['encounter']['uid'])['id']
 def progress(self):
  if self.goal['type']=='tutorial_room':return len(set(self.road.g['goals'])&self.road.seen),1
  return super().progress()
 def scene64(self,uid):
  if uid in P[ROAD]['aliases'].values():return next(v for v in BOOK['scenes'] if v['id']in P[ROAD]['aliases'] and v['mission']['origin']['uid']==uid)
  return super().scene64(uid)
 def deploy(self):
  # A supplied in-progress starting party already has its initial stress.
  embarking=bool(self.g.db['raids'])
  super().deploy()
  if not embarking:return
  audit=self.history[-1]['entry_stress']=[]
  table=self.profile['entry']
  for u in list(self.live()):
   level=self.ring[u]['base']['resolve_level']
   gap=min(len(table)-1,max(0,self.offer['difficulty']-level))
   before=self.unit(u)['stress'];amount=table[gap]
   if amount:self.native(u,'stress',amount)
   audit.append([u,gap,amount,before,self.unit(u)['stress']])
  if not self.live():self.end('wiped')
 def queue64(self,f,why):
  super().queue64(f,why)
  if self.plot:
   k=START['conditional'][self.offer['plot']][f['id']]
   self.night.update(uid=k,scene=k)
 def altar(self):
  f=super().altar()
  if not self.plot or not f:return f
  return f if f['id'] in START['conditional'].get(self.offer['plot'],{}) else None
 def combat(self,index=None):self.plot_combat(index)
 def relocate(self,rec):
  r=self.road;before=r.pos
  cfg=START['transit']
  candidates=sorted(k for k,v in r.g['cells'].items() if (not cfg['rooms'] or v[2]) and (not cfg['excludeOrigin'] or k!=before)
    and (cfg['visibility']!='visible' or r.visible(k)) and cfg['allowVisited' if k in r.seen else 'allowUnvisited'])
  need(candidates,'empty transit set')
  dest=self.pick(candidates,'teleport')
  rec['transit']=dict(origin=before,destination=dest,draw=self.counter,options=key(candidates))
  self.relocations.append([before,dest,len(self.log),self.counter]);self.record('teleport',before,dest)
  self.clock('return_room' if dest in r.seen else 'room');r.previous=None;r.pos=dest;r.trail=[dest];r.seen.add(dest);r.trigger();self.arrived()
 def victory(self,s):
  rec=self.log[-1]
  need(rec['outcome']=='won' and rec['uid']==s['mission']['origin']['uid'],'reward context')
  if 'rolls' in rec:return
  rolls=rec['rolls']={}
  for fact in rec.get('drop_facts',rec['facts']):
   if not fact.startswith('loot:'):continue
   _,kind,instance=fact.split(':')
   if instance in rolls:continue
   need(kind in self.cfg['drops'],'unknown drop owner')
   rolls[instance]=[kind,self.cfg['drops'][kind]]
   for code,n in self.cfg['drops'][kind]:
    if code and code!='NONE':
     for _ in range(n):self.drop_table(code)
  self.bonus('battle',self.live())
 def permit(self,u,o):
  return super().permit(u,None) and (not o or (self.ring[u]['base']['resolve_level']<=self.t.cfg['caps'][o['difficulty']] or list(self.t.event_rows('remove_quest_hero_level_restriction'))) and not(o['region'] in POL['retire_zones'] and u in self.story['retired'] and POL['return_policy']=='strict'))
 def observe(self):
  o=super().observe()
  o['mode']=self.mode
  if self.phase=='town':
   o['caps']=list(self.t.cfg['caps'])
   o['dispatch_reserve']=sorted(self.t.protected())
  return o
 def apply(self,a,index):
  need(not self.story['ending'],'frozen')
  super().apply(a,index)
  if a[0]==START['decision']['check']:
   verdict=outcome(self.mode,self.t.s['week'],self.g.db['raids'])
   if verdict:
    self.story['ending']=verdict
    self.phase='ending'
 def submit(self,session,revision,action):
  with self.lock:
   need(session==self.session and type(revision)is int and revision==len(self.tape),'stale')
   menu=self.available();need(type(action)is list and action in menu and encode(action)==encode(menu[menu.index(action)]),'illegal')
   try:self.apply(action,menu.index(action));return self.observe()
   except Exception:
    other=type(self)(self.c,self.seed,self.session,self.mode);other.restore_history(self.tape[:revision])
    lock=self.lock;self.__dict__.clear();self.__dict__.update(other.__dict__);self.lock=lock;self.t.game=self
    raise
 def checkpoint(self):
  with self.lock:
   x=dict(version=70,rules=STAMP70,mode=self.mode,session=self.session,seed=self.seed,tape=deepcopy(self.tape),digest=self.digest())
   return dict(body=x,sha=key(x))
 @classmethod
 def resume(cls,c,doc,expected):
  x=doc['body'];need(doc['sha']==key(x) and x['version']==70 and x['rules']==STAMP70 and x['session']==expected,'damaged or foreign save')
  game=cls(c,x['seed'],expected,x['mode']);game.restore_history(x['tape']);need(game.digest()==x['digest'],'state mismatch')
  return game
