"""Single writer. External decisions are public action arrays with a session and revision."""
from calendar61 import *
from bisect import bisect_right
from threading import RLock

class Cycle(Session):
 def permit(self,u,o):
  return self.t.idle(u) and super().permit(u,None if list(self.t.event_rows('remove_quest_hero_level_restriction')) else o)
 def available(self):
  if self.phase=='booked':return [['calendar']]
  if self.phase=='calendar':return [['open']]
  if self.phase=='event':
   return [['revive',u] for u in self.t.revive] if self.t.revive else [['ack',self.t.pending]]
  if self.phase=='blocked':return []
  a=super().available()
  if self.phase!='town':return a
  return [x for x in a if x[0]!='learn']+[['town',k] for k in self.t.choices()]+[['special',k]for k in self.t.special]
 def observe(self):
  if self.phase in ('booked','calendar','event','blocked'):
   x=dict(session=self.session,revision=len(self.tape),phase=self.phase,actions=self.available(),wallet=self.g.eq['wallet'],last=self.g.db['raids'][-1] if self.g.db['raids'] else None,
    pending=self.t.pending,blocked=self.blocked)
  else:x=super().observe()
  x.update(week=self.g.db['week'])
  if self.phase=='town':
   t=self.t;s=t.s
   x.update(offers=self.g.db['offers'],facilities={b:t.gate(b) for b in BUILDINGS},capacity_roster=t.capacity(),quotes=t.choices(),regions=t.regions,plots=t.special,
    hamlet={k:s.get(k) for k in ('done','highest','beds','coach','market','upgrades','active','used','town_events','caretaker','roster')},graveyard=sorted(t.graves))
   for u in t.dismissed:x['roster'].pop(u,None)
  return deepcopy(x)
 def price(self,k):
  return money(super().price(k),1+sum(self.t.event_values('provision_item_type_cost_change',k.split('/')[0])))
 def prepare(self):
  super().prepare()
  for k,n in self.vendor.items():self.vendor[k]=money(n,1+sum(self.t.event_values('provision_item_type_amount_change',k.split('/')[0])))
 def deploy(self):
  self.flags=dict(trait=False,deaths_door=False)
  super().deploy()
  self.xp_bonus=0
  for u in self.party:
   for i in self.ring[u].get('town_buffs',[]):
    self.cfg['buffs'][i]=[BUFFS[i]];self.buff(u,i,quest=True)
  for x in self.t.event_rows('embark_party_buff'):
   i=x['string_data'];b=BUFFS[i]
   if b['rule_type']=='in_dungeon' and b['rule_data']['string']!=self.offer['region']:continue
   if b['stat_type']=='resolve_xp_bonus_percent':self.xp_bonus+=bp(b['amount']);continue
   self.cfg['buffs'][i]=[dict(b,rule_type='always')]
   for u in self.party:self.buff(u,i,quest=True)
  self.track_flags()
 def track_flags(self):
  for v in self.frame['state']['units']:
   if v['side']!='hero':continue
   self.flags['deaths_door']|=bool(v.get('door') or v.get('recovering') or not v['alive'])
  self.flags['trait']|=any(e['type']=='resolve' and e.get('virtue') is False for e in self.frame['events'])
 def clock(self,*a,**kw):
  super().clock(*a,**kw);self.track_flags()
 def combat(self,*a):
  super().combat(*a);self.track_flags()
 def distribute(self,m,summary):
  g=self.g;xp=m['xp'];out=summary['individual']
  for u in summary['party']:
   h=self.ring[u];v=h['base'];old=h.get('xp',0);lv=v['resolve_level']
   bonus=g.field(u,'resolve_xp_bonus_percent',0,phase='road',light=0)['modifier_bp']+self.xp_bonus if h['alive'] else 0
   gain=round(xp*max(0,10000+bonus)/10000) if h['alive'] and summary['result']=='completed' else 0
   if gain:
    ref=self.raid+'/xp/'+u;g.credit(u,ref,gain)
    if lv<g.role(u)['max_level']:g.commit(g.ticket(ref,'grow',hero=u,grant=ref))
    else:h['xp']=old+g.db['awards'].pop(ref)['xp']
   h=self.ring[u]
   out[u]=dict(before=old,bonus_bp=bonus,gain=gain,after=h.get('xp',0),level=[lv,h['base']['resolve_level']],alive=h['alive'])
   need(out[u]['after']==old+gain,'xp reconciliation')
  if summary['result']!='completed':return
  summary.update(gold=m['wallet']['gold'],xp=xp,heirlooms=m['heirlooms'])
  wallet(g,'quest',summary['gold'],currency=m['heirlooms'],raid=self.raid)
  if m['prize']:
   k=BASE_ITEMS[m['prize']]
   if g.candidate(k):
    i=g._spawn(k);g.eq['records'][i]['source']=self.raid;summary['award']=[i,k]
   else:summary['duplicate_limit']=k
 def home(self):
  t=self.t;g=self.g;m=self.offer
  need(not any(x['id']==self.raid for x in g.db['raids']),'already paid')
  rooms=sum(bool(self.road.g['cells'][k][2]) for k in self.road.seen)
  marks=dict(self.flags,explore=rooms,battle=len(self.log))
  if self.result=='abandoned':self.clock('abandon',penalty=PENALTY)
  if not self.live():self.result='wiped'
  self.clock('home');goods=self.close_cargo()
  transfer=g.settle(self.frame);self.receipts.append(transfer)
  summary=dict(id=self.raid,week=t.s['week'],cargo=goods,result=self.result,party=self.party[:],dead=[u for u in self.party if not self.ring[u]['alive']],
   gold=0,xp=0,individual={},region=m['region'],kind=m['kind'],marks=marks,advance=self.result=='completed' or any(v>=DOMAIN['fields']['town_progression_'+k]['amount'] for k,v in marks.items()))
  self.distribute(m,summary);self.catalog()
  for u in self.party:
   h=self.ring[u]
   if h['alive']:
    v=h['base'];h['town_buffs']=[]
    if self.cfg['traits'].get(v['trait'],{}).get('overstress_type')!='affliction':v['trait']=''
    v.update(stress=min(100,v['stress']),scar=False,heart_injury=False,heart_recovery=False)
    g._sync(u);v['hp']=h['max_hp']
  g.db['raids'].append(summary);self.history[-1].update(result=summary,wallet=dict(g.eq['wallet']),revision=g.eq['revision'])
  g.audit();g.save();self.phase='booked';self.frame=self.road=None;self.party=[];self.notice=self.result
 def apply(self,a,index):
  op=a[0];t=self.t
  if op=='cancel':
   self.g.db=deepcopy(self.undo);self.catalog();self.offer=self.g.db['offers'][self.selected]
   self.phase='town';self.notice='Cancelled';t.project()
  elif op=='town':t.transact(t.choices()[a[1]])
  elif op=='calendar':
   summary=self.g.db['raids'][-1];t.advance(self.offer,summary)
   self.offer=None;self.phase='calendar'
  elif op=='open':self.phase='event' if t.pending else 'town'
  elif op in ('revive','ack'):
   t.acknowledge(a[1] if op=='revive' else None);self.phase='town'
   if a[1] in ('plot_quest_town_invasion_0','trinket_retention_add_from_storage'):
    self.phase='blocked';self.blocked=t.special[-1]
  elif op=='special':self.blocked=a[1];self.phase='blocked'
  else:
   super().apply(a,index)
   if op in ('slot','equip','unequip'):self.catalog()
   if self.phase=='town':t.project()
   return
  self.tape.append(a[:])
 def submit(self,session,revision,action):
  with self.lock:
   need(session==self.session and type(revision)is int and revision==len(self.tape),'stale')
   menu=self.available();need(type(action)is list and action in menu and encode(action)==encode(menu[menu.index(action)]),'illegal')
   try:
    self.apply(action,menu.index(action));return self.observe()
   except Exception:
    other=Cycle(self.c,self.seed,self.session);other.replay(self.tape[:revision])
    lock=self.lock;self.__dict__.clear();self.__dict__.update(other.__dict__);self.lock=lock;self.t.game=self
    raise
 def digest(self):
  t=self.t
  return key([self.offer,getattr(self,'xp_bonus',0),getattr(t,'revive',[]),super().digest(),t.s,t._cursor,t.events,t.graves,t.age,t.last,t.dry,t.regions,t.special,t.pending,t.dismissed,self.flags])
 def checkpoint(self):
  with self.lock:
   x=dict(version=61,rules=RULEHASH,session=self.session,seed=self.seed,tape=deepcopy(self.tape),digest=self.digest())
   return dict(body=x,sha=key(x))
 @classmethod
 def resume(cls,c,doc):
  x=doc['body'];need(doc['sha']==key(x) and x['version']==61 and x['rules']==RULEHASH,'damaged save')
  game=cls(c,x['seed'],x['session']);game.replay(x['tape']);need(game.digest()==x['digest'],'state mismatch')
  return game

