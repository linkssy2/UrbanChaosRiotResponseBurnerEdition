"""Derive a resource-only co-op LST from the user's multiplayer and campaign archives."""
from pathlib import Path
import argparse
import collections
import hashlib
import json
import re
import struct
import sys
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parent))
from analyze_frontend import parse_archive, unpack_entry

ANIMATION_PATH = 'assets_characteranimation\\characterspecific\\cca_multiplayer\\'
ROOTS = tuple('assets_characters\\cha_multiplayer\\cha_multiplayer_burners\\cha_multiplayer_' + name + '_skin.amf'
             for name in ('avenger', 'banger', 'magnum', 'prophet')) + (
    'assets_characters\\cha_multiplayer\\cha_multiplayer_tzero\\cha_multiplayer_tzero_skin.amf',
    'assets_playerarms\\arm_multiplayer_burner_arms_skin.amf',
)
# Original weapon tables 4FA090..4FA48F name distinct third-person meshes.
WEAPON_ROOTS = (
    'assets_characters\\cha_multiplayer\\cha_multiplayer_tzero\\cha_multiplayer_tzero_shield.amf',
    'assets_characters\\cha_cops\\cha_cop_tazer_skin.amf',
    'assets_characters\\cha_multiplayer\\cha_multiplayer_tzero\\cha_multiplayer_tzero_handgun_skin.amf',
    'assets_characters\\cha_patriotassault\\cha_patriotassault_assaultriffle_skin.amf',
    'assets_characters\\cha_burnerbanger\\cha_burnerbanger_shotgun_skin.amf',
    'assets_characters\\cha_saintavenger\\cha_saintavenger_machinepistol_skin.amf',
    'assets_characters\\cha_patriotmagnum\\cha_patriotmagnum_magnum_skin.amf',
    'assets_characters\\cha_burnerbrute\\cha_burnerbrute_cleaver_skin.amf',
    'assets_characters\\cha_saintprophet\\cha_saintprophet_saw_skin.amf',
    'assets_characters\\cha_patriotgrenade\\cha_patriotgrenade_grenadelauncher_skin.amf',
    'assets_characters\\cha_multiplayer\\cha_multiplayer_molotov_skin.amf',
    'assets_characters\\cha_multiplayer\\cha_multiplayer_nailbomb_skin.amf',
    'assets_characters\\cha_multiplayer\\cha_multiplayer_smokegrenade_skin.amf',
    'assets_characters\\cha_multiplayer\\cha_multiplayer_riotgrenade_skin.amf',
    'assets_characters\\cha_multiplayer\\cha_multiplayer_cop_shotgun_skin.amf',
    'assets_characters\\cha_multiplayer\\cha_multiplayer_cop_assaultrifle_skin.amf',
)
ROOTS += WEAPON_ROOTS
WEAPON_TEXTURES = {
    'characters\\cha_burnerblazer\\cha_burnerblazer_molotov.tga',
    'characters\\cha_burnerblazer\\cha_burnerblazer_molotov2.tga',
    'characters\\cha_multiplayer\\cha_multiplayer_tzero\\cha_mp_tzero_handgun.tga',
    'characters\\cha_multiplayer\\cha_multiplayer_tzero\\cha_mp_tzero_rifle.tga',
    'characters\\cha_multiplayer\\cha_multiplayer_tzero\\cha_mp_tzero_shield.tga',
    'characters\\cha_multiplayer\\cha_multiplayer_tzero\\cha_mp_tzero_shotgun.tga',
    'characters\\cha_patriotmagnum\\cha_patriotmagnum_shield.tga',
    'characters\\cha_saintprophet\\cha_saintprophet_blade.tga',
    'playerweaponsandequipment\\eqp_chainsaw\\eqp_chainsaw_main_new.tga',
    'playerweaponsandequipment\\eqp_cleaver\\eqp_cleaver.ifl',
    'playerweaponsandequipment\\eqp_cleaver\\eqp_cleaver.tga',
    'playerweaponsandequipment\\eqp_cleaver\\eqp_cleaver02.tga',
    'playerweaponsandequipment\\eqp_cleaver\\eqp_cleaver03.tga',
    'playerweaponsandequipment\\eqp_cleaver\\eqp_cleaver_handle.tga',
    'playerweaponsandequipment\\eqp_csgasgrenade\\eqp_csgasgrenade.tga',
    'playerweaponsandequipment\\eqp_csgasgrenade\\eqp_csgasgrenade_clip.tga',
    'playerweaponsandequipment\\eqp_grenadelauncher\\eqp_grenadelauncher.tga',
    'playerweaponsandequipment\\eqp_machinepistol\\eqp_machinepistol_new.tga',
    'playerweaponsandequipment\\eqp_magnum44\\eqp_magnum44_main.tga',
    'playerweaponsandequipment\\eqp_nailbomb\\eqp_nailbomb_dynamite01.tga',
    'playerweaponsandequipment\\eqp_nailbomb\\eqp_nailbomb_dynamite02.tga',
    'playerweaponsandequipment\\eqp_nailbomb\\eqp_nailbomb_fuse.tga',
    'playerweaponsandequipment\\eqp_nailbomb\\eqp_nailbomb_nailpoints.tga',
    'playerweaponsandequipment\\eqp_nailbomb\\eqp_nailbomb_nails.tga',
    'playerweaponsandequipment\\eqp_riotgrenade\\eqp_riotgrenade.tga',
    'playerweaponsandequipment\\eqp_riotgrenade\\eqp_riotgrenade_clip.tga',
    'playerweaponsandequipment\\eqp_riotgrenade\\eqp_riotgrenade_name.tga',
    'playerweaponsandequipment\\eqp_shotgun\\eqp_shotgun_new.tga',
    'playerweaponsandequipment\\eqp_taser\\eqp_taser3_low.tga',
    'playerweaponsandequipment\\eqp_tavor\\eqp_tavor_main.tga',
}
ANIMATIONS = tuple(ANIMATION_PATH + 'cca_multiplayer_anim_' + name + '.kfa' for name in (
    'shield_idle', 'shield_attack', 'shield_gren_throw_back', 'shield_gren_throw_loop', 'shield_gren_throw_forwards',
    'taser_idle', 'taser_attack_start', 'taser_attack_loop', 'taser_attack_end',
    'handgun_idle', 'handgun_fire', 'handgun_reload', 'handgun_idle_lowered',
    'enemyassaultrifle_idle', 'enemyassaultrifle_fire', 'enemyassaultrifle_reload', 'enemyassaultrifle_idle_lowered',
    'sawnoff_shotgun_idle', 'sawnoff_shotgun_fire', 'sawnoff_shotgun_reload', 'sawnoff_shotgun_idle_lowered',
    'machinepistols_idle', 'machinepistols_fire', 'machinepistols_reload', 'machinepistols_lowered',
    'magnum_idle', 'magnum_fire', 'magnum_reload', 'magnum_idle_lowered',
    'cleaver_idle', 'cleaver_swipe', 'cleaver_throw_back', 'cleaver_throw_hold_loop', 'cleaver_throw_forwards',
    'chainsaw_idle', 'chainsaw_melee', 'chainsaw_attack_start', 'chainsaw_attack_loop', 'chainsaw_attack_end',
    'grenadelauncher_idle', 'grenadelauncher_fire', 'grenadelauncher_reload', 'grenadelauncher_idle_lowered',
    'molotovnailsmokestun_idle', 'melee_molotov', 'grenadethrowhighstart', 'grenade_loop_hold', 'grenadethrowhighend',
    'grenadethrowlowstart', 'grenade_low_loop_hold', 'grenadethrowlowend',
    'copshotgun_idle', 'copshotgun_fire', 'copshotgun_reload', 'copshotgun_idle_lowered',
    'copassaultrifle_idle', 'copassaultrifle_fire', 'copassaultrifle_reload', 'copassaultrifle_idle_lowered',
    'stand', 'run', 'crouchforward', 'backwalk', 'crouch', 'crouchback', 'holstered_run',
    'deathpose_hand_feet', 'tazer_stun_loop', 'backrun', 'walk2',
))
TEMPLATES = {ANIMATION_PATH + 'cca_multiplayer_thirdperson_template.sttxt',
             'assets_playerweaponsandequipment\\eqp_reference_template.sttxt'}
