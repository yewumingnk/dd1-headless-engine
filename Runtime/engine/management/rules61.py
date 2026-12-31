from pathlib import Path
import sys,csv,json
HERE=Path(__file__).resolve().parent
ROOT61=HERE.parent
PARENT=ROOT61/'expedition'
TOWN=ROOT61/'town/town'
sys.path.insert(0,str(PARENT))
from raid import *
from registry import hashof
sys.path.insert(0,str(TOWN))
from trade import Trades,BUILDINGS,money
BOOK12=TOWN/'build/hamlet-e7a69cea494b9f79.json'
RULE12=read(BOOK12)
DOMAIN=read(R/'domain/state/domain.json')
ROLES={k for k,v in RULE12['units'].items() if v['scope']=='base'}
BASE_CLASSES={'dd1/base/'+k for k in ROLES}
OPTS={'enabled':[],'mode':'base'}
def rows(name):
 with (R/'events/town/data'/name).open(encoding='utf-8-sig') as f:return list(csv.DictReader(f,delimiter='\t'))
EVENTS={x['key']:dict(x,req=json.loads(x['requirements'])) for x in rows('eventList.tsv') if x['source'].startswith('campaign/') and 'arena.' not in x['source']}
SETTINGS={x['key']:json.loads(x['data']) for x in rows('state.tsv') if x['source'].startswith('campaign/town_events/')}

BUFFS={x['id']:x for x in read(RULES.parents[1]/'shared/buffs/base.buffs.json')['buffs']}
PLOTS=read(RULES/'quest.plot_quests.json')['plot_quests']
COUNTS=read(RULES/'number.quest.generation.json')['generation']['number']['number_of_quests_per_town_visit_table']
BASE_ITEMS={v['label']:k for k,v in LEDGER['items'].items() if k.startswith('dd1/base/') and v['kind']=='trinket'}
def restrict(g):
 need(not g.enabled and g.options==OPTS,'base only')
 g.classes={k:g.classes[k] for k in sorted(BASE_CLASSES)}
 g.items={k:v for k,v in g.items.items() if k.startswith('dd1/base/') and (v['kind']!='trinket' or k in BASE_ITEMS.values())}
 need(len(g.classes)==15 and all(x['class_id'] in BASE_CLASSES for x in g.db['roster'].values()),'foreign class')
 g.library={k:g.library[k] for k in g.classes}
 g.data=dict(g.data,classes=g.classes,items=g.items,modules=[],reward_tables={})
 g.db.update(academy=hashof(g.library),modules=[])
 g.fingerprint=g.eq['config']=hashof(g.data)
 g.validate_items();g.audit()
