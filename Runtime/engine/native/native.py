from prepare import *
import subprocess,os
class Native:
 def __init__(self,pack,audit=True,exe=D/'bin/Battle.exe',cursor=False):
  self.pack=sha(pack);self.cursor=cursor;self.last=None;self.active=False
  env=dict(os.environ);env.pop('HERO21_PRIVATE_CURSOR',None)
  if cursor:env['HERO21_PRIVATE_CURSOR']='1'
  self.proc=subprocess.Popen([exe,'--rules',pack,'serve']+(['--audit'] if audit else []),env=env,cwd=D,stdin=-1,stdout=-1,stderr=-1 if cursor else None)
 def __enter__(self):return self
 def __exit__(self,*args):
  try:self.proc.stdin.close()
  except OSError:pass
  self.proc.wait(10);self.proc.stdout.close()
  if self.proc.returncode and self.proc.stderr:print(self.proc.stderr.read().decode('utf8','replace'))
  if self.proc.stderr:self.proc.stderr.close()
  if not args[0]:check(self.proc.returncode==0,'native exit')
 def ask(self,op,**args):
  self.proc.stdin.write(json.dumps(dict(op=op,**args),ensure_ascii=False).encode()+b'\n');self.proc.stdin.flush()
  data=self.proc.stdout.readline()
  if not data:raise RuntimeError(self.proc.stderr.read() if self.proc.stderr else 'native closed')
  r=json.loads(data)
  if r.get('state') is not None and self.cursor:self.last=json.loads(self.proc.stderr.readline())['cursor']
  check(r['ok'],op+':'+r.get('error',''))
  return r
 def entry(self,x,op='reset'):
  x=deepcopy(x);x['entry']['rules_sha256']=self.pack
  if op=='profile':x.pop('seed')
  return self.ask(op,**x)
def ticket(r):
 return {k:r['state'][k] for k in ['id','v','seq']}
def start(c,x):
 r=c.entry(x);return c.ask('clock',**ticket(r),serial=1,timeline=x['entry']['timeline'],events=[dict(kind='begin')])
def values(u):return {a['name']:a['final'] for a in u['valuation']}
