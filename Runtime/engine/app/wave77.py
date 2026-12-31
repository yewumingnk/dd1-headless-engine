"""Scheduled encounter ownership. No parallel combat or cargo writer."""
import routes75 as routes
from copy import deepcopy
def register(field,configs):
 for k,c in configs.items():
  parent=c['template']
  if k in field['plots'] or parent not in field['plots'] or c['version']!=1:raise ValueError('wave namespace or version')
  link=deepcopy(routes.dispatch['bindings'][parent])
  if c['module']!=link['module'] or c['tier']!=link['tier']:raise ValueError('wave dependency')
  link.update(host=c['host'],sources={p:dict(local=True)for p in c['sources'] if p in link['sources']})
  if not link['sources'] or len(link['sources'])!=len(c['sources']):raise ValueError('wave inputs')
  routes.dispatch['bindings'][k]=link
  item=field['plots'][k]=deepcopy(field['plots'][parent]);item['id']=k
  q=item['quest'];q['dungeon']=link['host'];q['wave_params'].update(c['parameters'])
def start(g):
 pid=g.offer['plot'];link=routes.dispatch['bindings'][pid]
 g.wavebook=dict(quest=pid,host=link['host'],module=link['module'],version=link['version'],raid=g.raid,group=0,part=0,kills=0,threshold=0,battles=0,total=0,credit={},events=[],due={},pause=None)
def step_at(w,s):
 intro=w['intro_wave_groups'];loop=w.get('recurring_wave_groups',[])
 i=s['group']
 if i<len(intro):row=intro[i]
 elif loop:row=loop[(i-len(intro))%len(loop)]
 else:return None,False
 steps=row['wave_infos']
 return steps[s['part']],s['part']==len(steps)-1
def eligible_modifiers(g):
 s=g.wavebook
 return [v for v in routes.dispatch['modifiers'] if v['module']==s['module'] and v['id'] in g.context.get('potential_quest_modifiers',[]) and s['total']>=v['condition_number_data']]
def bonus(entries,buffs,n):
 rates=[buffs[b]['amount'] for worn in entries.values()for _,item in worn for b in item.get('buffs',[]) if buffs.get(b,{}).get('stat_type')=='shard_reward_percent'and buffs[b]['rule_type']=='always']
 return round(n*sum(rates))
def plan(g,forms):
 s=g.wavebook;w=g.wave();step,_=step_at(w,s)
 if step is None:
  if not g.complete():g.stopped=dict(cell=g.road.pos,request='exhausted group')
  return
 if not s['threshold']:
  a,b=step['killRange'];s['threshold']=g.pick(list(range(a,b+1)),'wave limit')
 selected=[];left=s['threshold']-s['kills']
 while left>0:
  f=routes.wave_draw(g,forms,w,s,step)
  if not f or not f['id']:
   g.stopped=dict(cell=g.road.pos,request='wave pool' if not f else [f['source'],f['line'],f['names']]);return
  take=len(f['names']) if not selected else min(left,len(f['names']))
  selected.append(dict(scenario=f['id'],take=take));left-=take
  if s['family']!='mash':break
 candidates=eligible_modifiers(g)
 if candidates and 'modifier'not in s:s['modifier']=g.pick(candidates,'wave modifier')['index']
 s['battles']+=1
 uid=selected[0]['scenario']
 g.night=dict(uid=uid,scene=uid,cause='wave',reserves=selected[1:])
 s['events'].append(dict(battle=s['battles'],cursor=s['cursor'][:],threshold=s['threshold'],source=s['source'],family=s['family'],plan=selected,rng=g.counter))
DEFAULT_CREDIT=routes.load(routes.D/'credit78.json')
def credit(g,width):
 s=g.wavebook;rec=g.log[-1];w=g.wave()
 if s['raid']!=g.raid:raise ValueError('stale wave')
 exclude=routes.policy['specs'][s['source']]['exclude']
 gates=w.get('credit_rules',DEFAULT_CREDIT)
 if set(gates)!=set(DEFAULT_CREDIT):raise ValueError('incomplete credit rules')
 rec.setdefault('drop_facts',[])
 # Terminal loot/excluded carry the final definition and instance even for ordinary
 # deaths lacking a special death fact. Join, linked exit and phase are not kills.
 terminal={}
 for fact in rec['facts']:
  if not fact.startswith(('loot:','excluded:')):continue
  flag,k,i=fact.split(':')
  if terminal.setdefault(i,(flag,k))!=(flag,k):raise ValueError('conflicting terminal owner')
 for i,(flag,k) in terminal.items():
  token=str(s['battles'])+'/'+i
  if token in s['credit']:continue
  tags=dict(loot_origin=flag=='loot',countable=k not in exclude,always=True,never=False)
  decisions={op:all(tags[t]for t in terms)for op,terms in gates.items()}
  row=s['credit'][token]=dict(unit=k,eligible=decisions['progress'],shards=0,flag=flag,rights=decisions)
  if decisions['record']:s.setdefault('kills_recorded',[]).append(token)
  if decisions['drop']:rec['drop_facts'].append('loot:'+k+':'+i)
  if decisions['progress']:s['kills']+=1;s['total']+=1
  if decisions['shard']:
   n=width.get(k,1)
   role='boss' if s['family'] in ('boss','miniboss','localminiboss') and k==g.wave_leader else 'double' if n>=2 else 'single'
   lo,hi=w[role+'_shard_rewards']
   row['shards']=g.pick(list(range(lo,hi+1)),'shards')
   s['due']['shard']=s['due'].get('shard',0)+row['shards']
