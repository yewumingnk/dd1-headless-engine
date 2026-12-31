"""Reuse the town quote API with the base tiers supplied by the caller. No store refresh."""
from core import *
from functools import lru_cache
sys.path.append(str(R/'town/town'))
from trade import Trades
@lru_cache(None)
def town():return read(R/'domain/state/domain.json')['town']
def quote(g,operation,z,u='',iid=''):
 t=town();api=Trades()
 api.r=t;api.sites=t['sites']['base'];api.trees=t['trees']['base']
 site='blacksmith' if operation=='forge' else 'nomad_wagon'
 gate=api.sites[site]['gate'];api.chains={site:[]}
 api.s=dict(phase='town',done=gate['done'],highest=gate['level'],upgrades=g.eq['facilities'],wallet=g.eq['wallet'],beds={},away_party=[],roster={},market={},trinkets={})
 if operation=='forge':
  api.s['roster'][u]=dict(role=g.role(u)['role'],level=g.holder(u)['base']['resolve_level'],alive=True,away=False,locked_activity=False,**{d['kind']:d['tier'] for i,r,d in g.owned(u) if d['kind']!='trinket'})
  target=z['kind']
 else:
  target=iid;api.s['market' if operation=='buy' else 'trinkets'][iid]=z['label']
 result=next(v for v in api.priced(site,u) if v['op']==operation and v['target']==target)
 need(not result['reason'],result['reason'])
 return result
