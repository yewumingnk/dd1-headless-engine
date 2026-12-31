from survival import *
def tool_name(k):return 'provision'if k=='provision/'else k.split('/',1)[1]+('#estate' if k.startswith('estate/')else '')
def lootid(r):return '/'.join([r['file'],r['idx'],r['sub']])
class Events:
 def place_drop(self,k,n,source):
  while n>0:
   count=min(n,self.stack(k));i=self.spawn(k,count,source);n-=count;self.tray.append(i)
   if k in self.g.items:wallet(self.g,'found',iid=i)
 def drop_table(self,k,path=()):
  need(k not in path,'loot cycle')
  candidates=[r for r in self.cfg['loot']if r['id']==k and ('infestation_sequence_element'not in r or r['infestation_sequence_element']==self.g.db.get('infestation_sequence_element')) and r['dungeon']in ('',self.offer['region'])and int(r['difficulty'])<=self.offer['difficulty']]
  if not candidates:
   self.record('missing table',k,'infestation' if any(r['id']==k and 'infestation_sequence_element'in r for r in self.cfg['loot'])else 'source or context');return
  score=lambda r:(bool(r['dungeon']),int(r['difficulty']))
  best=max(map(score,candidates))
  pool=[v for v in candidates if score(v)==best]
  if not any(float(v['weight'])>0 for v in pool):self.record('empty table',k);return
  r=self.pick(pool,'loot/'+k,lambda x:x['weight'])
  self.drop_row(r,path+(k,))
 def drop_row(self,r,path=()):
  t=r['type'];d=r['data'];src=lootid(r);self.record('drop',src,t)
  if t=='table':self.drop_table(d['table'],path)
  elif t=='trinket':
   enabled=self.cfg['extra'].keys()|self.cfg['generation'].keys()
   pool=[z for z in self.cfg['gear'] if z['rarity']==d['rarity'] and (not z.get('hero_class_requirements') or enabled.intersection(z['hero_class_requirements']))]
   if not pool:self.record('inactive rarity',src,d['rarity']);return
   k=self.pick(pool,'trinket')['id'];self.place_drop(self.gear_key(k),1,src)
  elif t=='item':
   n=int(d['amount'])
   if d['type']=='gold':n+=round(n*self.band()['loot_increase_gold']/100)
   self.place_drop(self.gear_key(d['id']) if d['type']=='trinket' else ident(d),n,src)
  elif t=='journal_page':
   pages=['journal/'+str(d['specific_page_index'])]if 'specific_page_index'in d else ['journal/'+str(i)for i in range(d['min_page_index'],d['max_page_index']+1)]
   known={r['key']for r in self.cargo['records'].values()if r['place']in ('archive','bag','loot')}
   choices=[i for i in pages if i not in known]
   if choices:self.place_drop(self.pick(choices,'page'),1,src)
  else:need(t=='nothing','loot type')
 def gear_key(self,k):
  return ('dd1/dlc/trinket/'if k in self.cfg['dlcGear']else 'dd1/base/trinket/')+k
 def bonus(self,kind,users):
  z=max((v for v in self.cfg['dark'][kind]if v['darkness']*100<=self.light()),key=lambda v:v['darkness'])
  if self.roll('dark/'+kind)<z['chance']:
   for i in z['codes']:self.drop_table(i)
  for u in users:
   k=self.cfg['extra'].get(self.role(u),{}).get('extra_'+('curio'if kind=='chest'else 'battle')+'_loot')
   if k:self.drop_table(k)
 def victory(self,scene):
  for monster in scene['mission']['origin']['types']:
   for code,n in self.cfg['drops'][monster]:
    for _ in range(n):self.drop_table(code)
  self.bonus('battle',self.live())
 def loot_menu(self):
  a=[]
  for i in self.tray:
   r=self.row(i)
   if self.room(r['key'])>=r.get('qty',1):a.append(['take',i])
   else:a.extend(['replace',i,j]for j in sorted(self.shelf))
  return a+[['leave'],['bag']]
 def claim(self,op,*v):
  if op=='leave':
   for i in self.tray:self.movement(i,'discarded','unclaimed')
   self.tray.clear();return
  i=v[0]
  if op=='replace':self.rearrange('drop',[v[1]])
  need(self.put(i),'no space');self.tray.remove(i)
 def audit_scope(self,expected,actual):
  need(len(expected)==len(actual)and all(e==z[:3] and z[3] in ('absent','different tag','eligible')for e,z in zip(expected,actual)),'missing_external_check')
 def scope(self,prop,requests):
  tags=self.cfg['tags'][prop];actual=[]
  for u,k,iid in requests:
   need(u in self.live(),'invalid holder')
   d=self.cfg['quirks'].get(k)
   need(d and d['curio_tag_chance']>0,'unverified scope')
   actual_id=self.ring[u]['items'].get(k,{}).get('iid')
   need(iid==actual_id,'wrong holder')
   result='absent' if iid is None else 'eligible' if d['curio_tag']in tags else 'different tag'
   actual.append([u,k,iid,result])
  self.audit_scope(requests,actual);self.record('scope',prop,actual)
  return actual
 def force(self,prop):
  requests=[[u,k,v['iid']] for u in self.live()for k,v in self.ring[u]['items'].items()if self.cfg['quirks'].get(k,{}).get('curio_tag_chance')]
  allowed={(u,k)for u,k,i,z in self.scope(prop,requests)if z=='eligible'}
  tags=self.cfg['tags'].get(prop,[])
  for u in self.live():
   for k in list(self.ring[u]['items'])+[self.unit(u).get('trait')]:
    d=self.cfg['quirks'].get(k)or self.cfg['traits'].get(k)
    if not d or not d.get('curio_tag_chance'):continue
    hit=(u,k)in allowed if k in self.ring[u]['items']else d['curio_tag'] in tags
    won=hit and self.roll('force/'+k)<d['curio_tag_chance']
    self.record('force',u,k,prop,hit,won)
    if won:return dict(holder=u,key=k,keep=d.get('keep_loot',False))
 def event(self,e):
  k=e['kind'].removeprefix('guarded_');prop=e.get('prop','')
  if k in ('objective','battle'):return
  if k=='treasure':k='curio'
  prop=self.cfg['aliases'].get(prop,prop)
  if k=='curio':prop=next((v['curio_type']for v in self.cfg['props']if v['zone']==self.offer['region']and v['prop']==prop and v['curio_type']),prop)
  if self.road.pos in self.deferred:self.queue.append(self.deferred.pop(self.road.pos));return
  ev=dict(pos=self.road.pos,kind=k,prop=prop)
  if k=='obstacle':ev['interaction']=self.cfg['objects'].get(prop,{}).get('default_data',{}).get('interaction_type','shovel_obstacle')
  if 'interaction'in e:ev['interaction']=e['interaction']
  self.queue.append(ev);self.record('arrive',k,ev['pos'],prop)
  if k=='curio':
   ev['forced']=self.force(prop)
   if ev['forced']:self.resolve_event('touch',ev['forced']['holder'],'')
  elif k=='trap'and ev['pos']not in self.scouted:self.resolve_event('trigger',self.pick(self.live(),'trap victim'))
 def event_menu(self):
  e=self.queue[0];k=e['kind'];a=[]
  if k=='curio':
   keys=sorted({self.row(i)['key']for i in self.shelf.values()if self.row(i)['key'].startswith(('supply/','provision/','estate/'))})
   for u in self.live():
    a.extend(['touch',u,t]for t in ['']+keys)
   a.append(['skip'])
  elif k=='trap':a=[['disarm',u]for u in self.live()]+[['trigger',u]for u in self.live()]
  elif k=='obstacle':
   a=[['clear',t]for t in self.tool_options(e.get('interaction','shovel_obstacle'))]+[['dig'],['turnback']]
  elif k=='hunger':
   n=self.portions(1)
   if self.qty('provision/')>=n:a.append(['ration',n])
   a.append(['starve'])
  elif k=='summon':return [['withdraw_special']]
  else:raise ValueError(k)
  return a+[['bag']]
 def tool_options(self,kind):
  kind=self.cfg['doors'].get(kind,kind)
  for r in self.cfg['interactions']:
   if r['name']==kind:
    for d in r['item_interaction_table']or []:
     if 'item_name'not in d:continue
     t=d['item_type']+'/'+d['item_name']
     if self.qty(t):yield t
 def branch(self,u,d,keep=False):
  t=d['result'];a=d['targets'];self.record('branch',d['uid'],u,t)
  if t=='Nothing':return
  if t=='Loot':
   begin=len(self.tray)
   for v in a:
    if v['value']=='Nothing':
     if self.roll('empty')*10000<pct(v['note']):return
    else:
     for _ in range(int(v['n'])):self.drop_table(v['value'])
   self.bonus('chest',[u])
   if keep:
    for i in self.tray[begin:]:self.movement(i,'discarded','withheld/'+u)
    del self.tray[begin:]
   return
  v=self.pick(a,t,lambda x:x['n'])['value'];self.record('variant',d['uid'],v)
  if t=='Effect':self.fx(u,v)
  elif t=='Disease'and v in self.cfg['fx']:
   r=self.cfg['fx'][v]
   if self.roll(v)*10000<pct(r['chance']):
    if r['disease'] in self.g.defs:self.mark(u,t,r['disease'])
    else:self.record('requires disease system',u,v,r['disease'])
  elif t in ('Purge','Quirk','Disease'):self.mark(u,t,v)
  elif t=='Scouting':
   n,category=v.split(' - ');self.scout(int(n),category)
  elif t=='Summon':self.record('requires summon',v);self.queue.append(dict(kind='summon',prop=v,pos=self.road.pos))
  else:raise ValueError(t)
 def trap(self,u,name,attempt):
  level=self.offer['difficulty'];d={}
  for r in self.cfg['traps']:
   if r['name']==name and r['level']in ('default',str(level)):d.update({k:v for k,v in r.items()if v!=None and v!=''})
  chance=self.unit(u)['trap_resist_field']/10000-self.rules['difficulty_trap_base'][level]+self.rules['trap_scout_disarm_bonus']
  success=attempt and self.roll('disarm')<chance
  self.record('trap',name,level,u,attempt,chance,success)
  if not success and float(d.get('health',0))<0:self.native(u,'hurt_pct',-bp(d['health']))
  for fx in d['ok'if success else 'fail']:
   if self.unit(u)['alive']:self.fx(u,fx)
  if not success:self.comment(u,'comment_trap_triggered')
  if not success and d.get('ambush')and self.live():self.ambush('trap')
 def resolve_event(self,op,*v):
  e=self.queue[0];r=self.road;prop=e['prop'];p=e['pos']
  need(p==r.pos and (p not in r.spent or op=='withdraw_special'),'spent')
  if op=='skip':self.deferred[p]=self.queue.pop(0);return
  if op=='turnback':self.queue.pop(0);self.move(r.previous);return
  if op=='withdraw_special':self.queue.pop(0);self.end('abandoned');return
  if op=='touch':
   u,k=v;force=e['forced']
   if force:need(u==force['holder']and not k,'forced')
   tool=tool_name(k)if k else ''
   if k:self.spend(k,1,'curio')
   pool=[d for d in self.cfg['curios']if d['id']==prop and d['tool']==tool]
   if not pool and k:self.record('wrong tool',prop,k);return
   self.branch(u,self.pick(pool,'branch/'+prop,lambda x:1 if x['weight']=='' else x['weight']),bool(force and force['keep']))
   self.opened[p]=dict(prop=prop,operation='open' if r.g['contents'][p]['kind'].endswith('treasure')or self.cfg.get('container_types',{}).get(prop)=='treasure' else 'touch')
   self.comment(u,'comment_curio_interaction')
  elif op in ('disarm','trigger'):self.trap(v[0],prop,op=='disarm')
  elif op=='clear':self.spend(v[0],1,op)
  elif op=='dig':
   rule=self.cfg['baseProps']['obstacle']
   for u in self.live():
    if rule['health']<0:self.native(u,'hurt_pct',-bp(rule['health']))
    for effect in rule['fail_effects']:
     if self.unit(u)['alive']:self.fx(u,effect)
   self.torch(pct(rule['torchlight']))
  elif op in ('ration','starve'):
   eat=op=='ration'
   self.feed(dict(type=op,rations_per=int(eat),healing=self.rules['hallway_hunger_HPrestore']if eat else -self.rules['hallway_hunger_starve_HPdmg'],stress=0 if eat else self.cfg.get('hunger_stress',20)),False)
  else:raise ValueError(op)
  self.queue.pop(0);self.record('resolved',p,op)
  if not self.queue or op=='touch':r.spent.add(p)
 def arrived(self):
  r=self.road;p=r.pos
  if r.pending:return
  if r.g['cells'][p][2]and p not in self.checked:self.scout();self.checked.add(p)
  if p not in r.spent and p in r.g['contents']:self.event(r.g['contents'][p])
 def exposed(self):
  r=self.road
  return {k:('spent'if k in r.spent else v['kind'].removeprefix('guarded_')if k in self.cleared else v['kind'])for k,v in r.g['contents'].items() if r.visible(k)and (k in r.seen and k not in self.unknown or k in self.scouted)}