SHARED_TEXTURES = {'characters\\cha_patriotbanger\\cha_patriotbanger_mask_suspect_si.tga'}
# ThirdPersonPlayer requests these directly when spawning, dying and drawing its
# shadow. They are not referenced by the skin, so body-only closure omits them.
LIFECYCLE_RESOURCES = ('multiplayer\\spawn01.simpleparticlesystem',
                       'multiplayer\\death_distortion.simpleparticlesystem',
                       'fx\\fx_shadows\\fx_shadows_blob02.tga')
LIFECYCLE_TEXTURES = {'particles\\gasexplosion01.tga', 'particles\\shapes\\ring.tga'}
# The original 40-01 archive repeats this texture. Retail lookup has both a
# sequential fast path (8C834) and a last-name map (8D8AB); preserve both original
# leaf records in order instead of deciding which the runtime will resolve.
DUPLICATE_TEXTURES = {'particles\\shapes\\ring.tga'}
REFERENCE = re.compile(rb'(?:\$n:\\)?(?:assets_|characters\\|playerarms\\|playerweaponsandequipment\\|particles\\)[a-z0-9_\\.$ -]+?\.(?:skcsf|tga|ifl|kfa|sttxt)')


# Stable ordering after the five original choices. The guest opens only the selected skins.
SKINS = (
    ('1-01.ent', 'Paramedic', 'assets_characters\\cha_paramedic_female\\cha_paramedic_female_skin.amf'),
    ('11-01.ent', 'Firefighter', 'assets_characters\\cha_fireman\\cha_fireman_skin.amf'),
    ('11-01.ent', 'Police Officer', 'assets_characters\\cha_cops\\cha_cop_skin.amf'),
    ('1-01.ent', 'Winter Officer', 'assets_characters\\cha_cops\\cha_cop_winter_skin.amf'),
    ('12-01.ent', 'Frank', 'assets_characters\\cha_cops\\cha_cop_skin_frank.amf'),
    ('21-01.ent', 'Helicopter Pilot', 'assets_characters\\cha_helocopterpilot\\cha_helocopterpilot_skin.amf'),
    ('6-01.ent', 'Cameraman', 'assets_characters\\cha_cameraman\\cha_cameraman_skin.amf'),
    ('6-01.ent', 'Reporter', 'assets_characters\\cha_reporter\\cha_reporter_skin.amf'),
    ('1-01.ent', 'Warehouse Worker', 'assets_characters\\cha_warehouseworker\\cha_warehouseworker_skin.amf'),
    ('4-01.ent', 'Dockworker', 'assets_characters\\cha_dockworker\\cha_dockworker_skin.amf'),
    ('5-01.ent', 'Station Worker', 'assets_characters\\cha_stationworker\\cha_stationworker_skin.amf'),
    ('8-01.ent', 'Construction Worker', 'assets_characters\\cha_constructionworker\\cha_constructionworker_skin.amf'),
    ('2-01.ent', 'Civilian', 'assets_characters\\cha_civilian1\\cha_civilian1_skin.amf'),
    ('9-01.ent', 'Civilian II', 'assets_characters\\cha_civilian1\\cha_civilian1_skin_9-01.amf'),
    ('46-01.ent', 'MP Civilian', 'assets_characters\\cha_multiplayer\\cha_multiplayer_civilian\\cha_multiplayer_civilian_male_skin.amf'),
    ('21-01.ent', 'Businessman', 'assets_characters\\cha_buisnessman\\cha_buisnessman.amf'),
    ('11-01.ent', 'G18 Chief', 'assets_characters\\cha_g18chief\\cha_g18chief_skin.amf'),
    ('8-01.ent', 'Injured Chief', 'assets_characters\\cha_g18chief\\cha_g18chief_inj_skin.amf'),
    ('13-01.ent', 'Butcher', 'assets_characters\\cha_butcher\\cha_butcher_skin.amf'),
    ('2-01.ent', 'Burner Brute', 'assets_characters\\cha_burnerbrute\\cha_burnerbrute_skin.amf'),
    ('11-01.ent', 'Burner Blazer', 'assets_characters\\cha_burnerblazer\\cha_burnerblazer_skin.amf'),
    ('21-01.ent', 'Burner Banger', 'assets_characters\\cha_burnerbanger\\cha_burnerbanger_skin.amf'),
    ('11-01.ent', 'Patriot Assault', 'assets_characters\\cha_patriotassault\\cha_patriotassault_skin.amf'),
    ('11-01.ent', 'Patriot Magnum', 'assets_characters\\cha_patriotmagnum\\cha_patriotmagnum_skin.amf'),
    ('11-01.ent', 'Patriot Grenadier', 'assets_characters\\cha_patriotgrenade\\cha_patriotgrenade_skin.amf'),
    ('12-01.ent', 'Patriot Blazer', 'assets_characters\\cha_patriotblazer\\cha_patriotblazer_skin.amf'),
    ('24-01.ent', 'Saint Avenger', 'assets_characters\\cha_saintavenger\\cha_saintavenger_skin.amf'),
    ('24-01.ent', 'Saint Apocalypse', 'assets_characters\\cha_saintapocalypse\\cha_saintapocalypse_skin.amf'),
    ('13-01.ent', 'Saint Prophet', 'assets_characters\\cha_saintprophet\\cha_saintprophet_skin.amf'),
    ('1-01.ent', 'Banger Informant', 'assets_characters\\cha_ganginformant\\cha_gang_informant_banger_skin.amf'),
    ('3-01.ent', 'Banger Informant II', 'assets_characters\\cha_ganginformant\\cha_ganginformant_banger_3-01.amf'),
    ('11-01.ent', 'Assault Informant', 'assets_characters\\cha_ganginformant\\cha_gang_informant_assault_skin.amf'),
    ('13-01.ent', 'Magnum Informant', 'assets_characters\\cha_ganginformant\\cha_ganginformant_magnum_13-01.amf'),
    ('4-01.ent', 'Avenger Informant', 'assets_characters\\cha_ganginformant\\cha_ganginformant_avenger.amf'),
    ('1-01.ent', 'Patriot Brute (Civilian)', 'assets_characters\\cha_patriotbrute\\cha_patriotbrute_civ_skin.amf'),
    ('1-01.ent', 'Patriot Blazer (Civilian)', 'assets_characters\\cha_patriotblazer\\cha_patriotblazer_civ_skin.amf'),
    ('1-01.ent', 'Banger (Civilian)', 'assets_characters\\cha_burnerbanger\\cha_burnerbanger_civ_skin.amf'),
)

