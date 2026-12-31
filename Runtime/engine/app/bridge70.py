from engine import *
from adapter import Route66
import atlas,math
from pathlib import Path
ROOT=Path(__file__).resolve().parent.parent/'story'
DB=read(ROOT/'story.json');POL=read(ROOT/'rules.json');P=DB['plots'];SC=DB['scenes']
STAMP66=key([STAMP,sha(BINARY66),sha(ROOT/'story.json'),POL,sha(ROOT/'adapter.py'),sha(ROOT/'engine.py')])
assert DB['maps']==sha(ROOT.parent/'maps/data/fixed.json')
MAPS=atlas.rules()
def reward(v):
 q=v['quest'];rw=q['completion_reward'];items=list(rw['items_definition']['items'].values())
 return dict(plot=v['id'],region=q['dungeon'],kind=q['type'],difficulty=q['difficulty'],length=q['length'],goal=q['goal_ids'][0],
   prize=None,xp=rw['resolve_xp'],wallet={'gold':sum(x['amount']for x in items if x['type']=='gold')},
   heirlooms={x['id']:x['amount']for x in items if x['type']=='heirloom'},items=[x for x in items if x['type'].startswith('trinket')])
class Board(Calendar):
 def board(self):
  super().board();self.refresh()
 def eligible(self,k):
  if not super().eligible(k):return False
  for ev in json.loads(EVENTS[k]['effects']):
   if ev['type']=='plot_quest' and ev['string_data'] in self.game.story['done'] and not P.get(ev['string_data'],{}).get('rule',{}).get('is_repeatable'):return False
  return True
 def refresh(self):
  story=self.game.story;seen=story['done'];eligible=[];zones=set()
  for i,z in P.items():
   v=z['rule'];q=v['quest'];zone=q['dungeon']
   if i in seen and not v['is_repeatable']:continue
   if v.get('plot_quest_dependency') and v['plot_quest_dependency'] not in seen:continue
   if v.get('is_generated_by_event') and i not in story['events']:continue
   if v.get('trinket_retention_count') and len(self.lost(v))<v['trinket_retention_count']:continue
   if self.level(zone)<v['dungeon_level']:continue
   if not q.get('map_name'):
    if zone in zones:continue
    zones.add(zone)
   eligible.append(i)
  self.special=eligible
 def lost(self,v):
  rar=['very_common','common','uncommon','rare','very_rare','ancestral','darkest_dungeon','crow'];g=self.game.g
  return [i for i,z in g.eq['records'].items() if z['place']=='lost' and g.items[z['key']]['rarity'] in rar[rar.index(v['trinket_retention_minimum_rarity']):]]
 def advance(self,m,receipt):
  g=self.game.g;s=self.s;party=receipt['party'];success=receipt['result']=='completed'
  self.project()
  for u in receipt['dead']:self.graves[u]=self.game.raid
  if success:s['done']+=1
  if success and (not m.get('plot') or P[m['plot']]['rule']['completion_dungeon_xp']):
   z=m['region'];self.regions[z]=self.regions.get(z,0)+self.cfg['xp'][m['length']]
   s['highest']=max(map(self.level,self.regions))
  if not receipt['advance']:self.refresh();return
  g.week();s['week']+=1;active=self.event_draw(m,success);s['week']-=1
  rest=sum(BUFFS[x['string_data']]['amount'] for x in self.event_rows('idle_buff'))
  for u,h in s['roster'].items():
   if not h['alive'] or u in party or not self.idle(u):continue
   h['stress']=max(0,h['stress']-money(self.cfg['rest'],rest))
   for n in self.event_values('idle_resolve_level',h['role']):
    h['level']=min(6,h['level']+int(n));h['xp']=max(h['xp'],self.cfg['levels'][h['level']])
  self.settle_week(party,[s['roster'][u]['level'] for u in receipt['dead']],active)
  self.sync('week');self.board()
  self.pending=next(iter(active),'')
  self.revive=[]
  for x in self.event_rows('dead_recruit'):self.revive=self.sample('revive',sorted(self.graves),int(x['number_data']))
  self.after_events()
 def after_events(self):
  g=self.game.g
  for x in self.event_rows('plot_quest'):self.invite(x['string_data'])
  for occurrence in dict.fromkeys(self.s.get('active',[])+([self.pending]if self.pending else [])):
   if occurrence not in POL['events']:continue
   if occurrence in self.s.setdefault('event_receipts',{}).setdefault(str(self.s['week']),[]):continue
   self.s['event_receipts'][str(self.s['week'])].append(occurrence)
   self.invite(POL['events'][occurrence])
   for ev in json.loads(EVENTS[occurrence]['effects']):
    if POL['event_types'].get(ev['type'])=='storage_loss':
     storage=sorted(i for i,z in g.eq['records'].items() if z['place']=='stock' and g.items[z['key']]['kind']=='trinket')
     selected=self.sample('event_storage',storage,min(len(storage),int(ev['number_data'])))
     for i in selected:g.eq['records'][i]['place']='lost'
     self.game.story['storage'].append([occurrence,selected]);self.project()
  self.refresh()
 def invite(self,i):
  if i in P and i not in self.game.story['events']:self.game.story['events'].append(i)
 def ignore(self,i,field):
  removed=[]
  for req in P[i]['rule'][field]:
   for _ in range(req['amount']):
    prerequisites={parent for owned in self.s['upgrades'] for parent in self.trees[owned.split('@')[0]][owned.split('@')[1]]['need']}
    choices=[k for k in self.s['upgrades'] if req['upgrade_tag']=='building' and k.split('.')[0] in BUILDINGS and k not in prerequisites]
    if not choices:break
    k=self.pick('downgrade',sorted(choices));self.s['upgrades'].remove(k);removed.append(k)
  self.game.g.eq['facilities']=self.s['upgrades'][:]
  self.game.story['penalties'].append([i,field,removed])
