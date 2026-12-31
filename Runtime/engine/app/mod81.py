"""Declarative entries only. Never interpret source strings as paths or code."""
from copy import deepcopy
import re
import registry71 as reg

CAPS={'condition:stackable':'基础堆叠大于一','trigger:catalog':'重建远征库存目录',
      'effect:capacity':'增加远征格数','behavior:stack':'提高可堆叠物品上限'}
EMPTY={'packages':[],'enabled':[]}
class Problem(ValueError):
 def __init__(self,m,obj,why):
  self.detail=dict(module=m.get('id'),source=m.get('source'),target=obj,reason=why)
  super().__init__(str(self.detail))
def require(ok,m,obj,why):
 if not ok:raise Problem(m if type(m)is dict else {},obj,why)
def label(x):return type(x)is str and bool(x.strip())
def strings(xs):return type(xs)is list and all(map(label,xs)) and len(set(xs))==len(xs)

def plan(local,official):
 require(type(local)is dict and set(local)=={'packages','enabled'}, {},'configuration','expected packages and enabled')
 packs=local['packages'];order=local['enabled']
 require(type(packs)is list and strings(order),{},'enabled','invalid list or duplicate')
 index={};normalized=[]
 for m in packs:
  require(type(m)is dict and all(label(m.get(k))for k in ['id','version','source']),m,'module','id/version/source required')
  k=m['id']
  require(re.fullmatch('[a-z][a-z0-9_]*/[a-z0-9_]+',k) and k.split('/')[0] not in ('official','core') and k not in index,m,k,'reserved or duplicate namespace')
  require(not set(m)-set('id version source publication api needs conflicts requires data variants texts'.split()) and m.get('api')==1 and type(m['api'])is int,m,k,'schema or api')
  deps=m.get('needs',{});conf=m.get('conflicts',[])
  require(type(deps)is dict and all(label(d) and label(v)for d,v in deps.items()) and strings(conf),m,k,'invalid dependencies')
  require(strings(m.get('requires',[])) and all(type(m.get(a,[]))is list for a in ('data','texts','variants')) and ('publication'not in m or label(m['publication'])),m,k,'invalid declaration')
  index[k]=m
 for k in order:
  require(k in index,{},k,'unknown module')
  m=index[k]
  for other in m.get('conflicts',[]):
   require(other not in order+official['modules'],m,other,'declared conflict')
  normalized.append(dict(id=k,version=m['version'],api=1,source=m['source'],needs=m.get('needs',{}),conflicts=m.get('conflicts',[]),exports=[]))
 # Registry order is the resolved official prefix followed by the requested local order.
 prefix=[m for m in reg.catalog()['modules'] if m['id']in official['modules']]
 reg.register(prefix+normalized,official['modules']+order)
 rules={'core/cargo':dict(slots=0,stack=0)};owners={'core/cargo':'core'}
 gameplay=[];trace=[];views={};texts={}
 for k in order:
  m=index[k];needs=m.get('needs',{});caps=m.get('requires',[])
  for cap in caps:require(cap in CAPS,m,cap,'missing required capability')
  if m.get('data') or caps:
   gameplay.append({a:m[a]for a in ['id','version','source','needs','requires','data']if a in m})
  for row in m.get('data',[]):
   require(type(row)is dict and set(row)in ({'op','target','values'},{'op','target','values','from'}),m,'data','invalid entry')
   op=row['op'];t=row['target'];v=row['values']
   require(label(t) and type(v)is dict and v and set(v)<={'slots','stack'} and all(type(n)is int and 0<=n<=1000 for n in v.values()),m,t,'expected cargo bonus slots/stack integers 0..1000')
   before=rules.get(t,{});prev=owners.get(t)
   if op=='add':
    require(t.startswith(k+'/') and re.fullmatch('[a-z0-9_]+',t[len(k)+1:]) and prev is None and 'from'not in row,m,t,'add requires fresh own key')
   else:
    require(op in ('extend','override') and prev and row.get('from')==prev and (prev in ('core',k) or prev in needs),m,t,'missing target, dependency or prior source '+str(prev))
    if op=='extend':require(not set(v)&set(before),m,t,'extension would overwrite a field')
    else:require(set(v)<=set(before),m,t,'override requires existing fields')
   rules[t]={**before,**v};owners[t]=k
   trace.append(dict(module=k,version=m['version'],source=m['source'],previous=prev,before=before,after=rules[t],**row))
  for row in m.get('variants',[]):
   require(type(row)is dict and set(row)=={'id','object'} and label(row['object']) and label(row['id']),m,'variant','expected id/object')
   uid=k+'/'+row['id']
   require(uid not in views,m,uid,'duplicate binding')
   views[uid]=dict(module=k,object=row['object'])
  for row in m.get('texts',[]):
   require(type(row)is dict and set(row)=={'id','value'} and all(map(label,row.values())),m,'text','expected id/value')
   uid=k+'/'+row['id'];require(uid not in texts,m,uid,'duplicate text');texts[uid]=row['value']
 bonus={key:sum(row.get(key,0)for row in rules.values()) for key in ('slots','stack')}
 return dict(packages=[dict(m,enabled=k in order)for k,m in index.items()],order=official['modules']+order,
             official=official,trace=trace,effective=rules,bonus=bonus,variants=views,texts=texts,gameplay=gameplay)

def attach(config,local):
 p=plan(local,config)
 if p['gameplay']:
  config=dict(config,local=dict(packages=p['gameplay'],bonus=p['bonus']))
  config['digest']=reg.stamp([config['digest'],config['local']])
 return config
class Appearance:
 def __init__(self):self.choices={}
 def request(self,m,obs,plan,slot):
  objects={u:'hero/'+h['role']for u,h in obs.get('roster',{}).items()}
  objects.update({h['uid']:'hero/'+h['def'] for h in obs.get('team',[])if 'uid'in h})
  if m['op']=='bind':
   require(set(m)=={'op','instance','variant','session','revision'} and m['session']==obs['session'] and type(m['revision'])is int and m['revision']==obs['revision'],{},slot,'stale view')
   u=m['instance'];v=m['variant']
   require(label(u) and u in objects,{},u,'unknown visible instance')
   if v is None:self.choices.pop(u,None)
   else:
    binding=plan['variants'].get(v) if label(v) else None
    require(binding and binding['object']==objects[u],next((p for p in plan['packages'] if binding and p['id']==binding['module']),{}),v,'missing variant or incompatible object')
    self.choices[u]=v
  return dict(slot=slot,revision=obs['revision'],bindings=[dict(instance=u,object=o,variant=self.choices.get(u))for u,o in objects.items()])


def compute_input(local):
 # Session choices, optional view rows and strings are host-owned.
 index={m['id']:m for m in local['packages']}
 selected=set()
 for k in reversed(local['enabled']):
  m=index[k]
  if k in selected or m.get('data') or m.get('requires'):
   selected.add(k);selected.update(m.get('needs',{}))
 order=[k for k in local['enabled'] if k in selected]
 return dict(enabled=order,packages=[{a:v for a,v in index[k].items()if a not in ('variants','texts','publication')}for k in order])

