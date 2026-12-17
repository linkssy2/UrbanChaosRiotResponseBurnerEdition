"""Convert May's end camera and October SimpleCutscene data from local discs."""
import hashlib
import math
from pathlib import Path
import struct

from roll_call_actors import locate
from roll_call_entities import parse_level
from roll_call_textures import _decode, _source, _word
from roll_call_weapons import _check, _skeleton, mul, pose_tracks

MAGIC = b'RCCINE01'
END_CAMERA = struct.Struct('<8sII')
EMPTY_SCENE = struct.pack('<8s5I', b'RCACT001', 0,0,0,0,0)
HEADER = struct.Struct('<8s3I5f')
KEY = struct.Struct('<fI9f')
MAX_BYTES = 128 << 20


def _names(skt, bones):
    at = skt.find(b'\0', 4, 512)+1
    if not skt.startswith(b'SKTP') or not at or _word(skt,at)!=bones:
        raise ValueError('Invalid cinematic skeleton')
    names = skt[at+4:].split(b'\0',bones)
    if len(names)!=bones+1:
        raise ValueError('Missing cinematic bones')
    return names[:-1]


def _cuts(trailer, names):
    if b'CameraDummy' not in names:
        raise ValueError('Missing cinematic camera')
    if trailer == bytes(8):
        return [(0., names.index(b'CameraDummy'))]
    _check(trailer,0,8)
    count, second = struct.unpack_from('<II',trailer)
    if count!=second or not 1<=count<=16:
        raise ValueError('Invalid cinematic trigger count')
    start = 12+20*count
    _check(trailer,0,start)
    size = _word(trailer,start-4)
    if size>4096 or len(trailer)!=start+size+4 or trailer[-4:]!=bytes(4):
        raise ValueError('Invalid cinematic trigger strings')
    items = trailer[start:-4].split(b'\0')
    result = []
    for i in range(count):
        t,kind,enabled,a,b = struct.unpack_from('<fIIII',trailer,8+20*i)
        action = items[4*i:4*i+4]
        if ((kind,enabled,a,b)!=(25,1,0,0) or len(action)!=4 or
                action[1:3]!=[b'SwitchToCamera',b'Camera'] or
                not action[3].startswith(b'CameraDummy') or action[3] not in names or
                not -1<=t<=1 or (not i and t>0) or (i and t<=result[-1][0])):
            raise ValueError('Unsupported cinematic trigger')
        result.append((max(t,0.),names.index(action[3])))
    return result


def _timeline(data, names):
    # These three linked KFNM files contain all rotations for every frame.
    # Negative track ids have constant translations after the first frame.
    _check(data,0,42)
    speed, = struct.unpack_from('<f',data,8)
    fmt,flags,count,n,_,size = struct.unpack_from('<IHIIiI',data,20)
    if (not data.startswith(b'KFNM') or not .02<=speed<=10 or fmt or flags!=1 or
            not 1<=count<=len(names) or not 2<=n<=1024):
        raise ValueError('Unsupported cinematic animation')
    _check(data,42,count*4+size+n*4)
    ids = struct.unpack_from(f'<{count}i',data,42)
    bones = [x if x>=0 else ~x for x in ids]
    moving = [x for x in ids if x>=0]
    if (len(set(bones))!=count or max(bones)>=len(names) or
            size!=count*20+(n-1)*(count*8+len(moving)*12)):
        raise ValueError('Invalid cinematic animation layout')
    start=42+4*count
    times = struct.unpack_from(f'<{n}f',data,start+size)
    if times[0]!=0 or times[-1]!=1 or not all(a<b for a,b in zip(times,times[1:])):
        raise ValueError('Invalid cinematic animation times')
    cuts = _cuts(data[start+size+4*n:],names)

    def frames():
        cursor,cut=start,0
        delta={}
        for i,t in enumerate(times):
            rotations={}
            for bone in bones:
                x,y,z,w=struct.unpack_from('<4h',data,cursor)
                cursor+=8
                q=(x/32767,y/32767,z/32767,w/1024)
                if bone and not .995<=math.hypot(*q)<=1.005:
                    raise ValueError('Invalid cinematic rotation')
                rotations[bone]=q
            for bone in (moving if i else bones):
                delta[bone]=struct.unpack_from('<3f',data,cursor)
                cursor+=12
                if not all(abs(x)<=10000 for x in delta[bone]):
                    raise ValueError('Invalid cinematic translation')
            while cut+1<len(cuts) and t>=cuts[cut+1][0]:
                cut+=1
            yield t,cuts[cut][1],{j:(q,delta[j]) for j,q in rotations.items()}

    return 1/speed,n,frames()


