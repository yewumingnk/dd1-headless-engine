from registry71 import D,load
policy=load(D/'policies.json')
dispatch=load(D/'dispatch.json')
def regions(active,link,tier,done,recurring,foreign):
 return [p for p,r in policy['specs'].items() if r['module']in active and p in link['sources'] and r['tier']==tier and link['sources'][p]['local']!=foreign and (not r['only'] or recurring) and set(r['quests'])<=set(done) and r['weight']>0]
def legal(f,area,tier,kind,state):
 if f.get('wave_source') or f['area']!=area or f['tier']!=tier or f['kind']!=kind or f['weight']<=0:return False
 c=f['condition']
 if 'infestation_activity_level'in c and state.get('activity')not in c['infestation_activity_level']:return False
 if not int(c.get('min_vampire_heroes',[0])[0])<=state['infected']<=int(c.get('max_vampire_heroes',[4])[0]):return False
 if not set(c.get('plot_quest_requirement',[]))<=set(state['done']):return False
 if not set(c.get('completed_flashback_id',[]))<=set(state['flash']):return False
 if state.get('ambush')and c.get('can_be_ambush')==['false']:return False
 route=c.get('random_dungeon_roaming_id',[''])[0]
 if route and (state['roaming'].get(route)!=area or route in state['placed']):return False
 return state['counts'].get(f['id'],0)<int(c.get('limit',[2147483647])[0])
def routes(game,forms):
 week=game.t.s['week'];out=game.story.setdefault('wander',{})
 for f in forms.values():
  c=f['condition']
  if not c.get('random_dungeon_roaming_id') or not set(c.get('plot_quest_requirement',[]))<=set(game.story['done']):continue
  k=c['random_dungeon_roaming_id'][0]
  if out.get(k,{}).get('week')==week:continue
  zones=sorted({z['area']for z in forms.values() if z['condition'].get('random_dungeon_roaming_id')==[k]})
  out[k]=dict(week=week,area=game.t.pick('roaming',zones))
 return {k:v['area']for k,v in out.items() if v['week']==week}
def ordinary(game,forms,activity,base):
 if game.plot or not forms:return
 area,tier=game.road.g['pool'].split('.');tier=int(tier)
 state=dict(activity=activity,infected=sum(bool(game.stage_of(u))for u in game.party),done=game.story['done'],flash=game.g.db.get('flashback',{}).get('done',[]),roaming=routes(game,forms),counts={},placed=[])
 graph=game.road.g
 for cell,e in sorted(graph['contents'].items()):
  if not e.get('encounter',{}).get('scene'):continue
  kind='room'if graph['cells'][cell][2]else 'hall'
  pool=[f for f in forms.values() if legal(f,area,tier,kind,state)]
  if not pool:continue
  weight=sum(row[0]for row in base[graph['pool']+'/'+kind])/10000
  f=game.pick([dict(weight=weight,id=None)]+pool,'conditional/'+kind,lambda x:x['weight'])
  if f['id'] is None:continue
  uid=f['id'];state['counts'][uid]=state['counts'].get(uid,0)+1
  state['placed'].extend(f['condition'].get('random_dungeon_roaming_id',[]))
  e['encounter']=dict(uid=uid,scene=uid,line=f['line'])
  game.record('conditional',cell,uid)
def wave_draw(game,forms,w,s,step):
 host,tier=game.road.g['pool'].split('.');tier=int(tier)
 link=dispatch['bindings'][s['quest']]
 if (host,tier)!=(link['host'],link['tier']):raise ValueError('wave ownership')
 kind=step.get('type','mash');key=[s['group'],s['part']]
 recurring=s['group']>=len(w['intro_wave_groups'])
 if s.get('cursor')!=key:
  remote=kind=='space'
  if kind=='miniboss':
   remote=game.roll('space miniboss')<w['space_miniboss_chance']
  sources=regions(game.g.enabled,link,tier,game.story['done'],recurring,remote)
  if kind=='miniboss':
   sources=[p for p in sources if any(f.get('owner_host')==host and f['source']==p and f['kind']==('localminiboss'if remote else 'miniboss')for f in forms.values())]
  if not sources:return None
  p=game.pick(sources,'wave source',lambda p:policy['specs'][p]['weight'])if len(sources)>1 else sources[0]
  s.update(cursor=key,source=p,family=('localminiboss'if remote else 'miniboss')if kind=='miniboss'else 'mash'if remote else kind)
 cfg=policy['specs'][s['source']]
 if s['source']not in regions(game.g.enabled,link,tier,game.story['done'],recurring,not link['sources'][s['source']]['local']):return None
 pool=[f for f in [*forms.values(),*policy['ghost']] if f.get('owner_host',host)==host and f['source']==s['source']and f['kind']==s['family']and f['weight']>0]
 if kind=='boss':
  match=[f for f in pool if f['condition'].get('background')==[step.get('background')]]
  if not match:return None
  pool=match
 if not pool:return None
 f=game.pick(pool,'wave',lambda x:x['weight'])
 game.record('wave_pick',key,s['source'],f['line'],f['id'])
 return f
