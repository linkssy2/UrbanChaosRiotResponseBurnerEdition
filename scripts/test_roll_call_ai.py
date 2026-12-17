"""Small synthetic Roll Call character behaviours and a two-node walk graph."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from roll_call_ai import (ai_data, _orders, RUN, WALK, FLAG, HOLD, BARREL, CAPTOR, WAKE, SAW, CANISTER,
                          DIE, FACE_ACTOR, FACE_NODE, MARKER, ON_FLAG, PAUSE, TEAM, TIMED_BARREL, WALL_JUMP,
                          CREW_ACTION, HOSE, VOICE)
from test_roll_call_entities import level, words
from test_roll_call_events import actor


def scene(initial='MoveRunBehaviour', payload=(1, 0xf00c8, 3),
          second=200, dest=1, role='BurnersBlazerBehaviour'):
    items = [actor('Character', 0, words(0, 1, 2, 0, 0)),
             actor(initial, 0, words(*payload)),
             actor(role, 0),
             actor('PlayLoopedAnimBehaviour', 0, words(0, -1082130432, 4, 1, 6, 5)),
             actor('BurnersBlazerAttackBehaviour', 0, words(5, 1, 0xf0014, 0, 0)),
             actor('NoCondition', 0)]
    data = bytearray(level(11, items))
    struct.pack_into('<I', data, 12 + 11*8 + 16, 2)
    for key, link in ((20, dest), (second, 0)):
        data.extend(struct.pack('<I3f4I', key, 0, 0, key, 1, 1, link, 0))
    return data


class NavigationTests(unittest.TestCase):
    def test_specialized_order_links_and_early_reactions(self):
        def orders(*rows):
            people = [{'kind': 'Character', 'payload': words(0, 1, 2)}]
            people.extend({'kind': k, 'payload': words(*args)} for k, args in rows)
            return list(_orders({'entities': people, 'revision': 11, 'flag_count': 8}, 0, {}))

        self.assertEqual(orders(('HostageTakerBehaviour', (1, 3, 0, 0, 1, 4, 4, -1, 0, 1, 2)),
                                ('BangerHostageTaker', ()), ('Character', ()), ('NoBehaviour', ())),
                         [(FLAG, 4), (CAPTOR, 3), (HOLD, 0)])
        self.assertEqual(orders(('PlayLoopedAnimBehaviour', (0, 0, 4, 1, 6, 3)),
                                ('BurnersBruteBehaviour', ()), ('IfCharacterIsShotRunBehaviour', (4,)),
                                ('ForcedDeathBehaviour', ())), [(WAKE, 6), (DIE, 0)])
        self.assertEqual(orders(('ChainsawDoor', (1, 3, 4)), ('SaintsProphetBehaviour', ()),
                                ('BreakableProp', ()), ('NoBehaviour', ())), [(SAW, 3), (HOLD, 0)])
        self.assertEqual(orders(('BruteGasCanisterAttackBehaviour', (0, 1, 3, 5)),
                                ('BurnersBruteBehaviour', ()), ('GasCanisterPoint', (1, 5, 1, 4)),
                                ('GasCanister', ()), ('NoBehaviour', ())), [(CANISTER, 3 << 16 | 4), (HOLD, 0)])
        self.assertEqual(orders(('TargetEntityBehaviour', (1, 3, 4)), ('BurnersBlazerBehaviour', ()),
                                ('DummyTarget', ()), ('ThrowBarrel', (0, 0, 0, 0, 0, 0, 1, 7, 5)),
                                ('NoBehaviour', ())), [(BARREL, 3), (FLAG, 7), (HOLD, 0)])
        def timed(low, high):
            return orders(('TargetEntityBehaviour', (1, 3, 4)), ('BurnersBlazerBehaviour', ()),
                          ('DummyTarget', ()), ('ThrowBarrel', (0, low, high, 0, 0, 0, 1, 7, 5)),
                          ('NoBehaviour', ()))
        self.assertEqual(timed(0x3f800000, 0x40400000),
                         [(TIMED_BARREL, 3 | 100 << 12 | 300 << 22), (FLAG, 7), (HOLD, 0)])
        with self.assertRaises(ValueError):
            timed(0x40400000, 0x3f800000)
        def police(condition):
            return orders(('JoinPlayersTeam', (0, 4, 3, 4, 4)), ('CopForPlayersTeam', ()),
                          (condition, (1, 6, 5)), ('NoBehaviour', ()),
                          ('PlayLoopedAnimBehaviour', (0, -1082130432, 6, 1, 7, 4)),
                          ('JoinPlayersTeam', (1, 2, 4, 4, 4, 4)))
        self.assertEqual(police('WhenFlagSetRunBehaviour'), [(TEAM, 6), (FLAG, 7), (TEAM, 2), (HOLD, 0)])
        with self.assertRaises(ValueError):
            police('NoCondition')
        with self.assertRaises(ValueError):
            orders(('ChainsawDoor', (1, 2, 3)), ('Character', ()), ('NoBehaviour', ()))

    def test_turn_to_sparse_node_or_entity_and_finite_loop(self):
        for ref, command, index in ((0xf00c8, FACE_NODE, 1), (2, FACE_ACTOR, 2)):
            data = ai_data(scene('FaceEntityBehaviour', (1, ref, 0, 0x430c0000, 3)))
            self.assertEqual(data[60:], words(3, command, index | 140 << 16, FLAG, 6, 6, 0) + bytes(20))
        for ref, rate in ((6, 0x430c0000), (0xf00aa, 0x430c0000), (2, 0), (2, 0x7fc00000)):
            with self.assertRaises(ValueError):
                ai_data(scene('FaceEntityBehaviour', (1, ref, 0, rate, 3)))
        data = ai_data(scene('PlayLoopedAnimBehaviour', (1, 0x41200000, 3, 0, 5)))
        self.assertEqual(data[60:], words(3, PAUSE, 10000, FLAG, 6, 6, 0) + bytes(20))

    def test_marker_faction_until_scripted_death(self):
        def row(kind, *args):
            return dict(kind=kind, payload=words(*args))
        actors = [row('Character', 1, 1, 2, 3), row('FactionDefinition', 0, 1, 4),
                  row('BurnersBruteAttackBehaviour', 5), row('BurnersBruteBehaviour'),
                  row('FactionDefinition', 0, 0), row('WhenFlagSetRunBehaviour', 1, 3, 6),
                  row('ForcedDeathBehaviour'), row('DummyTarget', 1, 1), row('DummyTarget', 1, 4)]
        stage = {'entities': actors, 'revision': 11, 'flag_count': 4}
        self.assertEqual(list(_orders(stage, 0, {})), [(MARKER, 8), (ON_FLAG, 3), (DIE, 0)])
        actors[1] = row('FactionDefinition', 0, 2, 4, 1)
        self.assertEqual(list(_orders(stage, 0, {})), [(ON_FLAG, 3), (DIE, 0)])

    def test_may_entrance_clip_and_facing_commands(self):
        level_data = {'revision': 9, 'nodes': [{'first': 1, 'position': (50, 0, 420)}],
                      'entities': [{'payload': words(0, 1, 2, 1, 3)},
                                   {'kind': 'PlayAnimBehaviour', 'payload': words(7, 4)},
                                   {'kind': 'BurnersBruteBehaviour'},
                                   {'matrix': (1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1)},
                                   {'kind': 'ScriptedBehaviour', 'payload': words(1, 0, 5),
                                    'scripts': [{'commands': ((14, (0, 1, 0)), (15, (3, 1, 0)))}],
                                    'groups': [{'choices': ((0, 0, 99),), 'priority': 1}],
                                    'conditions': []},
                                   {'kind': 'NoBehaviour', 'payload': b''}]}
        self.assertEqual(list(_orders(level_data, 0, {})), [(WALL_JUMP, 2 << 16), (FACE_NODE, 140 << 16),
                                                            (FACE_ACTOR, 3 | 140 << 16), (HOLD, 0)])

    def test_may_group_precedes_conditional_move(self):
        action = {'kind': 'ScriptedBehaviour', 'payload': words(1, 0, 2),
                  'scripts': [{'commands': ((3, 1),)}, {'commands': ((3, 0), (5, 0))}],
                  'groups': [{'choices': ((1, 0, 99),), 'priority': 1}],
                  'conditions': [{'choices': ((0, 0, 99),), 'priority': 3, 'tests': ((2, 1),)}]}
        level_data = {'revision': 9, 'nodes': [0, 1], 'flag_count': 3,
                      'entities': [{'payload': words(0, 1, 2)}, action, {'kind': 'NoBehaviour', 'payload': b''}]}
        self.assertEqual(list(_orders(level_data, 0, {})), [(RUN, 0), (FLAG, 2), (RUN, 1), (HOLD, 0)])
        action['groups'][0]['choices'] = ((-1, 0, 99),)
        with self.assertRaises(ValueError):
            list(_orders(level_data, 0, {}))

    def test_may_fireman_messages_and_chief_release(self):
        action = {'kind': 'ScriptedBehaviour', 'payload': words(1, 0, 5),
                  'scripts': [{'commands': ((22, 3), (21, 3.), (22, 4), (3, 0))}],
                  'groups': [{'choices': ((0, 0, 99),), 'priority': 1}], 'conditions': []}
        actors = [{'payload': words(0, 1, 2), 'links': ('Banks\\Dialogue\\BobChambers.amp#Now',)},
                  action, {'kind': 'FiremanBehaviour'}, {'kind': 'ScreenMessage'},
                  {'kind': 'ScreenMessage'}, {'kind': 'ExtinguishBehaviour', 'payload': words(1, 6, 1, 2, 7)},
                  {'kind': 'FXFire'}, {'kind': 'NoBehaviour', 'payload': b''}]
        stage = {'revision': 9, 'nodes': [0], 'flag_count': 3, 'entities': actors}
        self.assertEqual(list(_orders(stage, 0, {})),
                         [(CREW_ACTION, 1), (PAUSE, 3000), (RUN, 0), (HOSE, 6 | 2 << 12), (HOLD, 0)])
        actors[4] = {'kind': 'NoBehaviour'}
        self.assertEqual(list(_orders(stage, 0, {})), [(HOSE, 6 | 2 << 12), (HOLD, 0)])
        actors[5] = {'kind': 'PlayAnimBehaviour', 'payload': words(15, 7)}
        action['scripts'] = [{'commands': ((2, 0), (5, 1))}, {'commands': ((6, 30.), (20, None))},
                             {'commands': ((6, .400000006),)}]
        action['conditions'] = [{'choices': ((2, 0, 99),), 'priority': 2, 'tests': ((1, 1),)}]
        self.assertEqual(list(_orders(stage, 0, {})),
                         [(WALK, 0), (FLAG, 1), (PAUSE, 400), (VOICE, 5), (HOLD, 0)])
        action['scripts'][2]['commands'] = ((6, 61.),)
        with self.assertRaises(ValueError):
            list(_orders(stage, 0, {}))

    def test_walk_adjacency_uses_indices_but_destinations_use_sparse_keys(self):
        data = ai_data(scene())
        self.assertEqual(struct.unpack_from('<8s3I', data), (b'ROLLCAI1', 6, 2, 10))
        self.assertEqual(struct.unpack_from('<3f2I', data, 20), (0, 0, 20, 1, 1))
        self.assertEqual(struct.unpack_from('<3f2I', data, 40), (0, 0, 200, 1, 0))
        self.assertEqual(data[60:], words(3, 1, 1, 3, 6, 6, 0) + bytes(20))

    def test_hold_and_inactive_nonhostiles(self):
        hostage = scene('HostageTakerBehaviour', (), role='BangerHostageTaker')
        self.assertEqual(ai_data(hostage)[60:], words(1, 5, 0) + bytes(20))
        self.assertEqual(ai_data(scene(role='Civilian'))[60:], words(2, 1, 1, 3, 6) + bytes(20))
        self.assertEqual(ai_data(scene('InjuredBehaviour', (), role='Civilian'))[60:], bytes(24))
        self.assertEqual(ai_data(level(11, [])), struct.pack('<8s3I', b'ROLLCAI1', 0, 0, 10))

    def test_malformed_graph_orders_and_cycles(self):
        for bad in (scene(second=20), scene(dest=0), scene(dest=2), scene(payload=(1, 1, 3)),
                    scene(payload=(1, 0xf0014, 1)), scene(payload=(1, 0xf0014, 10)),
                    scene(payload=(1, 0xf0044, 3)), scene(payload=(2, 0xf0014, 3)),
                    scene('PlayLoopedAnimBehaviour', (0, 0, 4, 1, 10, 5)), scene()[:-1]):
            with self.assertRaises(ValueError):
                ai_data(bad)


if __name__ == '__main__':
    unittest.main()