def _influences(bank, model, bones):
    # Same VU prefetch order as roll_call_weapons._weights. Cache bone ids
    # and normalized weights once for all frames instead of posing the model
    # and re-parsing the DMA stream hundreds of times.
    skin=_word(bank,model+0x70)
    if not skin:
        return
    if _word(bank,skin)!=1:
        raise ValueError('Unsupported cinematic skin')
    table=_word(bank,skin+4)
    _check(bank,table,16)
    n,palette,vertices,count=struct.unpack_from('<4I',bank,table)
    if not 1<=n<=bones or not 1<=count<=65536:
        raise ValueError('Invalid cinematic palette')
    _check(bank,palette,n*2)
    _check(bank,vertices,count*32)
    ids=struct.unpack_from(f'<{n}H',bank,palette)
    if max(ids)>=bones:
        raise ValueError('Invalid cinematic bone')
    for i in range(count):
        at=vertices+i*32
        prev=vertices+32*((i-1)%count)
        links=struct.unpack_from('<I6xH6xH',bank,prev+12)
        weights=struct.unpack_from('<3H',bank,at+24)
        total=sum(weights)
        if not 4090<=total<=4096 or any(j%4 or j>=4*n for j in links):
            raise ValueError('Invalid cinematic influence')
        yield bank[at:at+12], tuple((ids[j//4],w/total) for j,w in zip(links,weights) if w)


def _material(bank, mat):
    # DrawLater modes 0/1 are the same light/shadow passes as level meshes.
    # Mode 2 keeps the texture alpha for glass and masked facial details.
    mode=_word(bank,mat+28)
    alpha=bank[mat+3]
    if mode==3:
        return 0,255
    if mode==0 and 1<=alpha<=128:
        return 1,alpha
    if mode==1 and alpha==128:
        return 2,129
    if mode==2 and alpha==128:
        return 3,130
    raise ValueError('Unsupported cinematic material')


def _mesh(bank, model, count, entity):
    from roll_call_dlc import VERTEX, atlas, packets
    influences=_influences(bank,model,count)
    surfaces,images={},[]
    # The same model's rigid accessories, scenery and weighted character
    # must stay in physical DMA order to match the VU weight stream.
    vertices,uvs=[],[]
    passes=[bytearray() for _ in range(4)]
    draws=struct.iter_unpack('<IIIIHHI',bank[_word(bank,model+80):_word(bank,model+92)])
    for mat,h,_,_,_,bone,endtag in sorted(draws,key=lambda row:row[1]):
        if endtag!=0x7f7fffff or mat+48>len(bank) or (bone!=65535 and bone>=count):
            raise ValueError('Invalid cinematic draw')
        layer,tag=_material(bank,mat)
        end=h+32+(_word(bank,h)&65535)*16
        chunk=bank[h:end]
        for _,num,xyz,uv,plain,_,_ in packets(chunk):
            for j in range(num):
                at=xyz+12*j
                links=((bone,1.),)
                if bone==65535:
                    record,links=next(influences,(None,None))
                    if record!=chunk[at:at+12]:
                        raise ValueError('Cinematic weight mismatch')
                if chunk[xyz-17]&1:
                    continue
                tex=_word(bank,mat+16)
                key=tex or -mat
                if key not in surfaces:
                    surfaces[key]=len(images)
                    images.append(_decode(bank,_source(bank,tex)) if tex else
                                  (1,1,bank[mat:mat+3]+b'\xff'))
                if plain:
                    u,v,adc=0,0,struct.unpack_from('<H',chunk,uv+2*j)[0]
                else:
                    u,v,adc=struct.unpack_from('<hhH',chunk,uv+6*j)
                last=len(vertices)
                if j>=2 and not adc&0x8000:
                    passes[layer].extend(struct.pack('<III',last-2+(j&1),last-1-(j&1),last))
                original=struct.unpack_from('<3f',chunk,at)
                if not all(abs(v)<=10000 for v in original) or last>=20000:
                    raise ValueError('Invalid cinematic vertex')
                vertices.append((*original,links))
                uvs.append((u/4096,v/4096,surfaces[key],tag))
    indices=b''.join(passes)
    if next(influences,None) is not None or not indices:
        raise ValueError('Cinematic model size mismatch')
    w,h,rects,pixels=atlas(images)
    out=bytearray(struct.pack('<8s5I3I',b'RCACT001',len(vertices),len(indices)//4,
                              w,h,1,entity,0,len(indices)//4))
    for u,v,slot,tag in uvs:
        out.extend(VERTEX.pack(0,0,0,u,v,115,115,115,tag,*rects[slot]))
    out.extend(indices)
    out.extend(pixels)
    return out,vertices


def _bake(vertices, transforms, base):
    bx,by,bz=base
    out=bytearray(len(vertices)*6)
    put=struct.Struct('<3h').pack_into
    for i,(x,y,z,links) in enumerate(vertices):
        px,py,pz=-bx,-by,-bz
        for bone,w in links:
            m=transforms[bone]
            px+=w*(x*m[0]+y*m[4]+z*m[8]+m[12])
            py+=w*(x*m[1]+y*m[5]+z*m[9]+m[13])
            pz+=w*(x*m[2]+y*m[6]+z*m[10]+m[14])
        if not (-2048<=px<=2047 and -2048<=py<=2047 and -2048<=pz<=2047):
            raise ValueError('Cinematic offset outside supported range')
        put(out,i*6,round(px*16),round(py*16),round(pz*16))
    return out


def _convert(bank, resources, level, may):
    entries=parse_level(resources[level+'.ent'])['entities']
    if may:
        # 0x244e78 registers the camera and its Look At entity array. The
        # supported level has one target, looked up at runtime (0x4e4b10).
        cameras=[i for i,e in enumerate(entries) if e['kind']=='EndOfLevelCamera']
        if not cameras:
            return MAGIC,EMPTY_SCENE
        i=cameras[0]
        raw=entries[i]['payload']
        if len(cameras)!=1 or len(raw)!=8:
            raise ValueError('Invalid May end camera')
        count,target=struct.unpack('<II',raw)
        if count!=1 or target>=len(entries) or entries[target]['kind']!='GenericButton':
            raise ValueError('Invalid May end camera target')
        return END_CAMERA.pack(b'RCCEND01',i,target),EMPTY_SCENE
    scenes=[(i,e) for i,e in enumerate(entries) if e['kind']=='SimpleCutscene']
    if not scenes:
        return MAGIC,EMPTY_SCENE
    if len(scenes)!=1:
        raise ValueError('Unsupported cinematic count')
    i,e=scenes[0]
    if not e['links'] or e['links'][0] not in resources or len(e['payload']) not in (16,20):
        raise ValueError('Missing cinematic data')
    name=e['asset'].replace('\\','/').split('/')[-1].lower()
    model=locate(bank,bank.lower(),name)
    rows,n=_skeleton(bank,model)
    at=_word(bank,model+0x6c)
    end=bank.find(b'\0',at,at+256)
    if end<0 or bank[at:end].decode('ascii') not in resources:
        raise ValueError('Missing cinematic skeleton')
    skt=resources[bank[at:end].decode('ascii')]
    names=_names(skt,n)
    duration,frames,timeline=_timeline(resources[e['links'][0]],names)
    fov,=struct.unpack_from('<f',e['payload'],8)
    if not 10<=fov<=150 or b'Bip01' not in names:
        raise ValueError('Invalid cinematic camera data')
    output,vertices=_mesh(bank,model,n,i)
    if len(output)+HEADER.size+frames*(KEY.size+len(vertices)*6)>MAX_BYTES:
        raise ValueError('Excessive cinematic data')
    inv=[struct.unpack_from('<16f',bank,rows+160*j+64) for j in range(n)]
    movie=bytearray()
    for t,cam,tracks in timeline:
        world=[mul(m,e['matrix']) for m in pose_tracks(bank,model,tracks)]
        if not movie:
            base=world[names.index(b'Bip01')][12:15]
            movie.extend(HEADER.pack(MAGIC,i,frames,len(vertices),duration,fov,*base))
        # CameraDummy uses local +Y forward, +Z up. In JanIntro the +Y
        # axis also matches each Camera0N.Target sight line.
        m=world[cam]
        movie.extend(KEY.pack(t,cam,*m[12:15],*m[4:7],*m[8:11]))
        movie.extend(_bake(vertices,[mul(a,b) for a,b in zip(inv,world)],base))
    return movie,output


def write_cinematic(actor_bank, resources, level, may, target):
    """Write the local scene stream and matching model into the install staging area."""
    camera,model=_convert(actor_bank,resources,level,may)
    result={}
    for ext,data in (('rccine',camera),('rcscene',model)):
        with Path(target).with_suffix('.'+ext).open('xb') as stream:
            stream.write(data)
        result[ext]=hashlib.sha256(data).hexdigest()
    return result
