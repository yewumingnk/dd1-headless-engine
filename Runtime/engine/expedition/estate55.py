"""Load compatible roster snapshots into 48 Campaign -> 43 death receipts."""
from pathlib import Path
import sys,json,gzip,hashlib,uuid,os
from copy import deepcopy
ROOT=Path(__file__).resolve().parent; R=ROOT.parent
P=R/'objects';M=R/'maps'
sys.path[:0]=[str(ROOT),str(P),str(M),str(R/'gear')]
from campaign import Campaign
assert Path(sys.modules['estate'].__file__).resolve()==ROOT/'estate.py'
from native import Native,ticket
import atlas
from field import Field,plan
from atlas import need,read,save,key,sha,encode,stream
PACK=ROOT/'data/pack.json'
BOOK=read(PACK);HASH=sha(PACK)
EXT=ROOT/'data'
OFFICIAL=read(EXT/'official.json')
LEDGER=read(EXT/'ledger.json');LEDGER['pack']=HASH
for q in BOOK['expedition']['quirks']:
 if 'in_corridor' in q:LEDGER['extra'][q['id']]=q['uid']
LIB=read(EXT/'catalog.json')
REQ=read(P/'data/wide/request.json');REQ['entry']['rules_sha256']=HASH
SCENES={s['mission']['origin']['uid']:s for s in BOOK['scenes'] if s['mission'].get('uses_offer')}
SK={s['ref']:s for s in BOOK['skills']}
for pool in atlas.rules()['pools'].values():
 for v in pool:v[2]=SCENES[v[1]]['id']
RULES=R/'rules/规则/campaign/quest'
GEN=read(RULES/'quest.generation.json')['generation']
THRESH=read(RULES/'quest.restriction.json')['restriction']['difficulty']['resolve_level_threshold_table']
ROAD=read(RULES.parent.parent/'shared/rules.json')['hallway_stress']
PENALTY=read(RULES/'quest.exit_penalty.json')['fail_penalty']['stress_damage']
GOALS={z['id']:z for z in read(RULES/'quest.types.json')['goals']}
OFFERS={o['ref']:o for o in BOOK['offers']}
class DriverEngine(Native):
 # Process-local tickets gate all native actions. Only the receipt receives a stable
 # logical instance for persistent campaign references, bound to the unique trip.
 def ask(self,op,**args):
  f=super().ask(op,**args)
  if op=='handoff':
   z=f['transfer'];need(z['id']==args['id'],'foreign terminal')
   z['id']=int(key(z['timeline'])[:14],16)
  return f
def engine():return DriverEngine(PACK,True,ROOT/'bin/Battle.exe')
def menu():
 d={}
 for row in atlas.rules()['layouts']:
  for difficulty in GEN['difficulty']['generated_resolve_level_difficulties']:
   z=row['dungeon_type'];typ=row['quest_type'];n=atlas.rules()['lengths'].index(row['size'])+1
   choices=[o for o in OFFERS.values() if (o['district'],o['length'],o['type'])==(z,n,typ) and o['weight']>0]
   if choices:
    i=difficulty['difficulty'];ref=choices[0]['ref']
    d[(int(row['line']),i)]=dict(offer=ref,region=z,kind=typ,length=n,difficulty=i,goal=row['goal_candidates'],layout='generated',scope='base')
 return d
