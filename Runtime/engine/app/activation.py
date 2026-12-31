import subprocess,sys,registry71
from registry71 import *
def export(g,config,doc):
 check(g.phase=='town' and not g.party and not g.offer and not g.g.db['trip'] and not g.t.pending and not g.story['ending'],'requires idle town')
 def fields(obj,names):return {k:getattr(obj,k) for k in names.split() if hasattr(obj,k)}
 return dict(previous=config,source=doc['sha'],db=g.g.save(),
   carry=fields(g,'story tape log notice receipts history recent elapsed flags marks relocations xp_bonus track counter raid'),
   town=fields(g.t,'s _cursor events extra regions last age dry special pending graves dismissed revive'))
def migrate(doc,add):
 proc=subprocess.run([sys.executable,'-E','-s','-S','-B','-X','utf8',str(D/'runtime.py'),'--export'],input=json.dumps([registry71.LOCAL,doc]).encode(),stdout=subprocess.PIPE,check=False)
 data=json.loads(proc.stdout)
 check(not proc.returncode and 'error'not in data,data.get('error','activation validation'))
 data['add']=add
 return data
def public(frame,o):
 if not frame or o['phase']!='combat':return
 units=frame['state']['units']
 for u in o.get('team',[])+o.get('enemies',[]):
  u['guard_targets']=[v['id'] for v in units if v.get('guarded_by')==u['id']]
  u['guarded_by']=next(v.get('guarded_by',0)for v in units if v['id']==u['id'])
