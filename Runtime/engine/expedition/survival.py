from cargo import *
from math import ceil

def bp(x):return round(float(x)*10000)
def pct(x):return round(float(str(x).rstrip('%'))*100)
def configure(delta,DATA=DATA):
 if not delta:return DATA
 cfg=deepcopy(DATA)
 for k,v in delta.items():
  if isinstance(cfg.get(k),dict):cfg[k].update(v)
  elif isinstance(cfg.get(k),list):cfg[k].extend(v)
  else:cfg[k]=v
 return cfg
from journey59 import Journey
class Survival(Journey):
 def init_field(self):
  self.cfg=configure(self.base.get('extension57'),self.g.field_rules)
  for d in BOOK['units']:
   if d['id']in self.cfg['generation']:self.cfg['extra'].setdefault(d['id'],{})['religious']='religious'in d['tags']
  self.cfg['quirks'].update({k:v for k,v in OFFICIAL['conditions'].items() if k in self.g.defs})
  self.cfg['traits'].update({k:v for k,v in OFFICIAL['traits'].items() if enabled(v['file'],self.cfg['active'])})
  self.rules=self.cfg['rules'].copy()
  self.context=self.cfg['plots'][self.base['field_context']] if 'field_context'in self.base else {}
  quest=self.context.get('quest',{})
  self.rules.update(self.cfg['profiles'][quest.get('raid_rules_override',self.base.get('raid_profile','default'))])
  self.lighting=self.cfg['lights'][quest.get('torch_setting',self.base.get('torch_profile','default'))]
  self.catalog()
  self.queue=[];self.track=[];self.requirements=[];self.scouted=set();self.night=None;self.camp=None;self.boosts=[];self.full={};self.browse=False
  self.school={v['id']:v for v in self.cfg['camp']}
  self.seats=self.rules['max_number_of_camping_skills']
  for u in self.ring:
   lib=[k for k,v in self.school.items()if self.camp_enabled(u,v)]
   z=self.campbook.setdefault(u,dict(known=lib[:self.seats],worn=lib[:self.seats]))
   need(set(z['known'])<=set(lib) and set(z['worn'])<=set(z['known']) and len(set(z['worn']))==len(z['worn'])<=self.seats,'camp conflict')
 def camp_enabled(self,u,v):
  role=v['hero_classes']
  dlc={a['id'] for m in LAYER_DATA['modules'].values() for a in m.get('heroes',[])}
  k=self.role(u);return k in role and (k not in dlc or k in self.cfg['generation'])
 def role(self,u):return self.g.role(u)['id'].split('/')[-1]
 def live(self):return [h['uid']for h in self.team()if h['alive']]
 def unit(self,u):return self.frame['state']['units'][self.party.index(u)]
 def light(self):return self.frame['state']['light']['value_bp']
 def band(self):
  return next(v['value']for v in self.rules['darkness']['range_table']if pct(v['range']['lower'])<self.light()<=pct(v['range']['upper']))
 def record(self,*z):
  self.track.append([len(self.tape),*z])
  if z[0] in ('requires disease system','requires wave','inactive rarity','missing table','requires summon'):
   self.requirements.append([len(self.tape),*z])
 def roll(self,tag):
  n=self.counter;self.counter+=1;v=stream(self.draw,'field/'+str(n)).random();self.record('rng',n,tag,v);return v
 def pick(self,seq,tag,weight=lambda _:1):
  rows=[(v,float(weight(v)))for v in seq if float(weight(v))>0]
  need(bool(rows),'no weight '+tag);n=self.roll(tag)*sum(w for _,w in rows)
  for v,w in rows:
   n-=w
   if n<0:return v
  return rows[-1][0]
 def native(self,u,op,value=0,ref='',src='',stat='',turns=0,gate=0,combat=False):
  a=self.unit(u)
  if not a['alive']:self.record('dead',u,op);return
  self.clock('travel',uid=u,instance=a['id'],op=op,code=round(value),key=ref,src=src,stat=stat,turns=turns,gate=gate,combat=int(combat),march_seed=int(self.roll(op)*(1<<31)))
  b=self.unit(u)
  self.record('field',u,op,value,ref,src,stat,turns,gate,[a['hp'],a['stress']],[b['hp'],b['stress'],b['alive']],self.light(),[e['type']for e in self.frame['events']])
 def torch(self,delta):
  if self.live() and delta:self.native(self.party[self.frame['state']['actor']-1]if self.phase=='combat'else self.live()[0],'light',delta)
 def reaction(self,u,action):
  if not self.unit(u)['alive']:return False
  d=self.cfg['traits'].get(self.unit(u).get('trait'))or OFFICIAL['behavior'].get(self.stage_of(u),{})
  for r in d.get('reaction_act_outs',[]):
   if r['id']==action and r['chance']and self.roll(action)<r['chance']:
    self.record('reaction',u,action)
    return True
  return False
 def comment(self,h,action):
  for u in self.live():
   if h!=u and self.unit(h)['alive'] and self.reaction(u,action):
    for r in (self.cfg['traits'].get(self.unit(u).get('trait'))or OFFICIAL['behavior'].get(self.stage_of(u),{})).get('reaction_act_outs',[]):
     if r['id']==action and r['data']['effect']:self.fx(h,r['data']['effect'])
 def mod(self,u,stat,camp=False):
  q=self.g.field(u,stat,0,light=self.light(),phase='camp' if camp else 'road')
  v=q['modifier_bp'];steps=q['steps']
  own=[OFFICIAL['items'][r['key'].split('/')[-1]] for _,r,_ in self.g.owned(u) if r['key'].startswith('dd1/dlc/trinket/')]
  for d in own:
   for a in d.get('other',[]):
    if a['gear_rule']=='is_vampire'and a['stat']==stat and bool(self.stage_of(u))!=a['inverse']:v+=a['amount']
  if camp:
   for _,_,item in self.g.owned(u):
    for m in item.get('modifiers',[]):
     if m.get('gear_rule')=='in_camp'and {'healing':'hp_heal_percent','stress_healing':'stress_heal_percent'}.get(m['stat'])==stat:
      if not m.get('pair')or sum(d.get('set_id')==m['pair']for d in own)>=2:v+=m['amount']
  for k in self.ring[u]['items']:
   for i in self.g.defs[k]['buffs']:
    rows=self.cfg['buffs'].get(i,[])
    if not rows:continue
    r=rows[0]
    if r['stat_type']!=stat:continue
    p=r['rule_data'];ok={'always':True,'in_camp':camp,'stress_above':self.unit(u)['stress']>p['float'],'in_dungeon':p['string']==self.offer['region']}.get(r['rule_type'],False)
    if ok!=r['is_false_rule']:v+=bp(r['amount'])
  return v+sum(a['amount']for a in self.boosts if a['stat']==stat and a['unit']==u)
 def team_mod(self,stat):return sum(self.mod(u,stat)for u in self.live())
 def sync_disease(self):
  updates=self.g.db['trip']['infections']
  for e in updates:
   h=self.ring[self.party[e['target']-1]]
   if 'replaced'in e:del h['items'][e['replaced']]
   self.g.attach(h,e['disease'],'battle',str([self.raid,len(self.log),e['n'],e['source']]))
  updates.clear()
 def remove_mark(self,u,k):
  self.native(u,'cure' if self.g.defs[k]['slot']=='disease'else 'forget',ref=k)
  del self.ring[u]['items'][k]
 def mark(self,u,kind,token):
  defs=self.g.defs;h=self.ring[u];held=h['items']
  slot='disease'if kind=='Disease'else token if token in ('negative','positive')else defs.get(token,{}).get('slot')
  pool=[k for k in sorted(defs)if self.g.allowed(h,k) and defs[k]['slot']==slot and k not in held and not any(j in defs[k]['conflicts']or k in defs[j]['conflicts']for j in held)]
  existing=[k for k in held if defs[k]['slot']==slot];free=[k for k in existing if not held[k]['locked']]
  if kind=='Purge':
   if free:self.remove_mark(u,self.pick(free,'purge'))
   else:self.record('no purge',u)
   return
  if slot=='disease' and self.roll('disease check')<self.unit(u)['disease_resist_field']/10000:self.record('resisted',u);return
  if token in ('negative','positive','random'):
   pool=[k for k in pool if defs[k]['weight']]
   if pool:token=self.pick(pool,'mark',lambda k:defs[k]['weight'])
  if token not in pool:self.record('ineligible',u,token);return
  if slot=='disease' and self.stage_of(u):
   self.record('protected',u);return
  if slot=='disease' and OFFICIAL['conditions'].get(token,{}).get('slot_size',1)>1:
   if any(not defs[j]['replace']or held[j]['locked']for j in existing):self.record('protected',u);return
   for j in existing:self.remove_mark(u,j)
  elif len(existing)>=self.g.rules['caps'][slot]:
   repl=[k for k in free if defs[k]['replace']]
   if not repl:self.record('protected',u);return
   self.remove_mark(u,self.pick(repl,'replace'))
  self.g.attach(h,token,'curio',self.raid+'/'+self.road.pos)
  self.native(u,'ill'if slot=='disease'else 'quirk',ref=token)
 def buff(self,u,i,amount=None,turns=0,src='',quest=False):
  r=self.cfg['buffs'][i][0];t=r['stat_type'];k=r['stat_sub_type'];v=r['amount']if amount is None else amount
  n=turns or r.get('duration',1)
  if t in ('party_surprise_chance','monsters_surprise_chance','scouting_chance'):
   self.boosts.append(dict(unit=u,stat=t,turns=n,amount=bp(v),source=i));return
  if k=='damage_high':return
  if r['rule_type']=='actorStatus' and r['rule_data']['string']=='tagged' and k=='damage_low':
   self.native(u,'buff',bp(v),stat='damage_marked',turns=n,src=i,ref='quest_end' if quest else '');return
  if r.get('attack_additional_effect_ids'):
   for name in r['attack_additional_effect_ids']:
    a=self.cfg['fx'][name]
    self.native(u,'buff',int(a['dotBurn']),stat='burn_hit',turns=n,combat=True,src=name,ref=str(a.get('duration',3)))
   return
  stat={'max_hp':'max_hp','damage_low':'damage','defense_rating':'dodge','speed_rating':'speed','attack_rating':'precision','crit_chance':'crit','protection_rating':'protection'}.get(k)
  if t=='resistance':stat=('blight'if k=='poison'else k)+'_resist'
  elif not stat:stat={'tag_blocked':'untaggable','ignore_protection':'pierce','resolve_check_percent':'resolve_bonus','damage_received_percent':'damage_received','hp_heal_percent':'healing','stress_heal_percent':'stress_healing','poison_chance':'poison_chance','bleed_chance':'bleed_chance','debuff_chance':'debuff_chance','hp_heal_received_percent':'healing_received','stress_dmg_received_percent':'stress_received'}[t]
  gate={'firstroundonly':6,'has_buff':7,'always':0,'meleeonly':1,'rangedonly':2,'monsterSize':3,'in_rank':5 if r['is_false_rule']else 4}[r['rule_type']]
  self.native(u,'buff',v if stat=='speed'else bp(v),ref='quest_end' if quest or r.get('duration_type')=='quest_end' else '',src=src or i,stat=stat,turns=n,gate=gate,combat=r.get('duration_type')=='combat_end')
 def fx(self,u,name,single=False):
  r=self.cfg['fx'][name];turns=int(r.get('duration',1))
  if not single and r.get('target')=='performer_group':
   for h in self.live():self.fx(h,name,True)
   return
  self.record('effect',u,name)
  if r.get('skips_endless_wave_curio')=='true':
   self.queue.append(dict(kind='summon',prop=name,pos=self.road.pos));self.record('requires wave',name);return
  if 'use_item_type'in r:
   k=r['use_item_type']+'/'+r['use_item_id']
   need(k=='supply/firewood','unbound action');self.camp_action('camp',True);return
  if 'heal_percent'in r:self.native(u,'heal_pct',bp(r['heal_percent']))
  if 'health_damage_blocks'in r:self.native(u,'block',int(r['health_damage_blocks']))
  if r.get('refreshes_skill_uses')=='true':self.native(u,'refresh')
  for k,stat in [('dotBleed','bleed'),('dotPoison','blight')]:
   if k in r and self.roll(name)*10000<pct(r['chance'])-self.unit(u)[stat+'_resist_field']:self.native(u,'buff',int(r[k]),stat=stat,src=name,turns=turns)
  for k,stat in [('cure_poison','blight'),('cure_bleed','bleed'),('clearDotStress','horror')]:
   if k in r or ('cure'in r and stat!='horror'):self.native(u,'clean',stat=stat)
  if 'clear_debuff'in r:self.native(u,'purge')
  for k,op,scale in [('heal','heal',1),('healstress','stress',-1),('stress','stress',1),('torch_increase','light',100),('torch_decrease','light',-100)]:
   if k in r:self.native(u,op,int(r[k])*scale)
  for i in r.get('buff_ids','').split():self.buff(u,i,turns=turns if 'duration'in r else 0,src=name)
  for k,stat in [('damage_low_multiply','damage'),('attack_rating_add','precision'),('crit_chance_add','crit'),('speed_rating_add','speed'),('defense_rating_add','dodge'),('protection_rating_add','protection')]:
   if k in r:self.native(u,'buff',int(r[k])if stat=='speed'else (pct(r[k]) if '%' in r[k]else bp(r[k])),stat=stat,turns=turns,src=name,combat='duration'not in r,gate=8 if 'monsterType'in r else 0,ref=r.get('monsterType',''))
 def use_menu(self,combat=False):
  a=[];users=[self.party[self.frame['state']['actor']-1]] if combat else self.live()
  for k in sorted({self.row(i)['key']for i in self.shelf.values()}):
   d=self.goods.get(k,{})
   if k=='supply/torch' and (self.light()<10000 if self.lighting['burn_down_enabled']else self.lighting.get('torch_setting_item_buffs') and not combat):a.append(['torch'])
   for u in users:
    if k=='provision/'and not combat and self.full.get(u,0)<self.rules['max_provisions_before_full']and self.unit(u)['hp']<self.unit(u)['max_hp']:a.append(['eat',u])
    if d.get('use')and (not self.cfg['fx'][d['use']].get('remove_vampire')or self.stage_of(u)) and (not d.get('roles')or self.role(u)in d['roles'])and ('combat'if combat else 'road')in d.get('phases',['combat','road']):a.append(['use',u,k])
  return a
 def use(self,op,v):
  if op=='torch':
   self.spend('supply/torch',1,op)
   if self.lighting['burn_down_enabled']:self.torch(self.cfg.get('torch_bp',2500))
   for rule in self.lighting.get('torch_setting_item_buffs',[]):
    if rule['item_name']=='torch':
     for buff in rule['hero_buff_list']:
      for h in self.live():self.buff(h,buff)
   return
  if op=='dim':self.torch(-2500);return
  u=v[0]
  if self.reaction(u,'block_item'):return
  if op=='eat':
   self.spend('provision/',1,op);self.full[u]=self.full.get(u,0)+1
   self.native(u,'heal_pct',round(bp(self.rules['provision_hp_heal'])*(10000+self.mod(u,'heal_eat'))/10000));return
  k=v[1];d=self.goods[k];self.spend(k,1,op)
  if self.special_item(u,k,d['use']):return
  if d['replace']:self.native(u,'replace',src=d['use'])
  seq=d.get('sequence')
  if seq:
   times=self.uses.setdefault(u,{});n=times.get(k,0);times[k]=n+1
   self.fx(u,seq[min(n,len(seq)-1)])
  else:
   self.fx(u,d['use'])
   if d.get('health_rule'):self.native(u,'hurt_pct',bp(self.rules[d['health_rule']]))
 def portions(self,n,camp=False):
  return ceil(sum(max(0,10000+self.mod(u,'food_consumption_percent',camp))for u in self.live())*n/10000)
 def feed(self,r,camp):
  n=self.portions(r['rations_per'],camp);self.spend('provision/',n,'meal');self.record('meal',r['type'],n)
  for u in self.live():
   if camp and self.reaction(u,'block_camping_meal'):continue
   h=r['healing'];s=r['stress']
   if h<0:self.native(u,'hurt_pct',max(1,min(10000,round(-h*(10000+self.mod(u,'starving_damage_percent',camp))))))
   elif h>0:self.native(u,'heal_pct',max(1,round(h*(10000+self.mod(u,'hp_heal_received_percent',camp)))))
   if s:self.native(u,'stress',s)
  self.full={}

 def study_menu(self):
  a=[]
  for u in self.party:
   z=self.campbook[u]
   for k,d in self.school.items():
    if not self.camp_enabled(u,d):continue
    if k not in z['known']:
     if self.g.eq['wallet'].get('gold',0)>=self.cfg['camp_costs'][k]:a.append(['learn',u,k])
    elif k not in z['worn']:
     for j in range(min(self.seats,len(z['worn'])+1)):a.append(['pack',u,k,j])
   a.extend(['unpack',u,k]for k in z['worn'])
  return a
 def study(self,op,u,k,*j):
  z=self.campbook[u]
  if op=='learn':wallet(self.g,op,-self.cfg['camp_costs'][k],hero=u,skill=k);z['known'].append(k)
  elif op=='pack':z['worn'][j[0]:j[0]+1]=[k]
  else:z['worn'].remove(k)
 def targets(self,u,v,e):
  sel=e['selection']
  for h in self.live():
   if not {'self':u==h,'individual':h==v and h!=u,'party':True,'party_other':u!=h}[sel]:continue
   r=self.unit(h);religion=self.cfg['extra'].get(self.role(h),{}).get('religious',False)
   ok=dict(religious=religion,not_religious=not religion,afflicted=bool(r.get('trait')and not r.get('virtue')),has_deaths_door_recovery_buffs=r.get('recovering'))
   if all(ok[k]for k in e['requirements']):yield h
 def camp_menu(self):
  z=self.camp
  if z['meal']is None:return [['meal',i,self.portions(m['rations_per'],True)]for i,m in enumerate(self.rules['meals_table'])if self.qty('provision/')>=self.portions(m['rations_per'],True)]
  a=[]
  for u in self.live():
   for k in self.campbook[u]['worn']:
    r=self.school[k]
    if int(r['cost'])>z['points'] or z['used'].get(u,{}).get(k,0)>=int(r['use_limit']):continue
    single=[e for e in r['effects']if e['selection']=='individual']
    for v in self.live()if single else [u]:
     if any(list(self.targets(u,v,e))for e in single or r['effects']):a.append(['cast',u,k,v])
  if not a or z['points']<=self.rules['camp_rest_point_threshold'] or len(self.live())<=self.rules['camp_rest_number_of_hero_threshold']:a.append(['rest'])
  return a
 def camp_effect(self,u,h,e):
  t=e['type'];n=e['amount'];k=e['sub_type']
  self.record('camp_effect',u,h,t,k,n)
  if t=='buff':self.buff(h,k,n)
  elif t=='remove_bleeding' or t=='remove_poison':self.native(h,'clean',stat='bleed'if t=='remove_bleeding'else 'blight')
  elif t=='stress_damage_amount':self.native(h,'stress',n)
  elif t=='stress_heal_amount':self.native(h,'stress',-round(n*max(0,10000+self.mod(u,'stress_heal_percent',True)+self.mod(h,'stress_heal_received_percent',True)+self.unit(h)['stress_heal_received_field'])/10000))
  elif t=='health_heal_max_health_percent':
   v=10000+self.mod(u,'hp_heal_percent',True)+self.mod(h,'hp_heal_received_percent',True)+self.unit(h)['healing_received_field']
   if v>0:self.native(h,'heal_pct',round(n*v))
  elif t=='health_damage_max_health_percent':self.native(h,'hurt_pct',bp(n))
  elif t=='remove_deaths_door_recovery_buffs':self.native(h,'recovery')
  elif t=='remove_disease':
   for illness in list(self.ring[h]['items']):
    if self.g.defs[illness]['slot']=='disease' and OFFICIAL['conditions'].get(illness,{}).get('can_remove_with_camping_skill',True):self.remove_mark(h,illness)
  elif t=='refresh_camp_skill_uses':self.camp['used'].pop(h,None)
  elif t=='loot':
   for _ in range(int(n)):self.drop_table(k)
  elif t=='reduce_torch':self.torch(-pct(n));self.camp['penalty']+=pct(n)
  elif t=='reduce_ambush_chance':self.camp['risk']=max(0,self.camp['risk']-n)
  else:raise ValueError(t)
 def camp_action(self,op,*args):
  z=self.camp
  if op=='camp':
   if not args:self.spend('supply/firewood',1,op)
   self.camp=dict(points=self.rules['camp_start_camping_points'],used={},meal=None,risk=self.rules['ambush_camping_base_chance'],penalty=0)
  elif op=='meal':
   m=self.rules['meals_table'][args[0]];z['meal']=m['type'];self.feed(m,True)
  elif op=='cast':
   u,k,v=args;r=self.school[k];z['points']-=int(r['cost']);used=z['used'].setdefault(u,{});used[k]=used.get(k,0)+1
   self.record('cast',u,k,v,z['points']);rolls={}
   if self.reaction(u,'block_camping_skill_performer')or (v!=u and self.reaction(v,'block_camping_skill_target')):return
   for e in r['effects']:
    c=e['chance']
    for h in list(self.targets(u,v,e)):
     if c['amount']!=1:
      code=h,c['code']
      if code not in rolls:rolls[code]=self.roll('camp/'+k)
      x=rolls[code];rolls[code]-=c['amount']
      if not 0<=x<c['amount']:continue
     self.camp_effect(u,h,e)
  elif op=='rest':
   self.nightmare();self.evolve(1,'camp')
   self.camp=None;night=self.roll('ambush')<z['risk'];self.record('rest',z,night)
   self.after_sleep=max(0,pct(self.rules['camp_restore_torch'])-z['penalty'])
   if night:self.ambush('night')
   else:self.torch(self.after_sleep-self.light())
 def repopulate(self,k):
  r=self.road;g=r.g
  if not g['cells'][r.pos][2]or k not in r.seen or k not in g['doors']:return
  prev=r.pos;dest=k;eligible=[]
  while dest in r.seen and not g['cells'][dest][2]:
   if dest not in g['doors']and dest not in g['contents']:eligible.append(dest)
   nxt=[x for x in g['links'][dest] if x!=prev and x not in g['hidden']]
   if len(nxt)!=1:break
   prev,dest=dest,nxt[0]
  if not eligible:return
  for rule in self.rules.get('corridor_return_content',[]):
   d=rule['data'];kind=rule['key'].removeprefix('ac_')
   v=next(z['value']for z in d['base_dark_mod_table']['range_table']if pct(z['range']['lower'])<self.light()<=pct(z['range']['upper']))
   if self.roll('return/'+kind)>=d['base_chance']+v:continue
   p=self.pick(eligible,'return cell');e=dict(kind=kind)
   if kind=='battle':
    row=self.pick(atlas.rules()['pools'][g['pool']+'/hall'],'return group',lambda x:x[0])
    e.update(encounter=dict(uid=row[1],scene=row[2]))
   elif kind=='trap':
    e['prop']=self.pick([a for a in self.cfg['props']if a['kind']=='traps'and a['zone']==self.offer['region']],'return trap',lambda a:a['weight'])['prop']
   g['contents'][p]=e;self.scouted.discard(p);r.spent.discard(p);self.unknown.add(p)
   self.record('return_content',p,kind);break
 def ambush(self,why):
  p=self.road.g['pool'];row=self.pick(atlas.rules()['pools'][p+'/room'],why,lambda x:x[0])
  self.night=dict(uid=row[1],scene=row[2],cause=why);self.record('ambush',why,row[1])
  if why=='night':self.torch(pct(self.rules['ambush_torch_reduction']))
 def surprise(self):
  if not self.context.get('is_surprise_enabled',True):return 'none'
  if self.night:
   for suffix,side in [('party','heroes'),('monsters','monsters')]:
    p=self.rules['surprise_ambush_'+suffix+'_base_chance']
    if p>=1 or p>0 and self.roll('surprise/ambush/'+suffix)<p:return side
   return 'none'
  r=self.road;mode=('known_'if r.pos in self.scouted else '')+('room'if r.g['cells'][r.pos][2]else 'corridor')
  for side,tag in [('party','heroes'),('monsters','monsters')]:
   p=self.rules['surprise_'+mode+'_'+side+'_base_chance']
   if p<0:continue
   p+=self.team_mod(side+'_surprise_chance')/10000+self.band()[tag+'_surprised_increase']/100
   if self.roll('surprise/'+side)<min(p,self.rules['surprise_max_'+side+'_surprised_chance']):return tag
  return 'none'
 def scout(self,reach=None,category='all'):
  if not self.context.get('is_scouting_enabled',True):return
  r=self.road;g=r.g;critical=False
  if reach is None:
   p=self.rules['scouting_chance_base']+self.band()['player_scouting_increase']/100+self.team_mod('scouting_chance')/10000
   if self.roll('scout')>=p:return
   critical=self.roll('critical')<self.rules['scouting_crit_success'];reach=1+int(critical)
  q=[(r.pos,0)];seen=set()
  while q:
   k,n=q.pop(0)
   if k in seen:continue
   seen.add(k);room=g['cells'][k][2];e=g['contents'].get(k,{})
   if k in g['hidden'] and k not in r.secrets:
    if not critical:continue
    r.secrets.add(k)
   if category=='map':self.scout_map.add(k)
   if category=='room_treasures' and room and e.get('kind','').endswith('treasure') or category=='all'or category==('room_battles'if room else 'hall_battles')and 'encounter'in e or category=='curios'and 'curio'in e.get('kind','') or category==e.get('kind','')+'s':self.scouted.add(k)
   if reach and n>=reach and room:continue
   for j in g['links'][k]:q.append((j,n+int(bool(g['cells'][j][2]))))
  self.record('scout',reach,category,sorted(self.scouted),sorted(r.secrets))
 def advance_light(self,k):
  r=self.road
  if not self.lighting['burn_down_enabled']:return
  if k in r.g['doors']or r.g['cells'][k][2]:return
  code='clear' if k in r.seen else 'dark'if not self.light()else 'dim'
  loss=next(z['data']for z in self.rules['tile_light_loss']if z['key']==code)
  before=self.light();self.torch(-pct(loss));self.record('light',k,code,before,self.light())

