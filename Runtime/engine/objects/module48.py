"""Package indexing, locking and typed resolution. Never execute package code."""
from skills import *
from xml.etree import ElementTree as ET
def digest(x):return hashlib.sha256(json.dumps(x,sort_keys=True,ensure_ascii=False,separators=(',',':'),allow_nan=False).encode()).hexdigest()
def compatible(required,loaded):
 a=unique(required,'id');b=unique(loaded,'id')
 for k,x in a.items():
  need(k in b,'missing module '+k)
  for field in ('version','sha256'):need(x[field]==b[k][field],field+' mismatch '+k)
 need(list(a)==list(b),'module order or additional dependency mismatch')
def fields(p):
 for n,line in enumerate(p.read_text('utf-8-sig').splitlines(),1):
  line=line.strip()
  if line and not line.startswith('//') and ':' in line:
   try:row=tokens(line)
   except ValueError as e:
    if REF not in p.parents:raise
    key=re.search(r'\.name\s+"([^"]+)"',line)
    row=dict(name=[key[1] if key else 'invalid-'+str(n)],invalid=[str(e)])
   yield n,line.split(':')[0],row
def source(path,patch=None):
 path=Path(path).resolve();xml=path/'project.xml';title=None;version='unversioned'
 if xml.exists():
  doc=ET.parse(xml);title=doc.findtext('Title')
  version='.'.join(doc.findtext('Version'+k) or '0' for k in ['Major','Minor'])
 files={p.relative_to(path).as_posix():sha(p) for p in sorted(path.rglob('*')) if p.is_file() and p.suffix.lower() in ('.xml','.json','.darkest')}
 need(files,'empty module '+str(path))
 seed=title or sorted(k for k in files if k.endswith('.info.darkest')) or list(files)
 opts=read(path/'mod.json') if 'mod.json' in files else {}
 opts.update(patch or {})
 mid=opts.get('id','auto-'+digest(seed)[:16]);need(re.fullmatch('[a-zA-Z0-9][a-zA-Z0-9_.-]*',mid) and mid!='base' and '__' not in mid,'bad module id')
 req={x if isinstance(x,str) else x['id']:None if isinstance(x,str) else x.get('version') for x in opts.get('requires',[])}
 need(len(req)==len(opts.get('requires',[])),'duplicate dependency '+mid)
 return dict(id=mid,path=path,files=files,opts=opts,req=req,title=title,version=str(opts.get('version',version)),sha256=digest([files,opts]))
def ordered(items):
 idx=unique(items,'id');waiting={};out=[]
 for k,x in idx.items():
  for dep,v in x['req'].items():
   need(dep in idx,'missing dependency '+dep+' for '+k)
   need(v is None or str(v)==idx[dep]['version'],'dependency version '+dep)
  waiting[k]=set(x['req'])|set(x['opts'].get('after',[]))
  need(waiting[k]<=idx.keys(),'missing order anchor '+k)
 while waiting:
  ready=[k for k,v in waiting.items() if not v];need(ready,'dependency cycle '+str(sorted(waiting)))
  k=min(ready,key=lambda s:(idx[s]['opts'].get('priority',0),s));out.append(idx[k]);del waiting[k]
  for deps in waiting.values():deps.discard(k)
 return out
TABLES={'.buffs.json':'buffs','.loot.json':'loot_tables','.monster_brains.json':'monster_brains',
 '.entries.trinkets.json':'entries','.trait_library.json':'traits','.quirk_library.json':'quirks',
 '.quirk_act_outs.json':'quirk_act_outs','.upgrades.json':'trees'}
