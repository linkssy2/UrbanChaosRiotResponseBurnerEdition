"""Synthetic KFNM keys, role selection and compact actor movement records."""
from pathlib import Path
import math
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'scripts'), str(ROOT/'launcher/burner-xbe')]
import roll_call_actors as actors


def clip(times=(0, .25, 1), masks=(0, 1, 2), x=32767, end=6, rate=.5):
    # Track 1 has moving translation. Track 2 has fixed translation and
    # flips quaternion sign without changing the represented rotation.
    keys = (struct.pack('<8h6f', 0,0,0,1024, 0,0,0,1024, 0,0,0, 10,20,30)
            + struct.pack('<4h3f', 0,0,0,-1024, 3,0,0)
            + struct.pack('<4h3f', x,0,0,0, end,0,0))
    return (b'KFNM' + struct.pack('<4xf8xIHIIiIii', rate, 0, 9, 2, 3, 0, len(keys), 1, ~2)
            + bytes(masks) + keys + struct.pack('<3f', *times))


def capsules(regions, bones):
    rows = []
    for region,bone in zip(regions,bones,strict=True):
        flags = (region<<12)|1
        rows.append(struct.pack('<fI8fIHHI',.125,flags, .25,0,1,.125, .25,.5,1,.125,
                                0,region,bone,flags))
    return struct.pack('<6I',1,1,0,0,1,len(rows))+b''.join(rows)+bytes(8)


def bone_matrix(x):
    return (1,0,0,0, 0,0,1,0, 0,1,0,0, x,0,0,1)


