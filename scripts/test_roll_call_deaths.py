"""Small synthetic tests for Roll Call ragdoll and death-animation imports."""
from contextlib import ExitStack
from pathlib import Path
import math
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'scripts'), str(ROOT/'launcher/burner-xbe')]
import roll_call_deaths as deaths


def clip(rate):
    keys = struct.pack('<4h3f4h3f', 0,0,0,1024, 0,0,0, 0,0,0,1024, 7,0,0)
    return (b'KFNM' + struct.pack('<4xf8xIHIIiIi', rate, 0, 1, 1, 2, 0, len(keys), 1)
            + keys + struct.pack('<2f',0,1))


def template(order=(2,1,3), rate=.5):
    labels = b''.join(b'GCA_NPC_Anim_Die%d.amf\0' % n for n in order)
    return {'dummy\\GCA_Character_template.skt': b'SKTP\0Character_Reference_Skin.amf\0'
            + labels + b''.join(clip(rate*n) for n in order)}


class DeathTests(unittest.TestCase):
    def test_rig_shapes_and_angles(self):
        box = dict(halfExtents='(0.02 0.09 0.05 0.01)')
        convex = dict(vertices='(0.08 0.1 0.18 1)(0.04 0.0 0 1)')
        for shape in (box,convex):
            self.assertEqual(deaths._shape(shape), (5,9))
        with self.assertRaises(ValueError):
            deaths._shape(dict(halfExtents='(0.02 0.09 nan 0)'))
        self.assertEqual(deaths._limit(dict(maxAngle='1.25')), (2,1.25))
        kind, angle = deaths._limit(dict(coneMinAngle='1', planeMinAngle='-.5', planeMaxAngle='0'))
        self.assertEqual(kind,1)
        self.assertAlmostEqual(angle,math.pi/6)
        with self.assertRaises(ValueError):
            deaths._rig('<hke/>',False)

    def test_poses_in_authored_order_through_last_key(self):
        out = deaths._clips(template())
        self.assertEqual([duration for duration,_ in out], [2,1,2/3])
        for _,frames in out:
            self.assertEqual([f[1][1][0] for f in frames], list(range(8)))

    def test_invalid_animation_table_and_rate(self):
        for resources in ({}, template((1,1,3)), template((1,2)), template(rate=0),
                          template(rate=float('nan'))):
            with self.assertRaises(ValueError):
                deaths._clips(resources)

    def test_rigid_and_weighted_packets_and_skipped_vertices(self):
        # A rigid joint, one omitted packet, then a skinned triangle.
        # The first two skinned bones share their physical parent.
        data = bytearray(336)
        struct.pack_into('<I',data,80,100)
        struct.pack_into('<I',data,92,148)
        for off,head,bone in [(100,160,1),(124,240,65535)]:
            struct.pack_into('<IIIIHHI',data,off,0,head,0,0,0,bone,0x7f7fffff)
            struct.pack_into('<I',data,head,4)
        data[240+15] = 1
        def packets(chunk):
            if chunk[15]:
                yield 0,1,32
            yield 0,3,60
        def weights(bank,model,palette):
            self.assertEqual(palette[0],palette[1])
            vector = tuple((a+b+2*c)/4 for a,b,c in zip(*palette))
            yield bytes(12),palette[2]
            for _ in range(3):
                yield bytes(12),vector
        with patch('roll_call_dlc.packets',packets), patch.object(deaths,'_weights',weights):
            result = [deaths.SKIN.unpack(v) for v in deaths._skin(bytes(data),0,[2,2,3])]
            self.assertEqual(result, [(2,0,0,0,1,0,0)]*3+[(2,3,0,0,.5,.5,0)]*3)
            data[240+60] = 1
            with self.assertRaisesRegex(ValueError, 'order'):
                list(deaths._skin(bytes(data),0,[2,2,3]))

    def test_bindings_exclude_attached_gear(self):
        stack = ExitStack()
        self.addCleanup(stack.close)
        folder = Path(stack.enter_context(tempfile.TemporaryDirectory()))
        path = folder/'test.rcdeath'
        dummy = dict(kind='Character', asset='CHA_Cop_Skin.amf',payload=bytes(20))
        entities = dict(entities=[dummy,dict(kind='Prop'),dummy,dummy])
        for f, result in [('actors.parse_level',entities), ('_read_rig',(['root'],[(-1,10,5,10,0,0)])),
                          ('_clips',[]), ('actors._directory',{}), ('actors.locate',0),
                          ('actors._select',(b'',0)), ('clip_tracks',{})]:
            stack.enter_context(patch('roll_call_deaths.'+f,return_value=result))
        mesh = stack.enter_context(patch.object(deaths,'_mesh',return_value=b'xyz'))
        one, two = (0,6,0,6),(9,6,12,6)
        def convert(ranges):
            deaths.write_deaths(None,False,'test',b'',{'test.ent':b''},path,ranges)
        for invalid in ({}, {0:one,2:one,3:two,1:two}, {0:one,2:one,3:(9,6,12,7)}):
            with self.assertRaises(ValueError):
                convert(invalid)
        convert({0:one,2:one,3:two})
        self.assertEqual(mesh.call_count,1)
        data = path.read_bytes()
        self.assertEqual(deaths.HEADER.unpack_from(data), (b'RCDEAD01',1,2,3))
        self.assertEqual(data[44:-24],struct.pack('<4I3s4I3s',*one,b'xyz',*two,b'xyz'))
        self.assertEqual(struct.unpack('<6I',data[-24:]),(0,0,2,0,3,1))

    def test_empty_arena_does_not_read_the_disc(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        folder = Path(temp.name)
        path = folder/'test.rcdeath'
        with patch.object(deaths.actors,'parse_level',return_value={'entities':[]}):
            deaths.write_deaths(None,False,'test',b'',{'test.ent':b''},path,{})
        self.assertEqual(deaths.HEADER.unpack(path.read_bytes()),(b'RCDEAD01',0,0,0))


if __name__ == '__main__':
    unittest.main()