MENU=menu()
from layers import BASE, PACK as LAYERS, assemble
DATA=read(BASE);LAYER_DATA=read(LAYERS)
RULEHASH=key([sha(BASE),sha(LAYERS),HASH,sha(EXT/'official.json')])
class ExpeditionCampaign(Campaign):
 def __init__(self,*a,saved=None,official=None,**kw):
  self.options=deepcopy((saved or {}).get('official',{}) if official is None else official)
  self.field_rules=assemble(DATA,LAYER_DATA,**self.options)
  self.enabled=self.field_rules['active']
  if saved and saved.get('official_id'):need(saved['official_id']==key(self.options),'campaign feature mismatch')
  super().__init__(*a,saved=saved,**kw)
  self.db['official']=self.options
  if self.options:self.db['official_id']=key(self.options)
 def observe(self,r):
  # Tag context includes field layers, passive entries and inventory instances.
  for row in r.get('audit',{}).get('details',{}).get('units',[]):
   for z in list(row.get('tag_context',[])):
    if z['condition']=='travel' or z['condition']=='living aura':
     need(z.get('inventory_uid','').isdigit() and z['definition'],'field trace identity')
     z['source_instance']=z.pop('inventory_uid')
     row['tag_context'].remove(z);row.setdefault('field_context',[]).append(z)
    elif z.get('inventory_uid','').isdigit() and z['definition'] in {q['uid']for q in BOOK['expedition']['quirks']}:
     z['source_instance']=z.pop('inventory_uid')
  return super().observe(r)
 def _spawn(self,key,*a,**kw):
  i=super()._spawn(key,*a,**kw)
  if key.startswith('dd1/dlc/trinket/'):
   z=OFFICIAL['items'][key.split('/')[-1]];r=self.eq['records'][i]
   if 'trigger_limit'in z:r['spent']=0
   if 'quest_uses'in z:r['uses']=z['quest_uses']
  return i
 def validate_items(self):
  for hero in self.db['roster'].values():
   trait=OFFICIAL['traits'].get(hero['base'].get('trait'))
   if trait:need(enabled(trait['file'],self.enabled),'inactive trait pack')
  need(all(r['key']in self.items for r in self.eq['records'].values()),'inactive gear pack')
  super().validate_items()
 def recruit(self,u,cid,events=(),permission=False,**kw):
  r=self.classes[cid]['role'];row=self.field_rules['generation'].get(r,{})
  need(permission or row.get('is_generation_enabled','true')=='true','generation disabled')
  need(not row.get('town_event_dependency')or row['town_event_dependency']in events,'event required')
  prior=deepcopy(self.db)
  try:
   self.enroll(u,cid,0,**kw)
   if not row:return
   rng=stream(kw.get('seed',0),u+'/recruit');h=self.holder(u)
   for slot in ('positive','negative'):
    count=rng.randint(int(row['number_of_'+slot+'_quirks_min']),int(row['number_of_'+slot+'_quirks_max']))
    for _ in range(count):
     pool=[k for k,z in self.defs.items()if z['slot']==slot and z['weight']>0 and k not in h['items']and z['combat']and self.allowed(h,k)and not any(j in z['conflicts']or k in self.defs[j]['conflicts']for j in h['items'])]
     if not pool:break
     k=rng.choices(pool,weights=[self.defs[z]['weight']for z in pool])[0]
     self.attach(h,k,'generation',u)
   camp=self.field_rules['camp'];limit=self.field_rules['rules']['max_number_of_camping_skills'];known=[]
   for which,shared in [('class_specific',False),('shared',True)]:
    pool=[z['id'] for z in camp if r in z['hero_classes']and (len(z['hero_classes'])>2)==shared]
    known.extend(rng.sample(pool,min(len(pool),int(row['number_of_'+which+'_camping_skills']))))
   self.db.setdefault('camp',{})[u]=dict(known=known,worn=known[:limit]);self._sync(u);self.validate()
  except Exception:self.db=prior;raise
 def deck(self,events=(),permissions=()):
  data={**OFFICIAL['generation'],**self.field_rules['generation']}
  pool={r:int(v['number_of_cards_in_deck'])for r,v in data.items() if (v.get('is_generation_enabled','true')=='true'or r in permissions) and (not v.get('town_event_dependency')or v['town_event_dependency']in events)}
  for k in list(pool):
   target=data[k].get('reduce_number_of_cards_in_deck_hero_class_id')
   if target in pool:pool[target]=max(0,pool[target]-int(data[k]['reduce_number_of_cards_in_deck_amount']))
  return pool
 def attach(self,h,k,source,origin):
  need(self.allowed(h,k),'incompatible class')
  d=OFFICIAL['conditions'].get(k,{})
  if self.defs[k]['slot']=='disease':
   used=sum(OFFICIAL['conditions'].get(j,{}).get('slot_size',1) for j in h['items'] if self.defs[j]['slot']=='disease')
   need(used+d.get('slot_size',1)<=self.rules['caps']['disease'],'disease slots')
  return super().attach(h,k,source,origin)
 def allowed(self,h,k):
  if 'singleton'in OFFICIAL['conditions'].get(k,{}).get('tags',[]) and any(t['alive']and k in t['items']for t in self.db['roster'].values()):return False
  return not any(k in v.get('incompatible_class_ids',[])for _,t,v in OFFICIAL['heroes'].get(h['base']['def'],{}).get('rows',[])if t=='quirk_modifier')
def enabled(file,active):
 a=file.split('/');n=a[1].partition('_')[2]
 return (n+'/'+a[3]if a[2]=='features'else n)in active
def estate(c,saved=None,official=None,**kw):
 opts=(saved or {}).get('official',{}) if official is None else official
 cfg=assemble(DATA,LAYER_DATA,**opts)
 classes={k:v for k,v in LEDGER['classes'].items()if v['role']not in OFFICIAL['heroes']or v['role']in cfg['generation']}
 items={k:v for k,v in LEDGER['items'].items()if (k.split('/')[-1]in cfg['dlcGear'] if k.startswith('dd1/dlc/trinket/')else not v.get('owner') or v['owner']in classes)}
 cond={k:v for k,v in LEDGER['official'].items()if enabled(v['source'][0],cfg['active'])}
 prices=OFFICIAL['mode_costs'].get(cfg['mode'],{})
 if prices:
  for k,v in items.items():
   node=v.get('package_gate')or v.get('gate')
   if node in prices:
    p=prices[node];items[k]=dict(v,cost=p['cost'],requires_level=p['level'],needs=[a for a in p['need']if not a.startswith(node.partition('@')[0]+'@')],mode_source=p['source'])
 ledger=dict(LEDGER,items=items,classes=classes,official=cond,policy=opts)
 return ExpeditionCampaign(c,REQ,ledger,{k:LIB[k] for k in classes},saved=saved,official=opts,**kw)
def reward(g,mission,order,raid):
 z=GEN['rewards'];d=mission['difficulty'];n=mission['length'];xp=z['resolve_xp_table'][d][n]
 money={r['type']:r['amount'] for r in z['item_table'][d][n] if r['type']=='gold'}
 need(mission.get('xp',xp)==xp and mission.get('wallet',money)==money,'quest reward drift')
 q=g.eq;before=dict(q['wallet']);rev=q['revision'];q['revision']+=1
 for k,v in money.items():q['wallet'][k]=q['wallet'].get(k,0)+v
 q['history'][raid+'/reward']=dict(command=dict(operation='quest',args=dict(raid=raid),revision=rev),result=dict(revision=rev+1,before=before,after=dict(q['wallet'])))
 for uid in order:
  if not g.db['roster'][uid]['alive']:continue
  actual=round(xp*max(0,10000+g.field(uid,'resolve_xp_bonus_percent',0,phase='road',light=0)['modifier_bp'])/10000)
  if not actual:continue
  ref=raid+'/xp/'+uid;g.credit(uid,ref,actual)
  if g.holder(uid)['base']['resolve_level']<g.role(uid)['max_level']:g.commit(g.ticket(ref,'grow',hero=uid,grant=ref))
 return money,xp