def rid(m,k):return m+'__'+k if m!='base' else k
def prefix(m):return 'mods/'+m+'/' if m!='base' else ''
class Registry:
 def __init__(self,items,book,report):
  self.book,self.log=book,report
  self.db={};self.used=set();self.shadows={};self.mounted={};self.req={}
  self.options={i['id']:i['opts'] for i in items};self.options['base']={}
  for i in [dict(id='base',path=REF,req={})]+items:
   m=i['id'];self.req[m]=i['req']
   names=i['files'] if m!='base' else ['effects/base.effects.darkest','shared/buffs/base.buffs.json','raid/ai/base.monster_brains.json','shared/quirk/quirk_library.json','shared/quirk/quirk_act_outs.json','shared/traits/base.trait_library.json','loot/loot.json']
   for name in sorted(names):
    p=i['path']/name
    if not p.is_file():continue
    self.mounted[p]=(m,prefix(m)+name)
    if name.endswith('.effects.darkest'):
     for n,t,f in fields(p):
      if t=='effect':self.put(m,'fx',f['name'][0],p,n,f)
    elif name.endswith('.info.darkest') and name.startswith(('heroes/','monsters/')):
     hero=name.startswith('heroes/');key=p.parent.name if hero else p.name.split('.')[0]
     self.put(m,'hero' if hero else 'enemy',key,p,1,list(fields(p)))
    else:
     for ext,table in TABLES.items():
      if not (name.endswith(ext) or m=='base' and name.endswith('/'+ext[1:])):continue
      for j,x in enumerate(read(p)[table]):
       self.put(m,table,x['quirk_id' if table=='quirk_act_outs' else 'id'],p,j+1,x,'/'+table+'/'+str(j))
      break
     else:
      if m!='base':report['outside'].append(prefix(m)+name)
   for target in self.options[m].get('overrides',[]):
    dep,t,key=target.split(':')
    need(dep in i['req'] and (dep,t,key) in self.db and (m,t,key) in self.db and t in ('buffs','fx','monster_brains','trees','loot_tables'),'invalid override '+target)
    need((dep,t,key) not in self.shadows,'override conflict '+target)
    self.shadows[dep,t,key]=m
  report['overrides']=[[*k,v] for k,v in sorted(self.shadows.items())]
 def put(self,m,t,k,p,n,x,ptr=None):
  key=m,t,k
  if key in self.db:
   if m=='base':
    if self.db[key][2]!=x:self.db[key]=(p,n,None)
    return
   raise ValueError('duplicate definition '+str(key)+' '+str(p)+' '+str(n))
  self.db[key]=(p,n,x)
  if m!='base':
   self.log['definitions'].append(dict(key=key,source=self.mounted[p][1],record=ptr or n,sha256=digest(x)))
   if t in ('hero','enemy'):
    fields={'hero':{'combat_skill','riposte_skill','weapon','armour','mode','skill_selection','resistances','tag','incompatible_party_member','crit','combat_move_skill','battle_start'},
     'enemy':{'display','stats','enemy_type','monster_brain','skill','life_time'}}[t]
    mapped={'generation':['number_of_random_combat_skills'],'deaths_door':['enter_effects'],'overstressed_modifier':['override_trait_type_ids'],'battle_modifier':['living_hero_buff_instance_ids','accelerate_stall_penalty','disable_stall_penalty','does_count_towards_stall_penalty'],'initiative':['number_of_turns_per_round']}
    for line,kind,f in x:
     if kind not in fields:
      residual={a:v for a,v in f.items() if a not in mapped.get(kind,[])}
      if residual:self.log['outside'].append([key,line,kind,residual])
   elif t=='buffs':
    remaining={a:v for a,v in x.items() if a not in ('id','stat_type','stat_sub_type','amount','rule_type','rule_data','is_false_rule','clear_buffs_on_rule_active')}
    if remaining:self.log['outside'].append([key,ptr,remaining])
 def lookup(self,m,t,k):
  src=m
  if ':' in k:
   src,k=k.split(':',1);need(src in (m,'base') or src in self.req[m],'undeclared dependency '+src)
  elif (src,t,k) not in self.db:
   choices=sorted(x for x in self.req[m] if (x,t,k) in self.db)
   choices=sorted(set(self.shadows.get((x,t,k),x) for x in choices))
   need(len(choices)<=1,'ambiguous reference '+t+'/'+k);src=choices[0] if choices else 'base'
  seen=set()
  while (src,t,k) in self.shadows:
   need(src not in seen,'override cycle');seen.add(src);src=self.shadows[src,t,k]
  key=src,t,k
  if key not in self.db:raise KeyError((m,t,k))
  p,n,x=self.db[key];need(x is not None,'conflicting base definition '+str(key));self.used.add(key)
  self.log['links'].append([m,t,k,src])
  return p,n,x
 def rows(self,m,t):
  for (src,tab,k),row in sorted(self.db.items()):
   if (src,tab)==(m,t):yield k,*row
 def bind(self,p):
  _,path=self.mounted[p];h=sha(p)
  need(self.book['sources'].setdefault(path,h)==h,'source conflict '+path)
  return path
 def strings(self,m):
  lang=self.options[m].get('language','schinese');out={}
  for p,(src,name) in sorted(self.mounted.items()):
   if src!=m or not name.endswith('.string_table.xml'):continue
   for group in ET.parse(p).iter('language'):
    for x in group.iter('entry'):
     k=x.get('id');locale=group.get('id','');key=(locale!=lang,locale!='english',locale)
     if not x.text:continue
     if k in out and key==out[k][0] and x.text!=out[k][1]:self.log['warnings'].append([name,k,'conflicting translation',locale])
     if k not in out or key<out[k][0]:out[k]=(key,x.text)
  return {k:v for k,(_,v) in out.items()}
