import events82
"""One immutable registration per process. Never change a live campaign's bindings."""
import sys,routes75 as routes,district75 as district
import registry71 as reg,content,wave77 as waves
sys.path.insert(1,str(reg.H))
import cycle70 as core
from cycle70 import *
import start
from api70 import serve
import msvcrt,re
from rules61 import rows
from town61 import wallet
LOCK=None
def install(config):
 global STAGES,ACTIVITY,START_EFFECTS,SPREAD,WIDTH,LOCK,FORMS,DROPS,LOCKS,DISTRICTS,INFEST
 reg.check(LOCK is None,'worker already bound')
 cat=reg.catalog()
 for p,h in cat['dependencies'].items():reg.check(reg.sha(reg.R/p)==h,'dependency mismatch '+p)
 LOCK=config
 global EVENT_GAPS
 EVENT_GAPS={}
 opts=config['options'];mode=opts['mode']
 field=estate55.assemble(estate55.DATA,estate55.LAYER_DATA,**opts)
 layers=field['active']
 STAGES={k:v for k,v in estate55.OFFICIAL['conditions'].items() if 'evolution_duration_min'in v and reg.owner(v['file'])in layers}
 if STAGES:
  verdict=core.outcome
  core.outcome=lambda mode,week,raids:verdict(mode,week,[dict(r,dead=list(dict.fromkeys([*r['dead'],*r.get('town_dead',[])])))for r in raids])
 waves.register(field,config.get("bindings",{}))
 FORMS,DROPS,LOCKS=content.mount(core,field)
 WIDTH={v['id']:v['width']for v in reg.load(reg.D/'actors.json')['units'] if v['id']in DROPS}
 for f in FORMS.values():
  for k,v in zip(f['names'],f['widths']):
   reg.check(WIDTH.setdefault(k,v)==v,'formation size mismatch')
 START_EFFECTS=reg.load(reg.D/'regions.json')['start_fx']
 SPREAD=next((v for k,v in reg.load(reg.D/'regions.json')['spread'].items()if k in layers),{})
 DISTRICTS=content.active_districts(config)
 INFEST=next((row['data']['infestation']['sequence_elements']for k in layers for row in estate55.LAYER_DATA['modules'][k].get('dependencies',[]) if 'infestation' in row['data']),[])
 ACTIVITY={v['id']:v for k in layers for row in estate55.LAYER_DATA['modules'][k].get('dependencies',[]) if 'infestation'in row['data']for v in row['data']['infestation']['activity_levels']}
 roles={v['role']:k for k,v in estate55.LEDGER['classes'].items() if k.startswith('dd1/') and (v['role'] in ROLES or v['role'] in field['generation'])}
 ROLES.update(roles);BASE_CLASSES.update(roles.values())
 for k,v in estate55.LEDGER['items'].items():
  if k.startswith('dd1/dlc/trinket/') and k.split('/')[-1] in field['dlcGear']:
   reg.check(v['label'] not in BASE_ITEMS,'duplicate gear '+v['label']);BASE_ITEMS[v['label']]=k
 scopes=sorted({m['scope']for m in cat['modules'] if m['id']in config['modules']})
 for z in rows('eventList.tsv'):
  if reg.owner(z['source']) not in layers:continue
  effects=json.loads(z['effects']);req=json.loads(z['requirements']);k=z['key']
  if not effects and not req.get('infestation_sequences'):
   EVENT_GAPS[k]='no effect or infestation link';continue
  allowed={'bonus_recruit','plot_quest','stress_treatment_debuff','districts_unlocked','bonus_currency','remove_vampire','idle_resolve_level','upgrade_tag_free','trinket_sell_multiplier','nomad_wagon_trinket_discount','idle_negative_quirk_remove','heirloom_gain_multiplier','bonus_recruit_stage_coach_level'}
  if not all(e['type']in allowed for e in effects) and not events82.supported(effects):
   EVENT_GAPS[k]=sorted(set(e['type']for e in effects)-allowed);continue
  selected=[e for e in effects if e['type']!='bonus_recruit' or e['string_data'] in roles]
  if effects and not selected:continue
  effects=selected
  v=dict(z,req=req,effects=json.dumps(effects))
  if k in EVENTS:
   reg.check(json.loads(EVENTS[k]['effects'])==effects,'event conflict '+k);continue
  EVENTS[k]=v
  RULE12['events'][k]=[dict(x,effects=effects,scope=next((m['scope']for m in cat['modules']if m['layer']==reg.owner(z['source'])),reg.owner(z['source'])))for x in RULE12['events'][k]if x['path']==z['source']]
 if mode in cat['replacement']:
  b=cat['replacement'][mode]['base']
  START['modes'][mode]=dict(START['modes'][b],limit=RULE12['modes'][mode])
  for label,v in [('weeks','new_game_plus_week_limit'),('deaths','new_game_plus_hero_death_limit')]:
   reg.check(START['modes'][mode]['limit'][label]==field['rules'][v],'limit mismatch')
 core.Town=Town71;core.fresh=fresh;core.isolate=isolate
 core.STAMP70=key([core.STAMP70,config])
 return roles,scopes
def isolate(g,mode):
 need(g.options==LOCK['options'],'profile mismatch')
 g.classes={k:dict(g.classes[k],levels=RULE12['modes'][mode]['levels']) for k in sorted(BASE_CLASSES)}
 g.items={k:v for k,v in g.items.items() if k.startswith('dd1/') and (v['kind']!='trinket' or k in BASE_ITEMS.values()) and (not v.get('owner') or v['owner'] in g.classes)}
 need(all(x['class_id'] in BASE_CLASSES for x in g.db['roster'].values()),'foreign class')
 g.library={k:g.library[k] for k in g.classes}
 g.data=dict(g.data,classes=g.classes,items=g.items,modules=[],reward_tables={})
 g.db.update(academy=hashof(g.library),modules=[])
 g.fingerprint=g.eq['config']=hashof(g.data)
 g.validate_items();g.audit()
