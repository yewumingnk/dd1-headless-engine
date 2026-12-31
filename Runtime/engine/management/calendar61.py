from town61 import *

class Calendar(Hamlet):
 def level(self,z):
  return sum(n<=self.regions.get(z,0) for n in self.cfg['region'])-1
 def board(self):
  s=self.s;zones=[z for z,n in DOMAIN['board'].items() if s['done']>=n]
  levels=[h['level'] for h in s['roster'].values() if h['alive']]
  self.special=[x['id'] for x in PLOTS if x['quest']['dungeon'] in zones and not x.get('is_generated_by_event') and not x.get('trinket_retention_count') and x['quest']['type']=='kill_boss' and self.level(x['quest']['dungeon'])>=x['dungeon_level']]
  lost=[self.game.g.items[z['key']]['rarity'] for z in self.game.g.eq['records'].values() if z['place']=='lost']
  rarities=['very_common','common','uncommon','rare','very_rare','ancestral']
  for x in PLOTS:
   if x.get('trinket_retention_count') and sum(y in rarities[rarities.index(x['trinket_retention_minimum_rarity']):] for y in lost)>=x['trinket_retention_count']:
    self.special.append(x['id'])
  candidates=[v for v in OFFERS.values() if v['source']=='campaign/quest/quest.generation.json' and v['district'] in zones and v['region_level']==self.level(v['district']) and v['weight']>0]
  diffs=GEN['difficulty']['generated_resolve_level_difficulties']
  quota=COUNTS[min(s['highest'],len(COUNTS)-1)]
  result=[];counts=Counter()
  while len(result)<quota:
   available=[z for z in zones if counts[z]<GEN['dungeon']['generated_quests_max_threshold'] and any(v['district']==z for v in candidates)]
   if not available:break
   z=next((z for z in available if not counts[z]),None) or self.pick('zone',available)
   counts[z]+=1
   d=1 if not result else self.pick('rank',diffs,lambda r:sum(i in r['resolve_levels'] for i in levels) or int(r['difficulty']==1))['difficulty']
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
  self.game.g.db['offers']=result
 def eligible(self,k):
  e=EVENTS[k];s=self.s;r=e['req'];w=s['week']
  if w<int(e['week']) or len(self.graves)<r['dead_heroes']:return False
  if k in self.last and (e['unique']=='true' or w-self.last[k]<=int(e['cooldown'])):return False
  if any(x['tree_id']+'@'+x['requirement_code'] not in s['upgrades'] for x in r['upgrades_purchased']):return False
  if any(sum(h['alive'] and h['level']>=x['level'] for h in s['roster'].values())<x['count'] for x in r['hero_level_counts']):return False
  return sum(x['place']=='stock' for x in self.game.g.eq['records'].values())>=r['trinket_storage_count']
 def event_draw(self,mission,success):
  forced=next((x['event_id'] for x in SETTINGS['quest_type_event_guarantees'] if success and (x['dungeon_type'],x['quest_type'])==(mission['region'],mission['kind'])),None)
  pool={k:int(x['weight'])+self.age.get(k,0)*int(x['increment']) for k,x in EVENTS.items() if self.eligible(k)}
  rates=next(x['event_chance_per_town_visits'] for x in SETTINGS['settings'] if x['id']=='normal')
  chosen=forced
  if not chosen and sum(pool.values()) and self.random('chance')<rates[min(len(rates)-1,self.dry)]:
   chosen=self.pick('event',list(pool),pool.get)
  for k in pool:self.age[k]=self.age.get(k,0)+1
  self.events.append(dict(event='draw',week=self.s['week'],pool=pool,forced=forced,chosen=chosen))
  self.dry=0 if chosen else self.dry+1
  if chosen:
   self.age[chosen]=0;self.last[chosen]=self.s['week'];self.s['town_events'].append(chosen)
  return [chosen] if chosen else []
 def advance(self,m,receipt):
  g=self.game.g;s=self.s;party=receipt['party'];success=receipt['result']=='completed'
  self.project()
  for u in receipt['dead']:self.graves[u]=self.game.raid
  if success:
   s['done']+=1;z=m['region'];self.regions[z]=self.regions.get(z,0)+self.cfg['xp'][m['length']]
   s['highest']=max(map(self.level,self.regions))
  if not receipt['advance']:return
  g.week();s['week']+=1;active=self.event_draw(m,success);s['week']-=1
  rest=sum(BUFFS[x['string_data']]['amount'] for x in self.event_rows('idle_buff'))
  for u,h in s['roster'].items():
   if not h['alive'] or u in party or not self.idle(u):continue
   h['stress']=max(0,h['stress']-money(self.cfg['rest'],rest))
   for n in self.event_values('idle_resolve_level',h['role']):
    h['level']=min(6,h['level']+int(n));h['xp']=max(h['xp'],self.cfg['levels'][h['level']])
  self.settle_week(party,[s['roster'][u]['level'] for u in receipt['dead']],active)
  self.sync('week');self.board()
  self.pending=next(iter(active),'')
  self.revive=[]
  for x in self.event_rows('dead_recruit'):self.revive=self.sample('revive',sorted(self.graves),int(x['number_data']))
  for x in self.event_rows('plot_quest'):self.special.append(x['string_data'])
  if self.pending=='trinket_retention_add_from_storage':self.special.append(self.pending)
  need(g.db['week']==s['week'],'calendar drift')
 def acknowledge(self,uid=None):
  if uid:
   # Preserve the frozen death receipt and bound gear. A new life has its own UID.
   prior=self.s['roster'][uid];new=self.uid('roster')
   actor=deepcopy(prior)
   actor.update(alive=True,away=0,locked_activity='',buffs=[],stress=0,trait='',affliction='',trinkets=[])
   self.s['roster'][new]=actor
   self.sync('revive',dict(previous=uid,hero=new))
   self.game.ring[new]['previous_life']=uid
   del self.graves[uid]
   self.events.append(dict(event='revived',previous=uid,hero=new))
  self.pending=''
