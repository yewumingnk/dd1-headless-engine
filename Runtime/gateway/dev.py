"""Local test-only JSONL supervisor. Fresh isolated worker per fork."""
from wire import *
import subprocess,re,os
from registry71 import resolve,check,stamp,load
import slot_names
book=Path(os.environ.get('DD1_INTERFACE89_TEST_STATE',str(STATE)))/'test_nodes'
def stop(p):
 if p:
  p.stdin.close()
  try:p.wait(12)
  except subprocess.TimeoutExpired:p.kill();p.wait()
  p.stdout.close()
def ask(p,m):
 p.stdin.write(json.dumps(m,ensure_ascii=False)+'\n');p.stdin.flush()
 return json.loads(p.stdout.readline())
def checkpoint(doc):
 body=dict(format='test85.1',payload=doc);ref=stamp(body)
 book.mkdir(exist_ok=True)
 path=book/(ref+'.json')
 if not path.exists():
  tmp=book/(uuid.uuid4().hex+'.tmp')
  with tmp.open('x',encoding='utf8')as f:
   json.dump(body,f,ensure_ascii=False);f.flush()
  try:tmp.rename(path)
  except FileExistsError:tmp.unlink()
 check(load(path)==body,'node collision')
 return dict(node=ref,digest=doc['digest'])
class Dev:
 def __init__(self):self.p=None
 def request(self,m):
  check(type(m)==dict,'object')
  op=m.get('op')
  if op=='status':return dict(adapter='interface89-candidate',isolation='test',extensions=dict(public_view_facts=1),format='test85.1',operations=['dev.prepare','dev.fork','dev.checkpoint','dev.inspect','observe','close'])
  if op=='close':stop(self.p);self.p=None;return dict(closed=True)
  if op=='dev.prepare'and 'bookmark'in m:
   check(set(m)=={'op','bookmark'},'bookmark fields')
   fixtures=load(ROOT/'fixtures/bookmarks.json')
   item=fixtures['bookmarks'].get(str(m['bookmark']));check(item is not None,'unknown bookmark')
   params=dict(op='dev.prepare',seed=fixtures['seed'],route=fixtures['route'][:item['length']])
   if item.get('allModules'):params['modules']=[x['id']for x in __import__('registry71').catalog()['modules']]
   return self.request(params)
  if op in ('dev.prepare','dev.fork'):
   args=set(m)-{'op','route'}
   route=m.get('route',[]);check(type(route)==list and len(route)<=512,'route')
   if op=='dev.fork':
    check(args=={'node'} and re.fullmatch('[a-f0-9]{64}',m['node']),'node')
    body=load(book/(m['node']+'.json'))
    check(body['format']=='test85.1' and stamp(body)==m['node'],'node mismatch')
    doc=body['payload']
   elif args=={'slot'}:
    slot=slot_names.canonical(STATE,m['slot']);p=slot_names.path_for(STATE,slot)
    check(p.resolve().parent==(STATE/'normal_slots').resolve() and not p.is_symlink(),'slot path')
    save=load(p);check(save['body']['session']==slot_names.engine_id(slot),'slot identity')
    doc=dict(config=save['body']['configuration'],save=save)
   elif args=={'fixture'}:
    doc=dict(config=resolve('base',[]),fixture=m['fixture'])
   else:
    check(args<={'mode','modules','seed'} and type(m.get('seed'))==int,'new campaign needs seed')
    doc=dict(config=resolve(m.get('mode','base'),m.get('modules',[])),seed=m['seed'],estate=uuid.uuid4().hex)
   child=subprocess.Popen([sys.executable,'-I','-S','-B','-X','utf8',str(ROOT/'launch.py'),'--lab'],stdin=-1,stdout=-1,text=True,encoding='utf8')
   try:
    o=ask(child,dict(doc,route=route))
    check('session'in o,o.get('error','worker failed'))
   except Exception:stop(child);raise
   old=self.p;self.p=child;stop(old)
   return o
  check(self.p is not None,'no active branch')
  result=ask(self.p,m)
  if 'snapshot'in result:return checkpoint(result['snapshot'])
  return result
if __name__=='__main__':
 d=Dev()
 try:
  for line in sys.stdin:
   try:result=d.request(json.loads(line))
   except Exception as e:result=dict(error=str(e)[:240])
   print(json.dumps(result,ensure_ascii=False),flush=True)
 finally:stop(d.p)
