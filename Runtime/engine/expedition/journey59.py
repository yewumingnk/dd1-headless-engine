"""Field hooks run only through the session's existing clock and estate writer."""
from cargo import *
class Journey:
 def stage_of(self,u):
  return next((k for k in self.ring[u]['items']if 'vampire'in OFFICIAL['conditions'].get(k,{}).get('tags',[])),None)
 def update_condition(self,u,k,reason):
  old=self.stage_of(u)
  if old:self.remove_mark(u,old)
  if k:
   self.g.attach(self.ring[u],k,reason,self.raid)
   self.native(u,'ill',ref=k)
  self.record('stage',u,old,k,reason)
 def evolve(self,n,reason):
  for u in self.live():
   k=self.stage_of(u)
   if not k:continue
   d=OFFICIAL['conditions'][k];item=self.ring[u]['items'][k]
   if 'span'not in item:
    item['span']=d['evolution_duration_min']+int(self.roll('duration/'+k)*(1+d['evolution_duration_max']-d['evolution_duration_min']))
   item['count']+=n
   if item['count']<item['span']+self.mod(u,'vampire_evolution_duration')//10000:continue
   if d.get('evolution_causes_death'):
    if not self.mod(u,'quirk_evolution_death_immune'):self.native(u,'fatal')
    else:self.record('immune',u,k)
   else:self.update_condition(u,d['evolution_class_id'],reason)
 def special_item(self,u,k,use):
  stage=self.stage_of(u)
  if not stage:return False
  if self.cfg['fx'][use].get('remove_vampire'):
   self.update_condition(u,None,k);return True
  for field in ('use_item_changes','use_item_dungeon_effects'):
   for row in OFFICIAL['conditions'][stage].get(field,[]):
    if row['item_type']+'/'+row['item_id']==k:
     if field=='use_item_changes':self.update_condition(u,row['change_quirk_class_id'],k)
     else:self.fx(u,row['effect'])
     return True
  return False
 def nightmare(self):
  story=self.g.db.setdefault('flashback',dict(done=[],attempts={}))
  for r in OFFICIAL['nightmares']:
   if r['start_type']!='camp_finish' or r['prerequisite']and r['prerequisite']not in story['done']:continue
   if story['done'].count(r['id'])>=r['campaign_complete_limit'] or story['attempts'].get(self.raid,0)>=r['raid_limit']:continue
   for u in self.live():
    h=self.unit(u)
    if self.role(u)not in r['required_hero_class_ids'] or (h.get('virtue')and not r['required_heroes_can_be_virtued']):continue
    if h['hp']<round(h['max_hp']*r['required_heroes_starting_min_health_percent']):continue
    hit=self.roll('nightmare')<r['chance']
    self.record('nightmare',r['id'],u,hit)
    if hit:
     story['attempts'][self.raid]=story['attempts'].get(self.raid,0)+1
     story.setdefault('pending',[]).append(dict(hero=u,trip=self.raid,ref=r['id'],requires='flashback battle'))
     self.requirements.append(['flashback',r['id']])
    return
 def supply_checks(self):
  if self.unit(self.party[0]).get('bag_spent'):self.native(self.live()[0],'bag_clear')
  for i in self.shelf.values():
   r=self.row(i)
   if OFFICIAL['items'].get(r['key'].split('/')[-1],{}).get('round_end_additional_effects'):
    self.native(self.live()[0],'bag_item',r.get('spent',0),ref=r['key'],src=i)
  need_stock={m['subject'] for u in self.live()for i,r,d in self.g.owned(u)for m in d.get('modifiers',[])if m.get('gear_rule')=='has_item_id'}
  seen=getattr(self,'last_supply',{})
  for u in self.live():
   for name in sorted(need_stock|set(seen)):
    current=any(self.row(i)['key'].split('/')[-1]==name for i in self.shelf.values())
    if current!=seen.get(name,False):self.native(u,'stock',int(current),ref=name)
  self.last_supply={name:True for name in need_stock if any(self.row(i)['key'].split('/')[-1]==name for i in self.shelf.values())}
 def post_combat(self,won):
  for i,n in self.unit(self.party[0]).get('bag_spent',{}).items():
   r=self.row(i)
   if n!=r.get('spent',0):
    wallet(self.g,'bag_trigger',iid=i,prior=r.get('spent',0),spent=n)
    r['spent']=n
   d=OFFICIAL['items'][r['key'].split('/')[-1]]
   if i in self.shelf.values()and n>=d['trigger_limit'] and d.get('destroy_on_triggers_exhausted'):
    self.shelf.pop(next(j for j,v in self.shelf.items()if v==i));self.movement(i,'discarded','exhausted')
    wallet(self.g,'exhaust',iid=i)
  for u in self.party:
   for z in self.unit(u).get('trinkets',[]):
    i=z['uid'];r=self.row(i);d=OFFICIAL['items'].get(z['def'])
    if not d:continue
    prior=r.get('spent')
    if 'spent'in z and prior is not None and prior!=z['spent']:
     r['spent']=z['spent']
     self.ring[u]['base'].update(self.g.loadout(u))
     wallet(self.g,'wear_trigger',iid=i,prior=prior,spent=r['spent'])
    if not self.unit(u)['alive']:continue
    for name in d.get('battle_finished_successfully_additional_effects',[])if won else ():
     a=OFFICIAL['fx'][name]
     if 'gain_trinket'in a:self.place_drop(self.gear_key(a['gain_trinket'][0]),1,i)
     if 'trigger_limit_minimum_increase'in a:
      lo=int(a['trigger_limit_minimum_increase'][0]);hi=int(a['trigger_limit_maximum_increase'][0])
      before=r['spent']
      r['spent']=max(0,before-lo-int(self.roll(name)*(hi-lo+1)));self.native(u,'charge',r['spent'],src=i)
      if before!=r['spent']:
       self.ring[u]['base'].update(self.g.loadout(u))
       wallet(self.g,'recharge',iid=i,prior=before,spent=r['spent'])
    if 'trigger_limit'in d and r['spent']>=d['trigger_limit'] and (d.get('destroy_on_triggers_exhausted')or d.get('transform_on_trigger_limit_exhausted')):
     self.native(u,'off',r['slot'],src=i,ref=r['key'])
     if d.get('destroy_on_triggers_exhausted'):r.update(place='discarded',owner='',slot=None)
     else:
      old=r['key']
      r.update(key=self.gear_key(d['transform_on_trigger_limit_exhausted']),spent=0)
      wallet(self.g,'transform',iid=i,prior=old,item=r['key'])
      if any(t['key']==r['key']and j!=i for j,t,z in self.g.owned(u)):
       r.update(place='stock',slot=None,owner='')
      else:self.native(u,'wear',r['slot'],src=i,ref=r['key'])
     self.ring[u]['base'].update(self.g.loadout(u))
     wallet(self.g,'exhaust',iid=i)
 def finish_gear(self,worn):
  for u,entries in worn.items():
   live=self.ring[u]['alive']
   for i,d in entries:
    r=self.row(i);after=None
    if not live:
     after=d.get('transform_on_wearer_killed')
     for name in d.get('was_killed_additional_effects',[]):
      if 'destroy_trinket'in OFFICIAL['fx'][name]:r.update(place='discarded',owner='',slot=None)
    elif self.result=='completed':
     if 'transform_on_quest_complete'in d and self.roll('change')<d.get('transform_on_quest_complete_chance',1):after=d['transform_on_quest_complete']
     if 'uses'in r and not any(a.get('blocks_other_slot_quest_uses_expend') for j,a in entries if j!=i):
      r['uses']-=1
      if not r['uses']:r.update(place='discarded',owner='',slot=None)
     for name in d.get('on_quest_complete_additional_effects',[]):
      a=OFFICIAL['fx'][name]
      if 'gain_random_quirk_negative'in a or 'gain_random_quirk_positive_percentage'in a:
       slot='positive' if self.roll(name)*100<float(a.get('gain_random_quirk_positive_percentage',[0])[0])else 'negative'
       pool=[k for k,q in self.g.defs.items()if q['weight']and q['slot']==slot and k not in self.ring[u]['items']and self.g.allowed(self.ring[u],k) and not set(q['conflicts'])&set(self.ring[u]['items'])]
       if pool and len(self.g.group(self.ring[u],slot))<self.g.rules['caps'][slot]:self.g.attach(self.ring[u],self.pick(pool,name),i,self.raid)
      elif 'gain_random_trinket'in a:
       self.drop_table(a['gain_random_trinket'][0])
       for prize in self.tray:
        gift=self.row(prize);need(gift['key']in self.g.items,'non-trinket reward');gift['place']='stock'
       self.tray.clear()
      elif 'buff_ids'in a:r.setdefault('earned',[]).extend(a['buff_ids'])
      else:self.g.db.setdefault('pending_rewards',[]).append(dict(event=name,owner=u,origin=i,trip=self.raid))
    if after:
     old=r['key'];r['key']=self.gear_key(after)
     wallet(self.g,'transform',iid=i,prior=old,item=r['key'])
     if live and any(j!=i and rec['key']==r['key']for j,rec,z in self.g.owned(u)):r.update(place='stock',owner='',slot=None)
    if after or 'uses'in r or d.get('was_killed_additional_effects'):wallet(self.g,'gear_progress',iid=i,item=r['key'],remaining=r.get('uses'))