def skin_header():
    lines = ['// Generated by coop_assets.skin_header()', 'inline constexpr Skin Skins[]={']
    for index, (_, label, model) in enumerate(SKINS):
        alias = model.replace('assets_characters', 'assets_coop')
        burner = model.startswith(('assets_characters\\cha_burner', 'assets_characters\\cha_patriot',
                                   'assets_characters\\cha_saint', 'assets_characters\\cha_ganginformant'))
        lines.append('    {' + json.dumps(label) + ',' + json.dumps(alias) +
                     ',"coopskin%02d",%s},' % (index, str(burner).lower()))
    return '\n'.join(lines + ['};', ''])


def stored_stream(payload):
    # zlib versions split level-zero blocks differently. Emit the same legal
    # stored DEFLATE blocks on both platforms for the launcher's SHA-256 check.
    result = bytearray(b'\x78\x01')
    for offset in range(0, len(payload), 65535):
        block = payload[offset:offset + 65535]
        last = offset + len(block) == len(payload)
        result.extend(struct.pack('<BHH', last, len(block), len(block) ^ 0xffff))
        result.extend(block)
    result.extend(struct.pack('>I', zlib.adler32(payload)))
    return bytes(result)


def _complete_offhand(payload, multiplayer):
    # The retail player looks up gundummy2. Its AMF slot is blank on many NPCs.
    local = 76 + 47 * 64
    bones = 76 + 73 * 64
    finger = bones + 21 * 160
    offhand = bones + 47 * 160

    def attached(data):
        if (len(data) < bones + 73 * 160 or data[:4] != b'AMF\n' or data[12:16] != struct.pack('<I', 73) or
                data[bones + 12 * 160 + 4:bones + 12 * 160 + 22].rstrip(b'\0') != b'Bip01 L Hand' or
                data[finger + 4:finger + 26] != struct.pack('<18sHH', b'Bip01 L Finger4', 12, 22)):
            raise ValueError('Unexpected character skeleton')
        link = struct.unpack_from('<H', data, finger + 26)[0]
        matrix = data[local:local + 64]
        record = data[offhand:offhand + 160]
        if link == 0 and not any(matrix) and not any(record):
            return False
        if link != 47 or not any(matrix) or record[4:28] != struct.pack('<18sHHH', b'gundummy2', 12, 0, 0):
            raise ValueError('Unexpected co-op attachment')
        return True

    if attached(payload):
        return payload
    raw, entries = parse_archive(multiplayer)
    donors = [e for e in entries if not e['bank'] and e['name'].lower() == ROOTS[4]]
    if struct.unpack_from('<I', raw)[0] != 0x1c or len(donors) != 1:
        raise ValueError('Missing or ambiguous T-Zero model')
    donor = unpack_entry(raw, donors[0])
    if not attached(donor):
        raise ValueError('Missing T-Zero attachment')
    # Keep every other bone and all skin weights. Link the new sibling to the hand.
    result = bytearray(payload)
    result[local:local + 64] = donor[local:local + 64]
    result[offhand:offhand + 160] = donor[offhand:offhand + 160]
    struct.pack_into('<H', result, finger + 26, 47)
    return bytes(result)


