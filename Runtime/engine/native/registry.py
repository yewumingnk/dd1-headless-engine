"""Single data compiler. Vanilla bytes are never rewritten."""
import json,hashlib,re,sys
from pathlib import Path
from copy import deepcopy
D=Path(__file__).resolve().parent
def load(p):return json.loads(p.read_bytes())
def dump(p,x):p.write_text(json.dumps(x,ensure_ascii=False,indent=1),'utf8')
def hashof(x):return hashlib.sha256(x if isinstance(x,bytes) else json.dumps(x,sort_keys=True).encode()).hexdigest()
def check(ok,msg):
 if not ok:raise ValueError(msg)
def one(items,key,v):
 rows=[x for x in items if x[key]==v]
 check(len(rows)==1,'missing or ambiguous '+key+':'+str(v))
 return rows[0]
def expand(x,b,t):
 if 'parent' not in x:return x
 check(set(x)==set('id label parent levels hp skin'.split()),'unsupported inheritance fields')
 ref=x['parent'];p=one(b['units'],'id',ref)
 check(p['hero'],'not hero')
 gears={};slots={}
 for slot in ('weapon','armour'):
  rows=sorted((g for g in b['gear'] if g['owner']==ref and g['slot']==slot),key=lambda g:g['level'])
  slots[slot]=[g['id'] for g in rows]
  for g in rows:gears[g['id']]=deepcopy(g['stats'])
 check(len(x['hp'])==len(slots['armour']),'hp curve')
 for key,hp in zip(slots['armour'],x['hp']):gears[key]['max_hp']=hp
 attrs=deepcopy(p['attributes']);attrs['max_hp']=x['hp'][0]
 return dict(id=x['id'],label=x['label'],skin=x['skin'],levels=x['levels'],curves={},
             source='legacy/'+x['id'],tags=p['tags'],crit_effects=p['crit_effects'],attributes=attrs,
             disease=one(b['expedition']['illness']['heroes'],'id',ref)['disease_resist_bp'],
             skills=p['kit'],gear=gears,slots=slots,trap=t['disarm'][ref],cards=t['town']['units'][ref]['generation']['number_of_cards_in_deck'])
