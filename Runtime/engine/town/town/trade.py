"""Queries and commits share a single price/eligibility function. No rendering imports."""
from population import Population,money,Reject,require
from book import BUILDINGS
from decimal import Decimal
from copy import deepcopy
class Trades(Population):
    def store(self,k):return self.sites[k]['data']['stores'][0]['data']
    def activity(self,site,k):
        for a in self.sites[site]['data']['activities']:
            if a['id']==k:return a['data']
        raise Reject('activity')
    def applies(self,row,default):
        if 'upgrade_requirement_code' not in row:return True
        return row.get('upgrade_tree_id',default)+'@'+row['upgrade_requirement_code'] in self.s['upgrades']
    def tier(self,rows,tree=''):
        return next(x for x in reversed(rows) if self.applies(x,tree))
    def capacity(self):
        return self.tier(self.store('stage_coach')['roster_size_upgrades'])['amount']+self.extra
    def gate(self,site):
        g=self.sites[site]['gate']
        if self.s['done']<g['done']:return 'quests_required'
        if self.s['highest']<g['level']:return 'district_required'
        return ''
    def idle(self,uid):
        h=self.s['roster'].get(uid)
        return bool(h and h['alive'] and not h['away'] and not h['locked_activity'] and uid not in self.s['beds'] and uid not in self.s['away_party'])
    def discounted(self,site,base):
        data=self.store(site) if site=='nomad_wagon' else self.sites[site]['data']
        vals=next(v for k,v in data.items() if k.endswith('_cost_discount_upgrades'))
        discount=sum(Decimal(str(x['discount_percent'])) for x in vals if self.applies(x,''))
        return money(base,Decimal(1)-discount)
    def next_upgrades(self,site):
        held=self.s['upgrades']
        for tree in sorted(self.chains[site]):
            for code in sorted(self.trees[tree]):
                if tree+'@'+code not in held:
                    yield tree+'@'+code
                    break
    def priced(self,site,hero=''):
        require(site in BUILDINGS,'site')
        s=self.s;h=s['roster'].get(hero)
        blocked=self.gate(site)
        def quote(op,target,cost,reason='',personal=False,**meta):
            stop=blocked or ('out_of_town' if s['phase']!='town' else '') or reason
            if personal and not self.idle(hero):stop=stop or 'unavailable'
            if s.get('active'):
                activity=meta.get('activity')
                if activity:
                    if self.event_values('activity_lock',activity):stop=stop or 'closed'
                    if self.event_values('free_activity',activity):cost={}
                    else:
                        change=sum(self.event_values('activity_cost_change',activity))
                        cost={'gold':money(cost['gold'],1+change)}
                tag={'upgrade':'building','forge':target,'camp':'camping_skill'}.get(op)
                if tag and sum(self.event_values('upgrade_tag_free',tag))>s['used'].get(tag,0):
                    meta['grant']=tag;cost={}
                if op=='buy' and 'gold' in cost:
                    off=sum(self.event_values('upgrade_tag_discount','trinket'))+sum(self.event_values('nomad_wagon_trinket_discount',''))
                    if off:cost={'gold':money(cost['gold'],max(0,1-off))}
            if not stop and any(s['wallet'].get(k,0)<v for k,v in cost.items()):stop='funds'
            return dict(op=op,site=site,hero=hero if personal else '',target=target,cost=cost,reason=stop,**meta)
        if site=='stage_coach':
            full=sum(x['alive'] for x in s['roster'].values())>=self.capacity()
            for uid,x in sorted(s['coach'].items()):
                yield quote('hire',uid,{},'capacity' if full else '',role=x['role'],level=x['level'])
        if site=='nomad_wagon':
            cfg=self.store(site);sell=cfg['trinket_sell_value_discount_upgrades'][0]['discount_percent']
            worn={i for a in s['roster'].values() for i in a['trinkets']}
            for i,k in sorted(s['market'].items()):
                item=self.r['wares'][k]
                cost={'shard':item['shard']} if 'shard' in item else {'gold':self.discounted(site,item['price'])}
                yield quote('buy',i,cost,item=k,rarity=item['rarity'])
            for i,k in sorted(s['trinkets'].items()):
                item=self.r['wares'][k]
                if i not in worn:
                    if 'price' in item:yield quote('sell',i,{},income=money(item['price'],Decimal(1)-Decimal(str(sell))),item=k)
                    if h:
                        reason=''
                        if item['classes'] and h['role'] not in item['classes']:reason='class'
                        if len(h['trinkets'])>=2 or k in [s['trinkets'][x] for x in h['trinkets']]:reason='equipment'
                        yield quote('equip',i,{},reason,True,item=k)
                elif h and i in h['trinkets']:yield quote('unequip',i,{},personal=True,item=k)
        if h:
            role=h['role'];spec=self.r['units'][role];lv=h['level']
            if site in ('blacksmith','guild'):
                for key in (['weapon','armour'] if site=='blacksmith' else spec['skills']):
                    code=h[key] if site=='blacksmith' else h['skills'].get(key,-1)+1
                    tree=role+'.'+key
                    row=self.trees[tree].get(str(code))
                    if row is None:continue
                    unmet=[a for a in row['need'] if a not in s['upgrades'] and not a.startswith(tree+'@')]
                    need='resolve' if lv<row['level'] else 'prerequisite' if unmet else ''
                    op='forge' if site=='blacksmith' else 'learn' if code==0 else 'improve'
                    yield quote(op,key,{'gold':self.discounted(site,row['cost'].get('gold',0))},need,True,
                                tier=code+1 if op=='forge' else code,requires=unmet,level=row['level'])
            if site=='camping_trainer':
                for k,x in sorted(self.r['camp'][role].items()):
                    if k not in h['camp']:yield quote('camp',k,{'gold':self.discounted(site,x['gold'])},personal=True)
            if site in ('camping_trainer','guild'):
                known,active=(h['camp'],h['camp_equipped']) if site=='camping_trainer' else (h['skills'],h['equipped'])
                for k in sorted(known):
                    on=k in active
                    reason='slot' if not on and len(active)>=4 else 'last' if on and len(active)==1 else ''
                    if role=='abomination' and site=='guild':continue
                    yield quote('disable' if on else 'enable',k,{},reason,True)
            if site in ('sanitarium','abbey','tavern'):
                for a in self.sites[site]['data']['activities']:
                    k=a['id'];v=a['data'];tree=site+'.'+k
                    def tier(name):return self.tier(v[name+'_upgrades'],tree)
                    def fee(name):return money(tier(name)['cost_currency']['amount'],self.cfg['multiplier'][lv])
                    cap=tier('slot')['number_of_slots'];used=self.occupied(site,k)
                    reason='beds' if used>=cap else ''
                    if spec['activities'] and k not in spec['activities']:reason='class'
                    common=dict(activity=k,used=used,capacity=cap)
                    if site!='sanitarium':
                        banned=set(h['quirks'])|set(h['diseases'])
                        if any(banned.intersection(r['data']['quirk_library_names']) for r in v['requirements'] if r['type']=='not_have_quirks'):reason='quirk'
                        if not h['stress'] and not h['affliction']:reason=reason or 'calm'
                        cure=tier('affliction_cure')['chance'];heal=tier('stress')
                        yield quote('relief',k,{'gold':fee('cost')},reason,True,**common,
                             low=spec['heal'] or heal['heal_low'],high=spec['heal'] or heal['heal_high'],cure=cure,
                             risk=v['side_effects']['chance'])
                    elif k=='disease_treatment':
                        for illness in sorted(h['diseases']):
                            denial=reason or ('' if self.r['traits'][illness]['modify'] else 'immutable')
                            yield quote('cure',illness,{'gold':fee('disease_quirk_cost')},denial,True,**common,
                                        all_chance=tier('disease_quirk_cure_all_chance')['chance'])
                    else:
                        traits=self.r['traits']
                        locks=sum(bool(on) and traits[q]['positive'] for q,on in h['quirks'].items())
                        full=locks>=self.r['limits']['quirks_max_locked_positive']
                        ups=[];downs=[]
                        for q,on in sorted(h['quirks'].items()):
                            positive=traits[q]['positive'];denial=reason or ('' if traits[q]['modify'] else 'immutable')
                            if positive:
                                if on:continue
                                cost=fee('positive_quirk_cost')
                                denial=denial or ('lock_limit' if full else '')
                                yield quote('lock',q,{'gold':cost},denial,True,**common)
                                if not denial:ups.append((q,cost))
                            else:
                                cost=fee('permanent_negative_quirk_cost' if on else 'negative_quirk_cost')
                                yield quote('remove',q,{'gold':cost},denial,True,**common)
                                if not denial:downs.append((q,cost))
                        for q,cost in downs:
                            for positive,other in ups:
                                yield quote('both',q,{'gold':cost+other},'',True,**common,positive=positive)
        for ref in self.next_upgrades(site):
            tree,code=ref.split('@');row=self.trees[tree][code]
            missing=[r for r in row['need'] if r not in s['upgrades']]
            yield quote('upgrade',ref,dict(row['cost']),'prerequisite' if missing else '',requires=missing)
    def occupied(self,site,k):
        return sum(v['site']==site and v['activity']==k for v in self.s['beds'].values())+self.s['caretaker'].get(k,0)
    def perform(self,q):
        s=self.s;op=q['op'];t=q['target'];site=q['site'];uid=q['hero'];h=s['roster'].get(uid)
        require(not q['reason'],q['reason'])
        if 'grant' in q:
            tag=q['grant'];s['used'][tag]=s['used'].get(tag,0)+1
        for k,v in q['cost'].items():s['wallet'][k]-=v
        if op=='upgrade':s['upgrades'].append(t)
        elif op=='hire':s['roster'][t]=s['coach'].pop(t)
        elif op=='buy':s['trinkets'][t]=s['market'].pop(t)
        elif op=='sell':
            del s['trinkets'][t];s['wallet']['gold']+=q['income']
        elif op=='equip':h['trinkets'].append(t)
        elif op=='unequip':h['trinkets'].remove(t)
        elif op=='forge':
            h[t]=q['tier']
            if t=='armour' and 'hp_modifiers' not in self.r:
                old=h['max_hp'];h['max_hp']=self.r['units'][h['role']]['hp'][h[t]]
                h['hp']=min(h['max_hp'],max(1,h['hp']+h['max_hp']-old))
        elif op in ('learn','improve'):h['skills'][t]=q['tier']
        elif op=='camp':h['camp'].append(t)
        elif op in ('enable','disable'):
            slots=h['equipped'] if site=='guild' else h['camp_equipped']
            if op=='enable':slots.append(t)
            else:slots.remove(t)
        elif op in ('cure','relief','remove','lock','both'):
            s['beds'][uid]=deepcopy(q)
        else:raise Reject('unsupported')
        if op in ('equip','unequip') or (op=='forge' and t=='armour'):self.town_hp(h)
        self.events.append(dict(event='accepted',**deepcopy(q)))
