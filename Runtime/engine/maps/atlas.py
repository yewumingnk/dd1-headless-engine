"""Trusted data compiler and headless spatial rules. Public observations live in field.py."""
from pathlib import Path
from collections import defaultdict,Counter,deque
from functools import lru_cache
import random,json,hashlib,csv,struct,math,itertools
D=Path(__file__).resolve().parent
R=D.parent
B=R/'objects'
RAID=R/'events/raid'
G=D/'offline'
def read(p):return json.loads(Path(p).read_bytes())
def encode(x):return json.dumps(x,sort_keys=True,separators=(',',':'),ensure_ascii=False,allow_nan=False)
def key(x):return hashlib.sha256(encode(x).encode()).hexdigest()
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def save(p,x):Path(p).write_text(encode(x),'utf8')
def table(p):
 with Path(p).open(encoding='utf-8-sig',newline='') as f:return list(csv.DictReader(f,delimiter='\t'))
def need(x,msg):
 if not x:raise ValueError(msg)
def graph(title,entry,end=None):
 return dict(schema=1,name=title,entry=entry,end=end,cells={},links={},contents={},gates={},goals=[],hidden={},draws={})
def put(g,k,pt,room=False):
 need(k not in g['cells'],'duplicate cell')
 g['cells'][k]=[pt[0],pt[1],room];g['links'][k]=[]
def edge(g,a,b,gate=0):
 need(a!=b and b in g['cells'],'invalid edge')
 if b not in g['links'][a]:g['links'][a].append(b)
 if gate:g['gates'].setdefault(a,{})[b]=gate
def link(g,a,b,gate=0):edge(g,a,b,gate);edge(g,b,a,gate)
def bfs(adj,start):
 dist={start:0};q=deque([start])
 while q:
  u=q.popleft()
  for w in adj[u]:
   if w not in dist:dist[w]=dist[u]+1;q.append(w)
 return dist
def path(adj,a,b):
 rev=bfs(adj,b);need(a in rev,'unreachable')
 out=[]
 while a!=b:
  a=next(v for v in adj[a] if rev[v]==rev[a]-1);out.append(a)
 return out
def validate(g):
 cells=g['cells'];adj=g['links']
 need(cells.keys()==adj.keys() and g['entry'] in cells,'missing entry')
 need(not g['end'] or g['end'] in cells,'missing end')
 for a,ns in adj.items():
  need(len(ns)==len(set(ns)) and all(b!=a and a in adj[b] for b in ns),'asymmetric link '+a)
  ns.sort()
 need(len(bfs(adj,g['entry']))==len(cells),'disconnected')
 need(g['contents'].keys()<=cells.keys() and set(g['goals'])<=cells.keys(),'dangling content')
 for a,row in g['gates'].items():
  for b,t in row.items():need(b in adj[a] and g['gates'][b][a]==t,'gate mismatch')
 visible={a:[b for b in ns if b not in g['hidden']]for a,ns in adj.items() if a not in g['hidden']}
 reach=bfs(visible,g['entry'])
 need(len(reach)==len(visible) and all(x in reach for x in g['goals']),'secret required')
 return g
def ident(x):
 if isinstance(x,int):return x.to_bytes(4,'little',signed=x<0).decode('ascii')
 return x
def point(t):
 v=t['mappos']
 return (v['x'],v['y']) if isinstance(v,dict) else struct.unpack('<ff',bytes.fromhex(v))
