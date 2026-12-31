import json,hashlib,re
from pathlib import Path
D=Path(__file__).resolve().parent
R=D.parent
H=R/'campaign'
def load(p):return json.loads(p.read_bytes())
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def stamp(x):return hashlib.sha256(json.dumps(x,ensure_ascii=False,sort_keys=True,separators=(',',':'),allow_nan=False).encode()).hexdigest()
def check(ok,msg):
 if not ok:raise ValueError(msg)
def register(manifests,selection):
 check(type(selection)is list and all(type(k)is str for k in selection),'module list')
 check(len(selection)==len(set(selection)),'duplicate module')
 index={};active=[];symbols={};seen=set()
 for m in manifests:
  k=m['id'];check(re.fullmatch('[a-z][a-z0-9_]*(/[a-z0-9_]+)+',k) and k not in index,'namespace conflict '+k)
  check(m['version'] and m['api']==1,'incompatible version '+k);index[k]=m
 for k in selection:check(k in index,'unknown module '+k)
 for k,m in index.items():
  if k not in selection:continue
  for dep,version in m['needs'].items():
   if 'source'in m and (dep not in seen or index[dep]['version']!=version):
    from mod81 import Problem
    raise Problem(m,dep,('missing dependency' if dep not in index else 'dependency must precede requester') if dep not in seen else 'expected '+version+' found '+index[dep]['version'])
   check(dep in seen,'missing or unordered dependency '+dep)
   check(index[dep]['version']==version,'version mismatch '+dep)
  for other in m.get('conflicts',[]):check(other not in selection,'module conflict '+other)
  for name in m['exports']:
   if name in symbols:check(m.get('replace',{}).get(name)==symbols[name],'rule conflict '+name)
   symbols[name]=k
  active.append(m);seen.add(k)
 return active,symbols
def catalog():return load(D/'catalog.json')
LOCAL=None
def resolve(mode,selection,local=None):
 from mod81 import attach
 config=official(mode,selection)
 local=LOCAL if local is None else local
 return attach(config,local) if local else config
def official(mode,selection):
 cat=catalog();check(type(mode)is str and mode in cat['modes'],'unknown mode')
 active,symbols=register(cat['modules'],selection)
 roots={};layers=[]
 for m in active:
  root,_,part=m['layer'].partition('/')
  roots.setdefault(root,[])
  if part:roots[root].append(part)
  layers.extend(m['layers'])
 for k,v in cat['replacement'].items():
  enabled=v['owner'] in selection
  check(mode!=k or enabled,'missing mode dependency '+v['owner'])
  check(mode!=v['base'] or not enabled,'mode replaced by '+k)
 opts=dict(mode=mode,enabled=list(roots),features=roots) if roots else dict(mode=mode,enabled=[])
 gaps=load(D/'actors.json')
 unresolved={k:sorted(set(gaps['unsupported'].get(k,{}))|set(gaps['missing'].get(k,[])))for k in layers if k in gaps['unsupported']or k in gaps['missing']}
 return dict(unresolved=unresolved,mode=mode,modules=[m['id']for m in active],versions={m['id']:m['version']for m in active},options=opts,
   digest=stamp([cat['parent'],sha(R/'lock.json'),sha(D/'catalog.json'),[(p,sha(D/p)) for p in ['runtime.py','content.py','registry71.py','api71.py','actors.json','bin/Battle.exe','regions.json','commerce.json','policies.json','routes75.py','district75.py','dispatch.json','wave77.py','cycle70.py','bridge70.py','credit78.json','activation.py','mod81.py']],opts,active]))
def owner(path):
 a=path.split('/')
 if a[0]!='dlc':return ''
 return a[1].split('_',1)[1]+('/'+a[3]if a[2]=='features'else '')

def extend(saved,added,local=None):
 check(resolve(saved['mode'],saved['modules'],local)==saved,'stale rules')
 check(type(added)is list and added and all(type(x)is str for x in added),'expected additions')
 selection=saved['modules']+added
 mode=saved['mode']
 for k,v in catalog()['replacement'].items():
  if mode==v['base'] and v['owner']in selection:mode=k
 return resolve(mode,selection,local)