def transition(g):
 s=g.wavebook;w=g.wave();q=g.context['quest'];step,last=step_at(w,s)
 e=s['events'][-1]
 if 'end'in e:return
 e.update(end=g.log[-1]['outcome'],total=s['total'],rng_end=g.counter)
 if e['end']!='won':return
 if s['kills']<s['threshold']:return g.next_wave()
 s.update(kills=0,threshold=0,part=s['part']+1)
 if last:
  rewards=q.get('threshold_rewards',{})
  if rewards:
   j=min(s['group'],len(rewards)-1);rw=rewards[str(j)]
   for item in rw['threshold_loot']['items'].values():
    k=item['id'] or item['type'];n=item['amount']
    if item['type']=='shard':n=round(n*w.get('threshold_shard_reward_multiplier',1)**(s['group']-j))
    s['due'][k]=s['due'].get(k,0)+n
   e['bonus']=deepcopy(s['due']);s['grade']=j
  s.update(group=s['group']+1,part=0)
 if g.complete():return
 prop=step.get('curio','')
 for group in w.get('curio_groups',[]):
  if prop==group['name']:
   prop=g.pick(group['curios'],'interlude');break
 s['pause']=dict(prop=prop);e['pause']=prop
def between(g):
 return g.phase=='field' and g.wave() and getattr(g,'wavebook',None) and g.wavebook['pause'] is not None and not (g.tray or g.camp or g.night or g.queue or g.browse)
def options(g):
 s=g.wavebook;prop=s['pause']['prop']
 a=[['continue_wave',s['battles']]]
 if prop:
  from events57 import tool_name
  tools={v['tool'] for v in g.cfg['curios'] if v['id']==prop}
  for u in g.live():
   if ''in tools:a.append(['wave_use',s['battles'],u])
   for k in sorted({g.row(i)['key']for i in g.shelf.values()}):
    if '/'in k and tool_name(k)in tools:a.append(['wave_use',s['battles'],u,k])
 if g.context['can_retreat']:a.append(['abandon'])
 return a
def interact(g,a):
 s=g.wavebook
 if a[0]=='continue_wave':
  s['pause']=None;g.next_wave();return
 prop=s['pause']['prop']
 from events57 import tool_name
 tool=tool_name(a[3]) if len(a)>3 else ''
 if tool:g.spend(a[3],1,'interlude')
 pool=[v for v in g.cfg['curios'] if v['id']==prop and v['tool']==tool]
 v=g.pick(pool,'interlude/'+prop,lambda x:float(x['weight'] or 1))
 g.branch(a[2],v);s['events'][-1]['used']=[prop,a[2],v['uid']];s['pause']['prop']=''
def book(g,m,r,wallet,buffs):
 s=g.wavebook
 if s['raid']!=r['id']:raise ValueError('wave receipt')
 if s['due'].get('shard') and r['result']!='wiped':
  extra=bonus(g._return_gear,buffs,s['due']['shard'])
  if extra:s['equipment_bonus']=extra;s['due']['shard']+=extra
 r['wave']=deepcopy(s)
 if r['result']!='wiped':wallet(g.g,'wave',currency=s['due'],raid=r['id'])
 q=g.context['quest']
 if s.get('grade',-1)>=q.get('completion_threshold',float('inf')) and r['result']=='abandoned':
  rw=q['threshold_rewards'][str(s['grade'])]
  m=deepcopy(m);m.update(xp=rw['resolve_xp'],heirlooms={},wallet={'gold':0})
  for item in rw['items_definition']['items'].values():
   if item['type']=='gold':m['wallet']['gold']+=item['amount']
   else:m['heirlooms'][item['id']]=item['amount']
  r.update(exit_reason=r['result'],result='completed',advance=True)
 return m
def displace(g,r):
 status=g.context.get('death_override',{}).get('status')
 if not status or not r['dead']:return
 rules=routes.dispatch['returns'][g.wavebook['module']]
 p=status+'_'
 v=next(x for x in rules if p+'missing_duration'in x)
 history=g.g.eq['history']
 token,=[k for k,v in history.items()if k.startswith('@death/')and v['command']['args']['timeline']==r['id']]
 row=history[token]
 if set(x['uid']for x in row['result']['casualties'])!=set(r['dead']):raise ValueError('displacement ownership')
 # Preserve original terminal facts and loss moves. Only permanent deaths use the tombstone invariant.
 history['displacement/'+r['id']]=history.pop(token)
 row['command']['operation']='displacement'
 r['missing']=r['dead'][:];r['dead']=[]
 for u in r['missing']:
  r['individual'][u].update(alive=True,disposition=status)
  h=g.ring[u];h.update(alive=True,away=v[p+'missing_duration'])
  h['base'].update(hp=h['max_hp'],stress=int(v[p+'stress']),trait=v[p+'affliction_id'],scar=False,heart_injury=False,heart_recovery=False)
  g.story.setdefault('displacements',{})[u]=dict(status=status,raid=r['id'],severity=v[p+'affliction_severity'],duration=v[p+'missing_duration'])
  g.g._sync(u)
