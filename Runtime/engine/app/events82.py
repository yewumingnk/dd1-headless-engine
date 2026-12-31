"""Town event payments use the projected roster, authoritative wallet and campaign tape."""
from collections import Counter
HEAL={'roster_disease_heal','roster_stress_heal'}
def supported(rows):
 costs=[v for v in rows if v['type']=='event_cost']
 heals=[v for v in rows if v['type'] in HEAL]
 return bool(costs and heals and len(costs)+len(heals)==len(rows) and all(v['string_data'] for v in costs)
             and all(v['number_data']>0 and int(v['number_data'])==v['number_data'] for v in rows))
def quote(t):
 if not t.pending or t.pending not in t.s.get('active',[]):return
 rows=next(x['effects'] for x in t.r['events'][t.pending] if t.available_scope(x))
 if not supported(rows):return
 cost=Counter()
 for v in rows:
  if v['type']=='event_cost':cost[v['string_data']]+=int(v['number_data'])
 return dict(id=t.pending,cost=dict(cost),effects=[v for v in rows if v['type'] in HEAL],affordable=all(t.game.g.eq['wallet'].get(k,0)>=n for k,n in cost.items()))
def apply(t,q):
 if not q or not q['affordable'] or q!=quote(t):raise ValueError('stale event')
 t.project()
 s=t.s
 for k,n in q['cost'].items():s['wallet'][k]-=n
 changes={}
 for uid,h in sorted(s['roster'].items()):
  if not h['alive']:continue
  record=changes[uid]=dict(stress_before=h['stress'],removed=[])
  for effect in q['effects']:
   n=int(effect['number_data'])
   if effect['type']=='roster_stress_heal':
    h['stress']=max(0,h['stress']-n)
    if not h['stress'] and h['affliction']:h.update(trait='',affliction='')
   elif effect['type']=='roster_disease_heal':
    pool=sorted(k for k in h['diseases'] if t.r['traits'].get(k,{}).get('modify') and t.modifiable(k))
    for k in t.sample('event_heal',pool,min(len(pool),n)) if pool else []:
     h['diseases'].remove(k);record['removed'].append(k)
  record['stress_after']=h['stress']
 t.sync('event_purchase',q)
 t.events.append(dict(event='event_purchase',week=s['week'],quote=q,changes=changes))
 t.acknowledge()