def build_skin(source, output, index, *, cancel=None):
    """Keep each alternate body separate so guest memory scales with the two selected players."""
    check = cancel or (lambda: None)
    source, output = Path(source), Path(output)
    filename, _, model = SKINS[index]
    multiplayer = source.with_name('40-01.ent')
    if source.name != filename or output.resolve() in (source.resolve(), multiplayer.resolve()):
        raise ValueError('Incorrect source for co-op skin')
    check()
    raw, entries = parse_archive(source)
    if struct.unpack_from('<I', raw)[0] != 0x1c:
        raise ValueError('Unsupported skin archive version')
    old = b'Assets_CharacterAnimation\\GCA_Character_template.sttxt'
    new = b'Assets_CharacterAnimation\\CharacterSpecific\\CCA_Multiplayer\\CCA_MultiPlayer_ThirdPerson_Template.sttxt'
    roots = {model[:-4] + ext for ext in ('.amf', '.mdlhk', '.entsupp')}
    by_name = {e['name'].lower(): e for e in entries if not e['bank']}
    pending = set(roots)
    references = {}
    changed = {}
    while pending:
        check()
        name = pending.pop()
        if name not in by_name:
            raise ValueError('Missing character resource: ' + name)
        entry = by_name[name]
        payload = unpack_entry(raw, entry)
        if name == model:
            original = payload
            payload = _complete_offhand(payload, multiplayer)
            suffix = struct.pack('<H', len(old)) + old
            if payload.endswith(suffix):
                payload = payload[:-len(suffix)] + struct.pack('<H', len(new)) + new
            elif not payload.lower().endswith(new.lower()):
                raise ValueError('Unexpected animation template: ' + name)
            if payload != original:
                packed = stored_stream(payload)
                entry.update(data_offset=0, packed_size=len(packed), unpacked_size=len(payload))
                changed[id(entry)] = packed
        if name in roots:
            entry['name'] = name.replace('assets_characters', 'assets_coop')
        deps = {m.decode('latin1') for m in REFERENCE.findall(payload.lower())} - {new.decode().lower()}
        for dep in deps:
            if not ((dep.startswith('$n:\\' + model + '$') and dep.endswith('.skcsf')) or
                    (dep.startswith(('characters\\', 'playerweaponsandequipment\\eqp_cleaver\\'))
                     and dep.endswith(('.tga', '.ifl')))):
                raise ValueError('Unexpected skin dependency: ' + dep)
        references[name] = sorted(deps)
        pending.update(deps - references.keys())
    selected = {id(by_name[name]) for name in references}
    return write_archive(output, raw, [e for e in entries if id(e) in selected], changed, references, check)


