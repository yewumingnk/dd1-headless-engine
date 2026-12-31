"""One expedition writer. Private checkpoints never cross the agent boundary."""
from events57 import *
from threading import RLock
class Road(Field):
 def trigger(self):
  self.done=set(self.spent)
  super().trigger()
  e=self.g['contents'].get(self.pos,{})
  if self.pos in getattr(self,'cleared',set()):self.pending=None;self.mode='walk'
  if e and self.pos not in self.done:self.spent.discard(self.pos)
  if self.pos in self.g['hidden'].values():self.notice='Move'
 def arrive(self,to):
  a=self.pos
  if self.g['cells'][to][2]:return 'return_room' if to in self.seen else 'room'
  if self.g['cells'][a][2]:return 'corridor'
  if to in self.g['doors']:return 'back' if to==self.entrance else 'door'
  if a in self.g['doors'] and a!=self.entrance:return 'door'
  return 'back' if to==self.previous else 'forward'
class Session(Events,Survival,Cargo):
 def __init__(self,c,home,seed,session=None):
  self.c=c;self.base=json.loads(encode(home));self.g=estate(c,self.base);self.seed=seed;self.session=session or uuid.uuid4().hex
  self.lock=RLock();self.tape=[];self.phase='town';self.party=[];self.offer=None;self.road=None;self.frame=None
  self.log=[];self.notice='';self.receipts=[];self.history=[];self.recent=[];self.elapsed=0
  self.g.db.setdefault('raids',[]);self.init_field()
 @property
 def ring(self):return self.g.db['roster']
 def team(self):
  return [{**{k:deepcopy(v[k])for k in ('id','def','rank','hp','max_hp','stress','states','alive')},'uid':self.party[v['id']-1]} for v in self.frame['state']['units'] if v['side']=='hero']
 def permit(self,u,o):
  h=self.ring[u]
  if u not in self.party:
   def excludes(a,b):
    rows=OFFICIAL['heroes'].get(self.role(a),{}).get('rows',[])
    tags=next(z['tags']for z in BOOK['units']if z['id']==self.g.role(b)['role'])
    return any(v['hero_tag'][0]in tags for _,t,v in rows if t=='incompatible_party_member')
   if any(excludes(u,b)or excludes(b,u)for b in self.party):return False
  return h['alive'] and not h.get('away') and self.g.ready(u) and h['base']['stress']<100 and (not o or h['base']['resolve_level']<=THRESH[o['difficulty']])
 def progress(self):
  r=self.road;g=r.g;rule=self.goal;kind=rule['type']
  if kind=='explore_room':return len(set(g['goals'])&r.seen),g['needed']
  if kind=='battle_room':return len(self.cleared.intersection(g['goals'])),len(g['goals'])
  if kind=='gather':
   item=rule['data']['item'];return self.qty(ident(item)),item['amount']
  return len(self.interacted),rule['data']['amount']
 def complete(self):
  a,b=self.progress();return a>=b
 def available(self):
  if self.phase=='town':
   offers=self.g.db['offers'];actions=[]
   for j,o in enumerate(offers):
    if all(self.permit(u,o)for u in self.party):actions.append(['quest',j])
   for u in sorted(self.ring):
    if u in self.party:actions.append(['remove',u])
    elif len(self.party)<4 and self.permit(u,self.offer):actions.append(['join',u])
   if self.offer and self.party:actions.append(['depart'])
   for u in self.party:
    h=self.ring[u];a=h['abilities'];spec=self.g.library[h['class_id']]
    if spec['selectable']:
     for skill in sorted(a['known']):
      if skill in a['worn'] or not spec['library'][skill]['slot']:continue
      for i in range(min(len(a['worn'])+1,spec['slots'])):actions.append(['slot',u,i,skill])
    for iid,item in sorted(self.g.eq['records'].items()):
     z=self.g.items[item['key']]
     if z['kind']!='trinket' or not z['ref']:continue
     if item['place']=='worn' and item['owner']==u:actions.append(['unequip',iid])
     if item['place']=='stock' and (not z['classes'] or h['class_id'] in z['classes']) and not any(t['key']==item['key']for _,t,_ in self.g.owned(u)):
      used={t['slot']for _,t,y in self.g.owned(u)if y['kind']=='trinket'}
      for slot in range(self.g.role(u)['slots']['trinket']):
       if slot not in used:actions.append(['equip',u,iid,slot])
   return actions+self.study_menu()
  if self.phase=='market':return self.shop()
  if self.phase=='combat':return [['skill',a['actor'],a['ref'],a['target']]for a in self.frame['legal']]+self.use_menu(True)
  if self.phase=='result':return [['return']]
  r=self.road
  if self.browse:return [['close']]+self.inventory_actions()
  if self.tray:return self.loot_menu()
  if self.night:return [['battle']]
  if self.camp:return self.camp_menu()
  if self.queue:return self.event_menu()
  if r.pending:return [['battle']]
  a=[['move',k]for k in r.choices()]
  if r.pos in r.g['goals'] and r.pos not in self.interacted and self.goal['type'] in ('activate','gather'):
   prop=r.g['contents'][r.pos]['prop']
   if self.goal['type']=='gather':
    if self.room(ident(self.goal['data']['item'])):a.append(['collect',r.pos,prop])
   else:
    for i in self.goal['starting_items']:
     if self.qty(ident(i)):a.append(['activate',r.pos,prop,i['id']])
  if r.pos in r.g['contents']and r.pos not in r.spent and r.g['contents'][r.pos]['kind']!='objective':a.append(['inspect'])
  if r.g['cells'][r.pos][2]and self.qty('supply/firewood'):a.append(['camp'])
  if self.light() and self.lighting['burn_down_enabled']:a.append(['dim'])
  for b,gate in r.g['gates'].get(r.pos,{}).items():
   if gate==1 and r.visible(b) and b not in r.choices():
    for tool in self.tool_options(r.g.get('gate_types',{}).get(b,'door_shovel')):a.append(['unlock',b,tool])
  return a+self.use_menu()+[['bag'],['finish' if self.complete() else 'abandon']]
 def observe(self):
  with self.lock:
   q=self.g.eq
   x=dict(session=self.session,revision=len(self.tape),phase=self.phase,actions=self.available(),party=self.party,notice=self.notice,official=self.cfg['active'],mode=self.cfg['mode'],pending_rules=self.requirements)
   x.update(slots={str(j):self.row(i) for j,i in self.shelf.items()},capacity=self.limit,loot=[self.row(i)for i in self.tray],camp=self.camp,book={u:self.campbook[u]for u in self.party},wallet=q['wallet'])
   if self.phase=='market':x.update(stock=self.vendor,cart=self.cart,currencies={k:self.currency(k) for k in self.vendor},prices={k:self.price(k)for k in self.vendor})
   elif self.phase=='town':
    x.update(wallet=q['wallet'],inventory=q['records'],offers=[{k:o[k] for k in ('region','kind','difficulty','length','goal')}for o in self.g.db['offers']],selected=self.selected if self.offer else None,
     roster={u:dict(role=h['base']['def'],alive=h['alive'],level=h['base']['resolve_level'],hp=h['base']['hp'],max_hp=h['max_hp'],stress=h['base']['stress'],skills=h['abilities']['worn'],traits=sorted(h['items'])) for u,h in self.ring.items()},last=self.g.db['raids'][-1]if self.g.db['raids']else None)
   else:
    r=self.road;a,b=self.progress()
    obs=r.observe()
    x.update(event=self.queue[0]if self.queue else None,known=self.exposed(),interactions=self.opened,scout_map=sorted(self.scout_map),torch=self.light(),ambush=bool(self.night),browse=self.browse)
    x.update(team=self.team(),kind=self.goal['type'],zone=self.offer['region'],progress=[a,b if self.goal['type']!='battle_room' or a>=b else None],complete=self.complete(),bag={k:self.qty(k)for k in {self.row(i)['key']for i in self.shelf.values()}},map={k:obs[k]for k in ['position','cells','edges','visited']},battles=len(self.log),events=self.recent)
    if self.phase=='combat':
     x.update(round=self.frame['state']['round'],enemies=[{k:v[k]for k in ('def','id','rank','hp','max_hp','alive','states')}for v in self.frame['state']['units']if v['side']!='hero'],actor=self.frame['state']['actor'])
     x['skills']={a[2]:{k:SK[a[2]][k]for k in ('native_id','damage','group','action','level')}for a in x['actions']if a[0]=='skill'and a[2] in SK}
   return deepcopy(x)
 def deploy(self):
  o=self.offer;db=self.g.db;number=len(db['raids']);self.raid='raid/'+key([db['campaign'],number,db.get('origin',{}).get('raid',0)])[:32]
  self.draw=self.seed if not number else stream(self.seed,str(number)).randrange(1<<30)
  self.spec=plan(dict(session='',revision=0,mark='',phase='town',plan=None,offers={o['offer']:o}),dict(session='',revision=0,mark='',op='plan',arg=o['offer']),self.draw)
  self.road=r=Road(self.spec);self.goal=GOALS[o['goal']]
  self.interacted={};self.bag={};self.log=[];self.recent=[];self.elapsed=0
  self.unknown=set();self.deferred={};self.checked={r.pos};self.cleared=r.cleared=set();self.opened={};self.uses={};self.scout_map=set();self.counter=0;self.scouted=set();self.boosts=[];self.full={};self.queue=[];self.night=None;self.camp=None;self.browse=False
  for k,e in self.cfg.get('events',{}).items():
   need(k in r.g['cells']and k not in r.g['contents'],'event conflict');r.g['contents'][k]=deepcopy(e)
  # A region context only. No enemy is spawned or drawn until next(actual UID).
  scene=next(s for s in SCENES.values()if s['mission']['pool']==r.g['pool'])
  req=deepcopy(REQ);req.update(scenario=scene['id'],seed=stream(self.draw,'combat').randrange(1<<30))
  req['entry'].update(light_bp=scene['light_bp'],offer_ref=o['offer'],timeline=self.raid,source_uid=scene['mission']['origin']['uid'])
  self.g.scope(req);self.frame=self.g.deploy(self.party);self.phase='field';self.notice='Entry'
  self.history.append(dict(raid=self.raid,order=self.party[:],spec=self.spec,geometry=key(r.g),loadouts=[self.g.member(u,i+1)for i,u in enumerate(self.party)],items=deepcopy(self.g.eq['records']),battles=self.log,walk=[],goals=self.interacted))
  self.native(self.live()[0],'scope')
  self.last_supply={}
  for buff in self.lighting.get('hero_buff_list',[]):
   for u in self.live():self.buff(u,buff,quest=True)
  if self.roll('entry')<self.rules['scouting_enter_dungeon_scout_chance']:self.scout(1)
  p=self.rules['scouting_enter_dungeon_quest_item_scout_chance']
  if p>0 and self.roll('quest scout')<p:self.scouted.update(k for k,v in r.g['contents'].items()if v.get('kind')=='objective')
 def clock(self,kind,**args):
  f=self.frame
  self.frame=self.g.observe(self.c.ask('clock',**ticket(f),serial=f['state']['clock']['serial']+1,timeline=self.raid,events=[dict(kind=kind,**args)]))
 def move(self,k):
  r=self.road;before=self.team();kind=r.arrive(k);attrs={}
  if kind in ('forward','back'):
   attrs.update(march_seed=stream(self.draw,'cross'+str(self.elapsed)).randrange(1<<31),light_bp=self.frame['state']['light']['value_bp']);self.elapsed+=1
  if kind=='corridor':self.repopulate(k)
  self.clock(kind,**attrs)
  if kind in ('forward','back'):self.evolve(1,kind)
  self.advance_light(k)
  if kind=='corridor':r.entrance=k
  if kind in ('forward','back') and k not in r.g['doors']:
   rng=stream(self.draw,'pressure'+str(self.elapsed));live=[h for h in self.team()if h['alive']]
   prefix='hallway_per_tile_stress_damage_';way='backing_up' if kind=='back' else 'fwd'
   if live and rng.random()<self.rules['hallway_stress'][prefix+'chance_'+way]+self.band()['stress_chance_increase']/100:
    h=rng.choice(live)
    self.clock('reverse_pressure' if kind=='back' else 'walk_pressure',uid=h['uid'],instance=h['id'],code=int(self.rules['hallway_stress'][prefix+way]),march_seed=rng.randrange(1<<31))
  r.submit(len(r.history),r.choices().index(k));r.clock[-1]=kind
  self.notice=r.notice;self.recent=[];self.unknown.discard(k)
  if self.live():self.arrived()
  after=self.team();self.history[-1]['walk'].append([k,kind,key(before),key(after),[(u,v)for u,v in zip(before,after)if u!=v]])
  if not any(v['alive']for v in after):self.end('wiped')
 def combat(self,index=None):
  r=self.road;ev=self.night or r.g['contents'][r.pos]['encounter']
  if index is None:
   self.supply_checks()
   s=SCENES[ev['uid']];need(s['id']==ev['scene'] and s['mission']['pool']==r.g['pool'],'encounter')
   rec=dict(uid=ev['uid'],surprise=self.surprise(),source=ev.get('cause','map'),cell=r.pos,prior=self.team(),uses=[],events=[])
   self.log.append(rec)
   self.frame=self.g.observe(self.c.ask('next',**ticket(self.frame),scenario=s['id'],source_uid=ev['uid'],light_bp=self.frame['state']['light']['value_bp'],surprise=rec['surprise']))
   self.phase='combat'
  else:self.frame=self.g.step(self.frame['legal'][index])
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
   self.victory(SCENES[ev['uid']])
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
 def end(self,result):
  if self.tray:self.claim('leave')
  self.queue=[];self.camp=None;self.night=None;self.browse=False
  self.history[-1]['progress']=self.progress();self.phase='result';self.notice=result;self.result=result
 def home(self):
  if self.result=='abandoned':self.clock('abandon',penalty=PENALTY)
  if not any(z['alive']for z in self.team()):self.result='wiped'
  self.clock('home');g=self.g
  goods=self.close_cargo()
  worn={u:[(i,OFFICIAL['items'][z['label']])for i,r,z in g.owned(u)if r['key'].startswith('dd1/dlc/trinket/')] for u in self.party}
  transfer=g.settle(self.frame);self.receipts.append(transfer)
  money,xp=reward(g,self.offer,self.party,self.raid) if self.result=='completed' else ({},0)
  self.finish_gear(worn)
  for u in self.party:
   if self.ring[u]['alive']:g._sync(u)
  summary=dict(cargo=goods,result=self.result,party=self.party[:],dead=[u for u in self.party if not self.ring[u]['alive']],gold=money.get('gold',0),xp=xp,region=self.offer['region'],kind=self.offer['kind'],battles=len(self.log))
  if self.result=='completed':g.db['offers'].pop(self.selected)
  g.db['raids'].append(summary);self.history[-1].update(result=summary,wallet=dict(g.eq['wallet']),revision=g.eq['revision'])
  g.audit();g.save();self.phase='town';self.party=[];self.offer=None;self.frame=self.road=None;self.notice=self.result

 def apply(self,a,index):
  op,*v=a;g=self.g
  if op=='join':self.party.append(v[0])
  elif op=='remove':self.party.remove(v[0])
  elif op=='quest':self.selected=v[0];self.offer=g.db['offers'][v[0]]
  elif op in ('slot','equip','unequip'):
   rid='gear/'+str(g.eq['revision'])
   if op=='slot':
    u,i,k=v;w=self.ring[u]['abilities']['worn'][:];w[i:i+1]=[k];t=g.ticket(rid,'wear',hero=u,worn=w)
   elif op=='equip':t=g.ticket(rid,op,hero=v[0],iid=v[1],slot=v[2])
   else:t=g.ticket(rid,op,iid=v[0])
   g.commit(t)
  elif op in ('learn','pack','unpack'):self.study(op,*v)
  elif op=='depart':self.prepare()
  elif op=='cancel':
   self.g=estate(self.c,self.undo);self.catalog();self.offer=self.g.db['offers'][self.selected];self.phase='town';self.notice='Cancelled'
  elif op in ('buy','refund'):self.trade(op,*v)
  elif op=='embark':self.deploy()
  elif op=='bag':self.browse=True
  elif op=='close':self.browse=False
  elif op in ('drop','split','swap','merge','wear','off'):self.rearrange(op,v)
  elif op in ('use','eat','torch','dim'):self.use(op,v)
  elif op in ('take','replace','leave'):self.claim(op,*v)
  elif op in ('camp','meal','cast','rest'):self.camp_action(op,*v)
  elif op=='inspect':self.event(self.road.g['contents'][self.road.pos])
  elif op=='unlock':
   self.spend(v[1],1,op);self.road.authorize('open',[self.road.pos,v[0]])
  elif self.queue and self.phase=='field':self.resolve_event(op,*v)
  elif op=='move':self.move(v[0])
  elif op in ('collect','activate'):
   r=self.road;pos=v[0];z=self.goal['data']
   need(pos==r.pos and z['curio_name']==v[1]==r.g['contents'][pos]['prop'] and pos not in self.interacted,'wrong object')
   if op=='collect':
    iid=self.spawn(ident(z['item']),1,self.raid+'/quest/'+pos);need(self.put(iid),'full')
   else:
    k='quest_item/'+v[2];iid=next(i for j,i in sorted(self.shelf.items())if self.row(i)['key']==k);self.spend(k,1,op,'delivered')
   r.spent.add(pos);self.interacted[pos]=dict(op=op,prop=v[1],iid=iid);self.notice=op
  elif op=='battle':self.combat()
  elif op=='skill':self.combat(index)
  elif op=='finish':self.end('completed')
  elif op=='abandon':self.end('abandoned')
  elif op=='return':self.home()
  else:raise ValueError('operation')
  if op in ('take','replace','leave','drop'):wallet(self.g,op,request=a,raid=self.raid)
  if self.phase=='field'and not self.live():self.end('wiped')
  self.tape.append(a[:])
 def submit(self,session,revision,action):
  with self.lock:
   need(session==self.session and type(revision)is int and revision==len(self.tape),'stale')
   menu=self.available();need(type(action)is list and action in menu and encode(action)==encode(menu[menu.index(action)]),'illegal')
   n=len(self.tape)
   try:
    self.apply(action,menu.index(action))
    return self.observe()
   except Exception:
    lock=self.lock
    other=Session(self.c,self.base,self.seed,self.session)
    other.replay(self.tape[:n]);self.__dict__.update(other.__dict__);self.lock=lock
    raise
 def replay(self,tape):
  for action in tape:
   m=self.available();i=m.index(action);need(encode(m[i])==encode(action),'replay mismatch');self.apply(action,i)
 def digest(self):
  saved=self.g.save()
  if saved['trip']:saved['trip']['id']=saved['trip']['timeline']
  self.integrity()
  private=[self.road.g['contents'],sorted(self.unknown),sorted(self.road.spent),self.deferred,sorted(self.cleared),self.road.history,self.opened,self.uses,sorted(self.scout_map)]if self.road else []
  return key([private,self.observe(),self.track,self.queue,getattr(self,'counter',0),self.boosts,self.full,sorted(self.scouted),self.night,saved,self.history,self.receipts,self.frame['audit']['hash']if self.frame else None])
 def checkpoint(self):
  with self.lock:
   x=dict(version=59,rules=RULEHASH,pack=HASH,home=self.base,session=self.session,seed=self.seed,tape=deepcopy(self.tape),digest=self.digest())
   return dict(body=x,sha=key(x))
 def persist(self,path):
  data=encode(self.checkpoint()).encode();p=Path(path);tmp=p.with_suffix('.partial')
  with tmp.open('wb')as f:f.write(data);f.flush();os.fsync(f.fileno())
  os.replace(tmp,p)
 @classmethod
 def resume(cls,c,doc):
  x=doc['body'];need(doc['sha']==key(x) and x['version']==59 and x['rules']==RULEHASH and x['pack']==HASH,'damaged save')
  game=cls(c,x['home'],x['seed'],x['session']);game.replay(x['tape']);need(game.digest()==x['digest'],'state mismatch')
  return game
def submit(game,o,a):return game.submit(o['session'],o['revision'],a)
