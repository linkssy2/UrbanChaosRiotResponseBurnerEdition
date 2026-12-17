"""Synthetic Roll Call scene keys, camera switches and no-scene outputs."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(ROOT/'scripts'),str(ROOT/'launcher/burner-xbe')]
import roll_call_cinematics as cine
from test_roll_call_entities import level, words, name, transform, blob


def animation(speed=.5, first=0, last=1):
    header=b'KFNM'+bytes(4)+struct.pack('<f8xIHIIiI',speed,0,1,2,2,-1,68)
    data=struct.pack('<ii8h6f',~0,1,0,0,0,1024,0,0,0,1024,0,0,0,1,2,3)
    data+=struct.pack('<8h3f',0,0,0,1024,0,0,0,1024,4,5,6)
    return header+data+struct.pack('<2f',first,last)+bytes(8)


class CinematicTests(unittest.TestCase):
    def test_original_light_shadow_and_glass_passes(self):
        material=bytearray(48)
        for mode,alpha,expected in ((0,128,(1,128)),(0,32,(1,32)),(1,128,(2,129)),
                                    (2,128,(3,130)),(3,128,(0,255))):
            material[3]=alpha
            struct.pack_into('<I',material,28,mode)
            self.assertEqual(cine._material(material,0),expected)
        struct.pack_into('<I',material,28,7)
        with self.assertRaises(ValueError):
            cine._material(material,0)

    def test_clock_and_sparse_translation(self):
        seconds,n,keys=cine._timeline(animation(),[b'Root',b'CameraDummy'])
        self.assertEqual((seconds,n),(2,2))
        a,b=list(keys)
        self.assertEqual(a[:2],(0,1))
        self.assertEqual(b[:2],(1,1))
        self.assertEqual(a[2][1][1],(1,2,3))
        self.assertEqual(b[2][1][1],(4,5,6))
        self.assertEqual(a[2][0],b[2][0])

    def test_reject_bad_animation(self):
        for data in (animation(0), animation(first=.1), animation(last=.9), animation()[:-1],
                     animation()+b'x', animation()[:65], b''):
            with self.assertRaises(ValueError):
                cine._timeline(data,[b'Root',b'CameraDummy'])

    def test_camera_switches_resolve_bone_names(self):
        names=[b'Root',b'CameraDummy',b'CameraDummy1']
        strings=b''.join(b'New Trigger\0SwitchToCamera\0Camera\0'+name+b'\0' for name in names[1:])
        times=b''.join(struct.pack('<f4I',t,25,1,0,0) for t in (-.1,.5))
        tail=struct.pack('<II',2,2)+times+struct.pack('<I',len(strings))+strings+bytes(4)
        self.assertEqual(cine._cuts(tail,names),[(0,1),(.5,2)])
        with self.assertRaises(ValueError):
            cine._cuts(tail,names[:-1])
        with self.assertRaises(ValueError):
            cine._cuts(tail.replace(b'Switch',b'Change'),names)

    def test_weighted_pose_world_translation(self):
        def move(x):
            return (1,0,0,0,0,1,0,0,0,0,1,0,x,3,4,1)
        vertices=[(10,0,0,((0,.75),(1,.25)))]
        self.assertEqual(cine._bake(vertices,[move(100),move(108)],(100,0,0)),
                         struct.pack('<3h',192,48,64))
        with self.assertRaises(ValueError):
            cine._bake(vertices,[move(0),move(0)],(5000,0,0))

    def test_empty_pair(self):
        with tempfile.TemporaryDirectory() as temp:
            for may in (True,False):
                path=Path(temp)/f'{may}.rccine'
                files=cine.write_cinematic(b'',{'x.ent':level(11,[])},'x',may,path)
                self.assertEqual(set(files),{'rccine','rcscene'})
                self.assertEqual(path.read_bytes(),cine.MAGIC)
                self.assertEqual(path.with_suffix('.rcscene').read_bytes(),cine.EMPTY_SCENE)
                with self.assertRaises(FileExistsError):
                    cine.write_cinematic(b'',{'x.ent':level(11,[])},'x',may,path)

    def test_may_ending_keeps_the_original_look_at_reference(self):
        def entity(kind,payload):
            return (words(9)+name(kind)+words(0,0,1)+transform(0)+words(0,0,0,0,0)+
                    name('test')+words(0)+blob(payload)+b'[--]')
        def convert(payload,kind='GenericButton',duplicate=False):
            camera=entity('EndOfLevelCamera',payload)
            rows=[entity(kind,b''),camera]+([camera] if duplicate else [])
            return cine._convert(b'',{'x.ent':level(9,rows)},'x',True)
        self.assertEqual(convert(words(1,0)),(struct.pack('<8sII',b'RCCEND01',1,0),cine.EMPTY_SCENE))
        for invalid in (words(1),words(2,0),words(1,-1),words(1,1),words(1,2)):
            with self.assertRaisesRegex(ValueError,'end camera'):
                convert(invalid)
        with self.assertRaisesRegex(ValueError,'end camera'):
            convert(words(1,0),'Character')
        with self.assertRaisesRegex(ValueError,'end camera'):
            convert(words(1,0),duplicate=True)


if __name__=='__main__':
    unittest.main()
