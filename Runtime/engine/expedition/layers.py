"""Pure offline layers. Never enumerate mods or join multiplayer tables."""
from pathlib import Path
import json,re,csv,hashlib,collections
from copy import deepcopy
D=Path(__file__).resolve().parent
G=D/'offline'
BASE=D.parent/'field/data/field.json'
PACK=D.parent/'layers/data/layers.json'
def assemble(base,data,enabled=(),mode='base',features=None):
 features={} if features is None else features
 if type(enabled) not in (tuple,list) or len(set(enabled))!=len(enabled) or not set(enabled)<=data['catalog'].keys() or not set(features)<=set(enabled):raise ValueError('single-player module')
 active=[]
 for k,parts in data['catalog'].items():
  if k in enabled:
   s=features.get(k,parts)
   if not isinstance(s,list)or not set(s)<=set(parts):raise ValueError('feature')
   active.extend([k]+[k+'/'+v for v in parts if v in s])
 mods=[data['modules'][k]for k in active]
 if mode not in data['modes'] or mode=='bloodmoon'and not any(mode in m.get('modes',[])for m in mods):raise ValueError('mode')
 x=deepcopy(base);x.update(active=active,aliases={},generation={},dlcGear={},lights={},profiles={},objects={},overrides=[],mode=mode)
 x['items']=[v for v in x['items']if v['type']!='arena_trinket_storage']
 x.update(plots={},currencies={},keep={})
 for d in [data['estate']]+[v for m in mods for v in m.get('estate',[])]:
  x['currencies'].update({v['id']:v for v in d['currencies']})
  x['keep'].update({v['type']:v['rate']for v in d['quest_fail_keep_rates']})
 x['rules'].update(data['modes'][mode])
 camp={r['id']:r for r in x['camp']}
 for settings in [data['defaults']]+[v for m in mods for v in m.get('settings',[])]:
  for target,k in [('lights','torch_settings_data_table'),('profiles','raid_rules_override_data_table')]:
   x[target].update({z['key']:z['data'] for z in settings[k]})
 for m in mods:
  x['plots'].update({v['id']:v for v in m.get('plots',[])if v.get('is_enabled',True)})
  for v in m.get('rules',[]):x['rules'].update(v)
  for k in ['items','curios','traps','provision','interactions']:x[k].extend(deepcopy(m.get(k,[])))
  x['aliases'].update(m.get('aliases',[]))
  x['generation'].update({z['id']:z['generation']for z in m.get('heroes',[])})
  for v in m.get('objects',[]):
   d=v['default_data'];x['objects'][v['name']]=v
   if 'interaction_type'in d:x['doors'][v['name']]=d['interaction_type']
   elif 'inherits_from'in d:x['doors'][v['name']]=d['inherits_from']['prop_type_name']
  for v in m.get('props',[]):x['props'].append(dict(v,curio_type=x['aliases'].get(v['prop'],'')))
  for v in m.get('curios',[]):x['tags'][v['id']]=v['tags']
  for v in m.get('effects',[]):x['fx'][v['name']]=v
  for v in m.get('buffs',[]):x['buffs'][v['id']]=[v]
  for v in m.get('gear',[]):x['dlcGear'][v['id']]=v
  for t in m.get('tables',[]):
   def match(r):return all(str(t.get(k,''))==str(r.get(k,''))for k in ['id','difficulty','dungeon','infestation_sequence_element'])
   old=[r for r in x['loot']if match(r)]
   if old:
    x['overrides'].append([t['id'],old[0]['file'],t['file'],len(old),len(t['entries'])])
    x['loot']=[r for r in x['loot']if not match(r)]
   for j,e in enumerate(t['entries']):
    x['loot'].append(dict({k:v for k,v in t.items() if k!='entries'},sub=str(j),type=e['type'],data=e['data'],weight=e['chances']))
  for v in m.get('camp',[]):
   k=v['id']
   if k in camp:
    old=camp[k]
    assert all(str(old[z])==str(v[z])for z in ('cost','level','use_limit'))and old['effects']==v['effects'] and old['upgrade_requirements']==v['upgrade_requirements'],k
    old['hero_classes']=list(dict.fromkeys(old['hero_classes']+v['hero_classes']))
   else:
    x['camp'].append(v);camp[k]=v
    x['camp_costs'][k]=sum(c['amount']for e in v['upgrade_requirements']for c in e['currency_cost']if c['type']=='gold')
 x['container_types']={v.get('curio_type')or v['prop']:'treasure'for v in x['props']if 'treasure'in v['kind']}
 for r in x['items']:
  if r.get('kind')=='inventory_item' and r.get('type')=='estate':
   if r['id']+'_item_health_damage_percent' in x['rules']:r['health_rule']=r['id']+'_item_health_damage_percent'
 x['gear'].extend(x['dlcGear'].values())
 for k,r in data['shared_fx'].items():
  if any(k==a['value']for v in x['curios']for a in v['targets'])or any(k in (t['ok']or [])+(t['fail']or [])for t in x['traps']):x['fx'].setdefault(k,r)
 for r in x['items']:
   if r.get('kind')!='inventory_item':continue
   k=r['type']+'/'+r['id'];seq=r.get('sequential_use_effects','').split()
   use=seq[0] if seq else r['id'] if r['id'] in x['fx'] and r['id'] else ''
   cur,price=next(((z[9:-6],int(n))for z,n in r.items()if z.startswith('purchase_')and z.endswith('_value')and n!=''),('gold',0))
   x['itemsByKey'][k]=dict(name=k,stack=int(r['base_stack_limit']),currency=cur,price=price,sell=int(r['sell_gold_value']),reserve=r.get('estate_can_be_provision')=='true',
    use=use,sequence=seq,health_rule=r.get('health_rule'),replace=r['replace_buffs']=='true',phases=['combat']if seq or 'health_damage_blocks'in x['fx'].get(use,{})else ['road','combat'])
 return x
