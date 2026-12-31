"""Campaign adaptor. All inventory operations and terminal settlement come from rc43."""
from skills import *
from threading import RLock

import death59 as estate43
from life59 import Life
from native import Native
from registry import hashof

need(Path(estate43.__file__).resolve()==Path(__file__).resolve().with_name('death59.py'),'wrong base')
class Estate(estate43.Estate):
 def __init__(self,engine,request,ledger,catalog,saved=None,wallet=None,*,facilities=(),offers=None,capacity=None):
  self.lock=RLock();self.library=deepcopy(catalog)
  self.data=ledger;self.items=ledger['items'];self.classes=ledger['classes']
  self.fingerprint=hashof(ledger)
  cat=read(R/'native/build/base.catalog.json');cat['pack']=ledger['pack']
  cat["catalog"].update(ledger.get("official",{}))
  for key,uid in ledger.get('extra',{}).items():cat['catalog'][key]['combat']=uid
  if saved is not None:
   from module48 import compatible
   compatible(saved.get('modules',[]),ledger.get('modules',[]))
  self.scope(request)
  Life.__init__(self,cat,engine,saved=saved)
  if saved is None:
   self.db['equipment']=dict(schema=1,config=self.fingerprint,serial=0,records={},revision=0,history={},wallet=dict(wallet or {}),facilities=list(facilities),offers=dict(offers or {}),capacity=ledger['storage'] if capacity is None else capacity,receipts={})
   self.db['skill_schema']=1
   if 'modules' in ledger:self.db['modules']=deepcopy(ledger['modules'])
  self.validate_items()
  if saved:
   for uid,h in self.db['roster'].items():
    if h['alive'] and not self.db['trip'] and self.role(uid)['ref'] and self.ready(uid):
     v=self.profile(uid);need((h['max_hp'],h['base']['hp'])==(v['max_hp'],v['hp']),'stale HP')
 def validate(self):
  super().validate()
  need(self.db.get('skill_schema',1)==1 and (not self.db['roster'] or 'skill_schema' in self.db),'unsupported skill schema')
  for uid,h in self.db['roster'].items():
   if uid==getattr(self,'creating',None):continue
   spec=self.library.get(h['class_id']);need(spec and 'abilities' in h,'missing class or skill state')
   p=validate(spec,h['abilities'])
   need(h['base']['skills']==self.references(spec,p),'equipped drift')
 def references(self,spec,p):
  return [spec['library'][k]['levels'][str(p['known'][k])]['ref'] for k in p['worn']+spec.get('aux',[]) if spec['library'][k]['kind']=='active']
 def ready(self,u):
  return None not in self.db['roster'][u]['base']['skills']
 def member(self,u,slot=1,profile=False):
  h=self.db['roster'][u]
  if 'abilities' in h:
   spec=self.library[h['class_id']]
   if not profile or self.ready(u):need(project(spec,h['abilities'])==h['base']['skills'],'skill mismatch')
   else:raise ValueError('pending skill cannot project')
  return super().member(u,slot,profile)
 def enroll(self,u,cid,level,hp=None,*,initial=None,worn=None,seed=0):
  with self.lock:
   spec=self.library[cid];person=generate(spec,seed,initial,worn)
   refs=self.references(spec,person)
   prior=deepcopy(self.db);self.creating=u
   try:
    super().enroll(u,cid,level,hp,skills=refs if None not in refs else None)
    h=self.db['roster'][u];h['abilities']=person;h['base']['skills']=refs
    self.creating=None;self.validate()
   except Exception:self.db=prior;raise
   finally:self.creating=None
 def wear(self,uid,revision,worn):
  with self.lock:
   self.home();h=self.holder(uid);p=h['abilities']
   need(type(revision)==int and revision==p['revision'],'stale skill request')
   spec=self.library[h['class_id']];need(spec['selectable'],'fixed loadout')
   need(type(worn)==list,'slot list')
   n=validate(spec,dict(p,worn=list(worn),revision=revision+1))
   refs=self.references(spec,n);h['abilities']=n;h['base']['skills']=refs
   return n['revision']
def rebind(savegame,old,new,oldlib,newlib):
 # Rebind only identical non-skill dependencies. Never modify a source document.
 g=deepcopy(savegame);need(not g['trip'],'live migration')
 need(g['equipment']['config']==hashof(old),'foreign ledger')
 def body(ledger):
  x=deepcopy(ledger);x.pop('pack')
  for c in x['classes'].values():c.pop('kit',None)
  return x
 need(body(old)==body(new),'equipment drift')
 cat=read(R/'native/build/base.catalog.json');cat['pack']=old['pack']
 for key,uid in old.get('extra',{}).items():cat['catalog'][key]['combat']=uid
 need(hashof(cat)==g['rules'],'foreign rules')
 for h in g['roster'].values():
  k=h['class_id'];need(k in newlib,'disabled class')
  p=validate(newlib[k],h['abilities'])
  for name in p['known']:
   for field in ('id','kind','slot','levels'):
    need(newlib[k]['library'][name][field]==oldlib[k]['library'][name][field],'changed skill identity')
 if 'academy' in g:
  need(g['academy']==hashof(oldlib),'foreign curriculum');g['academy']=hashof(newlib)
 cat['pack']=new['pack'];g.update(rules=hashof(cat));g['equipment']['config']=hashof(new)
 return g
