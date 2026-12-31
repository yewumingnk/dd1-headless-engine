import sys
from pathlib import Path
HERE70=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE70.parent/'story'))
import bridge70 as prior
from bridge70 import *
def isolate(g,mode):
 need(not g.enabled and g.options==dict(enabled=[],mode=mode),'base only')
 g.classes={k:dict(g.classes[k],levels=RULE12['modes'][mode]['levels']) for k in sorted(BASE_CLASSES)}
 g.items={k:v for k,v in g.items.items() if k.startswith('dd1/base/') and (v['kind']!='trinket' or k in BASE_ITEMS.values())}
 need(len(g.classes)==15 and all(x['class_id'] in BASE_CLASSES for x in g.db['roster'].values()),'foreign class')
 g.library={k:g.library[k] for k in g.classes}
 g.data=dict(g.data,classes=g.classes,items=g.items,modules=[],reward_tables={})
 g.db.update(academy=hashof(g.library),modules=[])
 g.fingerprint=g.eq['config']=hashof(g.data)
 g.validate_items();g.audit()

class Town(Board):
 def __init__(self,game):
  self.game=game;self._seed=game.seed;self._cursor={};self.events=[]
  self.r=dict(RULE12,units={k:RULE12['units'][k] for k in sorted(ROLES)},
    events={k:[x for x in RULE12['events'][k] if x['path']==v['source']] for k,v in EVENTS.items()},
    wares={k:v for k,v in RULE12['wares'].items() if v['scope']=='base'},
    traits={k:v for k,v in RULE12['traits'].items() if v['scope']=='base'})
  self.cfg=self.r['modes'][game.mode];self.extra=0
  self.sites={**self.r['sites']['base'],**self.r['sites'].get(game.mode,{})};self.trees={k:v for k,v in {**self.r['trees']['base'],**self.r['trees'][game.mode]}.items() if k.split('.')[0] in ROLES|set(BUILDINGS)}
  self.chains={b:[t for t in self.trees if t.startswith(b+'.')] for b in BUILDINGS}
  self.quirk_pool={p:sorted(k for k,x in self.r['traits'].items() if x['positive']==p and x['weight']>0 and not x['disease'] and x['scope']=='base' and k in game.g.defs) for p in (True,False)}
  self.goods={}
  for k,v in sorted(self.r['wares'].items()):
   if v['scope']=='base' and k in BASE_ITEMS and set(v['classes'])<=ROLES:self.goods.setdefault(v['rarity'],[]).append(k)
  self.s=dict(session=game.session,mode=game.mode,enabled=[],phase='town',week=0,done=0,highest=0,revision=0,serial=START['roster']['nextGuid']-1,
    upgrades=[],coach={},roster={},market={},trinkets={},wallet={},beds={},away_party=[],caretaker={},town_events=[],lane='campaign',raid=0,source_revision=0)
  self.regions={};self.last={};self.age={};self.dry=0;self.special=[];self.pending='';self.graves={};self.dismissed=[]
  self.project()
 def acknowledge(self,uid=None):
  previous=None
  if uid:
   need(uid in self.revive and uid in self.graves,'unavailable identity')
   previous=self.graves[uid]
  super().acknowledge(uid)
  if previous:
   new=self.events[-1]['hero']
   self.game.story.setdefault('lineage',[]).append(dict(previous=uid,deathRaid=previous,current=new))
   if uid in self.game.story['retired'] and new not in self.game.story['retired']:self.game.story['retired'].append(new)
   self.revive=[]
 def protected(self):
  # No recruit waiting, and losing this idle slot eliminates the last dispatch.
  if self.s['coach'] or self.game.party:return set()
  offers=list(self.game.g.db['offers'])+[reward(P[k]['rule']) for k in self.special]
  ready=[u for u in self.s['roster'] if any(self.game.permit(u,v) for v in offers)]
  return set(ready) if len(ready)==1 else set()
 def closes_path(self,q,protected):
  return q['hero'] in protected and (q['op']=='dismiss' or bool(q.get('activity')))
 def choices(self):
  quotes=super().choices();protected=self.protected()
  return {k:v for k,v in quotes.items() if not self.closes_path(v,protected)}
 def transact(self,q):
  need(not self.closes_path(q,self.protected()),'no dispatch or recruit')
  super().transact(q)
 def advance(self,m,receipt):
  g=self.game.g;s=self.s;party=receipt['party'];success=receipt['result']=='completed'
  self.project()
  for u in receipt['dead']:self.graves[u]=self.game.raid
  if success:s['done']+=1
  if success and (not m.get('plot') or P[m['plot']]['rule']['completion_dungeon_xp']):
   z=m['region'];self.regions[z]=self.regions.get(z,0)+self.cfg['xp'][m['length']]
   s['highest']=max(map(self.level,self.regions))
  if not receipt['advance']:self.refresh();return
  g.week();s['week']+=1;active=self.event_draw(m,success);s['week']-=1
  rest=sum(BUFFS[x['string_data']]['amount'] for x in self.event_rows('idle_buff'))
  for u,h in s['roster'].items():
   if not h['alive'] or u in party or not self.idle(u):continue
   h['stress']=max(0,h['stress']-money(self.cfg['rest'],1+rest))
   for n in self.event_values('idle_resolve_level',h['role']):
    h['level']=min(6,h['level']+int(n));h['xp']=max(h['xp'],self.cfg['levels'][h['level']])
  # Idle rest was applied with event modifiers above. Population owns bed and absence clocks.
  original=self.cfg
  try:
   self.cfg=dict(original,rest=0)
   self.settle_week(party,[s['roster'][u]['level'] for u in receipt['dead']],active)
  finally:self.cfg=original
  for u,h in s['roster'].items():
   if h['alive'] and h['stress']==0 and h['affliction']:h.update(affliction='',trait='')
  self.sync('week');self.board()
  self.pending=next(iter(active),'')
  self.revive=[]
  for x in self.event_rows('dead_recruit'):self.revive=self.sample('revive',sorted(self.graves),int(x['number_data']))
  self.after_events()
 def refresh_coach(self,first=False,dead=()):
  super().refresh_coach(first or self.s['week']==1,dead)
 def quota(self):
  index={'visit':max(0,self.s['week']-1),'region':self.s['highest']}[START['board']['quota_basis']]
  return COUNTS[min(index,len(COUNTS)-1)]
 def draw_board(self):
  s=self.s;zones=[r['id'] for r in GEN['dungeon']['generated_dungeons'] if s['done']>=r['required_number_of_quests_finished']]
  levels=[h['level']for h in s['roster'].values() if h['alive']]
  candidates=[v for v in OFFERS.values() if v['source']=='campaign/quest/quest.generation.json' and v['district'] in zones and v['region_level']==self.level(v['district']) and v['weight']>0]
  diffs=GEN['difficulty']['generated_resolve_level_difficulties']
  quota=self.quota()
  result=[];counts=Counter()
  plan=[];policy=START['board']
  while len(plan)<quota:
   available=[z for z in zones if counts[z]<GEN['dungeon']['generated_quests_max_threshold'] and any(v['district']==z for v in candidates)]
   if not available:break
   fresh=[z for z in available if not counts[z]]
   z=self.pick('zone',fresh if fresh and policy['one_per_zone'] else available)
   counts[z]+=1
   bands=[]
   if levels:
    level=self.pick('board_hero',levels)
    bands=[row['difficulty']for row in diffs if level in row['resolve_levels']]
   plan.append([z,self.pick('rank',bands) if bands else diffs[0]['difficulty']])
  if plan and policy['starter_slot'] and all(d!=diffs[0]['difficulty']for _,d in plan):
   plan[self.pick('guarantee',list(range(len(plan))))][1]=diffs[0]['difficulty']
  for z,d in plan:
   opt=self.pick('template',[v for v in candidates if v['district']==z],lambda v:v['weight'])
   n=opt['length']
   layout=next(v for v in MENU.values() if (v['region'],v['kind'],v['length'],v['difficulty'])==(z,opt['type'],n,d))
   rw=GEN['rewards'];typ=self.pick('heirloom',next(x['types'] for x in rw['heirloom_type_map'] if x['dungeon']==z))
   amount=next(x['amounts'][d][n] for x in rw['heirloom_amount_table'] if x['type']==typ)
   rarity=self.pick('rarity_reward',rw['trinket_chance_table'],lambda v:v['chances'][d][n])['rarity']
   pool=[k for k,j in sorted(BASE_ITEMS.items()) if self.game.g.items[j]['rarity']==rarity and self.game.g.candidate(j)]
   prize=self.pick('prize',pool) if pool else None
   result.append(dict(layout,offer=opt['ref'],board=s['week'],heirlooms={typ:amount},prize=prize,rarity=rarity,
    xp=rw['resolve_xp_table'][d][n],wallet={'gold':next(x['amount'] for x in rw['item_table'][d][n] if x['type']=='gold')}))
  self.game.g.db['offers']=result;self.refresh()
 def board(self):
  pending=[i for i in START['sequence'] if i not in self.game.story['done']]
  if pending:self.special=pending[:1];self.game.g.db['offers']=[]
  else:
   self.draw_board()
   rows=self.game.g.db['offers']
   counts=Counter(x['region']for x in rows)
   need(len(rows)<=self.quota() and all(n<=GEN['dungeon']['generated_quests_max_threshold']for n in counts.values()),'board quota')
   self.s['board_stamp']=key([self.s['week'],self.s['done'],self.regions,rows])
   self.events.append(dict(event='board',week=self.s['week'],zones=dict(counts),ranks=dict(Counter(str(x['difficulty'])for x in rows)),stamp=self.s['board_stamp']))
 def refresh(self):
  if set(START['sequence'])<=set(self.game.story['done']):super().refresh()
  else:self.board()

START=read(HERE70/'package.json')
SC.update(START['extraScenes'])
ROAD=START['sequence'][0]
P[ROAD]=START['road']
def fresh(c,mode):
 g=estate55.estate(c,official=dict(mode=mode,enabled=[]),wallet=START['wallet'])
 g.db.update(week=0,offers=[],origin=dict(raid=0,source=sha(HERE70/'package.json')))
 for i,v in START['roster']['heroes'].items():
  u='roster/'+i;skills=v['skills'];k=skills['selected_combat_skills'];camp=list(skills['selected_camping_skills'])
  g.enroll(u,'dd1/base/'+v['heroClass'],0,initial=k,worn=list(k))
  g.db.setdefault('camp',{})[u]=dict(known=camp,worn=camp)
  h=g.holder(u);h.update(xp=v['resolveXp'],name_id=v['actor']['name_id'],away=False)
  for k,q in v['quirks'].items():g.attach(h,k,'roster',u)['locked']=q['is_locked']
  h['base'].update(hp=v['actor']['current_hp']*10000,stress=v['stress']);g._sync(u)
 return g.save()
