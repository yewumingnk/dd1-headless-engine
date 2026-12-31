from raid import *
class Bridge:
 def combat(self,index=None):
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
  rec['events'].extend(self.recent);res=f['state']['status'];self.notice=res
  if res=='running':need(bool(f['legal']),'no decision');return
  need(res in ('won','lost','retreated'),'combat '+res+' '+str(f['state']['reason'])+' '+ev['uid'])
  rec.update(outcome=res,terminal=self.team());self.clock('end');rec.update(post=self.team())
  r.mode='walk';r.pending=None;self.phase='field'
  self.sync_disease();self.full={}
  self.post_combat(res=='won')
  if self.live():self.evolve(f['state'].get('round',1),'combat')
  self.boosts=[dict(z,turns=z['turns']-1)for z in self.boosts if z['turns']>1]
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
  elif self.night:self.night=None;self.end('abandoned')
  else:
   prev=r.previous;need(prev in r.choices(),'no retreat edge')
   self.move(prev);self.notice='retreated'
