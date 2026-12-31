from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent.parent))
"""Isolated simulation worker. No path or serialized state provided by the UI."""
from wire import *
import runtime as rt
from projection import Campaign
from registry71 import check,stamp
from copy import deepcopy
def number(x):return type(x)is int and 0<=x<2**31
def allowed(a,b):return type(a)==list and any(rt.encode(a)==rt.encode(v) for v in b)
class Arena:
 def __init__(self,c,s):
  check(set(s)=={'heroes','wallet','layout','difficulty','offer','formation','seed'},'fixture fields')
  check(all(number(s[k])for k in ('seed','layout','difficulty')),'numbers')
  e=rt.estate55;menu=e.MENU[(s['layout'],s['difficulty'])]
  check(s['offer']==menu['offer'],'layout/quest')
  db=e.atlas.rules()
  row=next(r for r in db['layouts']if int(r['line'])==s['layout'])
  world=e.atlas.generate(row,s['difficulty'],s['seed'],db)
  uid=s['formation'];scene=rt.SCENES[uid];origin=scene['mission']['origin']
  check(any(w>0 and ref==uid for w,ref,*_ in db['pools'][world['pool']+'/'+origin['kind']]),'pool or weight')
  self.world=world
  self.map=dict(pool=world['pool'],layout=s['layout'],cells=len(world['cells']),geometry=rt.key(world),quest=menu,formation=origin['types'])
  check(type(s['heroes'])==list and 1<=len(s['heroes'])<=4,'party')
  check(type(s['wallet'])==dict and all(k in rt.START['wallet'] and number(v) for k,v in s['wallet'].items()),'wallet')
  g=self.g=e.estate(c,official=rt.LOCK['options'],wallet=rt.START['wallet']);rt.isolate(g,'base')
  rt.wallet(g,'test-setup',currency={k:v-g.eq['wallet'][k] for k,v in s['wallet'].items()})
  order=[]
  for i,h in enumerate(s['heroes'],1):
   check(set(h)<={'class','skills','level','gear','trinkets'} and number(h['level']),'hero')
   u='roster/'+str(i);order.append(u);skills=h['skills'];cid=h['class']
   check(cid in g.classes and type(skills)==list and len(set(skills))==len(skills),'class/skills')
   g.enroll(u,cid,h['level'],initial=dict.fromkeys(skills,0),worn=skills)
   gear=h.get('gear',{})
   check(type(gear)is dict and set(gear)<=set(g.role(u)['lines']),'gear kind')
   for _,rec,item in g.owned(u):
    k=item['kind']
    if k in gear:
     check(gear[k] in g.role(u)['lines'][k],'foreign gear')
     rec['key']=gear[k]
   for j,k in enumerate(h.get('trinkets',[])):
    check(g.items[k]['kind']=='trinket' and g.candidate(k),'trinket limit')
    g._spawn(k,'worn',u,j)
   g._sync(u);g.validate_items()
  g.audit();self.tape=[]
  req=deepcopy(rt.REQ);req.update(scenario=scene['id'],seed=s['seed'])
  req['entry'].update(source_uid=uid,offer_ref=s['offer'],timeline='test/'+stamp(s)[:16])
  g.scope(req);f=g.deploy(order)
  self.f=g.observe(c.ask('clock',**rt.ticket(f),serial=1,timeline=req['entry']['timeline'],events=[dict(kind='begin')]))
 def observe(self):
  s=self.f['state']
  return dict(phase='combat' if s['status']=='running' else 'lab_result',result=s['status'],revision=len(self.tape),map=self.map,
   actions=[[a['actor'],a.get('skill'),a.get('target'),i]for i,a in enumerate(self.f['legal'])],
   units=[{k:u[k] for k in ('id','def','rank','side','hp','max_hp','stress','alive','guarded_by','counter_turns','states')if k in u} for u in s['units']],
   wallet=self.g.eq['wallet'],equipment=self.g.eq['records'],ledger=self.g.eq['history'],round=s['round'])
 def step(self,a):
  self.f=self.g.step(self.f['legal'][a[-1]]);self.tape.append(a)
def worker(doc):
 cfg=doc['config']
 check(rt.reg.resolve(cfg['mode'],cfg['modules'])==cfg,'configuration drift')
 with rt.profile(cfg) as c:
  stream=Stream(c);stream.start()
  lab='fixture'in doc
  if lab:g=Arena(c,doc['fixture'])
  elif 'save'in doc:g=Campaign.resume(c,doc['save'],doc['save']['body']['session'])
  else:g=Campaign(c,doc['seed'],doc['estate'],cfg['mode'])
  token=uuid.uuid4().hex
  def execute(a):
   check(allowed(a,g.observe()['actions']),'illegal at '+str(len(g.tape))+' '+str(a)[:90]+' legal='+str(g.observe()['actions'])[:96])
   stream.start()
   if lab:g.step(a)
   else:g.submit(g.session,len(g.tape),a)
  for a in doc.get('steps',[]):execute(a)
  def state():
   o=g.observe();o.pop('session',None)
   return o
  def digest():
   legacy=state();legacy.pop('view_facts',None)
   return stamp([legacy,g.f['audit']['hash'] if lab else g.digest()])
  if 'digest'in doc:check(doc['digest']==digest(),'replay mismatch')
  for a in doc.pop('route',[]):
   execute(a);doc.setdefault('steps',[]).append(a)
  def emit(delta):
   o=state();o.update(session=token,test=True)
   if delta:stream.finish(o)
   print(rt.encode(o),flush=True)
  emit('digest'not in doc and lab)
  for line in sys.stdin:
   m=json.loads(line);o=state()
   if m=={'op':'observe'}:emit(False);continue
   if not (type(m)==dict and m.get('session')==token and type(m.get('revision'))==int and m['revision']==o['revision']):
    print('{"error":"stale"}',flush=True);continue
   if set(m)=={'op','session','revision'} and m['op']=='dev.inspect':
    w=g.world if lab else (g.road.g if g.phase in ('field','combat') else {})
    detail=dict(test=True,kind='arena' if lab else 'campaign',map={k:w[k]for k in ('entry','cells','links','goals','gates','pool')if k in w},
     roles=sorted(g.g.classes),loadouts={uid:[i for i,r,z in g.g.owned(uid)]for uid in g.g.db['roster']},
     ledger=stamp(g.g.eq['history']),nodeDigest=digest())
    print(rt.encode(detail),flush=True);continue
   if set(m)=={'op','session','revision'} and m['op']=='dev.checkpoint' and o['actions']:
    if lab:snapshot=dict(doc,digest=digest())
    else:snapshot=dict(config=cfg,save=g.checkpoint(),digest=digest())
    print(rt.encode(dict(snapshot=snapshot)),flush=True);continue
   if set(m)!={'session','revision','action'} or not allowed(m['action'],o['actions']):
    print('{"error":"illegal or not a decision"}',flush=True);continue
   execute(m['action']);doc.setdefault('steps',[]).append(m['action']);emit(True)
if __name__=='__main__':
 try:worker(json.loads(sys.stdin.readline()))
 except Exception as e:
  print(json.dumps(dict(error=type(e).__name__+' '+str(e)[:200])),flush=True)
  if '--trace' in sys.argv:raise