class Town71(start.Town):
 def __init__(self,game):
  super().__init__(game)
  self.s['enabled']=SCOPES[:]
  self.r['trade']=dict(self.r['trade'])
  self.outlets=[v for v in reg.load(reg.D/'commerce.json') if v['layer'] in game.g.enabled]
  for store in self.outlets:
   for rate in store['exchange']:
    self.r['trade'][rate['exchange_from_type']+'>'+rate['exchange_to_type']]=rate
  self.r['traits']={k:v for k,v in RULE12['traits'].items() if self.available_scope(v) and k in game.g.defs}
  self.quirk_pool={p:sorted(k for k,x in self.r['traits'].items() if x['positive']==p and x['weight']>0 and not x['disease'])for p in (True,False)}
  for k,v in RULE12['wares'].items():
   if v['scope']!='base' and self.available_scope(v) and k in BASE_ITEMS and set(v['classes'])<=ROLES:
    self.r['wares'][k]=v;self.goods.setdefault(v['rarity'],[]).append(k)

 def priced(self,*args,**kw):
  for q in super().priced(*args,**kw):
   if q['op']=='sell':
    for v in self.event_rows('trinket_sell_multiplier'):q['income']=money(q['income'],v['number_data'])
   if q['op']=='relief':
    change=sum(v['number_data'] for v in self.event_rows('stress_treatment_debuff'))
    if change:
     for k in ['low','high']:q[k]=money(q[k],1+change)
   yield q
 def refresh_coach(self,first=False,dead=()):
  super().refresh_coach(first,dead)
  for v in self.event_rows('bonus_recruit_stage_coach_level'):
   for _ in range(int(v['number_data'])):
    self.s['coach'][self.uid('roster')]=self.make_hero(v['string_data'],self.roll_tier([]))
 def modifiable(self,target):
  v=estate55.OFFICIAL['conditions'].get(target,{})
  return not v.get('required_plot_quests_to_modify') or bool(set(v['required_plot_quests_to_modify'])&set(self.game.story['done']))
 def choices(self):
  quotes={k:v for k,v in super().choices().items() if v['op']!='cure' or self.modifiable(v['target'])}
  for store in self.outlets:
   if self.gate(store['site']):continue
   currency=store['currency']
   for name,cost in list(store['offers'].items())[:store['capacity']]:
    item=BASE_ITEMS.get(name)
    if not item or self.s['wallet'].get(currency,0)<cost or not self.game.g.candidate(item):continue
    q=dict(op='currency_purchase',site=store['site'],hero='',target=item,cost={currency:cost},reason='')
    quotes[key(q)[:24]]=q
  return quotes
 def transact(self,q):
  if q['op']!='currency_purchase':return super().transact(q)
  need(self.choices().get(key(q)[:24])==q,'invalid quote')
  g=self.game.g
  iid=g._spawn(q['target'])
  wallet(g,q['op'],currency={k:-n for k,n in q['cost'].items()},iid=iid,quote=q)
  self.events.append(dict(event=q['op'],iid=iid,item=q['target']))
  g.audit();self.project()
 def make_hero(self,role,bonus=None):
  h=super().make_hero(role,bonus)
  lib=self.game.g.library[ROLE_KEYS[role]]
  if not lib['selectable']:h['equipped']=lib.get('fixed',[k for k,z in lib['library'].items()if z['slot']])[:]
  return h
 def eligible(self,k):
  r=EVENTS[k]['req']
  if reg.owner(EVENTS[k]['source']):
   if r.get('building_unlocked') and (r['building_unlocked']not in self.sites or self.gate(r['building_unlocked'])):return False
   if r.get('available_plot_quest') and r['available_plot_quest']not in self.special:return False
   if not set(r.get('finished_plot_quests',[]))<=set(self.game.story['done']):return False
   if r.get('infestation_sequences')and self.game.g.db.get('infestation_sequence_element')not in r['infestation_sequences']:return False
   if r.get('minimum_number_of_district_buildings',0)>len(DISTRICTS):return False
  return super().eligible(k)
 def event_draw(self,m,success):
  forced=self.game.context.get('town_event_result_id_on_complete') if success and m.get('plot') else None
  if forced and forced in EVENTS:
   self.last[forced]=self.s['week'];self.s['town_events'].append(forced)
   self.events.append(dict(event='completion',week=self.s['week'],chosen=forced));return [forced]
  pool=[k for k,v in EVENTS.items() if reg.owner(v['source']) and v['unique']=='true' and not int(v['weight']) and not int(v['increment'])and self.eligible(k)]
  if not pool:return super().event_draw(m,success)
  k=max(pool,key=lambda k:EVENTS[k]['priority']=='highest')
  self.last[k]=self.s['week'];self.s['town_events'].append(k);self.dry=0
  self.events.append(dict(event='conditional',week=self.s['week'],chosen=k,pool=pool))
  return [k]
 def refresh(self):
  super().refresh()
  self.special=[i for i in self.special if i not in LOCKS or self.game.g.eq['wallet'].get(LOCKS[i],0)>0]
 def after_events(self):
  super().after_events()
  story=self.game.story
  if list(self.event_rows('remove_vampire')):
   for u,h in self.game.ring.items():
    if h['alive'] and not h.get('dismissed'):
     k=self.game.stage_of(u)
     if k:del h['items'][k];self.game.g._sync(u)
   self.project()
  if list(self.event_rows('districts_unlocked'))and not story.get('districts_open'):
   story['districts_open']=True
  for v in self.event_rows('idle_negative_quirk_remove'):
   for u,h in self.s['roster'].items():
    if not self.idle(u) or u in self.game.party:continue
    opts=[k for k,locked in h['quirks'].items()if not locked and k in self.r['traits'] and not self.r['traits'][k]['positive']]
    if opts:
     k=self.pick('remove',opts);del self.game.ring[u]['items'][k];self.game.g._sync(u)
  for v in self.event_rows('bonus_currency'):
   ticket=[self.s['week'],v['string_data'],v['number_data']]
   if ticket not in story.setdefault('currency_receipts',[]):
    wallet(self.game.g,'event',currency={v['string_data']:int(v['number_data'])});story['currency_receipts'].append(ticket)
  self.project()
 def advance(self,m,receipt):
  before=self.s['week']
  if STAGES or DISTRICTS:
   ledger=self.game.story.setdefault('town_ticks',{})
   if receipt['id'] in ledger:return
   if receipt['advance']:
    self.progress_idle(receipt)
    if SPREAD:self.exposure(receipt['party'])
   ledger[receipt['id']]=before
  super().advance(m,receipt)
  if self.s['week']==before:return
  story=self.game.story;g=self.game.g
  if INFEST:
   state=story.setdefault('infestation',dict(index=0,left=0))
   i=state['index'];state['left']-=1
   target=next((j for j,v in enumerate(INFEST) if j>i and v['plot_quest_dependency'] and v['plot_quest_dependency'] in story['done']),None)
   if target is not None:
    v=INFEST[target];i=target;state.update(index=i,left=self.pick('duration',list(range(v['minimum_duration_week'],v['maximum_duration_week']+1))))
   elif i+1<len(INFEST) and state['left']<=0:
    v=INFEST[i+1]
    if (not v['plot_quest_dependency'] or v['plot_quest_dependency']in story['done']) and (not v['town_event_dependency'] or v['town_event_dependency']in self.last):
     i+=1;state.update(index=i,left=self.pick('duration',list(range(v['minimum_duration_week'],v['maximum_duration_week']+1))))
   g.db['infestation_sequence_element']=INFEST[i]['id']
  if DISTRICTS and routes.policy['unlock']not in EVENTS and self.s['week']>=routes.policy['minimum'] and any(routes.policy['sites'][k]['enabled']for k in DISTRICTS):
   story['districts_open']=True
  district.weekly(self,DISTRICTS,wallet)
  for name in story.get('districts',[]):
   for e in DISTRICTS[name]['effects']:
    if e['type']=='DistrictEstateBuffData' and 'weekly_gold_interest'in e:
     wallet(g,'interest',int(g.eq['wallet']['gold']*e['weekly_gold_interest']),district=name)
    if e['type']=='DistrictSupplyBuffData'and e.get('target_inventory')=='estate':
     n=self.pick('district',list(range(e['range_min'],e['range_max']+1)))
     wallet(g,'supply',currency={e['item_type']+'/'+e['item_name']:n},district=name)
  g.audit();self.project()
 def change_stage(self,u,old,new,source):
  g=self.game.g;h=self.game.ring[u]
  need(new in STAGES and old in h['items'],'stage reference')
  del h['items'][old];g.attach(h,new,source,self.game.raid);g._sync(u)
  self.events.append(dict(event='stage',hero=u,old=old,new=new,source=source))
 def progress_idle(self,receipt):
  dead=[]
  for u,h in self.game.ring.items():
   if u in receipt['party'] or not h['alive'] or h.get('dismissed'):continue
   k=self.game.stage_of(u)
   if not k:continue
   self.game.tick_stage(u,STAGES[k]['evolution_town_progression_duration_change'],'week',self)
   if not h['alive']:dead.append(u)
  if dead:receipt['town_dead']=dead
 def exposure(self,party):
  from life59 import values
  game=self.game;g=game.g
  roster={u:h for u,h in game.ring.items()if h['alive']and not h.get('dismissed')}
  beds=self.s['beds'];live=len(roster)
  initial={u:game.stage_of(u) for u in roster if u not in party}
  for domain in ('activity','building','idle'):
   for rule in SPREAD.get(domain,[]):
    tags={k:v for k,v in estate55.OFFICIAL['conditions'].items()if rule['quirk_tag']in v.get('tags',[]) and v.get('contagious_class_id')}
    sources={u:tags[k]['contagious_class_id']for u,k in initial.items() if k in tags}
    if not sources or not rule['max_chance']:continue
    quota=math.ceil(live*rule['max_contraction_percent'])
    count=sum(game.stage_of(i) in tags for i in roster)
    for u,h in roster.items():
     if u in party or u in sources or (u not in beds)!=(domain=='idle'):continue
     near=[k for k in sources if k not in beds] if domain=='idle' else [k for k in sources if k in beds and beds[k]['site']==beds[u]['site']and ((domain=='activity')==(beds[k]['activity']==beds[u]['activity']))]
     if not near or not quota or count>=live*rule['roster_infected_limit_percent']:continue
     k=sources[near[0]]
     if not g.allowed(h,k) or game.stage_of(u):continue
     existing=[j for j in h['items'] if g.defs[j]['slot']=='disease']
     if any(not g.defs[j]['replace'] or h['items'][j]['locked'] for j in existing):continue
     resist=values(g.profile(u))['disease_resist']/10000
     p=rule['base_contraction_chance']+len(near)*rule['contraction_chance_per_infected_hero']-(resist+rule['disease_resistance_addition_mod'])*rule['disease_resistance_multiplication_mod']
     p=min(rule['max_chance'],max(rule['min_chance'],p));hit=self.random('contagion')<p
     self.events.append(dict(event='exposure',hero=u,domain=domain,chance=p,hit=hit))
     if hit:
      for j in existing:del h['items'][j]
      g.attach(h,k,'exposure',game.raid);g._sync(u);quota-=1;count+=1
 def sync(self,why,quote=None):
  game=self.game;g=game.g;s=self.s;q=g.eq
  before=q['wallet']
  wallet(g,why,currency={k:v-before.get(k,0) for k,v in s['wallet'].items() if v!=before.get(k)},quote=quote)
  q['facilities']=s['upgrades'][:]
  for i,z in list(q['records'].items()):
   if z['place']=='stock' and g.items[z['key']]['label'] in self.r['wares'] and i not in s['trinkets']:
    z['place']='sold' if why=='sell' else 'lost'
  for i,k in s['trinkets'].items():
   if i not in q['records']:
    iid=g._spawn(BASE_ITEMS[k]);self.events.append(dict(event='inventory',source=i,iid=iid))
  for u,x in s['roster'].items():
   if not x['alive']:continue
   new=u not in game.ring
   if new:
    g.enroll(u,ROLE_KEYS[x['role']],x['level'],initial=x['skills'],worn=x['equipped'] if g.library[ROLE_KEYS[x['role']]]['selectable'] else None)
   h=game.ring[u];v=h['base'];p=h['abilities']
   if p['known']!=x['skills']:
    p['known']=dict(x['skills']);p['revision']+=1;v['skills']=g.references(g.library[h['class_id']],p)
   game.campbook[u]=dict(known=x['camp'][:],worn=x['camp_equipped'][:])
   h.update(xp=x['xp'],away=x['away'],locked_activity=x['locked_activity'],town_buffs=x['buffs'][:])
   v.update(stress=x['stress'],trait=x['trait'],resolve_level=x['level'])
   for i,z,item in g.owned(u):
    kind=item['kind']
    if kind!='trinket':z['key']=g.role(u)['lines'][kind][x[kind]]
   wanted=dict.fromkeys(x['diseases'],False)|x['quirks']
   for k in set(h['items'])-wanted.keys():del h['items'][k]
   for k,on in wanted.items():
    if k not in h['items']:g.attach(h,k,'town',u)
    h['items'][k]['locked']=on
   g._sync(u)
   if new or why=='week' or x['hp']==x['max_hp']:v['hp']=h['max_hp']
  g.audit();g.save();self.project()