def fixed(name,raw):
 meta=raw['meta'];areas=raw['areas']
 e=ident(meta['entrance_id']);end=meta['final_room_id']
 end=ident(end) if end else None
 g=graph(name,e+'/0',end+'/0' if end and end!='none' else None)
 g['doors']=[]
 g.update(origin=raw['sha256'],ports=[],template=name,auto_doors=[],tiles={})
 for a,r in areas.items():
  for n,t in r['tiles'].items():
   i=int(n[4:]);u=f'{a}/{i}';put(g,u,point(t),r['kind']==0)
   g['tiles'][u]={k:t[k] for k in ('type','sidepos','light','hd_always_accessible','crit_scout','knowledge','mash_type','mash_index','content') if k in t}
   if t['type']==2:g['doors'].append(u)
   if t.get('hd_always_accessible'):g['auto_doors'].append(u)
   if t['content'] or t.get('mash_name') or t.get('cur'):
    ev=dict(kind='fixed',code=t['content'],cur=t.get('cur'),prop=t.get('curio_prop'),trap=t.get('trap'),obstacle=t.get('obstacle'))
    if t.get('mash_name'):ev['native_group']=t['mash_name']
    if name=='checkpoint' and t.get('mash_index',-1)>=0:ev['pending']='original_mash_index'
    if name=='start' and t.get('mash_index',-1)>=0:ev['native_group']='tutorial_'+str(t['mash_index']+1)
    if t.get('cur')==551778230 and name in ('DD_map2.dm','DD_map3.dm'):
     ev['objective']='beacon' if name=='DD_map2.dm' else 'teleporter';g['goals'].append(u)
    g['contents'][u]=ev
 for a,r in areas.items():
  def port(src,n,t):
   if t['area_to']=='none':return
   dst=ident(t['area_to'])+'/'+str(t['tile_to']);gate=t['type'];edge(g,src,dst,gate)
   g['ports'].append([src,n,dst,gate,t.get('implied')])
   if gate==2:
    room=src if g['cells'][src][2] else dst
    g['hidden'][room]=dst if room==src else src
  for n,t in r.items():
   if n.startswith('door'):port(a+'/0',n,t)
  for n,t in r['tiles'].items():
   i=int(n[4:]);u=f'{a}/{i}'
   if i:link(g,f'{a}/{i-1}',u)
   if t['type']==2 or t['door_to']['type']!=0:port(u,'door_to',t['door_to'])
 if name in ('DD_map1.dm','DD_map4.dm'):
  g['contents'].setdefault(g['end'],dict(kind='fixed'))['native_group']='dd_boss_'+name[-4];g['goals'].append(g['end'])
 if name=='tutorial_crypts.dm':
  g['marker']='rooB/0';g['goals']=[k for k,v in g['cells'].items() if v[2]];g['needed']=7
 if name=='town_invasion_0.dm':g['goals'].append(g['end'])
 return validate(g)
@lru_cache
def rules():return read(D/'data/atlas.json')
@lru_cache
def templates():return read(D/'data/fixed.json')
def choose(r,pool):
 n=r.randrange(sum(v[0] for v in pool))
 for v in pool:
  n-=v[0]
  if n<0:return v
 raise ValueError('weights')
def pair(x):return tuple(map(int,x.split()))
def stream(seed,domain):return random.Random(int.from_bytes(hashlib.sha256(f'map50|{seed}|{domain}'.encode()).digest()[:16],'little'))
def geometry(row,r):
 w,h=pair(row['gridsize']);n=int(row['goal_room_number']);base=int(row['base_room_number'])
 distance=int(row['min_final_distance']) if row['quest_type']=='kill_boss' else 0;target=int(row['base_corridor_number'])
 prob=float(row['connectivity']);bias=float(row['nudge_neighbour_bias']);center=float(row['nudge_map_centre_bias'])
 need(1<n<=w*h and 0<=prob<=1 and distance<n,'invalid layout')
 for attempt in range(128):
  start=(r.randrange(w),r.randrange(h));points=[start];adj={start:[]};stack=[start]
  def neighbors(p):
   x,y=p
   return [(a,b) for a,b in ((x+1,y),(x-1,y),(x,y+1),(x,y-1)) if 0<=a<w and 0<=b<h]
  while len(points)<n:
   p=stack[-1] if r.random()<min(1,prob*n/base) else r.choice(stack)
   options=[q for q in neighbors(p) if q not in adj]
   if not options:stack.remove(p);continue
   q=r.choice(options);points.append(q);adj[q]=[p];adj[p].append(q);stack.append(q)
  if max(bfs(adj,start).values())<distance:continue
  extras=[(p,q) for p in points for q in neighbors(p) if p<q and q in adj and q not in adj[p]]
  r.shuffle(extras);links=n-1
  for p,q in extras:
   if links>=target:break
   if r.random()>prob:continue
   adj[p].append(q);adj[q].append(p)
   if max(bfs(adj,start).values())<distance:adj[p].pop();adj[q].pop()
   else:links+=1
  dist=bfs(adj,start);farthest=max(dist.values());end=r.choice([p for p,v in dist.items() if v==farthest])
  pitch=int(row['spacing'])+3
  coords={p:[pitch*(p[0]-(w-1)/2),pitch*(p[1]-(h-1)/2)]for p in points}
  return points,adj,coords,end,attempt+1,farthest
 raise ValueError('layout retry exhausted')