def admitted(name):
    """Only reviewed body/arm/weapon families, materials and lifecycle effects are eligible."""
    if (name in ANIMATIONS or name in TEMPLATES or name in SHARED_TEXTURES or
            name in LIFECYCLE_RESOURCES or name in LIFECYCLE_TEXTURES or name in WEAPON_TEXTURES):
        return True
    if any(name == root[:-4] + ext for root in ROOTS for ext in ('.amf', '.mdlhk', '.entsupp')):
        return True
    if any(name.startswith('$n:\\' + root + '$') and name.endswith('.skcsf') for root in ROOTS):
        return True
    return (name.startswith(('characters\\cha_multiplayer\\cha_multiplayer_burners\\',
                             'characters\\cha_multiplayer\\cha_multiplayer_tzero\\', 'playerarms\\'))
            and name.endswith(('.tga', '.ifl')))


def build(source, output, *, cancel=None):
    source, output = Path(source), Path(output)
    check = cancel or (lambda: None)
    check()
    if source.resolve() == output.resolve():
        raise ValueError('The source game archive must remain unchanged')
    raw, entries = parse_archive(source)
    if struct.unpack_from('<I', raw)[0] != 0x1c:
        raise ValueError('Unsupported original archive version')
    by_name = {}
    all_names = {entry['name'].lower() for entry in entries}
    for entry in entries:
        name = entry['name'].lower()
        if entry['bank'] == 0 and admitted(name):
            if name in by_name and name not in DUPLICATE_TEXTURES:
                raise ValueError('Duplicate common character resource: ' + name)
            by_name[name] = entry
    selected = set(ROOTS) | set(ANIMATIONS) | TEMPLATES | set(LIFECYCLE_RESOURCES)
    selected.update(root[:-4] + ext for root in ROOTS for ext in ('.mdlhk', '.entsupp'))
    missing = selected - by_name.keys()
    if missing:
        raise ValueError('Missing original character resource: ' + sorted(missing)[0])
    payloads, references = {}, {}
    while selected - payloads.keys():
        check()
        name = sorted(selected - payloads.keys())[0]
        entry = by_name[name]
        if entry['packed_size'] == 0:
            raise ValueError('External character payload is unsupported: ' + name)
        payload = unpack_entry(raw, entry)
        payloads[name] = payload
        # These original binary records embed full material/template/texture names.
        # Keep exact original resource identities, including the $n: material prefix.
        lower = payload.lower()
        dependencies = {other for other in all_names if other != name and other.encode('latin1') in lower}
        dependencies.update(match.decode('latin1') for match in REFERENCE.findall(lower))
        dependencies.discard(name)
        forbidden = dependencies - by_name.keys()
        if forbidden:
            raise ValueError('Unreviewed character dependency: ' + sorted(forbidden)[0])
        references[name] = sorted(dependencies)
        selected.update(dependencies)
    ordered = [entry for entry in entries if entry['bank'] == 0 and entry['name'].lower() in selected]
    return write_archive(output, raw, ordered, {}, references, check)


