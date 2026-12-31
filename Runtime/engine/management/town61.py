"""12 quotes and population, projected from the authoritative rc59 estate."""
from rules61 import *

class Hamlet(Trades):
 def project(self):
  g=self.game.g;s=self.s
  s['wallet']=dict(g.eq['wallet']);s['trinkets']={};s['roster']={}
  for i,z in g.eq['records'].items():
   item=g.items[z['key']]
   if item['kind']=='trinket' and z['place'] in ('stock','worn') and item['label'] in self.r['wares']:s['trinkets'][i]=item['label']
  for u,h in self.game.ring.items():
   if h.get('dismissed'):continue
   v=h['base'];p=h['abilities'];c=self.game.campbook[u];lv=v['resolve_level']
   t=v['trait'];aff=t if self.game.cfg['traits'].get(t,{}).get('overstress_type')=='affliction' else ''
   x=s['roster'][u]=dict(role=v['def'],level=lv,xp=h.get('xp',self.cfg['levels'][lv]),hp=v['hp'],max_hp=h['max_hp'],stress=v['stress'],alive=h['alive'],
    skills=dict(p['known']),equipped=p['worn'][:],camp=c['known'][:],camp_equipped=c['worn'][:],trait=t,affliction=aff,
    quirks={k:y['locked']for k,y in h['items'].items() if g.defs[k]['slot']!='disease'},diseases=[k for k in h['items'] if g.defs[k]['slot']=='disease'],
    trinkets=[],buffs=h.get('town_buffs',[])[:],away=int(h.get('away') or 0),locked_activity=h.get('locked_activity',''))
   for i,z,item in g.owned(u):
    if item['kind']=='trinket':x['trinkets'].append(i)
    else:x[item['kind']]=item['tier']
 def town_hp(self,h):
  pass # rc59 profile is authoritative
 def resolve_side(self,h,act,uid):
  a=deepcopy(act)
  for row in a['side_effects']['results']:
   row['chance']*=self.gambling(h,self.s['beds'][uid]['activity'],row['type'])
  super().resolve_side(h,a,uid)
 def gambling(self,h,k,kind):
  return 1+sum(BUFFS[q+'_'+t]['amount'] for q in ('bad_gambler','skilled_gambler') if q in h['quirks'] for t in ('gold','trinket') if BUFFS[q+'_'+t]['stat_sub_type']==kind and k=='gambling')
 def occupied(self,site,k):
  return super().occupied(site,k)+sum(h['locked_activity']==k for h in self.s['roster'].values())
 def priced(self,site,hero=''):
  h=self.s['roster'].get(hero)
  for q in super().priced(site,hero):
   if bool(hero)!=bool(q['hero']) or q['op'] in ('enable','disable','equip','unequip'):continue
   op=q['op'];k=q['target']
   if op=='forge':
    name={'weapon':'weapons_haggler','armour':'armor_haggler'}[k]
    if name in h['quirks'] and q['cost']:
     off=BUFFS['QUIRK_'+k+'_UPGRADEDISCOUNT_B']['amount']
     price=money(q['cost']['gold'],1-off);q['cost']['gold']=price
     if q['reason']=='funds' and self.s['wallet']['gold']>=price:q['reason']=''
   if op=='relief':
    ids=[x['string_data'] for x in self.event_rows('in_activity_buff')]
    ids+=['QUIRK_in_activity_'+k+'_STRESSRECOVERY_B' for name,where in [('meditator','meditation'),('nymphomania','brothel')] if k==where and name in h['quirks']]
    factor=1+sum(BUFFS[i]['amount'] for i in ids if BUFFS[i]['rule_data']['string']==k)
    for field in ('low','high'):q[field]=money(q[field],factor)
   yield q
 def choices(self):
  out={};s=self.s
  def add(q):
   if not q['reason']:out[key(q)[:24]]=q
  for b in BUILDINGS:
   for q in self.priced(b):add(q)
   if b not in ('stage_coach','nomad_wagon'):
    for u in s['roster']:
     if self.idle(u) and u not in self.game.party:
      for q in self.priced(b,u):add(q)
  for u in s['roster']:
   if self.idle(u) and u not in self.game.party:add(dict(op='dismiss',site='roster',hero=u,target=u,cost={},reason=''))
  for k,v in self.r['trade'].items():
   a=v['exchange_from_type'];n=v['exchange_from_amount']
   if s['wallet'].get(a,0)>=n:add(dict(op='exchange',site='estate',target=k,hero='',cost={a:n},gain={v['exchange_to_type']:v['exchange_to_amount']},reason=''))
  return out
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
    g.enroll(u,'dd1/base/'+x['role'],x['level'],initial=x['skills'],worn=x['equipped'] if x['role']!='abomination' else None)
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
 def transact(self,q):
  s=self.s;op=q['op'];u=q['hero'];game=self.game
  if op=='dismiss':
   h=game.ring[u]
   for i,z,item in game.g.owned(u):
    if item['kind']=='trinket':z.update(place='stock',owner='',slot=None)
   h['base'].update(game.g.loadout(u));h.update(dismissed=True,away=True)
   self.dismissed.append(u);del s['roster'][u]
  elif op=='exchange':
   for k,n in q['cost'].items():s['wallet'][k]-=n
   for k,n in q['gain'].items():s['wallet'][k]+=n
  else:self.perform(q)
  self.sync(op,q)
 def refresh_coach(self,first=False,dead=()):
  super().refresh_coach(first,dead)
  for _ in range(int(sum(self.event_values('stage_coach_bonus_recruits','')))):
   k=self.pick('coach',sorted(ROLES),lambda k:self.r['units'][k]['generation']['number_of_cards_in_deck'])
   self.s['coach'][self.uid('roster')]=self.make_hero(k)