class MovementTests(unittest.TestCase):
    def test_sparse_and_nonuniform(self):
        data = b'SKTP' + clip()
        samples = actors.movement_frames(data, 0)
        self.assertEqual(samples[0], actors.clip_tracks(data, 0))
        self.assertEqual([s[1][1][0] for s in samples], [0,3,4,5])
        self.assertEqual([s[2][1] for s in samples], [(10,20,30)]*4)
        for frame in samples:
            self.assertEqual(abs(frame[2][0][3]), 1)
            self.assertAlmostEqual(math.hypot(*frame[1][0]), 1)
        self.assertAlmostEqual(samples[2][1][0][0], 1/math.sqrt(5))

    def test_invalid_nonzero_keys(self):
        for data in (clip()[:-1], clip(times=(0, 0, 1)), clip(times=(0, .8, .7)),
                     clip(x=0), clip(end=float('nan')), clip(masks=(0, 1, 3))):
            with self.assertRaises(ValueError):
                actors.movement_frames(b'SKTP'+data, 0)

    def test_original_hit_actions_and_key_times(self):
        names = [b'HitChest',b'HitLeftArm',b'HitLeftLeg',b'HitRightArm',b'HitRightLeg',
                 b'QuickHit1',b'QuickHit2',b'QuickHit3']
        def archive(labels,rate=1.):
            header = b'SKTP\0Character_Reference_Skin.amf\0'
            header += b''.join(b'GCA_NPC_Anim_'+s+b'.amf\0' for s in reversed(labels))
            return {'GCA_Character_template.skt':header+b''.join(
                clip(rate=rate*(names.index(s)+1)) for s in reversed(labels))}
        self.assertEqual(actors._reactions({},True),[])
        for may,count in [(True,5),(False,8)]:
            result = actors._reactions(archive(names[:count]),may)
            self.assertEqual([rate for rate,_ in result],list(range(1,count+1)))
            for i,(_,keys) in enumerate(result):
                expected = [0,1.5,4,6] if i<5 else [0,.6,3.5,6]
                self.assertEqual(len(keys),4)
                for frame,x in zip(keys,expected):
                    self.assertAlmostEqual(frame[1][1][0],x)
        for malformed in (archive(names[:-1]),archive(names+names[:1]),archive(names,math.nan),
                          {'GCA_Character_template.skt':b'SKTP\0KFNM'}):
            with self.assertRaises(ValueError):
                actors._reactions(malformed,False)

    def test_may_reference_path_is_not_a_clip(self):
        names = (b'Character_Reference_Skin.amf\0CCA_Cop_Anim_StandIdle.amf\0'
                 b'CCA_Cop_Anim_BackWalk.amf\0CCA_Cop_Anim_Run.amf\0')
        resources = {'GCA_Character.skt': b'SKTP\0' + names + clip()*3}
        self.assertEqual(actors.animation(resources, 'cha_cop_skin.amf', True)[1], 0)
        self.assertEqual(actors.animation(resources, 'cha_cop_skin.amf', True, True)[1], 2)
        self.assertIsNone(actors.animation(resources, 'cha_other_skin.amf', True, True))

    def test_motion_is_frame_major_relative_to_idle(self):
        names = (b'CCA_Cop_Anim_StandIdle.amf\0CCA_Cop_Anim_Run.amf\0'
                 b'CCA_Cop_Anim_TargetFrontFire.amf\0CCA_Cop_Anim_TargetFront.amf\0')
        resources = {'CCA_Cop.skt': b'SKTP\0'+names+clip()*2+clip(rate=2)+clip(rate=3), 'test.ent': b''}
        parsed = dict(entities=[dict(kind='Character',asset=f'cha_{role}_skin.amf',payload=bytes(20))
                                for role in ('cop','other','cop')])
        model_hits = capsules([9,16,16,17,17,18,14,14,15,15,0], [1]*10+[0])
        resources.update({f'Characters\\CHA_{role}_skin.mdlhk':model_hits for role in ('Cop','Other')})
        def mesh(bank, model, tracks, *, hit_poses):
            tx = tracks[1][1][0]
            hit_poses.append([bone_matrix(0),bone_matrix(tx)])
            yield 0, [(x+tx, 0, 0, 0, 0, 0) for x in (1,2,3)]
        with tempfile.TemporaryDirectory() as folder, patch.object(actors, 'parse_level', return_value=parsed), \
                patch.object(actors, 'locate', return_value=0), patch.object(actors, 'actor', mesh):
            path = Path(folder)/'test.rcactors'
            bodies,hits = {},[]
            self.assertEqual(actors.convert_actors(bytes(32), resources, 'test', False, path, bodies,hitboxes=hits), 3)
            self.assertEqual(bodies,{0:(0,3,0,3),1:(3,3,3,3),2:(0,3,0,3)})
            self.assertEqual([struct.unpack_from('<III',raw) for raw in hits],[(0,10,9),(3,10,9)])
            self.assertEqual(struct.unpack_from('<f6f',hits[0],12), (12.5,25,100,0,25,100,50))
            for raw,xs in zip(hits,([0,3,4,5],[0]*4),strict=True):
                self.assertEqual(len(raw),8+10*(8+17*24))
                self.assertEqual([struct.unpack_from('<f',raw,16+24*i)[0] for i in range(1,5)],
                                 [25+x for x in xs])
            data = path.read_bytes()
        magic,n,indices,w,h,rows = struct.unpack_from('<8s5I', data)
        self.assertEqual((magic,n,indices,rows), (b'RCACT001',6,6,3))
        start = 28+12*rows+32*n+4*indices+4*w*h
        self.assertEqual(data[start:start+8], b'RCWALK01')
        expected = b''.join(struct.pack('<3h', x*64,0,0)*3+bytes(18) for x in (0,3,4,5))
        at = start+8+len(expected)
        self.assertEqual(data[start+8:at], expected)
        self.assertEqual(struct.unpack_from('<8sI',data,at), (b'RCPOSE01',3))
        self.assertEqual(list(struct.iter_unpack('<I3f',data[at+12:at+60])),
                         [(3,.5,2,3),(0,.5,0,0),(3,.5,2,3)])
        idle = b''.join(struct.pack('<3h', x*64,0,0)*6 for x in (0,3,4,5))
        # Both characters have idle samples. Only the cop has a one-shot
        # firing clip and a looping aim clip. Shared meshes are written once.
        attack = b''.join(struct.pack('<3h', x,0,0)*3+bytes(18) for x in (0,213,299,384))
        self.assertEqual(data[at+60:],idle+attack+expected)

    def test_october_character_capsule_links_and_invalid_tracks(self):
        for skin,regions,links,correct in (
                ('burnerbanger',[9,16,17,17,18,14,14,15,15,0,16],
                 [8,12,34,33,4,52,52,57,57,0,0],[8,11,34,33,4,51,52,56,57,12]),
                ('burnerbrute',[9,16,16,17,17,18,14,14,15,15,0],
                 [8,13,11,35,33,3,52,51,58,56,0],[8,12,11,34,33,3,52,51,57,56])):
            name = 'cha_'+skin+'_skin'
            data = capsules(regions,links)
            poses = [[bone_matrix(i) for i in range(59)]]*49
            def record(body,frames=poses):
                return actors._hit_record({name+'.mdlhk':body},name+'.amf',False,72,frames)
            raw = record(data)
            self.assertEqual(struct.unpack_from('<II',raw),(72,10))
            self.assertEqual([struct.unpack_from('<f',raw,16+i*(8+49*24))[0]-25
                              for i in range(10)],correct)
            for bad in (data[:-1],data+bytes(4),capsules([1]+regions[1:],links),
                        capsules(regions,[59]+links[1:]),data[:24]+struct.pack('<f',math.nan)+data[28:],
                        data[:32]+struct.pack('<f',math.inf)+data[36:]):
                with self.assertRaises(ValueError):
                    record(bad)
            with self.assertRaises(ValueError):
                record(data,poses[:-1])

    def test_character_equipment_follows_jobs_and_disc_flags(self):
        def load(kind,payload=b'',may=False):
            return actors._loadout(dict(kind=kind,payload=payload),may)
        for may in (False,True):
            for option,weapon in enumerate(('burnerbrute_baseballbat','fireman_axe')):
                raw = bytes(48)+struct.pack('<I',option) if may else struct.pack('<II',option,8)
                self.assertEqual(load('BurnersBruteBehaviour',raw,may),(weapon,))
        self.assertEqual(load('Cop',bytes(8)),())
        self.assertEqual(load('Cop',struct.pack('<II',1,3)),('copa_handgun',))
        self.assertEqual(load('SaintsAvengerBehaviour'),('copa_handgun',)*2)
        self.assertEqual(load('BangerHostageTaker'),('copa_handgun',))
        self.assertEqual(load('BurnersBangerBehaviour'),('burnerbanger_shotgun',))
        for raw in (bytes(4),struct.pack('<II',2,0)):
            with self.assertRaisesRegex(ValueError,'weapon'):
                load('BurnersBruteBehaviour',raw)

    def test_hand_sockets_and_weapon_switches(self):
        mesh = [(0,[(0,0,0,0,0,0),(1,2,3,1,1,2)])]
        def socket(x):
            return (1,0,0,0, 0,1,0,0, 0,0,1,0, x,10,20,1)
        rows = bytearray(64*160)
        struct.pack_into('<I',rows,28,3)
        for bone,name in ((62,b'gundummy'),(63,b'gundummy2')):
            start=bone*160+134
            rows[start:start+len(name)]=name
        def draw(kind,lane):
            loadout = actors._loadout(dict(kind=kind),False)
            gear = actors._equipment(rows,rows,0,loadout)
            return [pts[1] for _,pts in actors._held(rows,0,{},gear,lane)]
        with patch.object(actors,'_skeleton',return_value=(0,64)), \
                patch.object(actors,'locate',return_value=0),patch.object(actors,'actor',return_value=mesh), \
                patch.object(actors,'pose_tracks',return_value={62:socket(-5),63:socket(5)}):
            held = (-4,13,22,1,1,2)
            hidden = (-5,10,20,1,1,2)
            self.assertEqual(draw('SaintsAvengerBehaviour',2),[held,(6,13,22,1,1,2)])
            self.assertEqual(draw('Fireman',0),[held,hidden])
            self.assertEqual(draw('Fireman',3),[hidden,held])
            self.assertEqual(draw('BurnersBlazerBehaviour',2),[hidden])
            self.assertEqual(draw('BurnersBlazerBehaviour',3),[held])
            rows[63*160+134]=0
            with self.assertRaisesRegex(ValueError,'socket'):
                draw('SaintsAvengerBehaviour',2)

    def test_drop_tracks_use_weapon_type_and_each_hand(self):
        mesh = [(0,[(0,0,0,0,0,0)]*3)]
        hands = [(62,'copa_handgun',mesh),(63,'copa_handgun',mesh)]
        def socket(x):
            return (1,0,0,0, 0,1,0,0, 0,0,-1,0, x,10,20,1)
        keys = [[socket(-i),socket(i)] for i in range(17)]
        rows = list(actors._drop_records(hands,keys,12,18))
        self.assertEqual(len(rows),2)
        for i,row in enumerate(rows):
            values = struct.unpack('<3I204f',row)
            self.assertEqual(values[:3],(12+i*3,3,1))
            self.assertEqual(values[-3:],((-16,16)[i],10,20))
        for count in (5,8):
            extra = [[socket(-i),socket(i)] for i in range(17,17+4*count)]
            for i,row in enumerate(actors._drop_records(hands,keys+extra,12,18,count)):
                self.assertEqual(row[:len(rows[i])],rows[i])
                self.assertEqual(len(row),12+48*(17+4*count))
                self.assertEqual(struct.unpack_from('<3f',row,-12),((2*i-1)*(16+4*count),10,20))
            with self.assertRaises(ValueError):
                list(actors._drop_records(hands,keys+extra[:-1],12,18,count))
        self.assertEqual(list(actors._drop_records(hands[:1],[row[:1] for row in keys],12,15)),[])
        for bad, end in ((keys[:-1],18),(keys,15),(keys,21)):
            with self.assertRaises(ValueError):
                list(actors._drop_records(hands,bad,12,end))
        keys[8][1]=socket(math.nan)
        with self.assertRaises(ValueError):
            list(actors._drop_records(hands,keys,12,18))

    def test_invalid_pose_rate(self):
        for rate in (-1,0,math.nan,math.inf,33):
            data = b'SKTP\0CCA_Cop_Anim_StandIdle.amf\0'+clip(rate=rate)
            clips = actors._directory({'CCA_Cop.skt':data},False)
            with self.assertRaisesRegex(ValueError, 'pose rate'):
                actors._poses(clips,b'cop',None,actors.clip_tracks(data,0))

    def test_range_casualty_and_thrower_share_skin_only(self):
        entry = dict(payload=struct.pack('<5i',1,12,0,1,0))
        for start, job, role in [('ReadyToBeCarried','Civilian',b'woundedcivilian'),
                                 ('BurnersBlazerAttackBehaviour','BurnersBlazerBehaviour',b'burnerblazer')]:
            entities = [dict(kind=start),dict(kind=job)]
            self.assertEqual(actors._actions('cha_burnerbanger_skin.amf',entry,entities,False),
                             (role,None))

    def test_wall_jump_keeps_rotation_without_duplicate_travel(self):
        data = (b'SKTP\0CCA_BurnerBrute_Anim_StandIdleBatReady.amf\0LCA_WallJump1.amf\0'
                +clip()+clip(rate=.35))
        clips = actors._directory({'GCA_Character.skt':data},True)
        entities = [dict(kind='PlayAnimBehaviour',payload=struct.pack('<i',6)),
                    dict(kind='BurnersBruteBehaviour')]
        entry = dict(payload=struct.pack('<5i',1,12,0,1,0))
        role,jump = actors._actions('cha_burnerbrute2_skin.amf',entry,entities,True)
        self.assertEqual((role,jump),(b'burnerbrute',b'walljump1'))
        info,poses = actors._poses(clips,role,jump,actors.clip_tracks(data,0))
        self.assertEqual(info[:3],(6,.5,0))
        self.assertAlmostEqual(info[3],.35)
        self.assertEqual([frame[1][1] for frame in poses[2]],[(0,0,0)]*4)
        self.assertEqual(poses[2][-1][1][0],(1,0,0,0))
        self.assertEqual(actors._actions('cha_burnerblazer_skin.amf',entry,entities,False),
                         (b'burnerbrute',None))
        with self.assertRaisesRegex(ValueError, 'character behaviour'):
            actors._actions('cha_burnerbrute_skin.amf',entry,entities[:1],True)

    def test_scripted_gate_orientation_and_selection(self):
        def gate(turn=False, x=0, enabled=True, asset='SIS_Gate_skin.amf'):
            basis = (0,0,-2,0, 0,1,0,0, 1,0,0,0) if turn else (1,0,0,0, 0,1,0,0, 0,0,1,0)
            payload = struct.pack('<f28xii8x',100, int(enabled), 0 if enabled else -1)
            return dict(kind='BreakableProp', asset=asset, matrix=basis+(x,200,30,1),
                        payload=payload, groups=[dict(choices=((0,0,99),), priority=1)],
                        scripts=[dict(commands=((17,1),))])
        parsed = dict(entities=[gate(x=400), gate(True), gate(True,800),
                                gate(enabled=False), gate(asset='other.amf')])
        def mesh(bank, model, tracks):
            self.assertEqual(tracks,{})
            yield 0, [(1,2,3,0,0,0),(1,3,3,0,0,0),(2,2,3,0,0,0)]
        with tempfile.TemporaryDirectory() as folder, patch.object(actors, 'parse_level', return_value=parsed), \
                patch.object(actors, 'locate', return_value=0), patch.object(actors, 'actor', mesh):
            path = Path(folder)/'test.rcactors'
            self.assertEqual(actors.convert_actors(bytes(32), {'test.ent':b''}, 'test', False, path), 0)
            data = path.read_bytes()
        magic,n,indices,w,h,rows = struct.unpack_from('<8s5I', data)
        self.assertEqual((magic,n,indices,rows), (b'RCACT001',6,6,3))
        start = 28+12*rows
        self.assertEqual(list(struct.iter_unpack('<3I', data[28:start])), [(0,0,3),(1,3,3),(2,3,3)])
        self.assertEqual(struct.unpack_from('<3f', data, start), (1,2,3))
        self.assertEqual(struct.unpack_from('<3f', data, start+32*3), (3,2,-2))
        walk = start+32*n+4*indices+4*w*h
        self.assertEqual(data[walk:], b'RCWALK01'+bytes(24*n))

    def test_elevator_exports_only_grille_motion(self):
        def prop(name):
            return dict(kind='AnimatingProp', asset='props\\'+name+'_skin.amf',
                        matrix=(1,0,0,0, 0,1,0,0, 0,0,1,0, 10,-500,40,1))
        parsed = dict(entities=[prop('sis_elevatordoor'),prop('SIS_elevator')])
        resources = {'4-01.ent': b'', 'props\\SIS_elevator_template.skt': b'animation'}
        poses = [{2:0, 68:0, 6:0}, {}, {2:490, 68:1, 6:87}, {}]
        def mesh(bank, model, tracks):
            yield 0, [(x,tracks[2],z,0,0,0) for x,z in
                      ((1,0), (2,tracks[68]), (3,tracks[6]))]
        with tempfile.TemporaryDirectory() as folder, patch.object(actors, 'parse_level', return_value=parsed), \
                patch.object(actors, 'locate', return_value=0), patch.object(actors, 'actor', mesh), \
                patch.object(actors, 'movement_frames', return_value=poses) as sample:
            path = Path(folder)/'4-01.rcactors'
            self.assertEqual(actors.convert_actors(bytes(32), resources, '4-01', False, path), 0)
            data = path.read_bytes()
            sample.assert_called_once_with(b'animation',1)
        self.assertEqual(struct.unpack_from('<4I3f',data,24), (1,1,0,3,1,0,0))
        shut = bytes(12)+struct.pack('<3h',0,0,87*64)
        self.assertTrue(data.endswith(b'RCWALK01'+bytes(18)+shut*2+bytes(18)))

    def test_elevator_rejects_missing_cabin_tracks(self):
        with self.assertRaises(ValueError):
            actors._elevator_frames({})
        with self.assertRaises(ValueError):
            actors._elevator_frames({'sis_elevator_template.skt': b'SKTP'+clip()*2})

    def test_fire_escape_uses_deployment_endpoint_and_button_press(self):
        resources = {'props\\SIS_Fire_Escape_template.skt': b'SKTP'+clip()+clip(end=9),
                     'SIH_Fire_Button_template.skt': b'SKTP'+clip(end=12)}
        poses = actors._escape_frames(resources, 'sis_fire_escape_skin.amf')
        self.assertEqual(len(poses), 4)
        for pose, expected in zip(poses, (0, 11/3, 19/3, 9)):
            self.assertAlmostEqual(pose[1][1][0], expected)
        button = actors._escape_frames(resources, 'sih_fire_button_skin.amf')
        self.assertEqual(button[-1][1][1][0], 12)
        with self.assertRaisesRegex(ValueError, 'Missing'):
            actors._escape_frames(resources, 'sis_fire_ladder_skin.amf')

    def test_long_ladder_uses_wide_motion_only_in_its_original_map(self):
        prop = dict(kind='AnimatingProp', asset='props\\SIH_Fire_Ladder_Skin.amf',
                    matrix=(1,0,0,0, 0,1,0,0, 0,0,1,0, 80,900,40,1))
        parsed = dict(entities=[prop, dict(prop, kind='ButtonProp')])
        resources = {'2-01.ent': b'', '4-01.ent': b'',
                     'SIH_Fire_Ladder_template.skt': b'SKTP'+clip()+clip(end=1175)}
        def mesh(bank, model, tracks, *, limit=1000):
            yield 0, [(x,975-tracks[1][1][0],0,0,0,0) for x in range(3)]
        with tempfile.TemporaryDirectory() as folder, patch.object(actors, 'parse_level', return_value=parsed), \
                patch.object(actors, 'locate', return_value=0), patch.object(actors, 'actor', mesh):
            for level,may in (('2-01',False), ('4-01',False), ('2-01',True)):
                dst = Path(folder)/f'{level}-{may}.rcactors'
                self.assertEqual(actors.convert_actors(bytes(32),resources,level,may,dst),0)
                data = dst.read_bytes()
                if may or level != '2-01':
                    self.assertEqual(len(data),28)
                    continue
                self.assertEqual(struct.unpack_from('<4I',data,24),(1,0,0,3))
                self.assertEqual(data[-18:],struct.pack('<3h',0,-1175*16,0)*3)


if __name__ == '__main__':
    unittest.main()
