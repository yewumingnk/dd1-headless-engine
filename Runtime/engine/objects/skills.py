"""Skill definition projection and save-safe loadout operations. No training purchases."""
from pathlib import Path
from copy import deepcopy
from collections import defaultdict
import json,hashlib,re,shlex,random,sys
from decimal import Decimal
D=Path(__file__).resolve().parent
R=D.parent
BASE=R/'gear'
REF=R/'rules/规则'
def read(p):
 def distinct(items):
  out=dict(items)
  if len(out)!=len(items):raise ValueError('duplicate object key')
  return out
 return json.loads(Path(p).read_bytes(),object_pairs_hook=distinct)
def save(p,v):Path(p).write_text(json.dumps(v,ensure_ascii=False,separators=(',',':'),allow_nan=False),'utf8')
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def need(ok,why):
 if not ok:raise ValueError(why)
def unique(rows,key):
 out={}
 for row in rows:
  k=row[key];need(k and k not in out,'duplicate '+key+' '+str(k));out[k]=row
 return out
def tokens(line):
 fields={}
 for tok in shlex.split(line.split(':',1)[1].split('//')[0]):
  if tok.startswith('.') and not tok[1:2].isdigit():
   k=tok[1:];need(k not in fields,'duplicate field '+k);fields[k]=[]
  else:fields[k].append(tok)
 return fields
def validate(spec,person):
 lib=spec['library'];slots=spec['slots']
 need(type(slots)==int and slots>=0,'invalid capacity')
 need(type(spec['selectable'])==bool,'selection policy')
 for field in ['initial','known']:
  need(isinstance(person[field],dict),'invalid grants')
  for k,n in person[field].items():
   need(k in lib,'missing skill '+k)
   need(type(n)==int and str(n) in lib[k]['levels'],'unknown tier')
   if field=='initial':need(person['known'].get(k,-1)>=n,'grant lost')
 worn=person['worn']
 need(type(person['revision'])==int and person['revision']>=0,'skill revision')
 need(isinstance(worn,list) and len(worn)<=slots,'over capacity')
 need(all(type(k)==str for k in worn) and len(set(worn))==len(worn),'duplicate equipped')
 for k in worn:
  need(k in lib,'missing skill '+k);need(k in person['known'],'not learned')
  need(lib[k]['slot'],'slotless passive')
 aux=spec.get('aux',[])
 need(len(set(aux))==len(aux) and all(k in person['known'] and not lib[k]['slot'] for k in aux),'missing or invalid auxiliary')
 if not spec['selectable']:need(worn==spec.get('fixed',[k for k in lib if lib[k]['slot']]),'fixed loadout')
 return person
def frozen_loadout(spec,hero):
 # No selection permission. Only validate the exact inbound battle slots. A
 # historic four-skill record is not evidence of that hero's learning history.
 need(hero['def']==spec['role'],'wrong owner')
 slots=hero['equipped']
 need(len(slots)<=spec['slots'],'historical over capacity')
 unique(slots,'id')
 rows=[]
 for s in slots:
  z=spec['library'].get(s['id'])
  need(z and z['slot'] and type(s['level'])==int and str(s['level']) in z['levels'],'unresolved history')
  rows.append(z['levels'][str(s['level'])])
 return rows

def generate(spec,seed,initial=None,worn=None):
 if initial is None:
  g=spec['initial'];must=g['guaranteed'];need(len(set(must))==len(must) and set(must)<=spec['library'].keys(),'invalid guaranteed')
  aux=spec.get('aux',[]);need(not set(aux)&set(must),'auxiliary grant overlaps pool')
  pool=[k for k in spec.get('order',spec['library']) if k not in aux and k not in must and spec['library'][k].get('generate',True)]
  n=g['count']-len(must);need(0<=n<=len(pool),'invalid grant count')
  initial=dict.fromkeys(must+random.Random(seed).sample(pool,n)+aux,0)
 if worn is None:
  if not spec['selectable']:worn=spec.get('fixed',[k for k,z in spec['library'].items() if z['slot']])
  else:worn=[k for k in initial if k in spec['library'] and spec['library'][k]['slot']][:spec['slots']]
 need(type(worn)==list and type(initial)==dict,'explicit grant shape')
 return validate(spec,dict(initial=dict(initial),known=dict(initial),worn=list(worn),revision=0))
def project(spec,person):
 validate(spec,person)
 out=[]
 for k in person['worn']+spec.get('aux',[]):
  z=spec['library'][k]
  if z['kind']=='active':
   ref=z['levels'][str(person['known'][k])]['ref']
   need(ref,'mechanism pending '+k);out.append(ref)
 return out
def extension(spec,book):
 u=next(u for u in book['units'] if u['unit_uid']==spec['owner_uid'])
 need(u['hero'] and spec['namespace'] and spec['definitions'] is not None,'missing class source')
 templates=unique(book['skills'],'ref')
 # Definitions in the active class package replace its previous embedded defaults.
 book['skills']=[a for a in book['skills'] if a['owner_uid']!=u['unit_uid']]
 lib={}
 for i,x in enumerate(spec['definitions']):
  k=x['key'];need(re.fullmatch('[a-zA-Z0-9_-]+',k) and k not in lib,'duplicate definition')
  ident=spec['namespace']+'/'+k
  z=dict(id=ident,label=x['label'],kind=x['kind'],slot=x['slot'],generate=x.get('generate',False),levels={})
  need(z['kind'] in ('active','passive') and type(z['slot'])==bool and (z['slot'] or z['kind']=='passive'),'skill kind')
  need(set(x)<=set('key label kind slot generate tiers'.split()),'unsupported definition field')
  for level,row in x['tiers'].items():
   need(str(int(level))==level and int(level)>=0,'tier')
   uid=ident+'@'+level; ref=None
   if z['kind']=='active':
    need(set(row)-{'upgrade'}=={'template','values'},'unsupported active mechanics')
    need(row['template'] in templates,'missing template')
    a=deepcopy(templates[row['template']])
    need(set(row['values'])<=set('launch target damage crit acc effects limit'.split()),'unsupported field')
    need(a['owner_uid']!=u['unit_uid'] and any(v['unit_uid']==a['owner_uid'] and v['hero'] for v in book['units']),'wrong template')
    a.update(row['values'])
    need(all(any(e['id']==key for e in book['effects']) for key in a['effects']),'missing effect')
    ref='sk_'+hashlib.sha256('\0'.join(['battle-skill/v2',u['source'],uid,u['unit_uid'],k,level,'']).encode()).hexdigest()
    a.update(uid=uid,owner=u['id'],owner_uid=u['unit_uid'],id=ident+'@'+level,source=u['source'],line=i+1,
       sha256=u['sha256'],native_id=k,ref=ref,label=x['label'],variant='',level=int(level),input_ref=row['template'])
    book['skills'].append(a)
   z['levels'][level]=dict(id=uid,ref=ref,upgrade=row.get('upgrade'),source=spec['namespace'],pointer='/definitions/'+str(i)+'/tiers/'+level,raw=row)
  need(z['levels'],'missing tiers')
  lib[k]=z
 unique(book['skills'],'ref')
 out=dict(role=u['id'],library=lib,initial=spec['initial'],slots=spec['slots'],selectable=spec['selectable'],source=spec['namespace'])
 u['skill_slots']=out['slots'];u['kit']=project(out,generate(out,0))
 return out

