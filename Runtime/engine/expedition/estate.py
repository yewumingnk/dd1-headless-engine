"""Town and expedition share one campaign document. Call issue() on its single writer."""
from core import *
from life59 import Life
from prices import quote
from decimal import Decimal,ROUND_HALF_UP
from threading import RLock

def whole(n):return type(n)==int and n>=0
class Estate(Life):
 def __init__(self,engine,request,wallet=None,facilities=(),offers=None,capacity=None,saved=None,extension=False,profile_engine=None):
  self.lock=RLock()
  self.data=read(D/'data'/('ext.ledger.json' if extension else 'base.ledger.json'))
  self.items=self.data['items'];self.classes=self.data['classes']
  self.fingerprint=hashof(self.data)
  cat=read(H/'build/base.catalog.json');cat['pack']=self.data['pack']
  self.scope(request)
  super().__init__(cat,engine,saved=saved,profile_engine=profile_engine)
  if saved is None:
   self.db['equipment']=dict(schema=1,config=self.fingerprint,serial=0,records={},revision=0,history={},wallet=dict(wallet or {}),facilities=list(facilities),offers=dict(offers or {}),capacity=self.data['storage'] if capacity is None else capacity,receipts={})
  self.validate_items()
  if saved:
   for uid,h in self.db['roster'].items():
    if h['alive'] and not self.db['trip'] and self.role(uid)['ref']:
     v=self.profile(uid)
     need((h['max_hp'],h['base']['hp'])==(v['max_hp'],v['hp']),'stale HP')
 @property
 def eq(self):return self.db['equipment']
 def role(self,u):return self.classes[self.db['roster'][u]['class_id']]
 def owned(self,u):
  return [(i,r,self.items[r['key']]) for i,r in self.eq['records'].items() if r['owner']==u and r['place']=='worn']
 def loadout(self,u):
  result={'trinkets':[]}
  for i,r,z in sorted(self.owned(u),key=lambda a:a[1]['slot']):
   need(z['ref'],'no native class')
   if z['kind']=='trinket':result['trinkets'].append(dict(uid=i,ref=z['ref'],slot=r['slot'],**{k:r[k]for k in ('spent','uses')if k in r}))
   else:
    result[z['kind']+'_ref']=z['ref'];result[z['kind']+'_uid']=i
  return result
 def member(self,uid,slot=1,profile=False):
  return dict(super().member(uid,slot,profile),**self.loadout(uid))
 def validate_items(self):
  q=self.eq
  need(q['config']==self.fingerprint and q['schema']==1 and whole(q['serial']) and q['serial']==len(q['records']),'equipment fingerprint')
  need(whole(q['revision']) and len(q['history'])==q['revision'],'revision')
  need(all(whole(v) for v in q['wallet'].values()),'funds')
  need(whole(q['capacity']) and q['capacity']<=self.data['storage'],'capacity setting')
  for k in q['offers'].values():need(self.items[k].get('market'),'unsupported offer')
  slots=set();defs=set();n=0
  for u,h in self.db['roster'].items():
   c=self.role(u);v=h['base']
   need(v['def']==c['role'] and whole(v['resolve_level']) and v['resolve_level']<=c['max_level'],'class level')
  for i,r in q['records'].items():
   need(i==r['iid'] and re.fullmatch('eq/[1-9][0-9]*',i) and int(i[3:])<=q['serial'],'identity')
   z=self.items[r['key']];kind=z['kind'];u=r['owner'];s=r['slot']
   if r['place']=='worn':
    need(u in self.db['roster'],'missing owner')
    c=self.role(u)
    need(whole(s) and s<c['slots'][kind] and (u,kind,s) not in slots,'occupied')
    need((u,z['id']) not in defs,'duplicate worn')
    slots.add((u,kind,s));defs.add((u,z['id']))
    if kind=='trinket':need(not z['classes'] or c['id'] in z['classes'],'class restriction')
    else:need(z['owner']==c['id'] and z['requires_level']<=self.db['roster'][u]['base']['resolve_level'],'gear level')
   else:
    need(kind=='trinket' and not u and s is None and r['place'] in ('lost','stock','sold','bag','loot','discarded'),'location')
    n+=r['place']=='stock'
  need(n<=q['capacity'],'storage full')
  for u,h in self.db['roster'].items():
   for kind in self.role(u)['lines']:need((u,kind,0) in slots,'missing equipment')
   if self.role(u)['ref']:
    for k,v in self.loadout(u).items():need(h['base'][k]==v,'snapshot drift')
 def save(self):
  with self.lock:
   self.validate_items()
   return super().save()
 def _spawn(self,key,place='stock',u='',slot=None):
  self.eq['serial']+=1;i='eq/'+str(self.eq['serial'])
  self.eq['records'][i]=dict(iid=i,key=key,place=place,owner=u,slot=slot)
  return i
 def enroll(self,u,cid,level,hp=None,skills=None):
  self.home();ident(u);need(u not in self.db['roster'],'hero duplicate')
  old=deepcopy(self.db)
  try:
   c=self.classes[cid]
   for kind,line in c['lines'].items():self._spawn(line[0],'worn',u,0)
   full=self.items[c['lines']['armour'][0]]['stats']['max_hp']*10000
   base={'uid':u,'def':c['role'],'hp':full if hp is None else hp,'hp_version':2,'hp_scale':10000,'stress':0,'resolve_level':level,'skills':skills or c.get('kit',[]),'trait':'','effects':[],'quirks':[],'diseases':[]}
   self.db['roster'][u]=dict(base=base,class_id=cid,items={},alive=True,max_hp=full)
   self._sync(u);self.validate_items();self.validate()
  except Exception:self.db=old;raise
 def _sync(self,u):
  h=self.holder(u);v=h['base']
  if self.role(u)['ref']:
   v.update(self.loadout(u));return super().refresh(u)
  # Missing battle class. Only the independent equipment projection is authorized.
  h['max_hp']=self.standalone(u)['max_hp']*10000;v['hp']=min(v['hp'],h['max_hp'])
 def standalone(self,u):
  stats=collections.Counter()
  for i,r,z in self.owned(u):
   if z['kind']!='trinket':stats.update(z['stats'])
  return dict(stats)
 def candidate(self,key):
  z=self.items[key];limit=z['limit']
  return not limit or sum(r['key']==key and r['place'] in ('stock','worn') for r in self.eq['records'].values())<limit
 def field(self,u,stat,base,*,light,phase='road',sub=''):
  need(whole(light) and light<=10000 and whole(base),'field context')
  rows=[];total=0
  for i,r,z in self.owned(u):
   for e in z.get('field',[]):
    if e['field']!=stat or e['sub']!=sub:continue
    ok={'always':True,'in_camp':phase=='camp','lightabove':light>100*e['value'],'lightbelow':light<100*e['value']}[e['rule']]
    if ok:total+=e['amount']
    rows.append(dict(uid=i,definition=z['id'],ref=e['ref'],active=ok,amount=e['amount']))
  additive=stat in ('party_surprise_chance','monsters_surprise_chance','scouting_chance')
  result=max(0,min(10000,base+total)) if additive else max(0,(base*(10000+total)+5000)//10000)
  return dict(before=base,modifier_bp=total,after=result,steps=rows)
 def issue(self,request_id,revision,op,**args):
  with self.lock:
   ident(request_id);q=self.eq;command=dict(operation=op,args=args,revision=revision)
   if request_id in q['history']:
    prior=q['history'][request_id];need(hashof(prior['command'])==hashof(command),'request conflict')
    return deepcopy(prior['result'])
   self.home();need(whole(revision) and revision==q['revision'],'stale')
   original=self.db;self.db=deepcopy(self.db)
   try:
    q=self.eq;rs=q['records'];before=dict(q['wallet']);touched=set()
    def pay(cost):
     for k,n in cost.items():
      need(whole(n) and q['wallet'].get(k,0)>=n,'funds')
      q['wallet'][k]=q['wallet'].get(k,0)-n
    def move(i,place,u='',slot=None):
     if rs[i]['owner']:touched.add(rs[i]['owner'])
     if u:touched.add(u)
     rs[i].update(place=place,owner=u,slot=slot)
    spec={'upgrade':'hero key','purchase':'hero key','award':'key receipt','buy':'offer','equip':'iid hero slot','swap':'iid hero slot','unequip':'iid','sell':'iid','lose':'iid','recover':'iid'}
    need(op in spec and set(args)==set(spec[op].split()),'operation')
    i=args.get('iid');u=args.get('hero');key=args.get('key')
    if i is not None:need(i in rs and self.items[rs[i]['key']]['kind']=='trinket','instance')
    if u is not None:self.holder(u)
    if op in ('purchase','upgrade'):
     z=self.items[key];need(z.get('owner')==self.role(u)['id'],'wrong class')
     i,r,_=next(a for a in self.owned(u) if a[2]['kind']==z['kind'])
     need(z['previous']==r['key'],'upgrade path')
     need(self.holder(u)['base']['resolve_level']>=z['requires_level'],'resolve')
     need(set(z['needs'])<=set(q['facilities']),'facility')
     if z['gate']and not z.get('mode_source'):
      q0=quote(self,'forge',z,u)
      need(q0['cost']==z['cost'] and q0['tier']==z['tier'],'forge quote drift')
     pay(z['cost']);r['key']=key;touched.add(u)
    elif op in ('award','buy'):
     if op=='buy':
      offer=args['offer'];need(offer in q['offers'],'no offer')
      key=q['offers'].pop(offer)
      price=quote(self,'buy',self.items[key],iid=offer)['cost']
      need(price=={'gold':self.items[key]['price']},'base price');pay(price)
     else:
      grant=ident(args['receipt']);need(grant not in q['receipts'],'duplicate award')
      q['receipts'][grant]=key
     need(self.items[key]['kind']=='trinket','award type')
     i=self._spawn(key)
    elif op in ('equip','swap'):
     r=rs[i];slot=args['slot'];need(whole(slot),'slot')
     need(r['place'] in ('stock','worn'),'not available')
     other=next((j for j,a,z in self.owned(u) if z['kind']=='trinket' and a['slot']==slot),None)
     if op=='swap':
      need(other and other!=i,'swap target')
      move(other,r['place'],r['owner'],r['slot'])
     else:need(not other,'occupied')
     move(i,'worn',u,slot)
    elif op=='sell':
     z=self.items[rs[i]['key']]
     need(rs[i]['place']=='stock' and z['rarity'] not in ('trophy','darkest_dungeon') and z['price']>0,'not saleable')
     income=int((Decimal(z['price'])*(1-Decimal(str(self.data['discount'])))).to_integral_value(rounding=ROUND_HALF_UP))
     if z['market']:need(quote(self,'sell',z,iid=i)['income']==income,'sell quote drift')
     need(income>0,'no resale value')
     q['wallet']['gold']=q['wallet'].get('gold',0)+income;move(i,'sold')
    else:
     origin,dest={'lose':(('stock','worn'),'lost'),'recover':(('lost',),'stock'),'unequip':(('worn',),'stock')}[op]
     need(rs[i]['place'] in origin,'wrong location');move(i,dest)
    for owner in sorted(touched):
     if self.role(owner)['ref']:self.holder(owner)['base'].update(self.loadout(owner))
    self.validate_items()
    for owner in sorted(touched):self._sync(owner)
    self.validate();q['revision']+=1
    result=dict(iid=i,revision=q['revision'],before=before,after=dict(q['wallet']),record=dict(rs[i]))
    q['history'][request_id]=dict(command=command,result=result)
    self.validate_items();return deepcopy(result)
   except Exception:self.db=original;raise
