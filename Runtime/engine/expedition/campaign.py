"""One writer for roster mutations, including the inherited rc43 death receipts."""
from estate45 import *
from estate import ident,whole
import uuid

class Campaign(Estate):
 def __init__(self,*args,**kw):
  super().__init__(*args,**kw)
  if 'campaign' not in self.db and kw.get('saved') is None:
   self.db['campaign']=uuid.uuid4().hex
   self.db['academy']=hashof(self.library)
  self.audit()
 def audit(self):
  need(self.db['academy']==hashof(self.library),'foreign curriculum')
  ident(self.db['campaign'])
  rows=sorted(self.eq['history'].values(),key=lambda x:x['result']['revision'])
  for n,row in enumerate(rows):
   c,y=row['command'],row['result']
   need(c['revision']==n and y['revision']==n+1 and (not n or rows[n-1]['result']['after']==y['before']),'transaction gap')
  need(not rows or rows[-1]['result']['after']==self.eq['wallet'],'wallet gap')
 def settle(self,frame):
  with self.lock:
   prior=self.db
   try:
    transfer=super().settle(frame)
    for h in transfer['heroes']:
     for drop in h.get('pending_rewards',[]):
      rows=self.data['reward_tables'][drop['table']]['entries']
      j=drop['index'];need(0<=j<len(rows),'reward row')
      low=sum(e['chances'] for e in rows[:j])
      need(low<=drop['roll']<low+rows[j]['chances'],'reward draw')
      self.db.setdefault('pending_rewards',[]).append(dict(owner=h['uid'],draw=drop,entry=deepcopy(rows[j])))
    return transfer
   except Exception:
    self.db=prior;raise
 def credit(self,u,origin,xp):
  # Trusted mission result, not a command accepting a client-supplied XP amount.
  with self.lock:
   self.home();self.holder(u);ident(origin);need(whole(xp) and xp>0,'xp')
   need(origin not in self.db.get('credited',[]),'repeat grant')
   self.db.setdefault('credited',[]).append(origin)
   self.db.setdefault('awards',{})[origin]=dict(hero=u,xp=xp)
 def ticket(self,request_id,op,**args):
  with self.lock:
   return dict(campaign=self.db['campaign'],request=ident(request_id),revision=self.eq['revision'],op=op,args=deepcopy(args))
 def commit(self,t):
  with self.lock:
   need(set(t)=={'campaign','request','revision','op','args'} and t['campaign']==self.db['campaign'],'foreign request')
   rid,rev,op,args=ident(t['request']),t['revision'],t['op'],deepcopy(t['args'])
   need(whole(rev) and type(args)==dict,'invalid command')
   cmd=dict(operation=op,args=args,revision=rev)
   prior=self.eq['history'].get(rid)
   if prior:
    need(hashof(cmd)==hashof(prior['command']),'request conflict')
    return deepcopy(prior['result'])
   self.home();need(rev==self.eq['revision'],'stale')
   self.audit()
   if op not in ('learn','raise','wear','grow'):return super().issue(rid,rev,op,**args)
   original=self.db;self.db=deepcopy(original)
   try:
    q=self.eq;before=dict(q['wallet'])
    u=args['hero'];h=self.holder(u);s=self.library[h['class_id']];p=h['abilities']
    prev=deepcopy(p);level=h['base']['resolve_level']
    if op=='grow':
     need(set(args)=={'hero','grant'} and level<self.role(u)['max_level'],'growth limit')
     origin=ident(args['grant']);awards=self.db.setdefault('awards',{})
     need(origin in awards and awards[origin]['hero']==u,'missing XP credit')
     from bisect import bisect_right
     levels=self.role(u)['levels']
     xp=h.get('xp',levels[level])+awards.pop(origin)['xp']
     h['xp']=xp;h['base']['resolve_level']=bisect_right(levels,xp)-1
    elif op=='wear':
     need(set(args)=={'hero','worn'},'bad slots')
     super().wear(u,p['revision'],args['worn'])
    else:
     need(set(args)=={'hero','skill','tier'} and whole(args['tier']),'bad training')
     key,n=args['skill'],args['tier']
     need(key in s['library'] and (key in p['known'])==(op=='raise'),'learning status')
     need(n==p['known'].get(key,-1)+1 and str(n) in s['library'][key]['levels'],'nonadjacent')
     r=s['library'][key]['levels'][str(n)]['upgrade']
     need(r and level>=r['level'],'qualification')
     for node in r['need']:
      link,code=node.rsplit('@',1);role,skill=link.split('.',1)
      if role in ('self',s['role']):need(p['known'].get(skill,-1)>=int(code),'prerequisite')
      else:need(node in q['facilities'],'facility')
     for currency,v in r['cost'].items():
      need(whole(v) and before.get(currency,0)>=v,'funds')
      q['wallet'][currency]=before.get(currency,0)-v
     p['known'][key]=n;p['revision']+=1
     h['base']['skills']=project(s,p)
    self._sync(u)
    q['revision']+=1
    result=dict(revision=rev+1,before=before,after=dict(q['wallet']),old=prev,new=deepcopy(h['abilities']),level=h['base']['resolve_level'])
    q['history'][rid]=dict(command=cmd,result=result)
    self.validate_items();self.validate()
    return deepcopy(result)
   except Exception:self.db=original;raise
 def issue(self,*args,**kwargs):raise ValueError('use bound ticket')
 def wear(self,*args,**kwargs):raise ValueError('use bound ticket')