def generate(row,difficulty,seed,db=None):
 db=db or rules();zone=row['dungeon_type'];pool=f'{zone}.{difficulty}'
 need(pool+'/room' in db['pools'] and pool+'/hall' in db['pools'],'no pool')
 pts,adj,coords,last,tries,distance=geometry(row,stream(seed,'shape'))
 names={p:'r'+str(i) for i,p in enumerate(pts)}
 g=graph(zone+' / '+row['quest_type']+' / '+row['size'],names[pts[0]],names[last])
 g.update(layout=int(row['line']),pool=pool,tries=tries,distance=distance)
 for p in pts:put(g,names[p],coords[p],True)
 g['farthest']=g['end']
 if row['quest_type']!='kill_boss':g['end']=None
 hall=[];i=0;g['doors']=[];g['segments']={}
 bends=stream(seed,'nudge')
 for p in pts:
  for q in adj[p]:
   if p>=q:continue
   i+=1;u=names[p];spacing=int(row['spacing']);axis=int(q[1]!=p[1]);cross=1-axis
   # Observed straight runs have two extra endpoint tiles. Lateral jogs add cells.
   span=bends.randint(*pair(row['nudge_span']));offset=0
   if span:
    pull=-coords[p][cross]*float(row['nudge_map_centre_bias'])+sum(v[cross]-p[cross] for v in adj[p])*float(row['nudge_neighbour_bias'])
    offset=span*(1 if bends.random()<.5+.3*math.tanh(pull) else -1)
   bend=bends.randint(2,spacing+1);route=[]
   for step in range(1,spacing+3):
    xy=coords[p].copy();xy[axis]+=step;xy[cross]+=(-offset/2 if step<=bend else offset/2);route.append(xy)
    if step==bend:
     for _ in range(span):
      xy=xy.copy();xy[cross]+=1 if offset>0 else -1;route.append(xy)
   g['segments'][str(i)]=[names[p],names[q],len(route)]
   for j,xy in enumerate(route):
    if span>=2:xy[cross]=coords[p][cross]+.72*(xy[cross]-coords[p][cross])
    v=f'h{i}.{j+1}';put(g,v,xy);link(g,u,v);u=v
    if j==0 or j==len(route)-1:g['doors'].append(v)
    else:hall.append(v)
   link(g,u,names[q])
 g['halls']=i;g['branches']=sum(len(a)>2 for a in adj.values())
 r=stream(seed,'placement');loot=stream(seed,'props');foes=stream(seed,'encounters')
 def item(kind):
  v=choose(loot,db['props'][zone+'/'+kind]);return dict(prop=v[1],line=v[2],pool=kind)
 def battle(kind):
  v=choose(foes,db['pools'][pool+'/'+kind]);return dict(uid=v[1],scene=v[2],line=v[3])
 def roll(k):
  value=r.randint(*pair(row[k]));g['draws'][k]=value;return value
 r.shuffle(hall);rooms=list(names.values())[1:];r.shuffle(rooms);events=g['contents']
 if g['end']:
  rooms.remove(g['end']);events[g['end']]=dict(kind='boss',pending='plot_group_required');g['goals'].append(g['end'])
 else:
  goal=row['goal_candidates'];config=db['goals'][goal];g['goal']=dict(id=goal,rule=config)
  for j in range(config.get('item',config).get('amount',0)):
   u=rooms.pop();events[u]=dict(kind='objective',prop=config['curio_name']);g['goals'].append(u)
 # Resolve joint constraints before drawing. Unspecified remainder is plain combat.
 fields=['room_battle','room_guarded_curio','room_guarded_treasure','room_curio','room_treasure','total_room_battles']
 counts=[range(a,b+1) for a,b in map(pair,[row[k] for k in fields])]
 allowed=[v for v in itertools.product(*counts) if sum(v[:3])<=v[5] and v[5]+sum(v[3:5])<=len(rooms)]
 need(allowed,'room content infeasible')
 v=r.choice(allowed);g['draws'].update(zip(fields,v))
 for name,count in zip(['battle','guarded_curio','guarded_treasure','curio','treasure'],[v[5]-sum(v[1:3]),*v[1:5]]):
  for _ in range(count):
   u=rooms.pop();event=events[u]=dict(kind=name)
   if name=='battle' or name.startswith('guarded'):event['encounter']=battle('room')
   if name!='battle':event.update(item('room_curios' if name.endswith('curio') else 'room_treasures'))
 if row['quest_type']=='cleanse':g['goals']=[u for u in names.values() if 'encounter' in events.get(u,{})]
 if row['quest_type']=='explore':g['goals']=list(names.values());g['needed']=math.floor(len(names)*config['percentage'])
 fields=['hallway_battle','hallway_curio','hallway_trap','hallway_obstacle','hallway_hunger','secret_rooms']
 for _ in range(128):
  values=[roll(k) for k in fields]
  if sum(values)<=len(hall):break
 else:raise ValueError('hall content infeasible')
 for k,num in zip(fields,values):
  for j in range(num):
   u=hall.pop();kind=k.removeprefix('hallway_')
   if k=='secret_rooms':
    a='secret'+str(j);x,y,_=g['cells'][u];put(g,a,[x+1.375,y+1.375],True)
    link(g,u,a,2);g['hidden'][a]=u;events[a]=dict(kind='treasure',**item('secret_room_treasures'));continue
   event=events[u]=dict(kind=kind)
   if kind=='battle':event['encounter']=battle('hall')
   elif kind in ('curio','trap','obstacle'):event.update(item('hall_curios' if kind=='curio' else kind+'s'))
 return validate(g)

