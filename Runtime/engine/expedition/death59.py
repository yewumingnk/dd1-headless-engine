"""2.3 closeout. The owner, store and battle adapters stay on 42's pinned implementation."""
from copy import deepcopy
from pathlib import Path
import sys

BASE = Path(__file__).resolve().parent.parent / 'gear'
if str(BASE) not in sys.path:
    sys.path.insert(0, str(BASE))
from estate import Estate as Original
from core import need


class Estate(Original):
    def same_definition(self,iid,original,revision):
        # A recovery may be followed by one or more documented conversions.
        current=original
        for entry in sorted(self.eq['history'].values(),key=lambda x:x['result']['revision']):
            cmd=entry['command']
            if cmd['revision']<revision or cmd['operation']!='transform':continue
            data=cmd['args']
            if data['iid']!=iid:continue
            if current!=data['prior'] or data['item'] not in self.items:return False
            current=data['item']
        return current==self.eq['records'][iid]['key']

    def validate_items(self):
        super().validate_items()
        for uid, hero in self.db['roster'].items():
            if not hero['alive']:
                need(not hero['base']['trinkets'], 'dead wearer')
        for key, row in self.eq['history'].items():
            if not key.startswith('@'):
                continue
            command, result = row['command'], row['result']
            rev = result['revision']
            need(key == f'@death/{rev}' and command['operation'] == 'death'
                 and rev == command['revision'] + 1 <= self.eq['revision']
                 and result['before'] == result['after'], 'death receipt')
            lost = set()
            for victim in result['casualties']:
                owner = victim['uid']
                h = self.db['roster'][owner]
                need(not h['alive'] and h['max_hp'] == victim['retained_max_hp'], 'death snapshot')
                for bound in victim['bound']:
                    need(bound == self.eq['records'][bound['iid']] and bound['owner'] == owner,
                         'dead gear drift')
                for move in victim['losses']:
                    before = move['from']
                    iid = before['iid']
                    need(iid not in lost and before['owner'] == owner and before['place'] == 'worn'
                         and self.same_definition(iid,before['key'],rev)
                         and move['to'] == dict(before, owner='', slot=None, place='lost'),
                         'loss receipt')
                    lost.add(iid)

    def _death_receipt(self, transfer, before, profiles):
        q = self.eq
        previous = before['equipment']
        casualties = []
        expected = deepcopy(previous['records'])
        for hero in transfer['heroes']:
            if hero['alive']:
                continue
            owner = hero['uid']
            need(before['roster'][owner]['alive'] and hero['death_event'] > 0, 'missing death event')
            actor = self.db['roster'][owner]
            bound, losses = [], []
            for iid, item in previous['records'].items():
                if item['owner'] != owner:
                    continue
                if self.items[item['key']]['kind'] != 'trinket':
                    bound.append(dict(item))
                    continue
                expected[iid].update(place='lost', owner='', slot=None)
                losses.append({'from': dict(item), 'to': dict(expected[iid])})
            if losses:
                # Re-evaluate with the pre-death, profile-safe actor and post-combat
                # diseases. Do not change the historical terminal frame or revive the actor.
                member = profiles[owner]
                member.update(trinkets=[], diseases=hero['diseases'], effects=[])
                request = deepcopy(self.template)
                request['entry']['heroes'] = [member]
                snapshot = self.profile_engine.entry(request, 'profile')['profiles'][0]
                actor['max_hp'] = snapshot['max_hp']
            casualties.append(dict(uid=owner, event=hero['death_event'], bound=bound, losses=losses,
                                   terminal_max_hp=hero['max_hp'], retained_max_hp=actor['max_hp']))
        need(q == dict(previous, records=expected), 'unexpected equipment mutation')
        if not casualties:
            return
        # '@' cannot appear in a public request ID. One atomic revision per terminal settlement.
        rev = previous['revision'] + 1
        key = f'@death/{rev}'
        need(key not in q['history'], 'duplicate death settlement')
        args = {k: transfer[k] for k in ('timeline', 'id', 'battle', 'seq', 'rules_sha256')}
        command = dict(operation='death', revision=previous['revision'], args=args)
        result = dict(revision=rev, before=dict(previous['wallet']), after=dict(q['wallet']),
                      casualties=casualties)
        q['history'][key] = dict(command=command, result=result)
        q['revision'] = rev

    def settle(self, frame):
        # issue(), save() and settlement share the same re-entrant writer lock.
        with self.lock:
            trip = self.db['trip']
            need(trip and frame['state']['clock']['uid'] == trip['timeline'], 'stale_trip')
            original = self.db
            self.db = self.save()
            try:
                profiles = {u: self.member(u, profile=True) for u in trip['order']}
                transfer = super().settle(frame)
                self._death_receipt(transfer, original, profiles)
                self.validate_items()
                self.validate()
                return transfer
            except Exception:
                self.db = original
                raise