class Cycle(Route66,old.Cycle):
 @property
 def plot(self):return P.get((self.offer or {}).get('plot'))
 def permit(self,u,o):
  if o and o['region'] in POL['retire_zones'] and u in self.story['retired'] and POL['return_policy']=='strict':return False
  return super().permit(u,o)
 def use_menu(self,combat=False):
  if combat and self.frame['state']['actor']>len(self.party):return []
  return super().use_menu(combat)
 def available(self):
  if self.phase=='ending':return []
  if self.stopped:return []
  a=super().available()
  if self.phase=='town':
   a=[x for x in a if x[0]!='special']
   for i in self.t.special:
    if all(self.permit(u,reward(P[i]['rule']))for u in self.party):a.append(['accept',i,self.t.s['week']])
   if self.plot:
    a=[x for x in a if x[0]!='depart' or self.offer['plot'] in self.t.special and all(self.permit(u,self.offer) for u in self.party)]
  if self.plot and self.phase=='field':
   if self.exit_available() and not self.tray and not self.browse:return [['return_unmet']]
   if not self.context['can_retreat']:a=[v for v in a if v[0]!='abandon']
   r=self.road
   if self.goal['type']=='activate' and not self.goal['starting_items'] and r.pos in r.g['goals'] and r.pos not in self.interacted and any(x[0]=='bag'for x in a) and not self.queue:
    a.append(['activate',r.pos,self.goal['data']['curio_name']])
  return a
 def exit_available(self):
  return (not self.context.get('can_retreat',True) and not self.complete() and bool(self.live()) and bool(self.log)
          and self.log[-1].get('outcome')=='won' and any(f.startswith('escape:')for f in self.log[-1]['facts']))
 def observe(self):
  if self.phase=='ending':return dict(phase=self.phase,actions=[],session=self.session,revision=len(self.tape),ending=deepcopy(self.story['ending']))
  x=super().observe()
  if self.phase=='town':
   x.update(plots=[dict(reward(P[i]['rule']),event=i in self.story['events'],eligible=['accept',i,self.t.s['week']]in x['actions'])for i in self.t.special],completed=list(self.story['done']),retired=list(self.story['retired']))
  if self.plot:
   x['plot']=self.offer['plot']
   if self.phase in ('town','market'):x['warning']={k:self.plot['rule'][k]for k in ['can_retreat','retreat_party_kill_count','suggested_trinkets','has_quest_select_warnings','has_provision_warnings']}
  if self.plot and 'warning'in x:
   x['warning']['missing']={v['trinket_id']:max(0,v['amount']-sum(1 for u in self.party for _,_,z in self.g.owned(u) if z['id']==BASE_ITEMS[v['trinket_id']]))for v in self.context_for_warning()}
  if self.phase=='town':x['bonus_next_completion']=list(self.story['bonus'])
  if 'map' in x:
   m=x['map'];visible=set(m['visited'])|self.scouted|self.scout_map|{i for i in self.road.g['links'][self.road.pos] if self.road.visible(i)}
   m['cells']={k:v for k,v in m['cells'].items() if k in visible}
   m['edges']=[t for t in m['edges'] if set(t)<=visible]
  if self.stopped:x['unsupported']=dict(cell=self.stopped['cell'],reason='unbound field interaction')
  return x
 def context_for_warning(self):return self.plot['rule']['suggested_trinkets']
 def apply(self,a,index):
  op=a[0]
  if op=='accept':
   self.offer=reward(P[a[1]]['rule']);self.selected=a[1]
   if self.plot['rule']['trinket_retention_count']:self.offer['lost']=self.t.lost(self.plot['rule'])
  elif op=='cancel' and self.plot:
   self.g.db=deepcopy(self.undo);self.catalog();self.phase='town';self.t.project()
  elif op=='activate' and len(a)==3:
   pos,prop=a[1:];self.interacted[pos]=dict(op=op,prop=prop);self.road.spent.add(pos)
  elif op=='return_unmet':self.end('unmet')
  elif op=='open' and self.story['ending']:self.phase='ending'
  else:
   super().apply(a,index)
   if op in ('ack','revive') and self.phase=='blocked':self.phase='town';self.blocked=''
   if op=='calendar' and self.story['ending']:self.phase='ending'
   return
  self.tape.append(a[:])
 def prepare(self):
  self.context=self.plot['rule'] if self.plot else {}
  q=self.context.get('quest',{})
  self.lighting=self.cfg['lights'][q.get('torch_setting','default')]
  self.rules.update(self.cfg['profiles'][q.get('raid_rules_override','default')])
  super().prepare()
  for item in self.context.get('additional_provisions',{}).get('items',{}).values():self.give(ident(item),item['amount'],'plot')
 def deploy(self):
  self.marks=[];self.relocations=[]
  if self.plot:
   self.flags=dict(trait=False,deaths_door=False);self.plot_deploy();self.xp_bonus=0;self.history[-1]['special64']={}
   for u in self.party:
    for i in self.ring[u].get('town_buffs',[]):
     self.cfg['buffs'][i]=[BUFFS[i]];self.buff(u,i,quest=True)
   for x in self.t.event_rows('embark_party_buff'):
    i=x['string_data'];b=BUFFS[i]
    if b['rule_type']=='in_dungeon' and b['rule_data']['string']!=self.offer['region']:continue
    if b['stat_type']=='resolve_xp_bonus_percent':self.xp_bonus+=bp(b['amount']);continue
    self.cfg['buffs'][i]=[dict(b,rule_type='always')]
    for u in self.party:self.buff(u,i,quest=True)
   self.track_flags()
  else:super().deploy()
  self.history[-1]['invitations']=list(self.story['events'])
 def layout66(self,o):
  q=self.context['quest']
  if q.get('map_name'):return dict(fixed=q['map_name']+'.dm',offer=o['plot'])
  row=next(x for x in MAPS['layouts']if x['quest_type']==o['kind'] and x['dungeon_type']==o['region'] and MAPS['lengths'].index(x['size'])+1==o['length'])
  return dict(line=int(row['line']),level=o['difficulty'],seed=self.draw,offer=o['plot'])
 def bind66(self,r):
  g=r.g;g['pool']=self.plot['pool'];aliases=self.plot['aliases']
  if self.goal['type']=='explore_room':g['needed']=math.ceil(len(g['goals'])*self.goal['data']['percentage'])
  if '$boss' in aliases:g['contents'][g['end']]=dict(native_group='$boss')
  for k,e in g['contents'].items():
   label=e.get('native_group') or e.get('encounter',{}).get('uid')
   if label:
    uid=aliases.get('cell/'+k,aliases.get(label));need(uid,'unbound '+str(label))
    e.update(kind='battle',encounter=dict(uid=uid,scene=uid))
   if label and str(e.get('prop')) in POL['props'] and not e.get('objective'):
    e.update(kind='guarded_curio',prop=POL['props'][str(e['prop'])])
   if e.get('objective'):e.update(kind='objective',prop=e['objective'])
   elif e['kind']=='fixed':
    kind=POL['map_content'].get(str(e.get('code')),'unknown')
    code=str(e.get('prop') or e.get('obstacle') or '')
    prop=POL['props'].get(code,code)
    pool=MAPS['props'].get(self.offer['region']+'/'+kind+'s',[])
    if not prop and len(pool)==1:prop=pool[0][1]
    e.update(kind=kind,prop=prop)
  r.mode='walk';r.pending=None;r.spent.clear();r.events.clear();r.trigger()
 def scene64(self,uid):
  if uid not in SC:return super().scene64(uid)
  z=SC[uid];need(z['quest']==self.offer['plot'],'foreign plot')
  return dict(id=uid,light_bp=10000,mission=dict(pool=self.plot['pool'],origin=dict(uid=uid,types=z['names'])))
 def repopulate(self,k):
  if not self.plot:super().repopulate(k)
 def ambush(self,why):
  if not self.plot:return super().ambush(why)
  pool=[SC[i] for k,i in self.plot['aliases'].items() if k.startswith('night/')]
  if pool:uid=self.pick(pool,why,lambda x:x['chance'])['id']
  else:
   rows=MAPS['pools'].get(self.road.g['pool']+'/room',[])
   if not rows:self.stopped=dict(cell=self.road.pos,request=why);return
   uid=self.plot['aliases'][self.pick(rows,why,lambda x:x[0])[1]]
  self.night=dict(uid=uid,scene=uid,cause=why);self.record('ambush',why,uid)
  if why=='night':self.torch(round(self.rules['ambush_torch_reduction']*100))
 def scout(self,*a,**kw):
  if self.context.get('is_scouting_enabled',True):super().scout(*a,**kw)
 def arrived(self):
  if not self.plot or not self.context['quest'].get('map_name'):return super().arrived()
  r=self.road;e=r.g['contents'].get(r.pos,{})
  if e.get('kind')=='door':r.spent.add(r.pos);return
  if not r.pending and 'code'in e and (e.get('kind')=='unknown' or e.get('kind','').endswith('curio') and e['prop'] not in self.cfg['tags'] or e.get('kind')=='trap' and not e.get('prop')):
   self.stopped=dict(cell=r.pos,request=e);return
  if not r.pending:Session.arrived(self)
 def combat(self,index=None):
  if not self.plot:return super().combat(index)
  self.plot_combat(index);self.track_flags()
 def progress(self):
  if self.goal['type']=='kill_monster':
   d=self.goal['data'];return sum(k in d['monster_class_ids'] for k in self.marks),d['amount']
  return super().progress()
 def facts66(self,rec):
  if 'counted' in rec:return
  if self.frame['state']['status']!='running':
   rec['counted']=True
   self.marks.extend(f.split(':')[1]for f in rec['facts']if f.startswith('death:'))
 def relocate(self,rec):
  r=self.road;before=r.pos
  dest=self.pick(sorted(k for k,v in r.g['cells'].items() if v[2] and k!=before and r.visible(k)),'teleport')
  self.relocations.append([before,dest,len(self.log),self.counter]);self.record('teleport',before,dest)
  self.clock('return_room' if dest in r.seen else 'room');r.previous=None;r.pos=dest;r.trail=[dest];r.seen.add(dest);r.trigger();self.arrived()
 def distribute(self,m,r):
  ok=r['result']=='completed';g=self.g;v=self.context;story=self.story
  if not ok and not v.get('is_town_progression_goals_enabled',True):
   r['advance']=False
  for invitation in self.history[-1].get('invitations',[]):
   if invitation not in story['events']:continue
   if invitation!=m.get('plot'):
    if not r['advance']:continue
    self.t.ignore(invitation,'upgrade_tags_to_remove_on_ignore')
   story['events'].remove(invitation)
   r.setdefault('consumed_invitations',[]).append(invitation)
  if ok:r['applied_bonus']=dict(story['bonus'])
  if ok:self.xp_bonus+=sum(round(BUFFS[k]['amount']*10000)for k in story['bonus'])
  super().distribute(m,r)
  if ok:story['bonus'].clear()
  if not self.plot:return
  pid=m['plot'];r.update(plot=pid,grants=[],recovered=[],transits=deepcopy(self.relocations))
  if not ok:
   self.t.ignore(pid,'upgrade_tags_to_remove_on_failure')
   if all(self.ring[u]['base']['resolve_level']>=v['roster_buff_on_failure_minimum_party_resolve_level']for u in r['party']):
    for k in v['roster_buffs_to_apply_on_failure']:story['bonus'][k]=self.raid
  if ok:
   if pid not in story['done']:story['done'].append(pid)
   for x in m['items']+v['additional_trinket_completion_rewards']:
    for _ in range(x['amount']):
     pool=[k for k,j in sorted(BASE_ITEMS.items())if (k==x['id'] if 'id'in x else g.items[j]['rarity']==x['rarity']) and g.candidate(j)]
     if not pool:r.setdefault('unavailable',[]).append(x);continue
     item=self.pick(pool,'award');iid=g._spawn(BASE_ITEMS[item]);g.eq['records'][iid]['source']=self.raid;r['grants'].append([iid,item])
   if m['region'] in POL['retire_zones']:story['retired'].extend(u for u in r['party']if self.ring[u]['alive'] and u not in story['retired'])
   if v['is_roster_stress_cleared_on_completion']:
    for h in self.ring.values():
     if h['alive']:h['base'].update(stress=0,trait='')
   if pid in POL['terminal']:
    r['terminal_goal']=pid
  traits=v['party_quirks_to_apply_on_completion' if ok else 'party_quirks_to_apply_on_failure']
  if traits:
   for u in r['party']:
    h=self.ring[u]
    if not h['alive']:continue
    for k in self.pick(traits,'trait',lambda z:z['chance'])['quirk_ids']:
     if k in g.defs and k not in h['items']:
      slot=g.defs[k]['slot']
      if len(g.group(h,slot))<g.rules['caps'][slot]:g.attach(h,k,'quest',self.raid);r.setdefault('traits',[]).append([u,k])
      else:r.setdefault('trait_cap',[]).append([u,k])
  if v['trinket_retention_count'] and any('trinket_recovery_check' in b['facts']for b in self.log):
   for i in self.offer.get('lost',[])[:v['trinket_retention_count']]:
    z=g.eq['records'][i]
    if z['place']=='lost':z.update(place='stock',owner='',slot=None);r['recovered'].append(i)
  # Snapshot belongs to the outer settlement writer after status and gear classification.
 def digest(self):return key([super().digest(),self.story,self.marks,self.relocations,self.stopped])
 def checkpoint(self):
  with self.lock:
   x=dict(version=66,rules=STAMP66,session=self.session,seed=self.seed,tape=deepcopy(self.tape),digest=self.digest())
   return dict(body=x,sha=key(x))
 @classmethod
 def resume(cls,c,doc):
  x=doc['body'];need(doc['sha']==key(x) and x['version']==66 and x['rules']==STAMP66,'damaged save')
  game=cls(c,x['seed'],x['session']);game.replay(x['tape']);need(game.digest()==x['digest'],'state mismatch')
  return game
