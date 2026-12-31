from registry71 import *
from collections import Counter
def mount(core,field):
 import atlas,raid
 a=load(D/'actors.json');r=load(D/'regions.json')
 forms={x['id']:x for x in a['forms']if x['module'] in field['active']}
 import routes75 as routes,os,json
 owners={}
 for pid,link in routes.dispatch['bindings'].items():
  if pid not in field['plots']:continue
  for path in link['sources']:
   hosts=owners.setdefault(path,[])
   if link['host']not in hosts:hosts.append(link['host'])
 os.environ['DD_ROUTES77']=json.dumps([dict(path=p,host=h)for p,hosts in owners.items()for h in hosts],separators=(',',':'))
 for uid,f in list(forms.items()):
  if not f.get('wave_source'):continue
  del forms[uid]
  for j,h in enumerate(owners.get(f['source'],[])):
   tag=uid+'_'+h if j else uid
   check(tag not in forms,'wave collision')
   forms[tag]=dict(f,id=tag,owner_host=h)
 drops={}
 for x in a['units']:
  if owner(x['source']) in field['active']:
   v=x['meta'].get('loot',{})
   drops[x['id']]=x['loot']
 for k in field['active']:
  for name,v in r['goals'].get(k,{}).items():
   check(name not in raid.GOALS or raid.GOALS[name]==v,'goal conflict '+name)
   raid.GOALS[name]=v
 maps=atlas.templates()
 locks={}
 for k,x in field['plots'].items():
  q=x['quest'];z=q['dungeon'];level=q['difficulty']
  pool=z+'.'+str(level)
  if 'wave_params'in q:
   import routes75 as routes
   link=routes.dispatch['bindings'][k]
   check(link['version']==1 and link['module']in field['active']and (link['host'],link['tier'])==(z,level),'wave binding')
   for source in link['sources']:
    spec=routes.policy['specs'][source]
    check((spec['module'],spec['tier'])==(link['module'],level),'wave source')
   allowed=[f for f in forms.values() if f.get('owner_host')==z and f['source']in link['sources']and link['sources'][f['source']]['local']and f['weight']>0]
  else:allowed=[f for f in forms.values() if f['area']==z and f['tier']==level and f['weight']>0 and not f.get('wave_source')]
  check(allowed,'no formation '+k)
  if q.get('map_name'):
   name=q['map_name']+'.dm';maps[name]=r['maps'][name]
   if k in r['locks']:locks[k]=r['locks'][k]
  elif 'wave_params'in q:
   name=k+'.wave'
   g=atlas.graph(name,'entry');atlas.put(g,'entry',(0,0),True)
   g.update(doors=[],auto_doors=[]);maps[name]=atlas.validate(g)
  else:raise ValueError('missing layout '+k)
  core.P[k]=dict(rule=dict(x,is_generated_by_event=x.get('is_started_by_event',False)),pool=pool,
     aliases={f['id']:f['id']for f in allowed},layout71=name)
 atlas.templates=lambda:maps
 return forms,drops,locks
def active_districts(config):
 cat=catalog();defs={}
 for k in config['modules']:
  v=cat['districts'].get(k,{})
  for name,b in v.get(config['mode'],v.get('*',{})).items():
   check(name not in defs,'duplicate district '+name)
   defs[name]=dict(cost={x['type']:x['amount'] for x in b['currency_cost']},effects=b['buff_list'])
 return defs