def fresh(c,mode):
 g=estate55.estate(c,official=LOCK['options'],wallet=START['wallet'])
 g.db.update(week=0,offers=[],origin=dict(raid=0,source=sha(HERE70/'package.json')))
 for i,v in START['roster']['heroes'].items():
  u='roster/'+i;skills=v['skills'];k=skills['selected_combat_skills'];camp=list(skills['selected_camping_skills'])
  g.enroll(u,'dd1/base/'+v['heroClass'],0,initial=k,worn=list(k))
  g.db.setdefault('camp',{})[u]=dict(known=camp,worn=camp)
  h=g.holder(u);h.update(xp=v['resolveXp'],name_id=v['actor']['name_id'],away=False)
  for k,q in v['quirks'].items():g.attach(h,k,'roster',u)['locked']=q['is_locked']
  h['base'].update(hp=v['actor']['current_hp']*10000,stress=v['stress']);g._sync(u)
 return g.save()
def profile(config):
 global ROLE_KEYS,SCOPES
 ROLE_KEYS,SCOPES=install(config)
 base=reg.catalog()['replacement'].get(config['mode'],{}).get('base',config['mode'])
 core.BIN=reg.D/"bin/Battle.exe"
 os.environ["DD_MODULES71"]="|"+"|".join(estate55.assemble(estate55.DATA,estate55.LAYER_DATA,**config["options"])["active"])+"|"
 c=core.engine(base);c.profile=config['mode']
 ask=c.ask
 def request(op,**args):
  if op=='next' and getattr(c,'incoming',None):args['reserves']=c.incoming
  if op=='next' and getattr(c,'wave_mod',None) is not None:args['wave_modifier']=c.wave_mod
  return ask(op,**args)
 c.ask=request
 return c
