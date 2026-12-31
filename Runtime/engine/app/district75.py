from routes75 import policy
from copy import deepcopy
def eligible(game,sites,k):
 if k not in sites or k in game.story.get('districts',[]):return False
 if not game.story.get('districts_open'):return False
 return all(game.g.eq['wallet'].get(t,0)>=n for t,n in sites[k]['cost'].items())
def tagged(game,u,v,book):
 tags=v.get('hero_type_tags',[])
 return not tags or bool(set(tags)&set(next(x['tags']for x in book['units']if x['id']==game.role(u))))
def setup(game):
 # Campaign-local item table, do not replace the shared definitions.
 for v in game.district_effects():
  if 'darkness'in v:game.rules['darkness']=deepcopy(v['darkness'])
  if 'extra_stack_limit_id'in v:
   stack=game.g.db.setdefault('stack_bonuses',[])
   if v['extra_stack_limit_id']not in stack:stack.append(v['extra_stack_limit_id'])
  if v['type']=='DistrictReplacementInventoryEffectBuffData':
   k=v['item_type']+'/'+v['item_id'];effect=v['effect']
   game.cfg['fx'][effect]=policy['fx'][effect]
   for name in policy['fx'][effect]['buff_ids'].split():game.cfg['buffs'][name]=[policy['buffs'][name]]
   game.goods[k]=dict(game.goods[k],use=effect)
def charge(game,v,u):
 r=game.cfg['buffs'][v][0];gate=r['rule_type'];stat=r['stat_sub_type']
 if stat=='eat':return
 if gate=='riposte'and stat=='attack_rating':
  game.native(u,'buff',round(r['amount']*10000),stat='precision',gate=9,turns=1,src=v,ref='quest_end')
 elif gate=='skill' and stat in ('damage_low','damage_high'):
  if stat=='damage_low':game.native(u,'buff',round(r['amount']*10000),stat='damage',gate=10,turns=1,src=v,ref=r['rule_data']['string'])
 else:
  if r['stat_type']!='scouting_chance':game.buff(u,v,quest=True)
def bonus(game,stat):
 return sum(round(r['amount']*10000) for v in game.district_effects()for k in v.get('buff_list',[]) for r in game.cfg['buffs'][k][:1]if r['stat_sub_type']==stat)
def reward(t,v,wallet):
 g=t.game;table=v['loot_table_code']
 if v.get('cc_loot_table_code') and any(x['rarity']=='crimson_court' for x in g.cfg['gear']):table=v['cc_loot_table_code']
 pool=[z for z in g.cfg['loot']if z['id']==table]
 for _ in range(v['roll_count']):
  row=t.pick('district_loot',pool,lambda z:z['weight']);data=row['data']
  if row['type']=='item' and data['type']=='heirloom':
   wallet(g.g,'district_loot',currency={data['id']:int(data['amount'])},source=table)
   t.events.append(dict(event='district_loot',source=table,gain=data))
  elif row['type']=='trinket':
   options=[g.gear_key(x['id']) for x in g.cfg['gear']if x['rarity']==data['rarity'] and g.gear_key(x['id']) in g.g.items and g.g.candidate(g.gear_key(x['id']))]
   if not options:
    t.events.append(dict(event='unavailable_rarity',source=table,data=data));continue
   k=t.pick('district_item',options);iid=g.g._spawn(k)
   wallet(g.g,'district_loot',source=table,iid=iid)
   t.events.append(dict(event='district_loot',source=table,item=k,iid=iid))
  else:raise ValueError('unhandled district reward '+table)
def weekly(t,sites,wallet):
 game=t.game
 for k in game.story.get('districts',[]):
  for v in sites[k]['effects']:
   if v['type']=='DistrictRandomLootBuffData':reward(t,v,wallet)
   if v['type']=='DistrictRosterStressReliefBuffData':
    for u,h in game.ring.items():
     if not h['alive'] or h.get('dismissed'):continue
     before=h['base']['stress'];h['base']['stress']=max(0,before-v['stress_relief'])
     if before and not h['base']['stress'] and game.cfg['traits'].get(h['base']['trait'],{}).get('overstress_type')=='affliction':h['base']['trait']=''
     if before:t.events.append(dict(event='district_relief',hero=u,before=before,after=h['base']['stress']))

