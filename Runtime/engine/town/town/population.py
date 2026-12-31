"""Deterministic town-only streams and population pools. Not DD1's native random generator."""
from copy import deepcopy
from decimal import Decimal,ROUND_HALF_UP
from hashlib import sha256
class Reject(ValueError):pass
def require(pred,code):
    if not pred:raise Reject(code)
def money(base,factor):
    return int((Decimal(str(base))*Decimal(str(factor))).to_integral_value(rounding=ROUND_HALF_UP))
class Population:
    def random(self,channel):
        cursors=self._cursor
        i=cursors.get(channel,0);cursors[channel]=i+1
        data=f'town/1|{self._seed}|{channel}|{i}'.encode()
        return int.from_bytes(sha256(data).digest()[:8],'little')/2**64
    def pick(self,channel,options,weight=lambda x:1):
        pairs=[(x,weight(x)) for x in options if weight(x)>0]
        require(pairs,'no_pool_'+channel)
        cursor=self.random(channel)*sum(v for _,v in pairs)
        for x,v in pairs:
            cursor-=v
            if cursor<0:return x
        return pairs[-1][0]
    def sample(self,channel,pool,n):
        a=list(pool);out=[]
        for _ in range(min(n,len(a))):
            x=self.pick(channel,a);a.remove(x);out.append(x)
        return out
    def uid(self,kind):
        self.s['serial']+=1
        return kind+'/'+str(self.s['serial'])
    def available_scope(self,entry):
        return entry['scope']=='base' or entry['scope'] in self.s['enabled']
    def set_events(self,active,spent=None):
        # Only the campaign supplies active event IDs. Recruitment prerequisites use history.
        for k in ('active','used'):self.s.pop(k,None)
        if not active:return
        require(len(set(active))==len(active),'duplicate_event')
        for name in active:
            rows=[x for x in self.r['events'].get(name,[]) if self.available_scope(x)]
            require(rows and all(x['effects']==rows[0]['effects'] for x in rows),'unresolved_event')
        self.s.update(active=list(active),used=dict(spent or {}))
    def event_rows(self,kind):
        for name in self.s.get('active',[]):
            r=next(x for x in self.r['events'][name] if self.available_scope(x))
            for row in r['effects']:
                if row['type']==kind:yield row
    def event_values(self,kind,key):
        return [x['number_data'] for x in self.event_rows(kind) if x['string_data']==key]
    def eligible_quirk(self,h,q):
        row=self.r['traits'][q]
        if q in h['quirks'] or q in h['diseases'] or row['disease'] or not self.available_scope(row):return False
        return all(k not in row['excludes'] and q not in self.r['traits'][k]['excludes'] for k in h['quirks'])
    def add_quirk(self,h,q):
        if not self.eligible_quirk(h,q):return False
        traits=self.r['traits'];positive=traits[q]['positive']
        group=[k for k in h['quirks'] if traits[k]['positive']==positive]
        if len(group)>=self.r['limits']['quirks_max_'+('positive' if positive else 'negative')]:
            pool=[k for k in group if not h['quirks'][k] and traits[k]['replace']]
            if not pool:return False
            old=self.pick('side',sorted(pool));del h['quirks'][old]
        h['quirks'][q]=False
        return True
    def town_hp(self,h):
        # Only permanent, unconditional effects from the same pre5 rule pack.
        # Preserve existing wounds. Never use this on a returned battle receipt.
        if not h['alive'] or 'hp_modifiers' not in self.r:return
        mods=self.r['hp_modifiers']
        delta=sum(mods[k].get(x,0) for k in ('diseases','quirks') for x in h[k])
        delta+=sum(mods['trinkets'].get(self.s['trinkets'][x],0) for x in h['trinkets'])
        base=self.r['units'][h['role']]['hp'][h['armour']]
        cap=max(1,(base*(10000+delta)+5000)//10000)
        h['hp']=cap if h['hp']==h['max_hp'] else min(max(1,cap-1),h['hp'])
        h['max_hp']=cap
    def make_hero(self,role,bonus=None):
        spec=self.r['units'][role];g=spec['generation'];b=bonus or {}
        level=b.get('level',0)
        hp=spec['hp'][level]
        known=list(spec['guaranteed'])
        n=g['number_of_random_combat_skills']+b.get('number_of_extra_combat_skills',0)
        known+=self.sample('loadout',[x for x in spec['skills'] if x not in known],n-len(known))
        camps=self.r['camp'][role]
        chosen=[]
        for shared,field in [(True,'number_of_shared_camping_skills'),(False,'number_of_class_specific_camping_skills')]:
            chosen+=self.sample('loadout',sorted(k for k,v in camps.items() if v['shared']==shared),g[field])
        target=g['number_of_shared_camping_skills']+g['number_of_class_specific_camping_skills']+b.get('number_of_extra_camping_skills',0)
        chosen+=self.sample('loadout',sorted(set(camps)-set(chosen)),target-len(chosen))
        h=dict(role=role,hp=hp,max_hp=hp,stress=0,xp=self.cfg['levels'][level],level=level,weapon=level,armour=level,
            skills={x:level for x in known},equipped=known[:4],camp=chosen,camp_equipped=chosen[:4],quirks={},diseases=[],
            alive=True,away=0,affliction='',buffs=[],trinkets=[],effects=[],locked_activity='',trait='',veteran=False)
        for positive,name in [(True,'positive'),(False,'negative')]:
            a=g['number_of_'+name+'_quirks_min'];z=g['number_of_'+name+'_quirks_max']
            amount=a+int(self.random('quirks')*(1+z-a))+b.get('number_of_extra_'+name+'_quirks',0)
            for _ in range(amount):
                pool=[k for k in self.quirk_pool[positive] if self.eligible_quirk(h,k)]
                if not pool:break
                self.add_quirk(h,self.pick('quirks',pool,lambda k:self.r['traits'][k]['weight']))
        self.town_hp(h)
        return h
    def roll_tier(self,deaths):
        rows=self.store('stage_coach')['upgraded_recruits_upgrades']
        applicable=[x for x in rows if self.applies(x,'')]
        for row in reversed(applicable):
            for lv in deaths:
                if lv in row['guaranteed_previous_raid_dead_hero_levels']:
                    deaths.remove(lv);return row
        u=self.random('tier')
        for row in reversed(applicable):
            u-=row['chance']
            if u<0:return row
        return None
    def refresh_coach(self,first=False,dead=()):
        data=self.store('stage_coach');deaths=list(dead)
        roles=list(data['first_hero_classes']) if first else []
        pool=[k for k,spec in self.r['units'].items() if self.available_scope(spec) and
              (not spec['requires_event'] or spec['requires_event'] in self.s['town_events'])]
        n=self.tier(data['number_of_recruits_upgrades'])['amount']
        while len(roles)<n:
            roles.append(self.pick('coach',sorted(pool),lambda k:self.r['units'][k]['generation']['number_of_cards_in_deck']))
        self.s['coach']={self.uid('roster'):self.make_hero(k,None if first else self.roll_tier(deaths)) for k in roles}
        for x in self.event_rows('bonus_recruit'):
            role=x['string_data']
            if self.available_scope(self.r['units'][role]):
                for _ in range(int(x['number_data'])):self.s['coach'][self.uid('roster')]=self.make_hero(role)
    def draw_item(self,rarity):
        used=list(self.s['trinkets'].values())+list(self.s['market'].values())
        pool=[k for k in self.goods[rarity] if not self.r['wares'][k]['limit'] or used.count(k)<self.r['wares'][k]['limit']]
        return self.pick('wares',pool) if pool else None
    def refresh_market(self):
        data=self.store('nomad_wagon')
        self.s['market']={}
        for i in range(self.tier(data['number_of_trinkets_upgrades'])['amount']):
            rarity=self.pick('rarity',data['rarity_generation_table'],lambda x:x['chance'])['rarity']
            item=self.draw_item(rarity)
            require(item,'stock_rule')
            self.s['market'][self.uid('trinket')]=item
        if 'farm' in self.s['enabled'] and 'shard_limit' in self.r:
            pool=[k for k,v in sorted(self.r['wares'].items()) if v['rarity']=='comet' and self.available_scope(v)
                  and all(self.available_scope(self.r['units'][c]) for c in v['classes']) and k not in self.s['trinkets'].values()]
            require(len(pool)<=self.r['shard_limit'],'shard_stock_rule')
            for k in pool:self.s['market'][self.uid('trinket')]=k
    def resolve_side(self,h,act,uid):
        side=act['side_effects']
        if self.random('side')>=side['chance']:return
        res=self.pick('side',side['results'],lambda x:x['chance'])
        typ=res['type'];opts=res['data']
        value=self.pick('side',opts,lambda x:x['chance']) if opts else {}
        effect=dict(event=typ,hero=uid,applied=True,value=value)
        if typ=='go_missing':h['away']=value['duration']
        elif typ=='activity_lock':
            h['locked_activity']=self.s['beds'][uid]['target']
        elif typ=='add_quirk':effect['applied']=self.add_quirk(h,value['quirk_library_name'])
        elif typ=='apply_buff':h['buffs'].extend(x for x in value['buff_library_ids'] if x not in h['buffs'])
        elif typ in ('add_currency','remove_currency'):
            cur=value['type'];w=self.s['wallet'];amt=value['amount']
            change=amt if typ=='add_currency' else -min(w.get(cur,0),amt)
            w[cur]=w.get(cur,0)+change;effect['delta']=change
        elif typ=='add_trinket':
            item=self.draw_item(value['rarity'])
            if item:
                iid=self.uid('trinket');self.s['trinkets'][iid]=item;effect.update(item=item,iid=iid)
            else:effect['applied']=False
        elif typ=='remove_trinket':
            worn={i for hero in self.s['roster'].values() for i in hero['trinkets']}
            pool=sorted(i for i,k in self.s['trinkets'].items() if i not in worn and self.r['wares'][k]['rarity']==value.get('rarity'))
            if pool:
                iid=self.pick('side',pool);effect.update(item=self.s['trinkets'].pop(iid),iid=iid)
            else:effect['applied']=False
        else:raise Reject('missing_side_rule')
        self.events.append(effect)
    def settle_week(self,party=(),dead=(),active=()):
        s=self.s;old=s['week'];s['week']+=1
        for uid,h in sorted(s['roster'].items()):
            if not h['alive'] or uid in party:continue
            if h['away']>0:
                h['away']-=1
                if not h['away']:self.events.append(dict(event='returned',hero=uid))
                continue
            bed=s['beds'].get(uid)
            if bed is None:
                if h['locked_activity']:
                    h['locked_activity']='';self.events.append(dict(event='released',hero=uid));continue
                h['stress']=max(0,h['stress']-self.cfg['rest']);continue
            typ=bed['op'];target=bed['target'];site=bed['site']
            before=h['stress']
            if typ=='relief':
                a=self.activity(site,target)
                amount=bed['low']+int(self.random('healing')*(1+bed['high']-bed['low']))
                h['stress']=max(0,h['stress']-amount)
                if h['affliction'] and self.random('healing')<bed['cure']:
                    if h['trait']==h['affliction']:h['trait']=''
                    h['affliction']=''
                self.resolve_side(h,a,uid)
            elif typ=='cure':
                h['diseases'].remove(target)
                if self.random('treatment')<bed['all_chance']:
                    h['diseases']=[x for x in h['diseases'] if not self.r['traits'][x]['modify']]
            elif typ in ('remove','lock','both'):
                if typ in ('remove','both'):del h['quirks'][target]
                if typ in ('lock','both'):h['quirks'][bed.get('positive',target)]=True
            else:raise Reject('bed_effect')
            self.town_hp(h)
            self.events.append(dict(event='settled',site=site,hero=uid,service=typ,target=target,before=before,after=h['stress'],
                                    **({'positive':bed['positive']} if typ=='both' else {})))
        s['beds'].clear();s['caretaker']={}
        self.set_events(active)
        self.refresh_coach(dead=dead);self.refresh_market()
        self.events.append(dict(event='week',before=old,after=s['week']))
