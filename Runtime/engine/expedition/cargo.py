"""One set of containers. Equipment uses its existing record, not a second copy."""
from estate55 import *
from collections import Counter
def ident(r):return r['type']+'/'+r['id']
def wallet(g,reason,gold=0,**data):
 q=g.eq;rev=q['revision'];before=dict(q['wallet']);q['wallet']['gold']=before.get('gold',0)+gold
 need(q['wallet']['gold']>=0,'funds')
 for k,n in data.pop('currency',{}).items():
  q['wallet'][k]=q['wallet'].get(k,0)+n
  need(q['wallet'][k]>=0,'currency')
 q['revision']+=1
 q['history']['travel/'+str(rev)]=dict(command=dict(operation=reason,args=data,revision=rev),result=dict(revision=rev+1,before=before,after=dict(q['wallet'])))
class Cargo:
 def catalog(self):
  self.goods=self.cfg['itemsByKey'];self.limit=self.cfg['slots']
  self.cargo=self.g.db.setdefault('cargo',dict(records={},serial=0,trace=[]))
  self.shelf={};self.tray=[];self.campbook=self.g.db.setdefault('camp',{})
  self.bag={};self.vendor={};self.cart={}
 def row(self,i):
  return self.g.eq['records'][i] if i in self.g.eq['records'] else self.cargo['records'][i]
 def movement(self,i,place,reason,qty=None):
  z=self.row(i);n=z.get('qty',1)if qty is None else qty
  need(0<n<=z.get('qty',1),'quantity')
  self.cargo['trace'].append([len(self.tape),i,z['key'],n,z['place'],place,reason])
  if n<z.get('qty',1):z['qty']-=n
  else:z.update(place=place)
 def spawn(self,k,n,source,place='loot'):
  need(type(n)is int and n>0,'quantity')
  if k in self.g.items:
   need(n==1 and self.g.items[k]['kind']=='trinket','trinket')
   i=self.g._spawn(k,place);z=self.row(i);z['source']=source
  else:
   need(k in self.goods or k.startswith('journal/'),'unknown item '+k)
   self.cargo['serial']+=1;i='item/'+str(self.cargo['serial'])
   self.cargo['records'][i]=dict(iid=i,key=k,source=source,place=place,qty=n,owner='',slot=None)
  self.cargo['trace'].append([len(self.tape),i,k,n,None,place,source]);return i
 def stack(self,k):
  if k not in self.goods:return 1
  n=self.goods[k]['stack']
  for u in self.party:
   z=self.cfg['extra'].get(self.role(u),{}).get('extra_stack_limit')
   for r in self.cfg['items']:
    if r['amount'] and r['id']==z and k==r['item_type']+'/'+r['item_id']:n+=int(r['amount'])
  for r in self.cfg['items']:
   if r['amount'] and r['id']in self.g.db.get('stack_bonuses',[]) and k.partition('/')[0]==r['item_type'] and (not r['item_id'] or k.partition('/')[2]==r['item_id']):n+=int(r['amount'])
  return n
 def qty(self,k):return sum(self.row(i).get('qty',1) for i in self.shelf.values() if self.row(i)['key']==k)
 def free(self):return next((j for j in range(self.limit)if j not in self.shelf),None)
 def room(self,k):
  cap=self.stack(k)
  return (self.limit-len(self.shelf))*cap+sum(cap-self.row(i).get('qty',1)for i in self.shelf.values()if self.row(i)['key']==k)
 def put(self,i,auto=True):
  z=self.row(i);k=z['key'];cap=self.stack(k)
  if auto and cap>1:
   for j,h in sorted(self.shelf.items()):
    b=self.row(h)
    if b['key']!=k or b['qty']>=cap:continue
    n=min(cap-b['qty'],z['qty']);b['qty']+=n
    self.movement(i,'merged','into '+h,n)
    if z['place']=='merged':return True
  j=self.free()
  if j is None:return False
  need(z.get('qty',1)<=cap,'stack overflow')
  self.movement(i,'bag','take');self.shelf[j]=i
  return True
 def give(self,k,n,src):
  need(self.room(k)>=n,'full')
  while n>0:
   count=min(n,self.stack(k));i=self.spawn(k,count,src,'incoming');need(self.put(i),'no slot');n-=count
 def spend(self,k,n,reason,place='used'):
  need(n>=0 and self.qty(k)>=n,'not enough '+k)
  for j,i in sorted(self.shelf.items()):
   if not n:break
   z=self.row(i)
   if z['key']!=k:continue
   m=min(n,z.get('qty',1));self.movement(i,place,reason,m);n-=m
   if z['place']!='bag':del self.shelf[j]
 def integrity(self):
  need(all(0<=j<self.limit for j in self.shelf),'slot')
  seen=set()
  for place,ids in [('bag',list(self.shelf.values())),('loot',self.tray)]:
   for i in ids:
    r=self.row(i);need(i not in seen and r['place']==place and 0<r.get('qty',1)<=self.stack(r['key']),'invalid holder')
    seen.add(i)
  for r in list(self.g.eq['records'].values())+list(self.cargo['records'].values()):
   if r['place']in ('bag','loot'):need(r['iid']in seen,'orphan')
  self.g.audit()
 def prepare(self):
  self.undo=self.g.save();self.undo=deepcopy(self.undo);self.phase='market';self.cart={};self.vendor={};self.shelf={};self.tray=[]
  for r in self.cfg['provision']:
   k=ident(r);n=int(r['amount'])
   if r['field']=='raid_starting_hero_class_item_lists':n*=sum(self.role(u)==r['idx']for u in self.party)
   elif int(r['idx'])!=self.offer['length']:continue
   if r['field']=='default_store_inventory_item_lists':self.vendor[k]=n
   elif n:self.give(k,n,'issue/'+r['idx'])
  for v in GOALS[self.offer['goal']]['starting_items']:self.give(ident(v),v['amount'],'objective')
  for k,d in self.goods.items():
   if d.get('reserve'):self.vendor[k]=self.g.eq['wallet'].get(k,0)
  self.notice='Provision'
 def currency(self,k):
  d=self.goods[k];return k if d.get('reserve')else d.get('currency','gold')
 def price(self,k):return 1 if self.goods[k].get('reserve')else self.goods[k]['price']
 def shop(self):
  a=[['embark'],['cancel']]
  for k,n in sorted(self.vendor.items()):
   if n and self.room(k)>0 and self.g.eq['wallet'].get(self.currency(k),0)>=self.price(k):a.append(['buy',k])
   if self.cart.get(k,0):a.append(['refund',k])
  return a
 def trade(self,op,k):
  n=1 if op=='buy' else -1;price=self.price(k)
  if n>0:self.give(k,n,'vendor')
  else:self.spend(k,1,op,'sold')
  self.vendor[k]-=n;self.cart[k]=self.cart.get(k,0)+n
  wallet(self.g,op,currency={self.currency(k):-price*n},item=k,stock=self.vendor[k],held=self.qty(k))
 def inventory_actions(self):
  a=[]
  for j,i in sorted(self.shelf.items()):
   z=self.row(i);k=z['key'];a.append(['drop',j])
   if z.get('qty',1)>1 and self.free()!=None:a.extend(['split',j,n]for n in sorted({1,z['qty']//2}))
   for b,h in sorted(self.shelf.items()):
    if j<b:a.append(['swap',j,b])
    if b!=j and self.row(h)['key']==k and self.row(h).get('qty',1)<self.stack(k):a.append(['merge',j,b])
   if k in self.g.items:
    item=self.g.items[k]
    for u in self.live():
     if item['ref'] and (not item['classes'] or self.ring[u]['class_id']in item['classes']) and not any(r['key']==k for _,r,_ in self.g.owned(u)):
      used={r['slot']for _,r,v in self.g.owned(u) if v['kind']=='trinket'}
      for s in range(self.g.role(u)['slots']['trinket']):
       if s not in used:a.append(['wear',j,u,s])
  if self.free()!=None:
   for u in self.live():
    for i,r,v in self.g.owned(u):
     if v['kind']=='trinket':a.append(['off',u,i])
  return a
 def rearrange(self,op,v):
  if op in ('wear','off'):
   if op=='wear':j,u,s=v;i=self.shelf.pop(j)
   else:u,i=v;s=self.row(i)['slot']
   z=self.row(i);d=self.g.items[z['key']]
   self.native(u,op,s,src=i,ref=d['ref'],turns=z.get('spent',0))
   if op=='wear'and 'uses'in z:self.native(u,'charge',z.get('spent',0),src=i,turns=z['uses'])
   if op=='wear':
    self.movement(i,'worn',u);z.update(owner=u,slot=s)
   else:
    z.update(owner='',slot=None);need(self.put(i),'full')
   self.ring[u]['base'].update(self.g.loadout(u))
   wallet(self.g,op,iid=i,holder=u);return
  j=v[0];i=self.shelf[j];z=self.row(i);k=z['key']
  if op=='drop':self.movement(i,'discarded','drop');del self.shelf[j]
  elif op=='split':
   n=v[1];self.movement(i,'split','split',n);need(self.put(self.spawn(k,n,'split/'+i,'incoming'),False),'slot')
  elif op=='swap':self.shelf[j],self.shelf[v[1]]=self.shelf[v[1]],i
  elif op=='merge':
   h=self.shelf[v[1]];r=self.row(h);n=min(self.stack(k)-r['qty'],z['qty'])
   self.movement(i,'merged','into '+h,n);r['qty']+=n
   if z['place']=='merged':del self.shelf[j]
 def close_cargo(self):
  wiped=self.result=='wiped';gold=0;currency=Counter()
  for j,i in sorted(self.shelf.items()):
   z=self.row(i);k=z['key'];n=z.get('qty',1);typ,_,name=k.partition('/')
   dest='sold'
   if wiped:dest='lost'
   elif k in self.g.items:dest='stock'
   elif typ=='quest_item':dest='delivered' if self.result=='completed' else 'expired'
   elif typ=='estate':currency[k]+=n;dest='banked'
   elif typ in ('estate_currency','shard'):currency[name or typ]+=n;dest='banked'
   elif typ=='heirloom':currency[name]+=n;dest='banked'
   elif typ=='gold':gold+=n;dest='banked'
   elif typ=='journal':dest='archive'
   else:
    rate=self.cfg['keep'].get(typ,1) if self.result=='abandoned' else 1
    amount=self.goods[k]['sell']*n
    gold+=int(amount*rate)
    if rate!=1:self.record('return rate',i,rate,amount,int(amount*rate))
   self.movement(i,dest,'return')
  self.shelf.clear();wallet(self.g,'cargo',gold,currency=currency,raid=self.raid,wiped=wiped)
  return dict(cash=gold,resources=dict(currency),loss=wiped)

