from raid import *
class Route66:
 def plot_deploy(self):
  o=self.offer;db=self.g.db;number=len(db['raids']);self.raid='raid/'+key([db['campaign'],number,db.get('origin',{}).get('raid',0)])[:32]
  self.draw=self.seed if not number else stream(self.seed,str(number)).randrange(1<<30)
  self.spec=self.layout66(o)
  self.road=r=Road(self.spec);self.goal=GOALS[o['goal']]
  self.bind66(r)
  self.interacted={};self.bag={};self.log=[];self.recent=[];self.elapsed=0
  self.unknown=set();self.deferred={};self.checked={r.pos};self.cleared=r.cleared=set();self.opened={};self.uses={};self.scout_map=set();self.counter=0;self.scouted=set();self.boosts=[];self.full={};self.queue=[];self.night=None;self.camp=None;self.browse=False
  for k,e in self.cfg.get('events',{}).items():
   need(k in r.g['cells']and k not in r.g['contents'],'event conflict');r.g['contents'][k]=deepcopy(e)
  # A region context only. No enemy is spawned or drawn until next(actual UID).
  scene=self.scene64(next(iter(self.plot['aliases'].values())))
  req=deepcopy(REQ);req.update(scenario=scene['id'],seed=stream(self.draw,'combat').randrange(1<<30))
  req['entry'].update(light_bp=scene['light_bp'],timeline=self.raid,source_uid=scene['mission']['origin']['uid'])
  req['entry'].pop('offer_ref',None)
  self.g.scope(req);self.frame=self.g.deploy(self.party);self.phase='field';self.notice='Entry'
  self.history.append(dict(raid=self.raid,order=self.party[:],spec=self.spec,geometry=key(r.g),loadouts=[self.g.member(u,i+1)for i,u in enumerate(self.party)],items=deepcopy(self.g.eq['records']),battles=self.log,walk=[],goals=self.interacted))
  self.native(self.live()[0],'scope')
  self.last_supply={}
  for buff in self.lighting.get('hero_buff_list',[]):
   for u in self.live():self.buff(u,buff,quest=True)
  if self.context['is_scouting_enabled'] and self.roll('entry')<self.rules['scouting_enter_dungeon_scout_chance']:self.scout(1)
  p=self.rules['scouting_enter_dungeon_quest_item_scout_chance']
  if self.context['is_scouting_enabled'] and p>0 and self.roll('quest scout')<p:self.scouted.update(k for k,v in r.g['contents'].items()if v.get('kind')=='objective')
 def plot_combat(self,index=None):
  r=self.road;ev=self.night or r.g['contents'][r.pos]['encounter']
  if index is None:
   self.supply_checks()
   s=self.scene64(ev['uid']);need(s['id']==ev['scene'] and s['mission']['pool']==r.g['pool'],'encounter')
   rec=dict(uid=ev['uid'],surprise=self.surprise(),source=ev.get('cause','map'),cell=r.pos,prior=self.team(),uses=[],events=[])
   self.log.append(rec)
   self.frame=self.g.observe(self.c.ask('next',**ticket(self.frame),scenario=s['id'],source_uid=ev['uid'],light_bp=self.frame['state']['light']['value_bp'],surprise=rec['surprise']))
   self.phase='combat'
  else:self.frame=self.g.step(self.frame['legal'][index])
  self.track_flags()
  f=self.frame;rec=self.log[-1];self.recent=[]
  for check in f.get('audit',{}).get('details',{}).get('relief_checks',[]):
   if check['result'].startswith('provisional'):self.record('relief',check)
  for e in f['events']:
   if e.get('reaction')=='消耗物品' and self.shelf:
    pool=[self.row(i)['key']for i in self.shelf.values()if self.row(i)['key'] in self.goods and self.goods[self.row(i)['key']].get('use')]
    if pool:self.spend(self.pick(pool,'consume'),1,'consume')
   if e['type']=='use':rec['uses'].append([e['source'],e['ref'],e['target']])
   if e['type'] in ('use','death','disease','damage','heal','stress','miss','move','retreat','guard','counter','resolve','expire','heart','mode'):
    self.recent.append({k:e[k] for k in ('type','source','target','before','after','ref')if k in e})
  rec['facts']=f.get('facts',[]);self.facts66(rec)
  rec['events'].extend(self.recent);res=f['state']['status'];self.notice=res
  if res=='running':need(bool(f['legal']),'no decision');return
  need(res in ('won','lost','retreated'),'combat '+res+' '+str(f['state']['reason'])+' '+ev['uid'])
  rec.update(outcome=res,terminal=self.team());self.clock('end');rec.update(post=self.team())
  r.mode='walk';r.pending=None;self.phase='field'
  self.sync_disease();self.full={}
  self.post_combat(res=='won')
  if self.live():self.evolve(f['state'].get('round',1),'combat')
  self.boosts=[dict(z,turns=z['turns']-1)for z in self.boosts if z['turns']>1]
  if 'teleport_request' in rec['facts']:self.relocate(rec);return
  if res=='won':
   self.victory(self.scene64(ev['uid']))
   if self.night:
    if self.night['cause']=='night':self.torch(self.after_sleep-self.light())
    self.night=None
   else:
    self.cleared.add(r.pos)
    self.record('room_won' if r.g['cells'][r.pos][2] else 'hall_won',r.pos,self.progress(),len(self.tray))
    if r.g['contents'][r.pos]['kind']=='battle':r.spent.add(r.pos)
    self.arrived()
  elif res=='lost':self.end('wiped')
  elif self.context.get('retreat_always_from_raid') or r.previous is None:self.end('abandoned')
  elif self.night:self.night=None;self.end('abandoned')
  else:
   prev=r.previous;need(prev in r.choices(),'no retreat edge')
   self.move(prev);self.notice='retreated'