def register(spec,b,a):
 x=expand(spec,b,a)
 check(set(x)==set('id source label skin levels curves tags crit_effects attributes disease skills slots gear trap cards'.split()),'unknown or missing field')
 k=x['id'];t=a['town'];path=x['source']
 check(re.fullmatch('[a-z][a-z0-9_]*',k) and k not in t['units'] and not any(u['id']==k for u in b['units']),'class collision')
 check(re.fullmatch('[A-Za-z0-9_/-]+',path) and path not in b['sources'],'source collision')
 check(x['label'].strip() and not re.search(r'[\r\n|~^]',x['label']),'label')
 levels=x['levels']
 check(levels and levels[0]==0 and sorted(set(levels))==levels and all(type(v)==int for v in levels) and all(len(seq)==len(levels) for seq in x['curves'].values()),'growth')
 check(isinstance(x['curves'],dict) and set(x['curves'])<=set('speed protection dodge crit precision damage stress_received death_resist blight_resist bleed_resist debuff_resist move_resist stun_resist disease_resist trap_resist'.split()),'unsupported growth')
 check(all(type(n)==int for seq in x['curves'].values() for n in seq),'growth integer')
 check(type(x['cards'])==int and x['cards']>0 and 0<=x['trap']<=1,'generation')
 check(set(x['attributes'])==set('max_hp dodge protection speed low high crit death_resist stun_resist blight_resist bleed_resist debuff_resist move_resist back forward'.split()),'attribute schema')
 check(all(type(v)==int for v in x['attributes'].values()) and type(x['disease'])==int,'attribute integer')
 stamp=hashof({key:v for key,v in x.items() if key not in ('label','skin')})
 def origin(field):
  return dict(uid=path+'/'+field,source=path,line=1,sha256=stamp)
 check(set(x['slots'])=={'weapon','armour'} and all(x['slots'].values()),'slots')
 uid='class/'+path+'/'+k
 gear=[];kit=[];skills=[];names=[]
 for slot in ('weapon','armour'):
  for n,ref in enumerate(x['slots'][slot]):
   check(ref in x['gear'],'missing gear '+ref);stats=x['gear'][ref]
   key=k+'_'+slot+'_'+str(n);attrs=dict(name=[key],spd=[str(stats['speed'])])
   if n:attrs.update(upgradeRequirementCode=[str(n-1)])
   if slot=='weapon':attrs.update(atk=[str(stats['acc']//100)+'%'],crit=[str(stats['crit']//100)+'%'],dmg=[str(stats['low']),str(stats['high'])])
   else:attrs.update({'def':[str(stats['dodge']//100)+'%'],'hp':[str(stats['max_hp'])],'prot':[str(stats['protection'])]})
   gear.append(dict(**origin(slot+'/'+str(n)),id=key,owner=k,owner_uid=uid,slot=slot,level=n,attributes=attrs,stats=stats,input_ref=ref))
 for ref in x['skills']:
  s=deepcopy(one(b['skills'],'ref',ref));name=s['native_id']
  check(not s['level'] and not s['variant'] and name not in names and one(b['units'],'id',s['owner'])['hero'],'unsupported or duplicate ability')
  names.append(name);s.update(origin('skill/'+name));s.update(owner=k,owner_uid=uid,id=k+'::'+name+'@0',input_ref=ref)
  s['ref']='sk_'+hashof('\0'.join(['battle-skill/v2',path,s['uid'],uid,name,'0','']).encode())
  skills.append(s);kit.append(s['ref'])
 check(1<=len(kit)<=4,'loadout')
 for effect in x['crit_effects']:one(b['effects'],'id',effect)
 for slot in ('weapon','armour'):
  first=x['gear'][x['slots'][slot][0]]
  for name,value in first.items():
   if name not in ('speed','acc'):check(x['attributes'][name]==value,'base gear mismatch '+name)
 check(sum(x['gear'][s[0]]['speed'] for s in x['slots'].values())==x['attributes']['speed'],'base speed mismatch')
 unit=dict(**origin('unit'),id=k,unit_uid=uid,label=x['label'],hero=True,inert=False,tags=x['tags'],crit_effects=x['crit_effects'],kit=kit,
           equipment=[g for g in gear if g['level']==0],movement=origin('movement'),base_ref=origin('attributes'),attributes=x['attributes'],
           replacement='',brain='',lifetime=0,stall_counts=False,stall_accelerates=False,stall_disabled=False,
           trap_base_bp=round(x['trap']*10000),growth=dict(weapons=len(x['slots']['weapon']),armours=len(x['slots']['armour']),count=len(levels),curves=x['curves']))
 b['sources'][path]=stamp;b['units'].append(unit);b['skills'].extend(skills);b['gear'].extend(gear)
 b['expedition']['illness']['heroes'].append(dict(**origin('disease'),id=k,disease_resist_bp=x['disease']))
 b['expedition']['resolve']['hero_classes'].append(k)
 gen=dict(number_of_cards_in_deck=x['cards'],card_chance=1,number_of_random_combat_skills=len(names),number_of_shared_camping_skills=0,number_of_class_specific_camping_skills=0)
 for p in ('positive','negative'):
  for endpoint in ('min','max'):gen['number_of_'+p+'_quirks_'+endpoint]=0
 t['units'][k]=dict(generation=gen,guaranteed=names,skills=names,activities=[],scope='base',requires_event='',heal=None,path=path,skin=x['skin'] or 'placeholder',
                    hp=[g['stats']['max_hp'] for g in gear if g['slot']=='armour'],weapon_count=unit['growth']['weapons'],levels=levels,skill_tier=0)
 t['camp'][k]={};a['disarm'][k]=x['trap'];t['fingerprint']=hashof([t['fingerprint'],stamp]);a['id']=hashof([a['id'],stamp])
 return k

