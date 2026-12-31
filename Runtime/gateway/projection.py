"""Additive public-fact candidate. Runs inside the calculation worker only."""
import runtime as rt
from copy import deepcopy
def project(game,o):
 facts=dict(schema=1,phase=o['phase'],modules=o.get('configuration',{}).get('modules',[])[:])
 if o['phase']=='town':
  t=game.t;s=t.s;sites={};offers=[]
  legal=o.get('quotes',{})
  for site in t.chains:
   trees={tree:[tree+'@'+code for code in t.trees[tree]]for tree in t.chains[site]}
   ids=[v for values in trees.values()for v in values];held=set(s['upgrades']);reason=t.gate(site)
   activities=[]
   for a in t.sites[site]['data'].get('activities',[]):
    k=a['id'];rows=a['data'].get('slot_upgrades',[])
    capacity=t.tier(rows,site+'.'+k)['number_of_slots']if rows else None
    activities.append(dict(id=k,occupied=t.occupied(site,k),capacity=capacity,closed=bool(t.event_values('activity_lock',k))))
   sites[site]=dict(logicalID='facility/'+site,access='locked'if reason else 'open',reason=reason,purchased=[k for k in ids if k in held],upgradeCount=sum(k in held for k in ids),upgradeTotal=len(ids),trees={k:dict(count=sum(v in held for v in vals),total=len(vals))for k,vals in trees.items()},appearanceStage=None,activities=activities,occupants=[dict(hero=u,activity=v['activity'])for u,v in s['beds'].items()if v['site']==site])
   for hero in ['',*s['roster']]:
    for q in t.priced(site,hero):
     key=rt.key(q)[:24];action=['town',key]if key in legal and ['town',key]in o['actions']else None
     # A filtered legal quote stays unavailable even if the generic price has no reason.
     row={k:deepcopy(v)for k,v in q.items()if k in ('op','site','hero','target','cost','reason','requires','activity','used','capacity','role','level','item','rarity','income','positive','disease')}
     row.update(id=key,action=action,reason=q.get('reason')or(''if action else 'not_available'))
     if row not in offers:offers.append(row)
  facts['town']=dict(facilities=sites,offers=offers,activeEvents=s.get('active',[])[:],eventHistory=s.get('town_events',[])[:],used=deepcopy(s.get('used',{})),heroAvailability={u:dict(idle=t.idle(u),away=h.get('away',0),lockedActivity=h.get('locked_activity',''))for u,h in s['roster'].items()})
 if o['phase']in ('town','market')and getattr(game,'offer',None):
  facts['selectedExpedition']={k:deepcopy(game.offer[k])for k in ('region','kind','difficulty','length','goal','plot')if k in game.offer}
 if o['phase']=='market':
  facts['supply']={k:deepcopy(o[k])for k in ('stock','prices','currencies','cart','capacity','slots','warning')if k in o}
 if o['phase']=='event':facts['event']={k:deepcopy(o[k])for k in ('pending','event_offer')if k in o}
 if o['phase']in ('field','combat'):
  m=o.get('map',{});p=m.get('position');v=m.get('cells',{}).get(p)
  if v is not None:
   typ='room'if v[2]else 'corridor'
   facts['scene']=dict(logicalID='region/'+o['zone']+'/'+typ,region=o['zone'],location=p,type=typ,entrance=p==game.road.g['entry'],atDoor=p in game.road.g.get('doors',[]),backgroundVariant=None,variantStatus='not-stored-by-core',plot=o.get('plot'),interactions=deepcopy(o.get('event')))
   wave=getattr(game,'wavebook',None)
   if wave and o['phase']=='combat':
    step,_=rt.waves.step_at(game.wave(),wave)
    if step and step.get('background')is not None:facts['scene'].update(backgroundVariant=step['background'],variantStatus='wave-step')
  facts['combat']=dict(actor=o.get('actor'),round=o.get('round'),wave=deepcopy(o.get('wave')),flashbacks=deepcopy(o.get('completed_flashbacks')))
 facts['transition']=dict(phase=o['phase'],week=o.get('week'),notice=o.get('notice'),pending=o.get('pending'),ending=deepcopy(o.get('ending')))
 # Stable per-domain tokens. Re-observing and resuming creates no synthetic game events.
 facts['tokens']={k:rt.key(v)for k,v in facts.items()if isinstance(v,dict)}
 return facts
class Campaign(rt.Campaign):
 def observe(self):
  o=super().observe()
  if not getattr(self,'_legacy_projection_digest',False):o['view_facts']=project(self,o)
  return o
 def digest(self):
  previous=getattr(self,'_legacy_projection_digest',False);self._legacy_projection_digest=True
  try:return super().digest()
  finally:self._legacy_projection_digest=previous