import activation,mod81
class Campaign(core.Cycle):
 def __init__(self,c,seed,session=None,mode='base'):
  if not getattr(c,'origin',None):return super().__init__(c,seed,session,mode)
  a=deepcopy(c.origin)
  need(reg.extend(a['previous'],a['add'])==LOCK and a['db']['campaign']==session and mode==c.profile==LOCK['mode'],'migration mismatch')
  self.mode=mode;db=a['db'];meta=fresh(c,mode)
  for k in ('official','official_id','academy','modules','rules'):db[k]=meta[k]
  db['equipment']['config']=meta['equipment']['config']
  Session.__init__(self,c,db,seed,session)
  self.profile=START['modes'][mode];self.cfg['keep']=dict(self.profile['keep'])
  isolate(self.g,mode)
  self.cfg['gear']=[x for x in self.cfg['gear']if x['id']in BASE_ITEMS]
  self.blocked='';self.stopped=self.selected=self.wavebook=None;self.mists={}
  for k,v in a['carry'].items():setattr(self,k,v)
  self.t=Town71(self)
  for k,v in a['town'].items():setattr(self.t,k,v)
  self.t.s.update(enabled=SCOPES[:],mode=mode)
  self.t.project();self.t.refresh();district.setup(self)
  self.tape.append(['enable',a['source'],a['add']])
  self.story.setdefault('activations',[]).append(dict(week=self.t.s['week'],previous=a['previous']['digest'],current=LOCK['digest'],added=a['add']))
  self.g.save()
 def restore_history(self,tape):
  if getattr(self.c,'origin',None):
   need(tape[:len(self.tape)]==self.tape,'activation history');tape=tape[len(self.tape):]
  return super().replay(tape)
 def sync_disease(self):
  updates=self.g.db['trip']['infections']
  for event in updates:
   uid=self.party[event['target']-1];h=self.ring[uid];k=event['disease']
   slots=estate55.OFFICIAL['conditions'].get(k,{}).get('slot_size',1)
   if slots==self.g.rules['caps']['disease']:
    removed=[j for j in h['items'] if self.g.defs[j]['slot']=='disease']
    need(all(self.g.defs[j]['replace'] for j in removed),'protected condition')
    for j in removed:del h['items'][j]
    self.record('exclusive',uid,k,removed)
   elif 'replaced'in event:del h['items'][event['replaced']]
   self.g.attach(h,k,'battle',str([self.raid,len(self.log),event['n'],event['source']]))
  updates.clear()
 def stage_of(self,u):
  return next((k for k in self.ring[u]['items'] if k in STAGES),None)
 def evolve(self,n,reason):
  for u in self.live():self.tick_stage(u,n,reason)
 def tick_stage(self,u,n,reason,town=None):
  k=self.stage_of(u)
  if not k:return
  d=STAGES[k];h=self.ring[u];item=h['items'][k]
  def modifier(stat):
   return self.g.field(u,stat,0,light=10000,phase='town')['modifier_bp'] if town else self.mod(u,stat)
  if 'span' not in item:
   draw=(town.random if town else self.roll)('duration/'+k)
   item['span']=d['evolution_duration_min']+int(draw*(1+d['evolution_duration_max']-d['evolution_duration_min']))
  item['count']+=n
  delta=modifier('vampire_evolution_duration')//10000
  if town:
   town.events.append(dict(event='progression',hero=u,stage=k,count=item['count'],limit=item['span']+delta))
   if 'evolution_town_attempt_use_item_duration_threshold'in d and item['count']>=d['evolution_town_attempt_use_item_duration_threshold']+delta:
    for change in d.get('use_item_changes',[]):
     resource=change['item_type']+'/'+change['item_id']
     if self.g.eq['wallet'].get(resource,0)>0:
      wallet(self.g,'stage',currency={resource:-1},hero=u,raid=self.raid)
      return town.change_stage(u,k,change['change_quirk_class_id'],resource)
  if item['count']<item['span']+delta:return
  if d.get('evolution_causes_death'):
   if modifier('quirk_evolution_death_immune'):
    if town:town.events.append(dict(event='immune',hero=u,stage=k))
    else:self.record('immune',u,k)
   elif town:
    worn=self.gear_snapshot([u])
    for iid,r,z in self.g.owned(u):
     if z['kind']=='trinket':r.update(place='lost',owner='',slot=None)
    h['base'].update(self.g.loadout(u));h['base']['hp']=0;h['alive']=False
    self.finish_gear(worn)
    town.graves[u]=self.raid;town.s['beds'].pop(u,None)
    town.events.append(dict(event='stage_death',hero=u,stage=k,raid=self.raid))
   else:self.native(u,'fatal')
  elif town:town.change_stage(u,k,d['evolution_class_id'],reason)
  else:self.update_condition(u,d['evolution_class_id'],reason)
 def catalog(self):
  super().catalog()
  self.limit+=LOCK.get('local',{}).get('bonus',{}).get('slots',0)
 def stack(self,k):
  n=super().stack(k)
  return n+LOCK.get('local',{}).get('bonus',{}).get('stack',0) if n>1 else n
 def init_field(self):
  super().init_field()
  self.cfg['itemsByKey']=dict(self.goods);self.goods=self.cfg['itemsByKey'];self.cfg['fx']=dict(self.cfg['fx']);self.cfg['buffs']=dict(self.cfg['buffs'])
  self.cfg['drops'].update(DROPS)
  self.cfg['camp']=[v for v in self.cfg['camp'] if not v['hero_classes'] or ROLES.intersection(v['hero_classes'])]
  self.school={z['id']:z for z in self.cfg['camp']}
 def scene64(self,uid):
  if uid not in FORMS:return super().scene64(uid)
  f=FORMS[uid]
  return dict(id=uid,light_bp=10000,mission=dict(pool=self.road.g['pool'],origin=dict(uid=uid,types=f['names'])))
 def layout66(self,o):
  if 'layout71' in self.plot:return dict(fixed=self.plot['layout71'],offer=o['plot'])
  return super().layout66(o)
 def bind66(self,r):
  if 'layout71' not in self.plot:return super().bind66(r)
  g=r.g;g['pool']=self.plot['pool']
  if g['end'] and self.goal['type']=='kill_monster':
   g['contents'].setdefault(g['end'],{})['kind']='boss'
  prior=self.story.get('saved_routes',{}).get(self.offer['plot'],{})
  for k,e in g['contents'].items():
   if e['kind'] not in ('named','draw','boss'):continue
   candidates=[FORMS[i]for i in self.plot['aliases']]
   kind='room' if g['cells'][k][2]else 'hall'
   pool=[f for f in candidates if (f['label']==e['label'] if e['kind']=='named' else f['kind']==kind)]
   if e['kind']=='boss':pool=[f for f in candidates if f['kind']=='boss'and set(f['names'])&set(self.goal['data']['monster_class_ids'])]
   if not pool:e.update(kind='unbound',request=e.get('label',kind));continue
   if k in prior.get('encounters',{}):
    f=FORMS[prior['encounters'][k]];need(f in pool,'stale formation')
   else:
    total=sum(z['weight'] for z in pool)
    roll=stream(self.draw,'formation/'+k).random()*total
    for f in pool:
     roll-=f['weight']
     if roll<0:break
   e.update(kind='guarded_objective' if e.get('objective') else 'guarded_curio' if e.get('prop')else 'battle',encounter=dict(uid=f['id'],scene=f['id']))
  if prior:
   r.spent.update(prior['spent']);r.seen.update(prior['seen'])
   r.pos=prior['pos'];r.previous=None;r.trail=[r.pos];r.secrets.update(prior['secrets'])
   for k in prior['cleared']:
    e=g['contents'].get(k,{})
    if e.get('kind','').startswith('guarded_'):e.pop('encounter',None);e['kind']=e['kind'][8:]
    else:g['contents'].pop(k,None)
 def arrived(self):
  e=self.road.g['contents'].get(self.road.pos,{})
  if e.get('kind')=='lock':return
  if e.get('kind')=='warp' and self.road.pos not in self.road.spent:
   r=self.road;pool=r.g['destinations'].get(e['tag'],[])
   if pool:
    origin=r.pos;r.spent.add(origin);r.pos=self.pick(pool,'mist');self.mists[origin]=r.pos;self.record('mist',origin,r.pos,self.counter);self.clock('return_room' if r.pos in r.seen else 'room');r.previous=None;r.trail=[r.pos];r.seen.add(r.pos);r.trigger();return self.arrived()
  if e.get('kind')=='unbound':
   self.stopped=dict(cell=self.road.pos,request=e['request']);return
  super().arrived()
 def district_effects(self):
  for k in self.story.get('districts',[]):yield from DISTRICTS[k]['effects']
 def prepare(self):
  district.setup(self)
  super().prepare()
  for i in self.prior_route().get('held',[]):
   need(self.row(i)['place']=='escrow' and self.put(i,False),'route cargo')
  for v in self.district_effects():
   if v['type']=='DistrictSupplyBuffData'and v.get('target_inventory')=='provision':
    k=v['item_type']+'/'+v['item_name']
    n=self.t.pick('district',list(range(v['range_min'],v['range_max']+1)))
    self.give(k,n,'district')
 def event(self,e):
  if e['kind']=='hunger' and any(v.get('disabled_type')=='hunger'for v in self.district_effects()):
   self.road.spent.add(self.road.pos);self.record('district',e['kind']);return
  super().event(e)
 def prior_route(self):
  return self.story.get('saved_routes',{}).get(self.offer.get('plot'),{}) if self.plot else {}
 def scout(self,*args,**kw):
  if not getattr(self,'resuming_route',False):return super().scout(*args,**kw)
 def deploy(self):
  if self.plot and self.offer['plot'] in LOCKS:
   wallet(self.g,'admission',currency={LOCKS[self.offer['plot']]:-1},quest=self.offer['plot'])
  prev=self.prior_route();self.resuming_route=bool(prev)
  self.mists=deepcopy(prev.get('mists',{}))
  try:super().deploy()
  finally:self.resuming_route=False
  if prev:
   self.checked.clear();self.scouted.clear()
   for name in ('checked','cleared','scout_map','scouted','opened','interacted','uses','deferred'):
    getattr(self,name).update(prev[name])
   self.marks[:]=prev['marks']
   r=self.road
   if r.pos not in self.cleared and 'encounter' in r.g['contents'].get(r.pos,{}):
    r.trigger()
    need(r.pending,'unresolved entry encounter')
  state=self.story.get('infestation',{})
  activity=INFEST[state['index']]['activity_level'] if state and INFEST else None
  routes.ordinary(self,FORMS,activity,MAPS.get('pools',{}))
  for v in self.district_effects():
   if 'darkness'in v and self.live():
    fields=['player_def_increase','player_crit_increase','monster_attack_increase','monster_crit_increase','monster_damage_increase','stress_damage_increase','stress_chance_increase']
    levels=[[max(-1,round(x['range']['lower']*100))]+[round(x['value'][k]*100)for k in fields]for x in v['darkness']['range_table']]
    self.native(self.live()[0],'light_profile',ref=' '.join(str(n)for row in levels for n in row))
   if v['type']!='DistrictHeroBuffData':continue
   for u in self.live():
    if district.tagged(self,u,v,BOOK):
     for name in v['buff_list']:district.charge(self,name,u)
  if INFEST and not self.plot and 'infestation'in self.story:
   rule=ACTIVITY[INFEST[self.story['infestation']['index']]['activity_level']]
   if self.offer['region']in rule['dungeons']:
    lo,hi=rule[['short_curio_count','med_curio_count','long_curio_count'][self.offer['length']-1]]
    graph=self.road.g
    candidates=sorted(k for k,c in graph['cells'].items()if not c[2]and k not in graph['contents'] and k not in graph['doors'])
    for _ in range(self.pick(list(range(lo,hi+1)),'infestation') if hi else 0):
     if not candidates:break
     k=self.pick(candidates,'infestation_cell');candidates.remove(k)
     graph['contents'][k]=dict(kind='curio',prop=rule['infestation_curio'])
  self.wavebook=None
  if self.wave():
   waves.start(self)
   self.next_wave()
 def place_drop(self,k,n,source):
  if k.startswith('heirloom/'):
   for v in self.t.event_rows('heirloom_gain_multiplier'):n=money(n,v['number_data'])
  return super().place_drop(k,n,source)
 def gear_snapshot(self,party):
  return {u:[(i,estate55.OFFICIAL['items'][z['label']])for i,r,z in self.g.owned(u)if r['key'].startswith('dd1/dlc/trinket/')]for u in party}
 def distribute(self,m,r):
  if self.wave():m=waves.book(self,m,r,wallet,estate55.OFFICIAL['buffs'])
  super().distribute(m,r)
  if self.wave():waves.displace(self,r)
  if self.plot and self.context.get('is_started_by_event') and r['result']!='completed':self.t.invite(m['plot'])
  worn=self._return_gear
  self._return_gear={}
  if any(worn.values()):
   self.finish_gear(worn)
   r['gear_receipts']={i:self.row(i)['key']for entries in worn.values() for i,_ in entries}
  if self.plot:
   need(not any(x['id']==r['id'] for x in self.story['ledger']),'duplicate plot receipt')
   self.story['ledger'].append(deepcopy(r))
 def close_cargo(self):
  self._return_gear=self.gear_snapshot(self.party)
  if self.context.get('is_persistent_through_campaign')and self.plot and 'layout71'in self.plot:
   pid=self.offer['plot'];r=self.road
   cache=self.story.setdefault('saved_routes',{})
   if self.result=='completed':cache.pop(pid,None)
   else:
    prior=cache.get(pid,{})
    held=[]
    for j,i in list(self.shelf.items()):
     if self.row(i)['key'].startswith('quest_item/'):
      self.shelf.pop(j);self.movement(i,'escrow','route');held.append(i)
    pos=r.previous if r.pending and r.previous else r.pos
    cache[pid]=dict(visited=self.raid,seen=sorted(r.seen),spent=sorted(r.spent),
      pos=pos,secrets=sorted(r.secrets),held=held,marks=self.marks[:],counter=self.counter,mists=self.mists,
      checked=sorted(self.checked),scouted=sorted(self.scouted),scout_map=sorted(self.scout_map),
      opened=deepcopy(self.opened),uses=deepcopy(self.uses),interacted=deepcopy(self.interacted),deferred=deepcopy(self.deferred),
      cleared=sorted(self.cleared|set(prior.get('cleared',[]))),
      encounters={**prior.get('encounters',{}),**{k:e['encounter']['uid']for k,e in r.g['contents'].items()if 'encounter'in e}})
  return super().close_cargo()
 def wave(self):return self.context.get('quest',{}).get('wave_params')
 def progress(self):
  if self.goal['type']=='survival':return self.wavebook['total'],self.goal['data']['amount']
  return super().progress()
 def complete(self):
  if self.goal['type']=='survival' and not self.goal['data']['amount']:return False
  return super().complete()
 def next_wave(self):
  waves.plan(self,FORMS)
  if self.night:self.wave_leader=FORMS[self.night['uid']]['names'][0]
 def summon_pool(self):
  if not self.queue or self.queue[0]['kind']!='summon':return []
  return [v for v in FORMS.values()if v['kind']=='named' and not v['condition'].get('flashback_id') and v['label']==self.queue[0]['prop'] and v['area']+'.'+str(v['tier'])==self.road.g['pool'] and v['weight']>0]
 def event_menu(self):
  return [['battle']] if self.summon_pool() else super().event_menu()
 def resolve_event(self,op,*args):
  pool=self.summon_pool()
  if op=='battle'and pool:
   e=self.queue.pop(0);need(e['pos']==self.road.pos,'summon cell')
   f=self.pick(pool,'summon',lambda z:z['weight'])
   self.night=dict(uid=f['id'],scene=f['id'],cause='summon');self.combat();return
  prop=self.queue[0]['prop'] if op=='touch' else None
  result=super().resolve_event(op,*args)
  if prop and self.road.pos in self.opened:
   for v in self.district_effects():
    if v.get('curio_tags') and set(v['curio_tags'])&set(self.cfg['tags'].get(prop,[])) and district.tagged(self,args[0],v,BOOK):
     self.native(args[0],'stress',-v['stress_heal'])
  return result
 def mod(self,u,stat,camp=False):
  amount=super().mod(u,stat,camp)
  if stat=='heal_eat':amount+=district.bonus(self,'eat')
  if stat=='scouting_chance':
   for v in self.district_effects():
    if not district.tagged(self,u,v,BOOK):continue
    for k in v.get('buff_list',[]):
     row=self.cfg['buffs'][k][0]
     if row['stat_type']==stat:amount+=round(row['amount']*10000)
  return amount
 def dreams(self):
  return [v for v in estate55.OFFICIAL['nightmares'] if reg.owner(v['file'])in self.g.enabled]
 def select_sleep(self):
  h=self.g.db.get('flashback',dict(done=[],attempts={}))
  area,tier=self.road.g['pool'].split('.')
  for v in self.dreams():
   ref=v['id']
   if v['start_type']!='camp_finish' or v['prerequisite'] and v['prerequisite']not in h['done']:continue
   if h['done'].count(ref)>=v['campaign_complete_limit'] or h['attempts'].get(self.raid,0)>=v['raid_limit']:continue
   pool=[f for f in FORMS.values() if f['condition'].get('flashback_id')==[ref] and f['area']==area and f['tier']==int(tier) and f['weight']>0]
   if not pool:continue
   for u in self.live():
    a=self.unit(u)
    if self.role(u)not in v['required_hero_class_ids'] or a.get('virtue') and not v['required_heroes_can_be_virtued']:continue
    if a['hp']<a['max_hp']*v['required_heroes_starting_min_health_percent']:continue
    hit=self.roll('nightmare')<v['chance'];self.record('nightmare',ref,u,hit)
    if not hit:return
    self.g.db['flashback']=h
    h['attempts'][self.raid]=h['attempts'].get(self.raid,0)+1
    f=self.pick(pool,'flashback',lambda z:z['weight'])
    return dict(uid=f['id'],scene=f['id'],cause='flashback',hero=u,ref=ref,failures=v['failures'],effects=v['required_heroes_starting_effects'])
 def nightmare(self):pass # selection precedes ordinary night roll
 def camp_action(self,op,*args):
  ev=self.select_sleep() if op=='rest' else None
  if ev:
   from survival import pct
   z=self.camp;self.evolve(1,'camp');self.camp=None;self.record('rest',z,ev['ref'])
   self.after_sleep=max(0,pct(self.rules['camp_restore_torch'])-z['penalty'])
   self.night=ev
   for k in ev['effects']:
    amount,duration=START_EFFECTS[k]
    self.native(ev['hero'],'buff',amount,stat='horror',turns=duration,src=k)
   return
  super().camp_action(op,*args)
  if op=='camp':
   if self.wave() and not MAPS['pools'].get(self.road.g['pool']+'/room'):self.camp['risk']=0
   for v in self.district_effects():
    if 'camping_points'in v and any(district.tagged(self,u,v,BOOK)for u in self.live()):self.camp['points']+=v['camping_points']
   for v in self.dreams():
    if v['id']in self.g.db.get('flashback',{}).get('done',[]):
     for u in self.live():
      if self.role(u)in v['required_hero_class_ids']:
       for k in v['completed_camping_start_buffs']:self.buff(u,k,quest=True)
 def facts66(self,rec):
  super().facts66(rec)
  p=self.night
  if not p or p['cause']!='flashback':return
  u=p['hero']
  if any(x['type']=='deaths_door'for x in p['failures']):
   if u not in self.live() or self.unit(u).get('door') or any(e['type']=='door' and e.get('target')==self.party.index(u)+1 for e in self.frame['events']):p['failed']=True
 def post_combat(self,won):
  super().post_combat(won)
  if self.night and self.night.get('cause')=='wave':waves.credit(self,WIDTH)
  p=self.night
  if not p or p['cause']!='flashback':return
  h=self.g.db['flashback'];ledger=h.setdefault('ledger',{})
  if self.raid in ledger:return
  v=next(x for x in self.dreams()if x['id']==p['ref'])
  ok=bool(won and not p.get('failed') and p['hero']in self.live())
  ledger[self.raid]=row=dict(**p,ok=ok,battle=self.log[-1]['outcome'],before=h['done'][:],grants=[])
  if ok:h['done'].append(v['id'])
  for e in v['results']:
   if e['is_on_complete']!=ok:continue
   k=e['string_data'];t=e['type']
   if t=='trinket':self.place_drop(self.gear_key(k),1,v['id'])
   elif t=='loot':self.drop_table(k)
   else:
    for u in self.live():
     if e['target_type']!='hero'and (u==p['hero'])!=(e['target_type']=='required_hero'):continue
     a=self.unit(u)
     if t=='buff':self.buff(u,k,quest=True)
     if t=='min_health_percent':
      n=round(10000*(e['number_data']-a['hp']/a['max_hp']))
      if n>0:self.native(u,'heal_pct',n)
     if t=='max_stress' and a['stress']>e['number_data']:self.native(u,'stress',int(e['number_data']-a['stress']))
   row['grants'].append([t,k,e['number_data']])
  row.update(after=h['done'][:],loot=[self.row(i)['key'] for i in self.tray])
  if self.live():self.torch(self.after_sleep-self.light())
 def combat(self,index=None):
  active=self.night and self.night.get('cause')=='wave'
  if active and index is None:
   self.c.incoming=self.night['reserves'];self.c.wave_mod=self.wavebook.get('modifier')
  try:super().combat(index)
  finally:self.c.incoming=None;self.c.wave_mod=None
  if active and self.phase!='combat':waves.transition(self)
 def available(self):
  if waves.between(self):return waves.options(self)
  a=super().available()
  if self.phase=='event' and a and not self.t.revive:
   q=events82.quote(self.t)
   if q and q['affordable']:a.append(['event_purchase',q['id']])
  if self.phase=='field' and not self.stopped:
   r=self.road
   if self.context.get('is_persistent_through_campaign'):
    protected=lambda i:self.row(i)['key'].startswith('quest_item/')
    a=[v for v in a if not (v[0] in ('drop','replace') and protected(self.shelf[v[-1]]) or v[0]=='leave' and any(map(protected,self.tray)))]
   if r.g['contents'].get(r.pos,{}).get('kind')=='guarded_objective':a=[x for x in a if x[0]!='inspect']
   for move in a[:]:
    if move[0]!='move':continue
    e=r.g['contents'].get(move[1],{})
    if e.get('kind')=='lock' and move[1]not in r.spent:
     a.remove(move)
     for t in self.tool_options(e['prop']):a.append(['unlock',move[1],t])
  if self.phase=='town' and self.story.get('districts_open'):
   for k,v in DISTRICTS.items():
    if district.eligible(self,DISTRICTS,k):
     a.append(['build_district',k])
  if self.phase=='field' and not self.stopped and self.night and self.night.get('cause')=='wave' and not self.tray and not self.browse and self.context.get('can_retreat',True):
   if ['abandon']not in a:a.append(['abandon'])
  return a
 def apply(self,a,index):
  if a[0]=='event_purchase':
   need(a in self.available(),'event unavailable')
   events82.apply(self.t,events82.quote(self.t));self.phase='town';self.tape.append(a[:]);return
  if a[0]in ('continue_wave','wave_use'):
   need(a in self.available(),'expired wave');waves.interact(self,a);self.tape.append(a[:]);return
  if a[0]=='unlock':
   need(a in self.available(),'invalid unlock')
   e=self.road.g['contents'].get(a[1],{})
   if e.get('kind')!='lock':return super().apply(a,index)
   self.spend(a[2],1,'unlock');self.road.spent.update(e.get('opens',[a[1]]));self.tape.append(a[:]);return
  if a[0]=='build_district':
   need(self.phase=='town' and district.eligible(self,DISTRICTS,a[1]),'district denied')
   wallet(self.g,'district',currency={t:-n for t,n in DISTRICTS[a[1]]['cost'].items()},building=a[1])
   self.story.setdefault('districts',[]).append(a[1]);district.setup(self);self.t.project();self.tape.append(a[:]);return
  super().apply(a,index)
  if a[0]=='accept' and 'layout71'in self.plot:
   for v in self.plot['rule']['quest']['completion_reward']['items_definition']['items'].values():
    if v['type']=='estate_currency':self.offer['heirlooms'][v['id']]=v['amount']
  if a[0]=='accept'and self.plot['rule']['quest'].get('wave_params'):
   for v in self.plot['rule']['quest']['completion_reward']['items_definition']['items'].values():
    if v['type'] in self.cfg['currencies'] and v['type']!='gold':self.offer['heirlooms'][v['type']]=v['amount']
 def digest(self):return key([super().digest(),getattr(self,'wavebook',None),getattr(self,'mists',None),self.g.db.get('flashback')])

 def observe(self):
  o=dict(super().observe(),configuration=deepcopy(LOCK))
  if self.phase in ('field','combat') and self.wave() and getattr(self,'wavebook',None):
   s=self.wavebook;o['wave']={k:deepcopy(s[k])for k in ('host','group','part','total','due','pause')}
  if self.dreams():o['completed_flashbacks']=self.g.db.get('flashback',{}).get('done',[])[:]
  if self.phase=='town' and self.story.get('infestation'):
   stage=INFEST[self.story['infestation']['index']]
   if stage.get('show_ui'):o['infestation']=stage['activity_level']
  if self.phase=='town'and self.story.get('districts_open'):
   o.update(districts=self.story.get('districts',[])[:],costs={k:v['cost']for k,v in DISTRICTS.items()})
  if self.phase=='event':o['event_offer']=events82.quote(self.t)
  o['classes']=sorted(self.g.classes)
  o['unbound_events']=dict(EVENT_GAPS)
  activation.public(self.frame,o)
  return o
 def checkpoint(self):
  x=super().checkpoint()['body'];x.update(version=82,configuration=LOCK,origin=getattr(self.c,'origin',None))
  return dict(body=x,sha=key(x))
 @classmethod
 def resume(cls,c,doc,expected):
  x=deepcopy(doc['body'])
  reg.check(doc['sha']==key(x) and x['version']==82 and x['configuration']==LOCK and x['mode']==LOCK['mode'],'incompatible save')
  c.origin=x.pop('origin')
  del x['configuration'];x['version']=70
  return super().resume(c,dict(body=x,sha=key(x)),expected)
