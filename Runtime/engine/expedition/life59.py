"""Base campaign lifecycle. Private state is never included in the battle observation."""
from copy import deepcopy
from registry import hashof,check
from native import values,ticket
import random

class Life:
 def __init__(self,catalog,engine,seed=0,saved=None,profile_engine=None):
  self.rules=catalog;self.defs=catalog['catalog'];self.engine=engine
  self.profile_engine=profile_engine or engine;check(self.profile_engine.pack==engine.pack,"profile rules mismatch")
  check(engine.pack==catalog['pack'],'package mismatch')
  self.db=deepcopy(saved) if saved is not None else dict(version='life/2',hp_version=2,hp_scale=10000,rules=hashof(catalog),seed=seed,draw=0,serial=0,week=0,roster={},trip=None,events=[])
  if self.db['version']=='life/1':
   self.home()
   check(self.db['rules']==hashof(self.rules),'foreign legacy')
   for h in list(self.db['roster'].values())+[event[key] for event in self.db['events'] for key in ('before','after') if 'base' in (event.get(key) or {})]:
    check(not {'hp_version','hp_scale'}&h['base'].keys(),'mixed_hp')
    row=self.engine.ask('health',rows=[dict(hp=h['base']['hp'],max_hp=h['max_hp'])])['rows'][0]
    h['base'].update(hp=row['hp'],hp_version=2,hp_scale=10000);h['max_hp']=row['max_hp']
   self.db.update(version='life/2',hp_version=2,hp_scale=10000)
  self.validate()
 def validate(self):
  s=self.db;seen=set()
  check(s['version']=='life/2' and s['hp_scale']==10000 and s['hp_version']==2 and s['rules']==hashof(self.rules),'save version')
  check(all(type(s[k])==int and s[k]>=0 for k in ('serial','draw','week','seed')),'cursor')
  for uid,h in s['roster'].items():
   if 'max_hp' in h:check(h['base'].get('hp_version')==2 and h['base'].get('hp_scale')==10000 and type(h['base']['hp'])==type(h['max_hp'])==int and 0<=h['base']['hp']<=h['max_hp']<=500000000,'hp_format')
   check(h['base']['uid']==uid,'holder')
   for k,r in h['items'].items():
    d=self.defs[k];iid=r['iid']
    check(r['uid']==uid and iid not in seen and 0<iid<=s['serial'] and r['definition']==d['definition'],'instance')
    check(type(iid)==int and type(r['locked'])==bool and type(r['count'])==int and r['count']>=0 and r['source'] and r['origin'],'metadata')
    check(not set(d['conflicts']).intersection(h['items']),'conflict')
    seen.add(iid)
   for slot,cap in self.rules['caps'].items():
    a=self.group(h,slot)
    check(len(a)<=cap and sum(r['locked'] for r in a)<=self.rules['locks'].get(slot,0),'capacity')
 def save(self):
  self.validate();return deepcopy(self.db)
 def group(self,h,slot):
  return [v for k,v in h['items'].items() if self.defs[k]['slot']==slot]
 def home(self):
  check(self.db['trip'] is None,'on expedition')
 def holder(self,uid):
  h=self.db['roster'][uid];check(h['alive'],'dead holder');return h
 def add(self,hero):
  self.home();uid=hero['uid']
  check(uid not in self.db['roster'] and uid,'uid in use')
  check(not hero['effects'] and not hero['trinkets'],'unsupported loadout')
  h=dict(base=deepcopy(hero),items={},alive=True)
  self.db['roster'][uid]=h;old=self.db['serial']
  try:
   for k in list(hero['quirks'])+list(hero['diseases']):
    check((self.defs[k]['slot']=='disease')==(k in hero['diseases']),'slot mismatch')
    item=self.attach(h,k,'roster',uid)
    if isinstance(hero['quirks'],dict) and k in hero['quirks']:item['locked']=hero['quirks'][k]
   h['base']['quirks']=[];h['base']['diseases']=[]
   self.validate();self.refresh(uid)
  except Exception:
   del self.db['roster'][uid];self.db['serial']=old;raise
 def attach(self,h,k,source,origin):
  check(k not in h['items'],'duplicate')
  self.db['serial']+=1
  v=dict(iid=self.db['serial'],definition=self.defs[k]['definition'],uid=h['base']['uid'],locked=False,count=0,
         source=source,origin=origin,acquired_week=self.db['week'])
  h['items'][k]=v;return v
 def member(self,uid,slot=1,profile=False):
  h=self.holder(uid);v=deepcopy(h['base']);v.update(instance=slot,rank=slot)
  for k in h['items']:
   d=self.defs[k]
   if not d['combat']:
    check(profile,'unresolved_quirk:'+uid+':'+k)
    continue
   v['diseases' if d['slot']=='disease' else 'quirks'].append(k)
  return v
 def scope(self,request):
  self.template=deepcopy(request);self.template['entry']['heroes']=[]
  return self
 def profile(self,uid):
  x=deepcopy(self.template);h=self.holder(uid)
  x['entry']['heroes']=[self.member(uid,profile=True)]
  v=self.profile_engine.entry(x,'profile')['profiles'][0]
  v['unmapped']=[k for k in h['items'] if not self.defs[k]['combat']]
  # Link the actual native contributions to persistent identities without changing amounts.
  names={alias:r for k,r in h['items'].items() for alias in (k,self.defs[k]['combat']) if alias}
  for item in v.get('external_diseases',[]):
   record=names[item['definition']]
   item.update(owner=uid,acquisition=record['iid'])
  for item in v['valuation']:
   for step in item['steps']:
    if step['definition'] in names:
     r=names[step['definition']]
     step.update(owner=uid,acquisition=r['iid'],source=r['definition'])
  return v
 def refresh(self,uid):
  v=self.profile(uid);h=self.holder(uid)
  h['base'].update(hp=v['hp'],hp_scale=v['hp_scale'],hp_version=v['hp_version']);h['max_hp']=values(v)['max_hp'];return v
 def apply(self,uid,op,*,source,origin,key=None,slot=None,iid=None,chance=None):
  self.home();h=self.holder(uid)
  check(all(isinstance(x,str) and x for x in (source,origin)),'source required')
  event=dict(op=op,uid=uid,week=self.db['week'],source=source,origin=origin,key=key,slot=slot,iid=iid,
             chance=chance,before=deepcopy(h),rolls=[],cursor_before=self.db['draw'])
  count=self.db['draw']
  def draw(n):
   nonlocal count
   value=random.Random('life/1/%d/%d'%(self.db['seed'],count)).randrange(n)
   event['rolls'].append([count,n,value]);count+=1;return value
  def end(status,commit=False):
   if commit:self.db['draw']=count
   event.update(status=status,after=deepcopy(h),cursor=self.db['draw'])
   self.db['events'].append(deepcopy(event));return event
  items=h['items'];draft=deepcopy(h);serial=self.db['serial']
  if source not in ('controlled','specified','draw','manual'):return end('unverified_source_rule')
  if op not in ('exposure','grant','random') and (chance is not None or slot is not None):return end('invalid_request')
  if op in ('remove','lock','unlock'):
   if key not in items or type(iid)!=int or items[key]['iid']!=iid:return end('stale_instance')
   r=items[key];slot=self.defs[key]['slot']
   if op=='remove':
    if r['locked']:return end('locked')
    del draft['items'][key]
   else:
    if slot not in self.rules['locks']:return end('no_lock_rule')
    if (op=='lock')==r['locked']:return end('unchanged')
    if op=='lock' and sum(v['locked'] for v in self.group(h,slot))>=self.rules['locks'][slot]:return end('lock_limit')
    draft['items'][key]['locked']=op=='lock'
  elif op in ('grant','random','exposure'):
   if op=='random' and key is not None or op=='grant' and key is None:return end('invalid_request')
   if key is not None:
    if key not in self.defs:return end('missing_definition')
    if slot and slot!=self.defs[key]['slot']:return end('slot_mismatch')
    slot=self.defs[key]['slot']
   if slot not in self.rules['caps']:return end('unknown_pool')
   event['slot']=slot
   if op=='exposure':
    if slot!='disease' or type(chance)!=int or not 0<=chance<=10000:return end('unsupported_exposure')
    if source!='controlled':return end('unverified_source_rule')
   elif chance is not None:return end('unsupported_probability')
   def conflict(k):
    return any(other in self.defs[k]['conflicts'] or k in self.defs[other]['conflicts'] for other in items)
   if key in items:return end('duplicate')
   if key and conflict(key):return end('conflict')
   pool=[k for k in sorted(self.defs) if self.defs[k]['slot']==slot and self.defs[k]['weight'] and k not in items and not conflict(k)]
   if not key and not pool:return end('empty_pool')
   group=self.group(h,slot)
   if len(group)>=self.rules['caps'][slot]:
    candidates=[k for k,r in items.items() if self.defs[k]['slot']==slot and not r['locked'] and self.defs[k]['replace']]
    event['replaceable']=candidates
    if not candidates:return end('no_replaceable')
    if len(candidates)>1:return end('unverified_replacement')
    del draft['items'][candidates[0]]
    event['candidate_iid']=items[candidates[0]]['iid']
   if op=='exposure':
    v=self.profile(uid)
    if v['unmapped']:return end('unresolved_resistance')
    if draw(10000)>=chance:return end('not_triggered',True)
    event['resistance_bp']=values(v)['disease_resist'];event['threshold_bp']=v['disease_threshold_bp']
    if draw(10000)>=v['disease_threshold_bp']:return end('resisted',True)
   if not key:
    n=draw(sum(self.defs[k]['weight'] for k in pool))
    for k in pool:
     n-=self.defs[k]['weight']
     if n<0:key=k;break
   event['selected']=key
   self.attach(draft,key,source,origin)
  else:return end('unverified_operation')
  self.db['roster'][uid]=draft
  try:
   self.validate()
   v=self.refresh(uid);event['unmapped']=v['unmapped']
  except Exception:
   self.db['roster'][uid]=h;self.db['serial']=serial;raise
  if 'candidate_iid' in event:
   event['replaced']=event['candidate_iid']
   check(all(r['iid']!=event['replaced'] for r in draft['items'].values()),'replacement commit')
  h=draft
  return end('accepted',True)
 def week(self):
  self.home();self.db['week']+=1
 def deploy(self,uids):
  self.home();check(len(set(uids))==len(uids),'duplicate deployment')
  x=deepcopy(self.template);x['entry']['heroes']=[self.member(u,i+1) for i,u in enumerate(uids)]
  r=self.engine.entry(x)
  self.db['trip']=dict(id=r['state']['id'],order=list(uids),timeline=x['entry']['timeline'],infections=[])
  return self.observe(r)
 def observe(self,r):
  t=self.db['trip']
  check(t and t['id']==r['state']['id'],'stale_frame')
  for unit in r.get('audit',{}).get('details',{}).get('units',[]):
   if unit['id'] in range(1,len(t['order'])+1):
    owner=t['order'][unit['id']-1]
    known={self.defs[k]['combat']:v for k,v in self.holder(owner)['items'].items() if self.defs[k]['slot']=='disease'}
    for step in unit.get('external_diseases',[])+[s for row in unit.get('valuation',[]) for s in row['steps'] if 'buff_refs' in s]:
     if step['definition'] in known:step.update(owner=owner,acquisition=known[step['definition']]['iid'])
   for step in unit.get('tag_context',[]):
    uid=t['order'][step['instance']-1]
    if 'inventory_uid' in step:
     item=self.db['equipment']['records'][step['inventory_uid']]
     check(item['owner']==uid and self.items[item['key']]['ref']==step['definition'],'trinket trace')
     continue
    check(step['roster_uid']==uid,'context owner')
    items=[v for k,v in self.holder(uid)['items'].items() if self.defs[k]['combat']==step['definition']]
    check(len(items)==1,'context instance')
    step.update(acquisition=items[0]['iid'],origin=items[0]['origin'])
  t['infections'].extend(deepcopy(e) for e in r['events'] if 'disease' in e and e not in t['infections'])
  return r
 def begin(self,r):
  return self.observe(self.engine.ask('clock',**ticket(r),serial=1,timeline=self.db['trip']['timeline'],events=[dict(kind='begin')]))
 def step(self,action):
  return self.observe(self.engine.ask('step',action=action))
 def settle(self,frame):
  trip=self.db['trip'];check(trip and trip['id']==frame['state']['id'],'stale_trip')
  t=self.engine.ask('handoff',**ticket(frame))['transfer']
  check(t['phase']=='terminal' and t['timeline']==trip['timeline'] and t['rules_sha256']==self.engine.pack,'terminal')
  check([v['uid'] for v in t['heroes']]==trip['order'],'identity')
  backup=self.save()
  try:
   for v in t['heroes']:
    uid=v['uid'];h=self.holder(uid);m=self.member(uid)
    check(m['def']==v['def'] and v['quirks']==m['quirks'],'identity drift')
    if 'equipment' in self.db:
     signature=lambda rows:[(z['uid'],z['ref'],z['slot'],z.get('spent'))for z in rows]
     check(signature(v['trinkets'])==signature(m['trinkets']),'inventory drift')
     for z in v['equipment']:
      check(m[z['slot']+'_uid']==z['uid'] and m[z['slot']+'_ref']==z['ref'],'gear drift')
    check(not any(not e.get('remove_after_battle') for e in v['effects']),'pending_field_effect')
    for e in trip['infections']:
     if 'disease' not in e or e['target']!=v['instance']:continue
     if 'replaced' in e:del h['items'][e['replaced']]
     self.attach(h,e['disease'],'battle',str([t['timeline'],t['id'],t['battle'],e['n'],e['source']]))
    check(set(self.member(uid)['diseases'])==set(v['diseases']),'missing_infection_receipt')
    h['alive']=v['alive']
    if not h['alive'] and 'equipment' in self.db:
     for iid,r,z in self.owned(uid):
      if z['kind']=='trinket':r.update(place='lost',owner='',slot=None)
     h['base'].update(self.loadout(uid))
    for k in ('hp','stress','trait','scar','heart_injury','heart_recovery'):h['base'][k]=v[k]
    h['max_hp']=v['max_hp']
   self.db['trip']=None;self.validate()
  except Exception:
   self.db=backup;raise
  return t
