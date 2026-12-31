from wire import STATE,ROOT
"""JSONL host. Only the worker owns game state and the journal."""
import sys,subprocess
from registry71 import *
from mod81 import CAPS, EMPTY, Problem, Appearance, plan, deepcopy, compute_input
import slot_names
class Host:
 def __init__(self):
  self.child=None
  self.staged=deepcopy(EMPTY)
  self.active=None
  self.observation=None
  self.appearance=Appearance()
 def close(self):
  c=self.child;self.child=None;self.active=None;self.observation=None;self.appearance=Appearance()
  if c:
   c.stdin.close()
   try:c.wait(8)
   except subprocess.TimeoutExpired:c.terminate();c.wait()
   c.stdout.close()
 def request(self,m):
  try:return deepcopy(self._request(m))
  except Problem as e:return dict(error=e.detail)
  except (ValueError,KeyError,TypeError,OSError,OverflowError)as e:
   return dict(error=dict(module=None,source=None,target=m.get('op')if type(m)is dict else None,reason=str(e)))
 def _request(self,m):
  check(type(m)is dict,'request object')
  op=m.get('op')
  if op=='slots':
   check(set(m)=={'op'},'slot query fields')
   names,unavailable=slot_names.listing(STATE)
   return dict(slots=names,unavailable=unavailable)
  if op=='next_slot':
   # Query names only. The worker still creates the slot under an exclusive lock.
   names={p.stem.casefold() for p in (STATE/'normal_slots').glob('*.json')}
   requested=m.get('slot','')
   if requested:slot_names.validate(requested)
   if requested and requested.casefold() not in names:return dict(slot=requested)
   i=1
   while ('estate%02d'%i) in names:i+=1
   return dict(slot='Estate%02d'%i)
  if op=='status':
   return dict(adapter='interface89-candidate',version='DD1-5.8-rc82',rules=sha(R/'lock.json'),staged=self.staged,active=self.active,capabilities=CAPS,extensions=dict(public_view_facts=1,slot_names=1),slot=self.slot if self.active else None)
  if op in ('validate','configure'):
   check(set(m)<={'op','local','mode','modules'} and 'local'in m,'configuration fields')
   local=deepcopy(m['local'])
   preview=plan(local,official(m.get('mode','base'),m.get('modules',[])))
   if op=='configure':self.staged=local
   return dict(proposed=preview,staged=op=='configure')
  if op in ('view','bind'):
   check(self.active and self.child and self.child.poll() is None,'no active slot')
   return self.appearance.request(m,self.observation,self.active,self.slot)
  if op=='list':
   c=catalog();return {k:c[k]for k in ('modules','modes','replacement')}
  if op=='resolve':
   return resolve(m.get('mode','base'),m.get('modules',[]),self.staged)
  if op=='close':self.close();return dict(closed=True)
  if op in ['new','resume','enable']:
   slot=slot_names.canonical(STATE,m.get('slot'));slot_names.path_for(STATE,slot)
   if op=='enable':
    check(set(m)=={'op','slot','modules','session','revision'} and self.child and slot==self.slot and m['session']==self.token,'activation context')
    check(type(m['revision']) is int and m['revision']==self.rev,'stale')
    extend(self.config,m['modules'],self.current)
   else:check(set(m)<=({'op','slot','mode','modules','versions'}if op=='new' else {'op','slot'}),'unexpected override')
   args=[op,slot]
   if op=='new':
    c=self._request(dict(m,op='resolve'));args+=[c['mode'],*c['modules']]
   if op=='resume':
    check((STATE/'normal_slots'/(slot+'.json')).is_file(),'missing slot')
    doc=load(STATE/'normal_slots'/(slot+'.json'))
    check(type(doc)is dict and type(doc.get('body'))is dict and 'configuration'in doc['body'],'damaged or foreign save')
    check(doc['body'].get('session')==slot_names.engine_id(slot),'damaged or foreign save')
    saved=doc['body']['configuration']
    candidate=resolve(saved['mode'],saved['modules'],self.staged)
    if candidate.get('local')!=saved.get('local'):
     old,new=({p['id']:p for p in cfg.get('local',{}).get('packages',[])} for cfg in (saved,candidate))
     for k in list(old)+list(new):
      if new.get(k)!=old.get(k):raise Problem(old.get(k)or new[k],k,'saved gameplay declaration missing or changed')
     raise Problem({},slot,'gameplay order changed')
   if op=='enable':args += [str(self.rev),self.snapshot,*m['modules']]
   local=self.current if op=='enable' else self.staged
   self.close()
   self.current=deepcopy(local)
   self.slot=slot
   self.child=subprocess.Popen([sys.executable,'-I','-S','-B','-X','utf8',str(ROOT/'launch.py'),'--worker','--managed',*args],stdin=subprocess.PIPE,stdout=subprocess.PIPE)
   self.child.stdin.write((json.dumps(compute_input(self.current))+'\n').encode());self.child.stdin.flush()
  else:
   check(self.child and self.child.poll() is None,'no active slot')
   self.child.stdin.write((json.dumps(m)+'\n').encode());self.child.stdin.flush()
  line=self.child.stdout.readline()
  if not line:self.close();raise ValueError('worker ended')
  result=json.loads(line)
  if 'error'in result and op in ['new','resume','enable']:self.close()
  if 'error'in result and type(result['error'])is str:
   result['error']=dict(module=None,source=None,target=op,reason=result['error'])
  if 'session'in result:
   if self.active is None:
    cfg=result['configuration']
    self.active=plan(self.current,official(cfg['mode'],cfg['modules']))
   self.observation=result
   self.token=result['session'];self.rev=result['revision'];self.config=result['configuration']
   self.snapshot=sha(STATE/'normal_slots'/(self.slot+'.json'))
  return result
if __name__=='__main__':
 h=Host()
 try:
  for line in sys.stdin:
   try:r=h.request(json.loads(line))
   except (ValueError,KeyError,TypeError,OSError)as e:r=dict(error=str(e))
   print(json.dumps(r,ensure_ascii=False),flush=True)
 finally:h.close()