def main(op,name,mode=None,*modules):
 reg.check(op in ['new','resume','enable'] and re.fullmatch('[a-zA-Z0-9_-]{1,48}',name),'invalid operation or slot')
 folder=reg.R/'saves';folder.mkdir(exist_ok=True)
 path=folder/(name+'.json')
 with path.with_suffix('.lock').open('a+b')as f:
  f.seek(0);msvcrt.locking(f.fileno(),msvcrt.LK_NBLCK,1)
  if op=='new':
   reg.check(not path.exists(),'occupied')
   config=reg.resolve(mode or 'base',list(modules))
  else:
   reg.check(path.is_file() and (op=='enable' or mode is None and not modules),'resume requires existing slot and no overrides')
   doc=reg.load(path);saved=doc['body']['configuration'];config=reg.resolve(saved['mode'],saved['modules'])
   reg.check(config.get('local')==saved.get('local'),'local rules missing or changed: '+str([m['id']for m in saved.get('local',{}).get('packages',[])]))
   reg.check(config==saved,'package or version mismatch')
  if op=='enable':
   reg.check(modules and modules[0]==reg.sha(path) and mode==str(len(doc['body']['tape'])),'stale slot')
   config=reg.extend(saved,list(modules[1:]))
   origin=activation.migrate(doc,list(modules[1:]))
  with profile(config) as c:
   if op=='enable':
    c.origin=origin
    g=Campaign(c,doc['body']['seed'],name,config['mode']);g.observe();g.persist(path)
    return serve(g,path)
   if op=='new':
    g=Campaign(c,int.from_bytes(os.urandom(4),'little')>>1,name,config['mode']);g.persist(path)
   else:g=Campaign.resume(c,doc,name)
   serve(g,path)
if __name__=='__main__':
 try:
  if sys.argv[1]=='--managed':
   reg.LOCAL=json.loads(sys.stdin.readline())
   main(*sys.argv[2:])
  elif sys.argv[1:]==['--export']:
   reg.LOCAL,doc=json.load(sys.stdin);x=doc['body'];cfg=reg.resolve(x['mode'],x['configuration']['modules'])
   with profile(cfg) as c:print(encode(activation.export(Campaign.resume(c,doc,x['session']),cfg,doc)))
  else:main(*sys.argv[1:])
 except mod81.Problem as e:print(encode(dict(error=e.detail)),flush=True);sys.exit(2)
 except (ValueError,KeyError,TypeError,OSError)as e:print(encode(dict(error=str(e))),flush=True);sys.exit(2)
