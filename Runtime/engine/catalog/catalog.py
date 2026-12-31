"""Definition-only catalog. Resolves immutable loadout descriptions, never commits game state."""
import json,re,hashlib
from pathlib import Path
from copy import deepcopy
SCHEMA='dd1.equipment/1'
def need(ok,reason):
    if not ok: raise ValueError(reason)
def unique(pairs):
    d={}
    for k,v in pairs:
        need(k not in d,'duplicate_key:'+k)
        d[k]=v
    return d
def read(p):return json.loads(Path(p).read_bytes(),object_pairs_hook=unique)
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def ident(s):
    need(isinstance(s,str) and re.fullmatch(r'[a-zA-Z0-9_.:/-]+',s) and all(x not in ('','.','..') for x in s.split('/')),'invalid_id')
    return s
def number(x):return type(x) is int and x>=0
def fields(obj,spec):
    need(type(obj) is dict and set(obj)==set(spec.split()),'invalid_fields')
def index(rows,reason):
    out={}
    for r in rows:
        k=ident(r['id'])
        need(k not in out,reason+':'+k)
        out[k]=r
    return out
STAT_KEYS={'weapon':'low high acc crit speed','armour':'max_hp dodge protection speed'}

class Catalog:
    def __init__(self,base,*extensions):
        doc=deepcopy(base)
        need(doc['schema']==SCHEMA and doc['mode']=='base' and doc['enabled']==[],'scope')
        self.effects=doc['effects']
        self.rarity=doc['rarities']
        self.requirements=doc['requirements']
        self.classes=index(doc['classes'],'duplicate_class')
        self.items=index(doc['items'],'duplicate_definition')
        self.sources=set(doc['sources'])
        for ext in extensions:self._extend(deepcopy(ext))
        self._validate()
    def _extend(self,ext):
        fields(ext,'schema source classes items')
        source=ident(ext['source'])
        need(ext['schema']=='dd1.equipment-extension/1' and source not in self.sources and source.split('/')[0] not in ('dd1','dlc'),'extension_source')
        self.sources.add(source)
        for n,table,err in [('classes',self.classes,'duplicate_class'),('items',self.items,'duplicate_definition')]:
            for i,row in enumerate(ext[n]):
                k=ident(row['id'])
                need(k not in table,err+':'+k)
                need(k.startswith(source+'/'),'namespace')
                need('ref' not in row and 'source' not in row,'forged_reference')
                row.update(source={'path':source,'pointer':f'/{n}/{i}'},ref=None)
                table[k]=row
    def _validate(self):
        used=set()
        linked=set()
        for key,c in self.classes.items():
            fields(c,'id label lines slots source ref')
            need(isinstance(c['label'],str) and c['label'].strip(),'class_label')
            need(set(c['lines'])==set(STAT_KEYS) and set(c['slots'])==set(STAT_KEYS)|{'trinket'},'slot_types')
            need(all(number(n) for n in c['slots'].values()),'capacity')
            for kind,line in c['lines'].items():
                need(type(line) is list and line and c['slots'][kind]>0,'empty_line')
                for i,k in enumerate(line):
                    need(k in self.items,'missing_gear:'+k)
                    r=self.items[k]
                    need(r['kind']==kind and r['owner']==key,'wrong_owner')
                    need(k not in linked,'repeated_gear')
                    linked.add(k)
                    need(number(r['tier']) and r['tier']==i and r['previous']==(line[i-1] if i else None),'broken_line')
                    need(number(r['requires_level']),'invalid_level')
                    if r['gate'] is not None:
                        gate=self.requirements.get(r['gate'])
                        need(gate and gate['definition']==k and gate['level']==r['requires_level'],'invalid_gate')
                        need(all(x in self.requirements for x in gate['needs']),'missing_prerequisite')
                    elif r['source']['path'] not in self.sources:raise ValueError('unknown_source')
                    elif 'sha256' in r['source'] and i:raise ValueError('missing_gate')
        for k,r in self.items.items():
            common='id label kind ref source '
            need(isinstance(r['label'],str) and r['label'].strip(),'item_label')
            if r['ref'] is not None:
                ref=ident(r['ref'])
                need(ref not in used,'duplicate_native_ref')
                used.add(ref)
            if r['kind']=='trinket':
                fields(r,common+'classes rarity limit buffs origin_dungeon price')
                owners=r['classes']
                need(type(owners) is list and len(set(owners))==len(owners) and all(x in self.classes for x in owners),'unknown_class')
                need(r['rarity'] in self.rarity,'unknown_rarity')
                need(number(r['limit']) and number(r['price']) and isinstance(r['origin_dungeon'],str),'invalid_metadata')
                need(type(r['buffs']) is list and all(k in self.effects and self.effects[k] for k in r['buffs']),'unknown_buff')
            else:
                need(r['kind'] in STAT_KEYS,'unknown_kind')
                fields(r,common+'owner tier stats previous gate requires_level')
                need(k in linked,'unlinked_gear')
                stats=r['stats']
                fields(stats,STAT_KEYS[r['kind']])
                need(all(type(x) is int for x in stats.values()),'invalid_stats')
                if r['kind']=='weapon':need(0<=stats['low']<=stats['high'],'damage_range')
                else:need(stats['max_hp']>0,'hp_range')
    def describe(self,k):
        need(k in self.items,'unknown_definition')
        r=deepcopy(self.items[k])
        if r['kind']=='trinket':
            r['conditions']=[deepcopy(self.effects[b]) for b in r['buffs']]
        elif r['gate']:r['conditions']=deepcopy(self.requirements[r['gate']])
        return r
    def resolve(self,heroes):
        """Validate a partial set of static references. No inventory or transactions."""
        seen=set(); counts={}; out=[]
        for hero in heroes:
            fields(hero,'uid class_id bindings')
            uid=ident(hero['uid']);cid=ident(hero['class_id'])
            need(uid not in seen,'duplicate_identity')
            seen.add(uid)
            need(cid in self.classes,'unknown_class')
            c=self.classes[cid];slots=set();worn=set()
            for binding in hero['bindings']:
                fields(binding,'iid definition kind slot')
                iid=ident(binding['iid']);k=ident(binding['definition'])
                need(iid not in seen,'duplicate_identity')
                seen.add(iid)
                need(k in self.items,'unknown_definition')
                r=self.items[k];kind=binding['kind'];n=binding['slot']
                need(kind==r['kind'],'wrong_kind')
                need(number(n) and n<c['slots'][kind],'slot_range')
                need((kind,n) not in slots,'occupied_slot')
                slots.add((kind,n))
                if kind=='trinket':
                    need(not r['classes'] or cid in r['classes'],'class_restriction')
                    need(k not in worn,'duplicate_on_hero')
                    worn.add(k)
                    counts[k]=counts.get(k,0)+1
                    need(not r['limit'] or counts[k]<=r['limit'],'declared_limit')
                else:need(r['owner']==cid,'wrong_owner')
                out.append(dict(hero=uid,class_id=cid,**binding,ref=r['ref'],source=deepcopy(r['source'])))
        return out
    def legacy_refs(self,hero):
        """Only return references representable in the frozen 39 entry schema."""
        rows=self.resolve([hero]);c=self.classes[hero['class_id']]
        need(c['ref'] is not None,'class_not_in_kernel')
        need(all(r['ref'] is not None for r in rows),'item_not_in_kernel')
        refs={}
        for kind in STAT_KEYS:
            matches=[r for r in rows if r['kind']==kind]
            need(len(matches)==1 and matches[0]['slot']==0,'legacy_gear_shape')
            refs[kind+'_ref']=matches[0]['ref']
        ts=sorted((r for r in rows if r['kind']=='trinket'),key=lambda r:r['slot'])
        need([r['slot'] for r in ts]==list(range(len(ts))),'legacy_slot_gap')
        need(all(len(r['iid'])<=120 for r in ts),'legacy_uid_length')
        refs['trinkets']=[dict(uid=r['iid'],ref=r['ref']) for r in ts]
        return refs