def write_archive(output, raw, ordered, extra, references, check):
    if len(ordered) > 0xffff:
        raise ValueError('Character resource count exceeds the retail directory capacity')
    names = [entry['name'].encode('latin1') + b'\0' for entry in ordered]
    if any(len(name) >= 0x400 for name in names):
        raise ValueError('Character resource name exceeds the retail reader limit')
    directory_size = 4 + sum(2 + len(name) + 16 for name in names)
    # 8D950/8D670: version, admitted capacity, fixed format flag, local stream ID.
    # No entity/audio banks or external SAF storage belong to this resource-only LST.
    result = bytearray(0xc8)
    struct.pack_into('<I', result, 0, 0x1c)
    struct.pack_into('<HHH', result, 0x12, len(ordered), 1, 0)
    struct.pack_into('<II', result, 0xc0, directory_size, len(ordered))
    position = 0xc4 + directory_size
    compressed = []
    for entry, name in zip(ordered, names):
        check()
        start, size = entry['data_offset'], entry['packed_size']
        if size == 0:
            raise ValueError('External character payload is unsupported: ' + entry['name'])
        packed = extra.get(id(entry), raw)[start:start + size]
        result.extend(struct.pack('<H', len(name)) + name)
        result.extend(struct.pack('<IIII', position, entry['unpacked_size'], size, 0))
        compressed.append(packed)
        position += size
    for packed in compressed:
        result.extend(packed)
    check()
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(result)
    checked, checked_entries = parse_archive(output)
    if len(checked_entries) != len(ordered):
        raise ValueError('Written character directory is incomplete')
    for old, new, packed in zip(ordered, checked_entries, compressed):
        assert old['name'] == new['name'] and new['bank'] == 0
        assert checked[new['data_offset']:new['data_offset'] + new['packed_size']] == packed
        assert unpack_entry(checked, new) == unpack_entry(extra.get(id(old), raw), old)
    return {'source_sha256': hashlib.sha256(raw).hexdigest(), 'sha256': hashlib.sha256(result).hexdigest(),
            'size': len(result), 'entries': len(ordered), 'types': dict(collections.Counter(e['extension'] for e in ordered)),
            'names': [e['name'] for e in ordered], 'dependencies': references,
            'scope': 'Original character resources and reviewed spawn/death/shadow effects only; no world, UI, text-bank or audio payloads. Runtime preload not yet verified.'}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--skins', action='store_true', help='Also generate the additional co-op archives beside the output')
    args = parser.parse_args()
    report = build(args.source, args.output)
    if args.skins:
        for index, (filename, _, _) in enumerate(SKINS):
            path = args.output.with_name(f'coopskin{index:02d}.lst')
            build_skin(args.source.with_name(filename), path, index)
    args.output.with_suffix('.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({key: report[key] for key in ('entries', 'size', 'sha256', 'types')}))
