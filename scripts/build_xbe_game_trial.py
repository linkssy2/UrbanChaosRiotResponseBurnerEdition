"""Build Urban Chaos against the complete pinned XboxXBERecomp runtime."""
from pathlib import Path
import hashlib,json,os,subprocess,struct,sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
ROOT=Path(__file__).resolve().parents[1]
AREA=ROOT/'build/xbe-full-integration-20261014'
SDK=ROOT/'build/upstream-review-xboxxbe-20261014'
RELEASE=os.environ.get('UCRR_XBE_RELEASE')=='1'
if RELEASE and os.environ.get('UCRR_XBE_INPUT_DIAG')=='1':
 raise SystemExit('Input recording is only available in development builds.')
BUILD_ONLY=os.environ.get('UCRR_XBE_BUILD_ONLY')=='1'
assert os.environ.get('UCRR_SERVICES_HEAVY_MUTEX')=='owned'
report=json.loads((AREA/'integration-status.json').read_text())
assert report['tools_qualified']
env={k.upper():v for k,v in os.environ.items()}
vc=Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/MSVC/14.44.35207')
sdk=Path('C:/Program Files (x86)/Windows Kits/10');v='10.0.26100.0'
env['INCLUDE']=';'.join(map(str,[vc/'include',sdk/f'Include/{v}/ucrt',sdk/f'Include/{v}/shared',sdk/f'Include/{v}/um',sdk/f'Include/{v}/winrt']))
env['LIB']=';'.join(map(str,[vc/'lib/x64',sdk/f'Lib/{v}/ucrt/x64',sdk/f'Lib/{v}/um/x64']))
env['PATH']=str(vc/'bin/Hostx64/x64')+';'+str(sdk/f'bin/{v}/x64')+';'+env['PATH']
def save():(AREA/'integration-status.json').write_text(json.dumps(report,indent=2)+'\n')
def run(name,args):
 if BUILD_ONLY and name.startswith('test-'):
  report['deferred_tests'].append(name);save();return
 print(name,flush=True)
 with (AREA/(name+'.log')).open('w')as log:p=subprocess.run(list(map(str,args)),cwd=AREA,env=env,stdout=log,stderr=subprocess.STDOUT)
 report['steps'].append(dict(name=name,exit=p.returncode));save()
 assert p.returncode==0,(AREA/(name+'.log')).read_text()[-5000:]
try:
 from prepare_xbe_cheat_policy import unprepare as unprepare_cheat_policy
 unprepare_cheat_policy(AREA)
 report['runtime_built']=False
 report['runtime_compiled']=False
 report['deferred_tests']=[]
 report['live_status']='New executable pending checks and live verification'
 save()
 from prepare_xbe_entity_pool import unprepare as unprepare_entity_pool
 unprepare_entity_pool(AREA)
 from prepare_xbe_entity_registry import unprepare as unprepare_entity_registry
 unprepare_entity_registry(AREA)
 from prepare_xbe_entity_parent import unprepare as unprepare_entity_parent
 unprepare_entity_parent(AREA)
 from prepare_xbe_entity_records import unprepare as unprepare_entity_records
 unprepare_entity_records(AREA)
 from prepare_xbe_weapon_wheel import unprepare as unprepare_weapon_wheel
 unprepare_weapon_wheel(AREA)
 from prepare_xbe_weapon_wheel_time import unprepare as unprepare_weapon_wheel_time
 unprepare_weapon_wheel_time(AREA)
 from prepare_xbe_tv_audio import unprepare as unprepare_tv_audio
 unprepare_tv_audio(AREA)
 from prepare_xbe_blood_pools import unprepare as unprepare_blood_pools
 unprepare_blood_pools(AREA)
 from prepare_xbe_cheats import unprepare as unprepare_cheats
 unprepare_cheats(AREA)
 from prepare_xbe_ragdoll_drag import unprepare as unprepare_ragdoll_drag
 unprepare_ragdoll_drag(AREA)
 from prepare_xbe_corpse_shield_impact import unprepare as unprepare_corpse_shield_impact
 unprepare_corpse_shield_impact(AREA)
 from prepare_xbe_corpse_shield import unprepare as unprepare_corpse_shield
 unprepare_corpse_shield(AREA)
 from prepare_xbe_corpse_shield_physics import unprepare as unprepare_corpse_shield_physics
 unprepare_corpse_shield_physics(AREA)
 from prepare_xbe_coop_hazards import unprepare as unprepare_coop_hazards
 unprepare_coop_hazards(AREA)
 (AREA/'src/compat').mkdir(parents=True,exist_ok=True)
 from prepare_xbe_coop_aim_blur import unprepare as unprepare_coop_aim_blur
 from prepare_xbe_coop_aim_blur_render import unprepare_guest as unprepare_coop_aim_blur_render
 unprepare_coop_aim_blur_render(AREA)
 unprepare_coop_aim_blur(AREA)
 from prepare_xbe_aim_mode import unprepare as unprepare_aim_mode
 unprepare_aim_mode(AREA)
 from prepare_xbe_controller_deadzone import unprepare as unprepare_controller_deadzone
 unprepare_controller_deadzone(AREA)
 from prepare_xbe_movement_inertia import unprepare as unprepare_movement_inertia
 unprepare_movement_inertia(AREA)
 from prepare_xbe_camera_push import unprepare as unprepare_camera_push
 unprepare_camera_push(AREA)
 from prepare_xbe_ragdoll_force import unprepare as unprepare_ragdoll_force
 from prepare_xbe_death_spasm import unprepare as unprepare_death_spasm
 unprepare_death_spasm(AREA)
 unprepare_ragdoll_force(AREA)
 from prepare_xbe_ragdoll_recovery import unprepare as unprepare_ragdoll_recovery
 unprepare_ragdoll_recovery(AREA)
 from prepare_xbe_daniels_spawn import unprepare as unprepare_daniels_spawn
 unprepare_daniels_spawn(AREA)
 from prepare_xbe_blink import unprepare as unprepare_blink
 unprepare_blink(AREA)
 from prepare_xbe_coop_cinematics import unprepare as unprepare_coop_cinematics
 from prepare_xbe_coop_hostage_time import unprepare as unprepare_coop_hostage_time
 from prepare_xbe_coop_hostage import unprepare as unprepare_coop_hostage
 from prepare_xbe_coop_spin import unprepare as unprepare_coop_spin
 from prepare_xbe_coop_pickups import unprepare as unprepare_coop_pickups
 from prepare_xbe_coop_orders import unprepare as unprepare_coop_orders
 from prepare_xbe_coop_controls import unprepare as unprepare_coop_controls
 from prepare_xbe_coop_input import unprepare as unprepare_coop_input
 from prepare_xbe_aim_diagnostic import unprepare as unprepare_aim_diagnostic
 from prepare_xbe_coop_downed_blur import unprepare as unprepare_coop_downed_blur
 from prepare_xbe_coop_death import unprepare as unprepare_coop_death
 from prepare_xbe_coop_downed_camera import unprepare as unprepare_coop_downed_camera
 from prepare_xbe_health_packs import unprepare as unprepare_health_packs
 from prepare_xbe_coop_shields import unprepare as unprepare_coop_shields
 from prepare_xbe_coop_progression import unprepare as unprepare_coop_progression
 from prepare_xbe_coop_interactions import unprepare as unprepare_coop_interactions
 from prepare_xbe_coop_rewards import unprepare as unprepare_coop_rewards
 from prepare_xbe_coop_collectibles import unprepare as unprepare_coop_collectibles
 from prepare_xbe_coop_ko_rewards import unprepare as unprepare_coop_ko_rewards
 from prepare_xbe_coop_turrets import unprepare as unprepare_coop_turrets
 from prepare_xbe_coop_turret_assets import unprepare as unprepare_coop_turret_assets
 from prepare_xbe_coop_turret_view import unprepare as unprepare_coop_turret_view
 from prepare_xbe_pc_prompts import unprepare_prompt_context
 unprepare_coop_spin(AREA)
 unprepare_coop_pickups(AREA)
 unprepare_coop_orders(AREA)
 unprepare_coop_controls(AREA)
 unprepare_coop_input(AREA)
 unprepare_aim_diagnostic(AREA)
 unprepare_coop_turret_view(AREA)
 unprepare_coop_turret_assets(AREA)
 unprepare_coop_turrets(AREA)
 unprepare_coop_interactions(AREA)
 unprepare_coop_ko_rewards(AREA)
 unprepare_coop_collectibles(AREA)
 unprepare_coop_rewards(AREA)
 unprepare_coop_progression(AREA)
 unprepare_prompt_context(AREA)
 unprepare_coop_downed_blur(AREA)
 unprepare_coop_cinematics(AREA)
 unprepare_coop_hostage_time(AREA)
 unprepare_coop_hostage(AREA)
 unprepare_coop_downed_camera(AREA)
 unprepare_coop_death(AREA)
 unprepare_health_packs(AREA)
 unprepare_coop_shields(AREA)
 from prepare_xbe_graphics_compat import prepare
 prepare()
 from prepare_xbe_visibility import prepare as prepare_visibility
 prepare_visibility(SDK, AREA)
 from prepare_xbe_inline_draws import prepare as prepare_inline_draws
 prepare_inline_draws(SDK, AREA)
 from prepare_xbe_resource_refs import prepare as prepare_resource_refs
 prepare_resource_refs(SDK, AREA)
 from prepare_xbe_shader_state import prepare as prepare_shader_state
 prepare_shader_state(SDK, AREA)
 from prepare_xbe_missing_texture import prepare as prepare_missing_texture
 prepare_missing_texture(AREA)
 from prepare_xbe_target60 import prepare as prepare_target60
 d3d_path=AREA/'src/compat/d3d8.cpp'
 d3d_path.write_text(prepare_target60(d3d_path.read_text(), AREA))
 from prepare_xbe_vblank_wait import prepare as prepare_vblank_wait
 prepare_vblank_wait(AREA)
 from prepare_xbe_signed_lighting import prepare as prepare_signed_lighting
 renderer_path=AREA/'src/compat/d3d12.cpp'
 renderer_path.write_text(prepare_signed_lighting(renderer_path.read_text(), AREA))
 from prepare_xbe_depth_alias import prepare as prepare_depth_alias
 prepare_depth_alias(SDK, AREA)
 from prepare_xbe_smooth_fog import prepare as prepare_smooth_fog
 prepare_smooth_fog(SDK, AREA)
 from prepare_xbe_graphics_settings import prepare as prepare_graphics_settings
 settings_source,main_source,renderer_source=prepare_graphics_settings(
  (SDK/'runtime/app/settings.cpp').read_text(),(SDK/'runtime/app/main.cpp').read_text(),renderer_path.read_text(),AREA)
 main_source=main_source.replace('#include "xbe_trial_graphics_ui.h"','#include "xbe_trial_graphics_ui.h"\n#include "xbe_health_packs.h"',1)
 boot='    if (!kernel::Boot(std::move(game.xbe), IMAGE_XBE, game.dir.string(), (app::ExeDir() / hdd).string())) {'
 assert main_source.count(boot)==1
 main_source=main_source.replace(boot,'    TrialHealthPackStorage(app::ExeDir() / hdd / "health-packs");\n'+boot,1)
 (AREA/'src/compat/settings.cpp').write_text(settings_source)
 (AREA/'src/compat/main.cpp').write_text(main_source)
 from prepare_xbe_msaa import prepare as prepare_msaa
 renderer_source=prepare_msaa(renderer_source,AREA,SDK)
 from prepare_xbe_perf import prepare as prepare_perf
 renderer_source=prepare_perf(renderer_source,AREA)
 from prepare_xbe_shader_cache import prepare as prepare_shader_cache
 renderer_source=prepare_shader_cache(renderer_source,AREA)
 renderer_path.write_text(renderer_source)
 from prepare_xbe_filter_check import prepare as prepare_filter_check
 prepare_filter_check(AREA)
 # Let SDL select its supported Windows backends, including XInput Xbox pads.
 controller_source=(SDK/'runtime/core/input.cpp').read_text()
 for hint in ('SDL_HINT_JOYSTICK_WGI','SDL_HINT_JOYSTICK_RAWINPUT','SDL_HINT_XINPUT_ENABLED','SDL_HINT_JOYSTICK_DIRECTINPUT'):
  import re
  controller_source,n=re.subn(r'    SDL_SetHint\('+hint+r', "[01]"\);\n','',controller_source)
  assert n==1,hint
 for name in ('xbe_controller_style.h','xbe_controller_device.h','xbe_coop.h','xbe_coop_input.h'):
  (AREA/'src/compat'/name).write_text((ROOT/'scripts'/name).read_text())
 controller_source=controller_source.replace('#include "core/input.h"','#include "core/input.h"\n#include "xbe_controller_device.h"\n#include "xbe_coop.h"\n#include "xbe_coop_input.h"')
 controller_source=controller_source.replace('    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");',
  '    SDL_SetHint("SDL_GAMECONTROLLER_USE_BUTTON_LABELS", "0"); // Keep physical face positions consistent.\n    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");')
 controller_source=controller_source.replace('            p.connected = true;',
  '            p.connected = true;\n            if(physical<2)(physical?trial_controller::second_family:trial_controller::family).store(trial_controller::Identify(SDL_GetRealGamepadType(pad)));')
 controller_source=controller_source.replace('        g_pads[i] = nullptr;',
  '        g_pads[i] = nullptr;\n        if(i<2)(i?trial_controller::second_family:trial_controller::family).store(trial_controller::Xbox);')
 old='        if (SDL_Gamepad* pad = port >= 0 && port < 4 ? g_pads[port] : nullptr) {'
 assert controller_source.count(old)==1
 controller_source=controller_source.replace(old,'        const int physical=trial_coop::PhysicalPort(port,trial_coop::Active());\n        if (SDL_Gamepad* pad = physical >= 0 ? g_pads[physical] : nullptr) {')
 old='    if (port >= 0 && port < 4 && g_pads[port]) SDL_RumbleGamepad(g_pads[port], left, right, 0);'
 assert controller_source.count(old)==1
 controller_source=controller_source.replace(old,'    const int physical=trial_coop::PhysicalPort(port,trial_coop::Active());\n    if (physical >= 0 && g_pads[physical]) SDL_RumbleGamepad(g_pads[physical], left, right, 0);')
 (AREA/'src/compat/input.cpp').write_text(controller_source)
 from prepare_xbe_input import prepare as prepare_input
 prepare_input()
 from prepare_xbe_coop_input import prepare as prepare_coop_input
 prepare_coop_input(AREA)
 from prepare_xbe_coop import prepare as prepare_coop
 prepare_coop(AREA)
 from prepare_xbe_coop_shields import prepare as prepare_coop_shields
 prepare_coop_shields(AREA)
 from prepare_xbe_coop_progression import prepare as prepare_coop_progression
 prepare_coop_progression(AREA)
 from prepare_xbe_coop_resources import prepare as prepare_coop_resources
 prepare_coop_resources(AREA)
 from prepare_xbe_coop_body import prepare as prepare_coop_body
 prepare_coop_body(AREA)
 from prepare_xbe_coop_effects import prepare as prepare_coop_effects
 prepare_coop_effects(AREA)
 from prepare_xbe_coop_cinematics import prepare as prepare_coop_cinematics
 prepare_coop_cinematics(AREA)
 from prepare_xbe_coop_hostage import prepare as prepare_coop_hostage
 prepare_coop_hostage(AREA)
 from prepare_xbe_coop_hostage_time import prepare as prepare_coop_hostage_time
 prepare_coop_hostage_time(AREA)
 from prepare_xbe_coop_downed_blur import prepare as prepare_coop_downed_blur
 prepare_coop_downed_blur(AREA)
 from prepare_xbe_coop_rewards import prepare as prepare_coop_rewards
 prepare_coop_rewards(AREA,SDK)
 from prepare_xbe_coop_collectibles import prepare as prepare_coop_collectibles
 prepare_coop_collectibles(AREA)
 from prepare_xbe_coop_ko_rewards import prepare as prepare_coop_ko_rewards
 prepare_coop_ko_rewards(AREA)
 from prepare_xbe_coop_turrets import prepare as prepare_coop_turrets
 prepare_coop_turrets(AREA)
 from prepare_xbe_coop_turret_assets import prepare as prepare_coop_turret_assets
 prepare_coop_turret_assets(AREA)
 from prepare_xbe_coop_turret_view import prepare as prepare_coop_turret_view
 prepare_coop_turret_view(AREA)
 from prepare_xbe_firearm_cycle import prepare as prepare_firearm_cycle
 prepare_firearm_cycle(AREA)
 from prepare_xbe_event_callback import prepare as prepare_event_callback
 prepare_event_callback(SDK, AREA)
 from prepare_xbe_effect_settings import prepare as prepare_effect_settings
 prepare_effect_settings(AREA)
 from prepare_xbe_receiver_inverse import prepare as prepare_receiver_inverse
 prepare_receiver_inverse(AREA)
 from prepare_xbe_ragdoll_force import prepare as prepare_ragdoll_force
 prepare_ragdoll_force(AREA)
 from prepare_xbe_ragdoll_recovery import prepare as prepare_ragdoll_recovery
 prepare_ragdoll_recovery(AREA)
 from prepare_xbe_daniels_spawn import prepare as prepare_daniels_spawn
 prepare_daniels_spawn(AREA)
 from prepare_xbe_blink import prepare as prepare_blink
 prepare_blink(AREA)
 from prepare_xbe_ragdoll_settings import prepare as prepare_ragdoll_settings
 prepare_ragdoll_settings(AREA)
 from prepare_xbe_ragdoll_contacts import prepare as prepare_ragdoll_contacts
 prepare_ragdoll_contacts(AREA)
 from prepare_xbe_coop_death import prepare as prepare_coop_death
 prepare_coop_death(AREA)
 from prepare_xbe_health_packs import prepare as prepare_health_packs
 prepare_health_packs(AREA)
 from prepare_xbe_camera_push import prepare as prepare_camera_push
 prepare_camera_push(AREA)
 from prepare_xbe_intro_skip import prepare as prepare_intro_skip
 prepare_intro_skip(AREA)
 from prepare_xbe_fmv_layout import prepare as prepare_fmv_layout
 prepare_fmv_layout(AREA)
 from prepare_xbe_health_pulse import prepare as prepare_health_pulse
 prepare_health_pulse(SDK, AREA)
 from prepare_xbe_view_layout import prepare as prepare_view_layout
 prepare_view_layout(AREA)
 from prepare_xbe_health_upgrade_fade import prepare as prepare_health_upgrade_fade
 prepare_health_upgrade_fade(AREA)
 from prepare_xbe_coop_downed_camera import prepare as prepare_coop_downed_camera
 prepare_coop_downed_camera(AREA)
 from prepare_xbe_pc_prompts import prepare as prepare_pc_prompts, prepare_guest as prepare_pc_prompt_guest
 prepare_pc_prompt_guest(AREA)
 from prepare_xbe_frontend import prepare as prepare_frontend
 prepare_frontend(AREA)
 from prepare_xbe_online_resume import prepare as prepare_online_resume
 prepare_online_resume(AREA)
 from prepare_xbe_multiplayer_menu import prepare as prepare_multiplayer_menu
 prepare_multiplayer_menu(AREA)
 from prepare_xbe_online_menu import prepare as prepare_online_menu
 prepare_online_menu(AREA)
 from prepare_xbe_level_details import prepare as prepare_level_details
 prepare_level_details(AREA)
 from prepare_xbe_frontend_fonts import prepare as prepare_frontend_fonts
 prepare_frontend_fonts(AREA)
 from prepare_xbe_menu_style import prepare as prepare_menu_style
 prepare_menu_style(AREA)
 from prepare_xbe_coroutines import prepare as prepare_coroutines
 prepare_coroutines()
 from prepare_xbe_io_apc import prepare as prepare_io_apc
 prepare_io_apc(SDK, AREA)
 from prepare_xbe_audio_config import prepare as prepare_audio_config
 prepare_audio_config(SDK, AREA)
 from prepare_xbe_language import prepare as prepare_language
 prepare_language(SDK, AREA)
 from prepare_xbe_online_des import prepare as prepare_online_des
 prepare_online_des(AREA)
 from prepare_xbe_online_modexp import prepare as prepare_online_modexp
 prepare_online_modexp(AREA)
 from prepare_xbe_online_console import prepare as prepare_online_console
 prepare_online_console(AREA)
 from prepare_xbe_file_query_efficiency import prepare as prepare_file_query_efficiency
 prepare_file_query_efficiency(AREA)
 from prepare_xbe_heap_probe import prepare as prepare_heap_probe
 prepare_heap_probe(AREA)
 from prepare_xbe_coop_spin import prepare as prepare_coop_spin
 prepare_coop_spin(AREA)
 from prepare_xbe_coop_pickups import prepare as prepare_coop_pickups
 prepare_coop_pickups(AREA)
 from prepare_xbe_coop_orders import prepare as prepare_coop_orders
 prepare_coop_orders(AREA)
 from prepare_xbe_blood_pools import prepare as prepare_blood_pools
 prepare_blood_pools(AREA)
 from prepare_xbe_tv_audio import prepare as prepare_tv_audio
 prepare_tv_audio(AREA)
 xbe=(AREA/'assets/Default.xbe').read_bytes()
 u=lambda o:struct.unpack_from('<I',xbe,o)[0]
 base=u(0x104); table=u(0x120)-base
 pins={0x423b41:'8b4424048d48f8f7d81bc023c18b0850ff5104c20400',
       0x3e5230:'51568b3538423f008b866c190000',
       0x42501d:'8b442404ff7424088bc883c0e4f7d91b',
       0x42506f:'e992fdffff56e83beaffff0fb6f0a120',
       0x42601c:'8b442404ff74240c8bc8ff74240c83c0',
       0x426190:'e908fcffff558becff7518d9451483ec',
       0x426d23:'8b4424048bc883c0f8f7d91bc923c851',
       0x427181:'ff7424108b442408ff7424108bc8ff74241083c0f8f7d91bc923c851e835fcffffc21000',
       0x426156:'e9eafaffff',
       0x3ef870:'83ec2c5355568b3538423f005733ed55',
       0x3e2c30:'8b4424048b0d38423f008bd0c1ea08',
       0x3e39f0:'53568b3538423f00578b7c24108b84be980f0000',
       0x3e9350:'8b0d38423f006a00e873520000',
       0x3e9370:'8b4424048b0d38423f008901c20400'}
 matched=set()
 for i in range(u(0x11c)):
  o=table+i*56;va,vs,raw=[u(o+j) for j in (4,8,12)]
  for address,expected in pins.items():
   if va<=address<va+vs:
    assert xbe[raw+address-va:raw+address-va+len(expected)//2].hex()==expected,hex(address)
    matched.add(address)
 assert matched==pins.keys()
 (AREA/'src/compat/device_refs.h').write_text('''#pragma once
#include <stdint.h>
static uint32_t uc_ds_ref(uint32_t &refs,bool add){
 if(add){if(refs!=UINT32_MAX)++refs;}else if(refs)--refs;
 return refs;
}
''')
 ds=(SDK/'runtime/xdk/dsound.cpp').read_text()
 from prepare_xbe_stream_factory import prepare as prepare_stream_factory
 ds=prepare_stream_factory(ds, AREA/'src/compat/test_stream_factory.cpp')
 from prepare_xbe_audio_rolloff import prepare as prepare_audio_rolloff
 ds=prepare_audio_rolloff(ds, AREA/'src/compat/test_audio_rolloff.cpp')
 (AREA/'src/compat/xbe_voice_mode.h').write_text((ROOT/'scripts/xbe_voice_mode.h').read_text())
 ds=ds.replace('#include "xdk/hle.h"','#include "xdk/hle.h"\n#include "xbe_voice_mode.h"',1)
 assert ds.count('uint32_t mode = 0;')==1
 ds=ds.replace('uint32_t mode = 0;','uint32_t mode = 0, pending_mode = UINT32_MAX;',1)
 old_commit='HLE_STDCALL(IDirectSound_CommitDeferredSettings, 1) { return 0; }'
 assert ds.count(old_commit)==1
 ds=ds.replace(old_commit,'''HLE_STDCALL(IDirectSound_CommitDeferredSettings, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    for(auto& [id,v]:g_voices)uc_voice_mode_commit(v);
    return 0;
}''',1)
 ds=ds.replace('#include "xdk/hle.h"','#include "xdk/hle.h"\n#include "device_refs.h"\n#define SYM_IDirectSound_AddRef 00423B41',1)
 assert '#define SYM_IDirectSound_AddRef' in ds
 ds=ds.replace('uint32_t g_ds = 0;','uint32_t g_ds = 0, g_ds_refs = 0;',1)
 ds=ds.replace('    W32(a[1], g_ds);','    uc_ds_ref(g_ds_refs,true);\n    W32(a[1], g_ds);',1)
 old='HLE_STDCALL(IDirectSound_Release, 1) { return 0; }'
 assert ds.count(old)==1
 ds=ds.replace(old,'''// Urban Chaos .XTLID B0036: stdcall AddRef, one interface argument.
HLE_STDCALL(IDirectSound_AddRef, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    return a[0] == g_ds && g_ds ? uc_ds_ref(g_ds_refs,true) : 0;
}
HLE_STDCALL(IDirectSound_Release, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    // Keep the upstream process-owned audio device alive until shutdown.
    return a[0] == g_ds && g_ds ? uc_ds_ref(g_ds_refs,false) : 0;
}''',1)
 # GetVoiceProperties wrappers reach NV2A/APU objects absent from the host mixer.
 marker='BUFFER(Release, 1) {'
 assert ds.count(marker)==1
 ds=ds.replace(marker,'''// Public SetMode interfaces: (voice, DS3DMODE, immediate/deferred).
#define SYM_UrbanChaos_BufferMode 0042601C
#define SYM_UrbanChaos_StreamMode 00426190
static uint32_t VoiceMode(const Args& a) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    return uc_voice_mode(Find(a[0]),a[1],a[2]);
}
HLE_STDCALL(UrbanChaos_BufferMode, 3) { return VoiceMode(a); }
HLE_STDCALL(UrbanChaos_StreamMode, 3) { return VoiceMode(a); }
#define SYM_UrbanChaos_BufferVoiceProperties 0042501D
#define SYM_UrbanChaos_StreamVoiceProperties 0042506F
static uint32_t VoiceProperties(const Args& a) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    Voice* v = Find(a[0]);
    if (!v || !a[1]) return 0x80070057u;
    // shortcut: software mix bins are exact; hardware DSP/3D telemetry needs its native owner.
    std::memset(HostPtr(a[1]), 0, 0x5c);
    uint32_t n = v->nbins ? v->nbins : 2;
    W32(a[1], n);
    for (uint32_t i = 0; i < 8; ++i) {
        uint32_t bin = i < n ? (v->nbins ? v->bin[i] : i) : 0xffffffffu;
        W32(a[1] + 4 + i*8, bin);
        W32(a[1] + 8 + i*8, i < n ? uint32_t(v->bin_mb[bin]) : uint32_t(-10000));
    }
    return 0;
}
HLE_STDCALL(UrbanChaos_BufferVoiceProperties, 2) { return VoiceProperties(a); }
HLE_STDCALL(UrbanChaos_StreamVoiceProperties, 2) { return VoiceProperties(a); }
#define SYM_UrbanChaos_BufferPitch 00424F31
#define SYM_UrbanChaos_StreamPitch 0042503E
static uint32_t VoicePitch(const Args& a) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    Voice* v = Find(a[0]);
    int32_t pitch = int32_t(a[1]);
    if (!v || pitch < -8192 || pitch > 8191) return 0x80070057u;
    v->freq = uint32_t(std::lround(v->rate * std::exp2(pitch / 4096.0)));
    return 0;
}
HLE_STDCALL(UrbanChaos_BufferPitch, 2) { return VoicePitch(a); }
HLE_STDCALL(UrbanChaos_StreamPitch, 2) { return VoicePitch(a); }

'''+marker,1)
 from prepare_xbe_audio_cone import prepare as prepare_audio_cone
 ds=prepare_audio_cone(ds, AREA)
 from prepare_xbe_audio_factors import prepare as prepare_audio_factors
 ds=prepare_audio_factors(ds, AREA)
 from prepare_xbe_audio_pitch import prepare as prepare_audio_pitch
 ds=prepare_audio_pitch(ds, AREA)
 from prepare_xbe_stream_status import prepare as prepare_stream_status
 ds=prepare_stream_status(ds, AREA)
 from prepare_xbe_audio_routing import prepare as prepare_audio_routing
 ds=prepare_audio_routing(ds, AREA)
 from prepare_xbe_audio_loop import prepare as prepare_audio_loop
 ds,audio_output=prepare_audio_loop(ds,(SDK/'runtime/audio/xaudio2.cpp').read_text(),AREA)
 from prepare_xbe_audio_decode_cache import prepare as prepare_audio_decode_cache
 ds=prepare_audio_decode_cache(ds,AREA)
 from prepare_xbe_audio_surround import prepare as prepare_audio_surround
 ds,audio_output=prepare_audio_surround(ds,audio_output,AREA)
 from prepare_xbe_audio_filter import prepare as prepare_audio_filter
 ds=prepare_audio_filter(ds,AREA)
 from prepare_xbe_audio_dsp import prepare as prepare_audio_dsp
 ds=prepare_audio_dsp(ds,AREA)
 from prepare_xbe_roll_call import audio as roll_call_audio
 (AREA/'src/compat/xaudio2.cpp').write_text(roll_call_audio(audio_output))
 (AREA/'src/compat/dsound.cpp').write_text(ds)
 (AREA/'src/compat/test_device_refs.cpp').write_text('''#include "device_refs.h"
#include <cstdlib>
int main(){uint32_t r=0;if(uc_ds_ref(r,false)!=0||uc_ds_ref(r,true)!=1||uc_ds_ref(r,true)!=2||uc_ds_ref(r,false)!=1||uc_ds_ref(r,false)!=0)return 1;r=UINT32_MAX;if(uc_ds_ref(r,true)!=UINT32_MAX)return 2;return 0;}
''')
 (AREA/'src/common').mkdir(parents=True,exist_ok=True)
 import shutil
 shutil.copytree(ROOT/'scripts/rexliveless',AREA/'src/common/rexliveless',dirs_exist_ok=True)
 from prepare_xbe_cursor import prepare as prepare_cursor
 from prepare_xbe_graphics_input import prepare as prepare_graphics_input
 for name in ('xbe_trial_menu_input.cpp','xbe_trial_hud.cpp','xbe_trial_graphics_ui.cpp','xbe_trial_graphics_ui.h',
              'xbe_roll_call.h','xbe_roll_call_walk.h','xbe_roll_call_render.h','xbe_roll_call_audio.h','xbe_roll_call_ui.inc',
              'xbe_roll_call_game.h','xbe_roll_call_events.h','xbe_roll_call_player.h',
              'xbe_roll_call_ai.h','xbe_roll_call_fire_escape.h','xbe_roll_call_cinematics.h',
              'xbe_roll_call_deaths.h',
              'xbe_weapon_wheel_ui.cpp','xbe_weapon_wheel_ui.h',
              'xbe_xrevive_popups.h','xbe_xrevive_popups_ui.inc',
              'xbe_online_game_menu.h','xbe_online_achievements.h','xbe_online_account_disk.h','xbe_online_restart.h',
              'xbe_online_guide.h','xbe_online_guide_ui.inc','xbe_online_guide_input.h','xbe_online_json.h','xbe_online_session.h','xbe_online_account.h','xbe_online_console.h','xbe_online_gamerpic.h','xbe_online_gamerpic_image.h','xbe_rex_guide_ui.inc',
              'xbe_coop_controls.cpp','xbe_coop_controls.h','xbe_player_actions.h',
              'xbe_coop_preview.h','xbe_coop_preview.cpp','xbe_coop_preview_assets.h','xbe_coop_preview_assets.cpp',
              'xbe_window_keys.h','xbe_menu_key_taps.h','xbe_controls.h','xbe_controls_backend.inc','xbe_controls_capture.h','xbe_controls_ui.inc','xbe_language_ui.inc','xbe_cheats_ui.inc',
              'xbe_host_input.h','xbe_keyboard_bindings.inc','xbe_controller_bindings.inc'):
  source=(ROOT/'scripts'/name).read_text()
  if name=='xbe_trial_menu_input.cpp':
   source,renderer_source=prepare_pc_prompts(source,renderer_path.read_text(),AREA)
   renderer_path.write_text(renderer_source)
   source=prepare_graphics_input(prepare_cursor(source,AREA),AREA)
  (AREA/'src/common'/name).write_text(source)
 if os.environ.get('UCRR_XBE_INPUT_DIAG')=='1':
  from prepare_xbe_input_diagnostic import prepare as prepare_input_diagnostic
  prepare_input_diagnostic(AREA)
 from prepare_xbe_conversation_skip import prepare as prepare_conversation_skip
 prepare_conversation_skip(AREA)
 from prepare_xbe_coop_interactions import prepare as prepare_coop_interactions
 prepare_coop_interactions(AREA)
 from prepare_xbe_coop_controls import prepare as prepare_coop_controls
 prepare_coop_controls(AREA)
 from prepare_xbe_aim_mode import prepare as prepare_aim_mode
 prepare_aim_mode(AREA)
 (AREA/'src/compat/test_weapon_wheel_ui.cpp').write_text((ROOT/'scripts/test_xbe_weapon_wheel_ui.cpp').read_text())
 from prepare_xbe_movement_inertia import prepare as prepare_movement_inertia
 prepare_movement_inertia(AREA)
 from prepare_xbe_controller_deadzone import prepare as prepare_controller_deadzone
 prepare_controller_deadzone(AREA)
 info=(SDK/'templates/game/src/common/game_info.cpp').read_text()
 info=info.replace('#include "app/app.h"','#include "app/app.h"\n#include "xbe_graphics_settings.h"\nextern bool TrialInputMessage(void*, uint32_t, uintptr_t, intptr_t, intptr_t*);\nextern void TrialInputWindow(void*);\nextern void TrialInputPad(int, input::Pad&);\nextern void TrialHudUi(double);\nextern bool TrialShowFps;\nextern bool TrialSmoothFog;\nextern bool TrialDistanceFog;\nextern uint32_t TrialFogDistanceMode;')
 info=info.replace('.window = nullptr,','.window = TrialInputWindow,')
 info=info.replace('.message = nullptr,','.message = TrialInputMessage,').replace('.pad = nullptr,','.pad = TrialInputPad,')
 assert info.count('.ui = nullptr,')==1 and info.count('.options = {},')==1
 info=info.replace('.ui = nullptr,','.ui = TrialHudUi,').replace('.options = {},','.options = {{"fps_counter", &TrialShowFps, nullptr}, {"smooth_fog", &TrialSmoothFog, nullptr}, {"distance_fog", &TrialDistanceFog, nullptr}, {"fog_distance_mode", nullptr, &TrialFogDistanceMode}, {"aspect_ratio", nullptr, &TrialAspectRatio}, {"field_of_view", nullptr, &TrialFieldOfView}, {"msaa_samples", nullptr, &TrialMsaaSamples}, {"scenery_lighting", &TrialSceneryLighting, nullptr}, {"character_lighting", &TrialCharacterLighting, nullptr}, {"character_quality", nullptr, &TrialCharacterQuality}, {"ragdoll_amount", nullptr, &TrialRagdollMode}},')
 assert info.count('.init = nullptr,')==1
 info=info.replace('.init = nullptr,','.init = trial_graphics::Initialize,')
 info=info.replace('#include "xbe_graphics_settings.h"','#include "xbe_graphics_settings.h"\n#include "xbe_language.h"')
 info=info.replace('{"ragdoll_amount", nullptr, &TrialRagdollMode}', '{"death_convulsions", &TrialDeathConvulsions, nullptr}, {"gameplay_blur", &TrialGameplayBlur, nullptr}, {"frame_ghosting", &TrialFrameGhosting, nullptr}, {"first_person_body", &TrialFirstPersonBody, nullptr}, {"iron_sights", &TrialIronSights, nullptr}, {"ragdoll_amount", nullptr, &TrialRagdollMode}')
 info=info.replace('{"ragdoll_amount", nullptr, &TrialRagdollMode}',
                   '{"ragdoll_amount", nullptr, &TrialRagdollMode}, {"language", nullptr, &TrialLanguage}, {"world_textures", &TrialWorldTextures, nullptr}, {"hd_ui", &TrialHdUi, nullptr}, {"reticle_scale", nullptr, &TrialReticleScale}, {"reticle_normal_color", nullptr, &TrialReticleColors[0][0]}, {"reticle_enemy_color", nullptr, &TrialReticleColors[0][1]}, {"reticle_friendly_color", nullptr, &TrialReticleColors[0][2]}, {"reticle_spin_color", nullptr, &TrialReticleColors[0][3]}, {"player2_reticle_normal_color", nullptr, &TrialReticleColors[1][0]}, {"player2_reticle_enemy_color", nullptr, &TrialReticleColors[1][1]}, {"player2_reticle_friendly_color", nullptr, &TrialReticleColors[1][2]}, {"player2_reticle_spin_color", nullptr, &TrialReticleColors[1][3]}, {"weapon_fov_scale", nullptr, &TrialWeaponFovScale}, {"player2_field_of_view", nullptr, &TrialPlayer2FieldOfView}, {"player2_weapon_fov_scale", nullptr, &TrialPlayer2WeaponFovScale}, {"fmv_scale", nullptr, &TrialFmvScale}')
 info=info.replace('#include "xbe_graphics_settings.h"','#include "xbe_graphics_settings.h"\n#include "xbe_audio_output.h"\n#include "xbe_health_settings.h"\n#include "xbe_cheats.h"')
 info=info.replace('{"fmv_scale", nullptr, &TrialFmvScale}', '{"fmv_scale", nullptr, &TrialFmvScale}, {"sound_output", nullptr, &TrialSoundOutput}, {"stored_health_packs", &TrialStoredHealthPacks, nullptr}, {"corpse_shield", &TrialCorpseShield, nullptr}')
 info=info.replace('.init = trial_graphics::Initialize,',
                   '.init = []{trial_graphics::Initialize();trial_language::Initialize();trial_audio::Initialize();trial_health::Initialize();trial_cheats::Initialize();},')
 info=info.replace('Game Title','Urban Chaos XboxXBERecomp Integration').replace('L"Game"','L"UrbanChaosXbeTrial"').replace('"game",','"urban_chaos_xbe_trial",').replace('"Game"}}','"UrbanChaosXbeTrial"}}')
 if RELEASE:
  info=info.replace('L"Urban Chaos XboxXBERecomp Integration"','L"Urban Chaos: Riot Response - Burner Edition"')
  info=info.replace('.short_title = L"UrbanChaosXbeTrial"','.short_title = L"Burner Edition"')
 (AREA/'src/common/game_info.cpp').write_text(info)
 from prepare_xbe_frame_costs import prepare as prepare_frame_costs
 prepare_frame_costs(AREA)
 from prepare_xbe_texture_formats import prepare as prepare_texture_formats
 prepare_texture_formats(SDK, AREA)
 from prepare_xbe_draw_reuse import prepare as prepare_draw_reuse
 prepare_draw_reuse(AREA)
 from prepare_xbe_release import prepare as prepare_release
 prepare_release(SDK, AREA)
 from prepare_xbe_state_costs import prepare as prepare_state_costs
 prepare_state_costs(AREA)
 from prepare_xbe_draw_batches import prepare as prepare_draw_batches
 prepare_draw_batches(AREA)
 from prepare_xbe_device_busy import prepare as prepare_device_busy
 prepare_device_busy(SDK, AREA)
 from prepare_xbe_draw_bindings import prepare as prepare_draw_bindings
 prepare_draw_bindings(AREA)
 from prepare_xbe_screen_sampling import prepare as prepare_screen_sampling
 prepare_screen_sampling(AREA)
 from prepare_xbe_hd_ui import prepare as prepare_hd_ui
 prepare_hd_ui(AREA)
 from prepare_xbe_guide_picture import prepare as prepare_guide_picture
 prepare_guide_picture(AREA)
 from prepare_xbe_roll_call import prepare as prepare_roll_call
 prepare_roll_call(AREA)
 from prepare_xbe_world_textures import prepare as prepare_world_textures
 prepare_world_textures(AREA,SDK)
 from prepare_xbe_coop_blur import prepare as prepare_coop_blur
 prepare_coop_blur(AREA)
 # The brightness experiment added a second readback in live Canals captures.
 from prepare_xbe_brightness import restore_generated
 restore_generated(AREA)
 from prepare_xbe_release_assets import prepare as prepare_release_assets
 prepare_release_assets(SDK, AREA)
 from prepare_xbe_online_disk import prepare as prepare_online_disk
 prepare_online_disk(AREA)
 from prepare_xbe_xnet import prepare as prepare_xnet
 prepare_xnet(AREA, SDK)
 from prepare_xbe_online_guest_net import prepare as prepare_online_guest_net
 prepare_online_guest_net(AREA, SDK)
 from prepare_xbe_coop_aim_blur import prepare as prepare_coop_aim_blur
 prepare_coop_aim_blur(AREA)
 from prepare_xbe_coop_aim_blur_render import prepare as prepare_coop_aim_blur_render
 prepare_coop_aim_blur_render(SDK, AREA)
 from prepare_xbe_road_barrier import prepare as prepare_road_barrier
 prepare_road_barrier(AREA)
 from prepare_xbe_coop_hazards import prepare as prepare_coop_hazards
 prepare_coop_hazards(AREA)
 # Add the read-only recorder after production-body fixtures are exported.
 from prepare_xbe_death_spasm import prepare as prepare_death_spasm
 prepare_death_spasm(AREA)
 from prepare_xbe_ragdoll_drag import prepare as prepare_ragdoll_drag
 prepare_ragdoll_drag(AREA)
 from prepare_xbe_corpse_shield_impact import prepare as prepare_corpse_shield_impact
 prepare_corpse_shield_impact(AREA)
 from prepare_xbe_corpse_shield import prepare as prepare_corpse_shield
 prepare_corpse_shield(AREA)
 from prepare_xbe_corpse_shield_native import prepare as prepare_corpse_shield_native
 prepare_corpse_shield_native(AREA)
 from prepare_xbe_corpse_shield_physics import prepare as prepare_corpse_shield_physics
 prepare_corpse_shield_physics(AREA)
 from prepare_xbe_aim_diagnostic import prepare as prepare_aim_diagnostic
 prepare_aim_diagnostic(AREA)
 if os.environ.get('UCRR_XBE_SHADOW_DIAG')=='1':
  assert not RELEASE, 'Shadow captures must not enter a release build'
  from prepare_xbe_shadow_diagnostic import prepare as prepare_shadow_diagnostic
  prepare_shadow_diagnostic(AREA)
 from prepare_xbe_coop_input import prepare_host as prepare_coop_pause_host
 prepare_coop_pause_host(AREA)
 from prepare_xbe_simple_state_costs import prepare as prepare_simple_state_costs
 prepare_simple_state_costs(AREA)
 from prepare_xbe_vertex_constant_costs import prepare as prepare_vertex_constant_costs
 prepare_vertex_constant_costs(AREA)
 from prepare_xbe_lighting_bounds import integrate as prepare_lighting_bounds
 prepare_lighting_bounds(AREA)
 from prepare_xbe_sync_downsample_costs import prepare as prepare_sync_downsample_costs
 prepare_sync_downsample_costs(AREA)
 from prepare_xbe_frame_costs import finalize_target_lookup
 finalize_target_lookup(SDK,AREA)
 from prepare_xbe_draw_bindings import finalize as finalize_draw_bindings
 finalize_draw_bindings(AREA)
 from prepare_xbe_draw_reuse import finalize_shader_lookup
 finalize_shader_lookup(AREA)
 from prepare_xbe_dirty_epoch import prepare as prepare_dirty_epoch
 prepare_dirty_epoch(AREA)
 from prepare_xbe_texture_pages import prepare as prepare_texture_pages
 prepare_texture_pages(AREA)
 from prepare_xbe_pipeline_seed import prepare as prepare_pipeline_seed
 prepare_pipeline_seed(AREA)
 from prepare_xbe_shader_cache import prepare_startup
 prepare_startup(AREA)
 from prepare_xbe_fixed_state import prepare as prepare_fixed_state
 prepare_fixed_state(AREA)
 from prepare_xbe_uv_scan import prepare as prepare_uv_scan
 prepare_uv_scan(AREA)
 from prepare_xbe_adler import prepare as prepare_adler
 prepare_adler(AREA)
 from prepare_xbe_inflate import prepare as prepare_inflate
 prepare_inflate(AREA)
 from prepare_xbe_resource_case import prepare as prepare_case
 prepare_case(AREA)
 from prepare_xbe_loading_progress import prepare as prepare_loading
 prepare_loading(AREA)
 from prepare_xbe_material_chain import prepare as prepare_material_chain
 prepare_material_chain(AREA)
 from prepare_xbe_shadow_constants import prepare as prepare_shadow_constants
 prepare_shadow_constants(AREA)
 from prepare_xbe_front_read import prepare as prepare_front_read
 prepare_front_read(AREA)
 from prepare_xbe_shadow_pool import prepare as prepare_shadow_pool
 prepare_shadow_pool(AREA)
 from prepare_xbe_weapon_wheel import prepare as prepare_weapon_wheel
 prepare_weapon_wheel(AREA)
 from prepare_xbe_weapon_wheel_time import prepare as prepare_weapon_wheel_time
 prepare_weapon_wheel_time(AREA)
 from prepare_xbe_weapon_wheel_blur import prepare as prepare_weapon_wheel_blur
 prepare_weapon_wheel_blur(AREA)
 from prepare_xbe_entity_records import prepare as prepare_entity_records
 prepare_entity_records(AREA)
 from prepare_xbe_entity_parent import prepare as prepare_entity_parent
 prepare_entity_parent(AREA)
 from prepare_xbe_entity_registry import prepare as prepare_entity_registry
 prepare_entity_registry(AREA)
 from prepare_xbe_entity_pool import prepare as prepare_entity_pool
 prepare_entity_pool(AREA)
 from prepare_xbe_entity_capacity import prepare as prepare_entity_capacity
 prepare_entity_capacity(AREA)
 # Fixtures first pin the retail reload/selection bodies. Apply the intentional
 # ammo-cheat changes afterward and execute them in the dedicated cheat fixture.
 from prepare_xbe_cheats import prepare as prepare_cheats
 prepare_cheats(AREA)
 from prepare_xbe_cheat_policy import prepare as prepare_cheat_policy
 prepare_cheat_policy(AREA)
 from prepare_xbe_release import prepare_support_progress
 prepare_support_progress(AREA)
 zlib_dll=Path(os.environ.get('UCRR_ZLIB_DLL','C:/Users/Administrator/.cache/codex-runtimes/codex-primary-runtime/dependencies/native/git/mingw64/bin/zlib1.dll'))
 assert zlib_dll.is_file(),f'Missing zlib dependency: {zlib_dll}'
 (AREA/'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.25)
project(UrbanChaosXbeTrial LANGUAGES C CXX RC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include("'''+SDK.as_posix()+'''/cmake/XbeRecomp.cmake")
set(UC_ZLIB_DLL "'''+zlib_dll.as_posix()+'''")
set(UC_ZLIB_INCLUDE "C:/Users/Administrator/.cache/codex-runtimes/codex-primary-runtime/dependencies/python/Lib/site-packages/lxml/includes/extlibs")
# The pinned runtime uses clang's GNU frontend/llvm-ar; the existing archive
# target expects cl/lib flags. Reuse its C sources with this toolchain instead.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/zlib.def" "LIBRARY zlib1.dll\\nEXPORTS\\n uncompress2\\n zlibVersion\\n")
get_filename_component(trial_compiler_dir "${CMAKE_C_COMPILER}" DIRECTORY)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/zlib-existing.lib"
    COMMAND "${trial_compiler_dir}/llvm-lib.exe" /nologo /machine:x64 "/def:${CMAKE_CURRENT_BINARY_DIR}/zlib.def" "/out:${CMAKE_CURRENT_BINARY_DIR}/zlib-existing.lib"
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/zlib.def" VERBATIM)
add_custom_target(trial_zlib_import DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/zlib-existing.lib")
add_library(uc_native_texture STATIC "'''+(ROOT/'native/texture_asset/texture_asset.c').as_posix()+'''"
    "'''+(ROOT/'native/archive_reader/archive_reader.c').as_posix()+'''" "'''+(ROOT/'native/archive_lookup.c').as_posix()+'''")
add_dependencies(uc_native_texture trial_zlib_import)
target_include_directories(uc_native_texture PRIVATE "${UC_ZLIB_INCLUDE}" PUBLIC "'''+(ROOT/'native/archive_reader').as_posix()+'''")
target_link_libraries(uc_native_texture PUBLIC "${CMAKE_CURRENT_BINARY_DIR}/zlib-existing.lib")
add_library(uc_native_preview STATIC
    "'''+(ROOT/'native/model_asset.c').as_posix()+'''"
    "'''+(ROOT/'native/model_pose.c').as_posix()+'''"
    "'''+(ROOT/'native/model_render.c').as_posix()+'''"
    "'''+(ROOT/'native/material_asset.c').as_posix()+'''"
    "'''+(ROOT/'native/texture_sequence.c').as_posix()+'''"
    "'''+(ROOT/'native/animation_asset.c').as_posix()+'''"
    "'''+(ROOT/'native/animation_sample.c').as_posix()+'''"
    "'''+(ROOT/'native/animation_blend.c').as_posix()+'''"
    "'''+(ROOT/'native/animation_skeleton.c').as_posix()+'''"
    "'''+(ROOT/'native/animation_binding.c').as_posix()+'''")
target_link_libraries(uc_native_preview PUBLIC uc_native_texture)
configure_file("${UC_ZLIB_DLL}" "${CMAKE_CURRENT_BINARY_DIR}/zlib1.dll" COPYONLY)
file(GLOB XBE_HOST_SOURCES CONFIGURE_DEPENDS src/common/*.cpp)
list(FILTER XBE_HOST_SOURCES EXCLUDE REGEX "/test_[^/]*[.]cpp$")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/xdk/dsound.cpp$")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/xdk/xnet.cpp$")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/xnet.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/common/xbe_online_guest_net.cpp")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/audio/xaudio2.cpp$")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/xdk/d3d8.cpp$")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/gpu/d3d12.cpp$")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/gpu/vertex.cpp$")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/gpu/texture.cpp$")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/gpu/shaders.cpp$")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/kernel/(xboxkrnl|files|disc)[.]cpp$")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/files.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/disc.cpp")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/core/input.cpp$")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/input.cpp")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/core/log.cpp$")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/gpu/render_thread.cpp$")
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/runtime/app/(settings|main|game_files)[.]cpp$")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/game_files.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/settings.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/main.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/xbe_graphics_settings.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/xboxkrnl.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/log.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/render_thread.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/control_indexed.c")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/xbe_pc_prompt_art.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/xbe_shader_cache.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/xbe_frontend_fonts.cpp" "'''+(ROOT/'native/font.c').as_posix()+'''")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/xbe_hd_ui.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/vertex.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/texture.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/shaders.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/dsound.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/xbe_dsp_image.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/xaudio2.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/xbe_audio_loop.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/xbe_audio_settings.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/xbe_health_settings.cpp")
list(APPEND XBE_HOST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/d3d8.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/d3d12.cpp")
add_executable(test_controller_device "'''+(ROOT/'scripts/test_xbe_controller_device.cpp').as_posix()+'''" src/compat/input.cpp "'''+(SDK/'runtime/core/log.cpp').as_posix()+'''")
target_include_directories(test_controller_device PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_controller_device PRIVATE SDL3::SDL3)
add_executable(test_device_refs src/compat/test_device_refs.cpp)
add_executable(test_depth_clip src/compat/test_depth_clip.cpp)
add_executable(test_event_callback src/compat/test_event_callback.cpp)
target_include_directories(test_event_callback PRIVATE "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_stream_factory src/compat/test_stream_factory.cpp)
add_executable(test_io_apc src/compat/test_io_apc.cpp)
target_include_directories(test_io_apc PRIVATE "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_heap_probe src/compat/test_heap_probe.cpp)
target_include_directories(test_heap_probe PRIVATE "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_visibility src/compat/test_visibility.cpp)
target_include_directories(test_visibility PRIVATE "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_query_resolves src/compat/test_query_resolves.cpp)
add_executable(test_query_resolves_gpu src/compat/test_query_resolves_gpu.cpp)
target_link_libraries(test_query_resolves_gpu PRIVATE d3d12 dxgi d3dcompiler)
add_executable(test_inline_draws src/compat/test_inline_draws.cpp)
add_executable(test_immediate_pack src/compat/test_immediate_pack.cpp)
target_include_directories(test_inline_draws PRIVATE "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_resource_refs src/compat/test_resource_refs.cpp)
target_include_directories(test_resource_refs PRIVATE "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_shader_state src/compat/test_shader_state.cpp)
target_include_directories(test_shader_state PRIVATE "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_cursor src/compat/test_cursor.cpp)
target_include_directories(test_cursor PRIVATE "'''+ROOT.as_posix()+'''")
target_link_libraries(test_cursor PRIVATE user32 gdi32)
add_executable(test_target60 src/compat/test_target60.cpp)
target_include_directories(test_target60 PRIVATE "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_vblank_wait src/compat/test_vblank_wait.cpp)
add_executable(test_signed_lighting src/compat/test_signed_lighting.cpp)
target_include_directories(test_signed_lighting PRIVATE src/compat "'''+(SDK/'runtime').as_posix()+'''" generated/game)
target_link_libraries(test_signed_lighting PRIVATE d3d12 dxgi d3dcompiler)
add_executable(test_depth_alias src/compat/test_depth_alias.cpp)
target_include_directories(test_depth_alias PRIVATE src/compat src "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_depth_alias PRIVATE d3d12 dxgi d3dcompiler)
add_executable(test_msaa src/compat/test_msaa.cpp)
target_include_directories(test_msaa PRIVATE src/compat src "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_msaa PRIVATE d3d12 dxgi d3dcompiler)
add_executable(test_perf src/compat/test_perf.cpp "'''+(SDK/'runtime/core/log.cpp').as_posix()+'''")
target_include_directories(test_perf PRIVATE "'''+(SDK/'runtime').as_posix()+'''")
target_compile_definitions(test_perf PRIVATE NDEBUG)
add_executable(test_frame_reuse src/compat/test_xbe_frame_reuse.cpp)
add_executable(test_wall_depth src/compat/test_xbe_wall_depth.cpp)
add_executable(test_descriptor_lifetime src/compat/test_xbe_descriptor_lifetime.cpp)
add_executable(test_draw_reuse src/compat/test_draw_reuse.cpp)
add_executable(test_shader_lookup src/compat/test_shader_lookup.cpp)
target_link_libraries(test_shader_lookup PRIVATE d3dcompiler)
add_executable(test_draw_bindings src/compat/test_draw_bindings.cpp)
target_include_directories(test_draw_bindings PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_simple_state_costs src/compat/test_simple_state_costs.cpp)
target_include_directories(test_simple_state_costs PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_vertex_constant_costs src/compat/test_vertex_constant_costs.cpp)
target_include_directories(test_vertex_constant_costs PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_fixed_state src/compat/test_fixed_state.cpp)
target_include_directories(test_fixed_state PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_uv_scan src/compat/test_uv_scan.cpp)
target_include_directories(test_uv_scan PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_adler src/compat/test_adler.cpp)
target_include_directories(test_adler PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_inflate src/compat/test_inflate.cpp)
target_include_directories(test_inflate PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_resource_case src/compat/test_resource_case.cpp)
target_include_directories(test_resource_case PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_loading_progress src/compat/test_loading_progress.cpp)
target_include_directories(test_loading_progress PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_material_chain src/compat/test_material_chain.cpp)
target_include_directories(test_material_chain PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_shadow_pool src/compat/test_shadow_pool.cpp)
target_link_libraries(test_shadow_pool PRIVATE d3d12 dxgi)
add_executable(test_shadow_constants src/compat/test_shadow_constants.cpp)
target_include_directories(test_shadow_constants PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_lighting_bounds src/common/test_lighting_bounds.cpp)
target_include_directories(test_lighting_bounds PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_sync_downsample src/compat/test_xbe_sync_downsample.cpp)
target_link_libraries(test_sync_downsample PRIVATE d3d12 dxgi d3dcompiler)
add_executable(test_screen_sampling src/compat/test_xbe_screen_sampling.cpp src/compat/shaders.cpp)
target_include_directories(test_screen_sampling PRIVATE src src/compat "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_screen_sampling PRIVATE d3d11 d3dcompiler)
add_executable(test_sampler_inputs src/compat/test_sampler_inputs.cpp)
target_include_directories(test_sampler_inputs PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_vertex_costs src/compat/test_vertex_costs.cpp)
target_include_directories(test_vertex_costs PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_palette_init src/compat/test_xbe_palette_init.cpp)
target_include_directories(test_palette_init PRIVATE src)
add_executable(test_texture_constants src/compat/test_xbe_texture_constants.cpp)
add_executable(test_target_lookup src/compat/test_xbe_target_lookup.cpp)
add_executable(test_dirty_epoch src/compat/test_dirty_epoch.cpp)
target_include_directories(test_dirty_epoch PRIVATE src/common)
add_executable(test_texture_formats src/compat/test_xbe_texture_formats.cpp)
target_include_directories(test_texture_formats PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_draw_batches src/compat/test_draw_batches.cpp)
target_link_libraries(test_draw_batches PRIVATE d3d12 dxgi d3dcompiler)
add_executable(test_texture_pages src/compat/test_xbe_texture_pages.cpp)
target_link_libraries(test_texture_pages PRIVATE d3d12 dxgi)
add_executable(test_readback_reuse src/compat/test_xbe_readback_reuse.cpp)
target_link_libraries(test_readback_reuse PRIVATE d3d12 dxgi)
add_executable(test_shader_cache src/compat/test_shader_cache.cpp)
target_include_directories(test_shader_cache PRIVATE src/compat "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_shader_cache PRIVATE bcrypt d3d12 dxgi d3dcompiler)
add_executable(test_effect_settings src/compat/test_effect_settings.cpp)
target_include_directories(test_effect_settings PRIVATE src/common src/compat "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_receiver_inverse src/compat/test_receiver_inverse.cpp)
target_include_directories(test_receiver_inverse PRIVATE src/common src/compat "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_ragdoll_force src/compat/test_ragdoll_force.cpp)
target_include_directories(test_ragdoll_force PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_death_spasm src/compat/test_death_spasm.cpp)
target_include_directories(test_death_spasm PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_ragdoll_drag src/compat/test_ragdoll_drag.cpp)
target_include_directories(test_ragdoll_drag PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_corpse_shield_impact src/compat/test_corpse_shield_impact.cpp)
target_include_directories(test_corpse_shield_impact PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_corpse_shield src/compat/test_corpse_shield.cpp)
target_include_directories(test_corpse_shield PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_corpse_shield_query src/compat/test_corpse_shield_query.cpp)
target_include_directories(test_corpse_shield_query PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_corpse_shield_step src/compat/test_corpse_shield_step.cpp)
target_include_directories(test_corpse_shield_step PRIVATE "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_corpse_shield_native src/compat/test_corpse_shield_native.cpp)
target_include_directories(test_corpse_shield_native PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_ragdoll_recovery src/compat/test_ragdoll_recovery.cpp)
target_include_directories(test_ragdoll_recovery PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_daniels_spawn src/compat/test_daniels_spawn.cpp)
target_include_directories(test_daniels_spawn PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_blink src/compat/test_blink.cpp)
target_include_directories(test_blink PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_ragdoll_settings src/compat/test_ragdoll_settings.cpp)
target_include_directories(test_ragdoll_settings PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_ragdoll_contacts src/compat/test_ragdoll_contacts.cpp)
target_include_directories(test_ragdoll_contacts PRIVATE "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_audio_rolloff src/compat/test_audio_rolloff.cpp)
target_include_directories(test_audio_rolloff PRIVATE "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_audio_cone src/compat/test_audio_cone.cpp)
target_include_directories(test_audio_cone PRIVATE "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_audio_factors src/compat/test_audio_factors.cpp)
target_include_directories(test_audio_factors PRIVATE "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_audio_pitch src/compat/test_audio_pitch.cpp)
target_include_directories(test_audio_pitch PRIVATE "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_stream_status src/compat/test_stream_status.cpp)
add_executable(test_audio_loop src/compat/test_audio_loop.cpp src/compat/xbe_audio_loop.cpp)
add_executable(test_audio_routing src/compat/test_audio_routing.cpp)
add_executable(test_audio_decode_cache src/compat/test_audio_decode_cache.cpp)
add_executable(test_audio_surround src/compat/test_audio_surround.cpp src/compat/xbe_audio_settings.cpp)
target_include_directories(test_audio_surround PRIVATE "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_audio_dsp src/compat/test_audio_dsp.cpp src/compat/xbe_dsp_image.cpp)
target_include_directories(test_audio_dsp PRIVATE "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_audio_filter src/compat/test_audio_filter.cpp)
target_include_directories(test_audio_filter PRIVATE "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_audio_output src/compat/test_audio_output.cpp)
target_include_directories(test_audio_routing PRIVATE "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" generated/game)
target_compile_definitions(test_audio_loop PRIVATE XBE_AUDIO_TRACE_TEST=1)
target_include_directories(test_stream_status PRIVATE "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_recorded_draws "'''+(ROOT/'scripts/test_xbe_recorded_draws.cpp').as_posix()+'''" src/compat/control_indexed.c)
target_include_directories(test_recorded_draws PRIVATE "'''+ROOT.as_posix()+'''" "'''+(ROOT/'native').as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" src/compat)
add_executable(test_voice_mode "'''+(ROOT/'scripts/test_xbe_voice_mode.cpp').as_posix()+'''")
add_executable(test_coroutines src/compat/test_coroutines.cpp)
target_include_directories(test_coroutines PRIVATE "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_pc_keyboard "'''+(ROOT/'scripts/test_xbe_input_bindings.cpp').as_posix()+'''")
target_include_directories(test_pc_keyboard PRIVATE "'''+(ROOT/'scripts').as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_pc_keyboard PRIVATE user32)
add_executable(test_pc_camera "'''+(ROOT/'scripts/test_pc_mouse_camera.c').as_posix()+'''")
add_executable(test_pc_memory "'''+(ROOT/'scripts/test_xbe_input_memory.cpp').as_posix()+'''")
add_executable(test_graphics_menu_context src/common/test_xbe_graphics_menu_context.cpp)
target_include_directories(test_graphics_menu_context PRIVATE src/common)
add_executable(test_device_busy src/compat/test_device_busy.cpp)
add_executable(test_pistol_spin src/compat/test_pistol_spin.cpp)
target_include_directories(test_pistol_spin PRIVATE src/compat "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_firearm_cycle src/compat/test_firearm_cycle.cpp)
target_include_directories(test_firearm_cycle PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_view_layout src/compat/test_view_layout.cpp)
target_include_directories(test_view_layout PRIVATE src/common src/compat "'''+(SDK/'runtime').as_posix()+'''" )
add_executable(test_coop_input src/compat/test_coop_input.cpp)
target_include_directories(test_coop_input PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_controls src/compat/test_coop_controls.cpp)
target_include_directories(test_coop_controls PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_pause_imgui src/compat/test_pause_imgui.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
target_include_directories(test_pause_imgui PRIVATE src/common ${imgui_SOURCE_DIR})
add_executable(test_coop_guest src/compat/test_coop_guest.cpp)
target_include_directories(test_coop_guest PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_resources src/compat/test_coop_resources.cpp)
target_include_directories(test_coop_resources PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
foreach(release_fixture IN ITEMS coop_guest coop_resources aim)
    if(release_fixture STREQUAL "aim")
        add_executable(test_aim_release src/compat/test_aim_release.cpp)
    else()
        add_executable(test_${release_fixture}_release src/compat/test_${release_fixture}.cpp)
    endif()
    target_include_directories(test_${release_fixture}_release PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
    target_compile_definitions(test_${release_fixture}_release PRIVATE UC_BURNER_RELEASE)
endforeach()
add_executable(test_coop_body src/compat/test_coop_body.cpp)
target_include_directories(test_coop_body PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_effects src/compat/test_coop_effects.cpp)
target_include_directories(test_coop_effects PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_hazards src/compat/test_coop_hazards.cpp)
target_include_directories(test_coop_hazards PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_aim_blur src/compat/test_coop_aim_blur.cpp)
target_include_directories(test_coop_aim_blur PRIVATE src/common src/compat "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_aim_blur_render src/compat/test_coop_aim_blur_render.cpp)
target_include_directories(test_coop_aim_blur_render PRIVATE src/common src/compat "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_aim_blur_render_gpu src/compat/test_coop_aim_blur_render_gpu.cpp src/compat/shaders.cpp)
target_include_directories(test_coop_aim_blur_render_gpu PRIVATE src src/common src/compat "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_coop_aim_blur_render_gpu PRIVATE d3d11 d3dcompiler)
add_executable(test_road_barrier src/compat/test_xbe_road_barrier.cpp)
target_include_directories(test_road_barrier PRIVATE src src/compat "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_road_barrier PRIVATE d3d11 d3dcompiler bcrypt windowscodecs ole32)
add_executable(test_coop_cinematics src/compat/test_coop_cinematics.cpp)
target_include_directories(test_coop_cinematics PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_hostage src/compat/test_coop_hostage.cpp)
target_include_directories(test_coop_hostage PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_hostage_time src/compat/test_coop_hostage_time.cpp)
target_include_directories(test_coop_hostage_time PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_spin src/compat/test_coop_spin.cpp)
target_include_directories(test_coop_spin PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_pickups src/compat/test_coop_pickups.cpp)
target_include_directories(test_coop_pickups PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_orders src/compat/test_coop_orders.cpp)
add_executable(test_blood_pools src/compat/test_blood_pools.cpp)
add_executable(test_tv_audio src/common/test_xbe_tv_audio.cpp)
add_executable(test_blood_creation src/compat/test_blood_creation.cpp)
target_include_directories(test_blood_creation PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
target_include_directories(test_blood_pools PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
target_include_directories(test_coop_orders PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_aim_diagnostic src/compat/test_aim_diagnostic.cpp)
target_include_directories(test_aim_diagnostic PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_death src/compat/test_coop_death.cpp)
target_include_directories(test_coop_death PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_downed_camera src/compat/test_coop_downed_camera.cpp)
target_include_directories(test_coop_downed_camera PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_downed_blur src/compat/test_coop_downed_blur.cpp)
target_include_directories(test_coop_downed_blur PRIVATE src/common src/compat "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_shields src/compat/test_coop_shields.cpp)
target_include_directories(test_coop_shields PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_progression src/compat/test_coop_progression.cpp)
target_include_directories(test_coop_progression PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_interactions src/compat/test_coop_interactions.cpp)
target_include_directories(test_coop_interactions PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_rewards src/compat/test_coop_rewards.cpp)
target_include_directories(test_coop_rewards PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_collectibles src/compat/test_coop_collectibles.cpp)
target_include_directories(test_coop_collectibles PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_ko_rewards src/compat/test_coop_ko_rewards.cpp)
target_include_directories(test_coop_ko_rewards PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_turrets src/compat/test_coop_turrets.cpp)
target_include_directories(test_coop_turrets PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_turret_assets src/compat/test_coop_turret_assets.cpp)
target_include_directories(test_coop_turret_assets PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_turret_view src/compat/test_coop_turret_view.cpp)
target_include_directories(test_coop_turret_view PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_health_packs src/compat/test_health_packs.cpp)
target_include_directories(test_health_packs PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_aim_mode src/compat/test_aim_mode.cpp)
target_include_directories(test_aim_mode PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_weapon_wheel src/compat/test_weapon_wheel.cpp)
target_include_directories(test_weapon_wheel PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_weapon_wheel_time src/compat/test_weapon_wheel_time.cpp)
target_include_directories(test_weapon_wheel_time PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_entity_records src/compat/test_entity_records.cpp)
target_include_directories(test_entity_records PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_entity_parent src/compat/test_entity_parent.cpp)
target_include_directories(test_entity_parent PRIVATE src/compat src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_entity_registry src/compat/test_entity_registry.cpp)
target_include_directories(test_entity_registry PRIVATE src/compat src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_entity_pool src/compat/test_entity_pool.cpp)
target_include_directories(test_entity_pool PRIVATE src/compat src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_entity_capacity src/compat/test_entity_capacity.cpp)
target_include_directories(test_entity_capacity PRIVATE src/compat src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_entity_body src/compat/test_entity_body.cpp)
target_include_directories(test_entity_body PRIVATE src/compat src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_weapon_wheel_blur_gpu src/compat/test_weapon_wheel_blur_gpu.cpp)
target_include_directories(test_weapon_wheel_blur_gpu PRIVATE src/compat)
target_link_libraries(test_weapon_wheel_blur_gpu PRIVATE d3d12 dxgi d3dcompiler)
add_executable(test_camera_push src/compat/test_camera_push.cpp)
add_executable(test_movement_inertia src/compat/test_movement_inertia.cpp)
target_include_directories(test_movement_inertia PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_controller_deadzone src/compat/test_controller_deadzone.cpp)
target_include_directories(test_controller_deadzone PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
target_include_directories(test_camera_push PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_coop_menu src/compat/test_coop_menu.cpp)
target_include_directories(test_coop_menu PRIVATE src/common "'''+ROOT.as_posix()+'''")
add_executable(test_health_pulse src/compat/test_health_pulse.cpp)
target_include_directories(test_health_pulse PRIVATE src src/compat "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_health_upgrade_fade src/compat/test_health_upgrade_fade.cpp)
target_include_directories(test_health_upgrade_fade PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_intro_skip src/compat/test_intro_skip.cpp)
add_executable(test_fmv_layout src/compat/test_fmv_layout.cpp)
target_include_directories(test_fmv_layout PRIVATE src/common src/compat "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_menu_key_taps "'''+(ROOT/'scripts/test_xbe_menu_key_taps.cpp').as_posix()+'''")
add_executable(test_conversation_skip src/compat/test_conversation_skip.cpp)
target_include_directories(test_conversation_skip PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''" generated/game)
target_include_directories(test_intro_skip PRIVATE src src/compat "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_pc_prompts src/compat/test_pc_prompts.cpp src/compat/xbe_pc_prompt_art.cpp)
target_include_directories(test_pc_prompts PRIVATE src/compat "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_pc_prompts PRIVATE gdi32 user32)
add_executable(test_hd_ui_renderer src/compat/test_hd_ui_renderer.cpp)
target_include_directories(test_hd_ui_renderer PRIVATE src/compat src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_hd_ui_prompts src/compat/test_hd_ui_prompts.cpp src/compat/xbe_pc_prompt_art.cpp)
target_include_directories(test_hd_ui_prompts PRIVATE src/compat "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_hd_ui_prompts PRIVATE gdi32 user32)
add_executable(test_hd_ui_gpu src/compat/test_hd_ui_gpu.cpp)
target_include_directories(test_hd_ui_gpu PRIVATE src/compat src "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_hd_ui_gpu PRIVATE d3d12 dxgi d3dcompiler)
add_executable(test_guide_picture_gpu src/compat/test_guide_picture_gpu.cpp)
target_link_libraries(test_guide_picture_gpu PRIVATE d3d12 dxgi)
add_executable(test_coop_blur_gpu src/compat/test_coop_blur_gpu.cpp)
target_include_directories(test_coop_blur_gpu PRIVATE src/compat src/common src "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_coop_blur_gpu PRIVATE d3d12 dxgi d3dcompiler)
add_executable(test_hd_ui src/compat/test_hd_ui.cpp src/compat/xbe_hd_ui.cpp "'''+(ROOT/'native/font.c').as_posix()+'''")
target_include_directories(test_hd_ui PRIVATE src/compat "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_hd_ui PRIVATE uc_native_texture windowscodecs ole32 bcrypt)
add_executable(test_world_textures src/compat/test_xbe_world_textures.cpp)
target_include_directories(test_world_textures PRIVATE src/compat)
target_link_libraries(test_world_textures PRIVATE windowscodecs ole32 bcrypt)
add_executable(test_hd_ui_restored src/compat/test_hd_ui_restored.cpp)
target_include_directories(test_hd_ui_restored PRIVATE src/compat)
target_link_libraries(test_hd_ui_restored PRIVATE windowscodecs ole32 bcrypt)
add_executable(test_hd_ui_reconstruct src/compat/test_hd_ui_reconstruct.cpp "'''+(ROOT/'native/font.c').as_posix()+'''")
target_include_directories(test_hd_ui_reconstruct PRIVATE src/compat "'''+ROOT.as_posix()+'''")
target_link_libraries(test_hd_ui_reconstruct PRIVATE uc_native_texture)
add_executable(test_prompt_handoff src/compat/test_prompt_handoff.cpp)
target_include_directories(test_prompt_handoff PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_state_costs src/compat/test_state_costs.cpp)
target_include_directories(test_state_costs PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
target_compile_options(test_state_costs PRIVATE -fno-strict-aliasing)
add_executable(test_language src/compat/test_language.cpp)
add_executable(test_audio_config src/compat/test_audio_config.cpp)
target_include_directories(test_audio_config PRIVATE "'''+ROOT.as_posix()+'''" src/common src/compat src "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_missing_texture src/compat/test_missing_texture.cpp src/compat/shaders.cpp)
target_include_directories(test_missing_texture PRIVATE src src/compat "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_missing_texture PRIVATE d3d11 d3dcompiler)
target_include_directories(test_language PRIVATE "'''+ROOT.as_posix()+'''" src/common src/compat src "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_release src/compat/test_release.cpp src/compat/log.cpp)
target_include_directories(test_release PRIVATE src src/compat "'''+(SDK/'runtime').as_posix()+'''")
target_compile_definitions(test_release PRIVATE UC_BURNER_RELEASE)
add_executable(test_release_assets src/compat/test_release_assets.cpp src/compat/disc.cpp "'''+(SDK/'runtime/kernel/crypto.cpp').as_posix()+'''")
target_include_directories(test_release_assets PRIVATE src/compat "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_disc_files src/compat/test_disc_files.cpp src/compat/disc.cpp)
target_include_directories(test_disc_files PRIVATE src/compat "'''+(SDK/'runtime').as_posix()+'''" generated/game)
add_executable(test_filter src/compat/test_filter.cpp)
target_include_directories(test_filter PRIVATE src "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_frontend src/compat/test_frontend.cpp)
target_include_directories(test_frontend PRIVATE src src/common src/compat generated/game "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_online_menu src/compat/test_online_menu.cpp)
target_include_directories(test_online_menu PRIVATE src/common "'''+(ROOT/'scripts').as_posix()+'''")
add_executable(test_cheats src/compat/test_cheats.cpp)
target_include_directories(test_cheats PRIVATE src src/common src/compat generated/game "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_level_details src/compat/test_level_details.cpp)
target_include_directories(test_level_details PRIVATE src/common "'''+(ROOT/'src').as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_frontend_fonts src/compat/test_frontend_fonts.cpp src/compat/xbe_frontend_fonts.cpp src/compat/xbe_hd_ui.cpp src/compat/xbe_pc_prompt_art.cpp "'''+(ROOT/'native/font.c').as_posix()+'''"
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
target_include_directories(test_frontend_fonts PRIVATE src/compat "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" ${imgui_SOURCE_DIR})
target_link_libraries(test_frontend_fonts PRIVATE uc_native_texture gdi32 windowscodecs ole32 bcrypt)
add_executable(test_weapon_wheel_ui src/compat/test_weapon_wheel_ui.cpp src/common/xbe_weapon_wheel_ui.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
target_include_directories(test_weapon_wheel_ui PRIVATE src/common src/compat "'''+(SDK/'runtime').as_posix()+'''" ${imgui_SOURCE_DIR})
add_executable(test_online_guide "'''+(ROOT/'scripts/test_xbe_online_guide.cpp').as_posix()+'''"
 ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
target_include_directories(test_online_guide PRIVATE "'''+(ROOT/'scripts').as_posix()+'''" ${imgui_SOURCE_DIR})
target_link_libraries(test_online_guide PRIVATE winhttp shell32 user32 windowscodecs ole32 comdlg32 bcrypt)
add_executable(test_online_session "'''+(ROOT/'scripts/test_xbe_online_session.cpp').as_posix()+'''")
add_executable(test_online_des "'''+(ROOT/'scripts/test_xbe_online_des.cpp').as_posix()+'''")
target_link_libraries(test_online_des PRIVATE bcrypt)
add_executable(test_online_des_exports src/compat/test_online_des_exports.cpp)
add_executable(test_online_modexp src/compat/test_online_modexp.cpp)
target_include_directories(test_online_modexp PRIVATE src/common)
add_executable(test_online_console src/compat/test_online_console.cpp)
target_include_directories(test_online_console PRIVATE src/common)
add_executable(test_online_ethernet "'''+(ROOT/'scripts/test_xbe_online_ethernet.cpp').as_posix()+'''")
add_executable(test_online_account_disk "'''+(ROOT/'scripts/test_xbe_online_account_disk.cpp').as_posix()+'''")
target_link_libraries(test_online_account_disk PRIVATE bcrypt)
add_executable(prepare_online_account_image "'''+(ROOT/'scripts/prepare_xbe_account_image.cpp').as_posix()+'''")
target_link_libraries(prepare_online_account_image PRIVATE bcrypt advapi32)
add_executable(test_online_guest_net src/compat/test_online_guest_net.cpp)
add_executable(test_online_peer_route "'''+(ROOT/'scripts/test_xbe_online_peer_route.cpp').as_posix()+'''")
add_executable(test_online_nat "'''+(ROOT/'scripts/test_xbe_online_nat.cpp').as_posix()+'''")
target_link_libraries(test_online_nat PRIVATE bcrypt)
add_executable(test_online_net_diagnostics "'''+(ROOT/'scripts/test_xbe_online_net_diagnostics.cpp').as_posix()+'''")
target_include_directories(test_online_guest_net PRIVATE src/common "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_online_guest_net PRIVATE ws2_32 winhttp bcrypt)
target_include_directories(test_online_des_exports PRIVATE src/common)
target_link_libraries(test_online_des_exports PRIVATE bcrypt)
add_executable(test_xnet_address "'''+(ROOT/'scripts/test_xbe_xnet_address.cpp').as_posix()+'''")
target_include_directories(test_xnet_address PRIVATE src/common)
add_executable(test_xnet_registration src/compat/test_xnet_registration.cpp)
target_include_directories(test_xnet_registration PRIVATE src/common)
add_executable(test_xrevive_popups "'''+(ROOT/'scripts/test_xbe_xrevive_popups.cpp').as_posix()+'''"
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
target_include_directories(test_xrevive_popups PRIVATE "'''+(ROOT/'scripts').as_posix()+'''" ${imgui_SOURCE_DIR})
add_executable(test_menu_style src/compat/test_menu_style.cpp src/compat/xbe_audio_settings.cpp src/compat/xbe_health_settings.cpp src/compat/xbe_frontend_fonts.cpp src/compat/xbe_hd_ui.cpp src/compat/xbe_pc_prompt_art.cpp "'''+(ROOT/'native/font.c').as_posix()+'''"
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
target_include_directories(test_menu_style PRIVATE src/common src/compat "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" ${imgui_SOURCE_DIR})
target_link_libraries(test_menu_style PRIVATE winhttp shell32 comdlg32 uc_native_texture gdi32 user32 windowscodecs ole32 bcrypt)
add_executable(test_coop_preview "'''+(ROOT/'scripts/test_xbe_coop_preview.cpp').as_posix()+'''" src/common/xbe_coop_preview.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
target_include_directories(test_coop_preview PRIVATE src/common ${imgui_SOURCE_DIR})
add_executable(test_coop_preview_assets "'''+(ROOT/'scripts/test_xbe_coop_preview_assets.cpp').as_posix()+'''" src/common/xbe_coop_preview_assets.cpp)
target_include_directories(test_coop_preview_assets PRIVATE src/common src/compat "'''+ROOT.as_posix()+'''")
target_link_libraries(test_coop_preview_assets PRIVATE uc_native_preview)
add_executable(test_coop_preview_render "'''+(ROOT/'scripts/test_xbe_coop_preview_render.cpp').as_posix()+'''" src/common/xbe_coop_preview.cpp src/common/xbe_coop_preview_assets.cpp
    src/compat/xbe_frontend_fonts.cpp src/compat/xbe_hd_ui.cpp src/compat/xbe_pc_prompt_art.cpp "'''+(ROOT/'native/font.c').as_posix()+'''"
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
target_include_directories(test_coop_preview_render PRIVATE src/common src/compat "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''" ${imgui_SOURCE_DIR})
target_link_libraries(test_coop_preview_render PRIVATE uc_native_preview gdi32 windowscodecs ole32 bcrypt)
add_executable(test_graphics_input src/compat/test_graphics_input.cpp)
target_include_directories(test_graphics_input PRIVATE src/common "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_graphics_input PRIVATE user32)
add_executable(test_controls "'''+(ROOT/'scripts/test_xbe_controls.cpp').as_posix()+'''")
target_include_directories(test_controls PRIVATE src/common "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_controls PRIVATE user32)
add_executable(test_graphics_settings src/compat/test_graphics_settings.cpp)
target_include_directories(test_graphics_settings PRIVATE src/compat "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_graphics_settings PRIVATE user32)
add_executable(test_target_resize src/compat/test_target_resize.cpp)
target_include_directories(test_target_resize PRIVATE src/compat "'''+(SDK/'runtime').as_posix()+'''")
add_executable(test_smooth_fog src/compat/test_smooth_fog.cpp "'''+(ROOT/'native/environment_fog.c').as_posix()+'''")
target_include_directories(test_smooth_fog PRIVATE src/compat src "'''+ROOT.as_posix()+'''" "'''+(SDK/'runtime').as_posix()+'''")
target_link_libraries(test_smooth_fog PRIVATE d3d12 dxgi d3dcompiler)
add_xbe_image(UrbanChaosXbeTrial Default.xbe game.toml 128 game)
set_property(TARGET UrbanChaosXbeTrial PROPERTY COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:C,CXX>:-fno-strict-aliasing>")
# Main and splash window classes already load icon resource 1 from this executable.
configure_file("'''+(ROOT/'launcher/burner/burner.ico').as_posix()+'''" "${CMAKE_CURRENT_BINARY_DIR}/burner.ico" COPYONLY)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/game-icon.rc" "1 ICON \\"${CMAKE_CURRENT_BINARY_DIR}/burner.ico\\"\\n")
target_sources(UrbanChaosXbeTrial PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/game-icon.rc")
option(UC_BURNER_RELEASE "Remove development captures and routine logging" OFF)
if(UC_BURNER_RELEASE)
    target_compile_definitions(UrbanChaosXbeTrial PRIVATE UC_BURNER_RELEASE IMGUI_DISABLE_DEBUG_TOOLS)
    target_compile_definitions(test_menu_style PRIVATE IMGUI_DISABLE_DEBUG_TOOLS)
    # Let the linker discard the SDK's unused guest tracing function. Keep
    # crash symbols locally without embedding the developer's directory.
    set_property(SOURCE "${XBE_SDK_DIR}/runtime/cpu/dispatch.cpp" APPEND PROPERTY COMPILE_OPTIONS -ffunction-sections)
    target_link_options(UrbanChaosXbeTrial PRIVATE "LINKER:/OPT:REF" "LINKER:/PDBALTPATH:UrbanChaosXbeTrial.pdb")
endif()
target_compile_definitions(UrbanChaosXbeTrial PRIVATE UC_PRESENT_SURFACE_LAYOUT=2)
target_link_libraries(UrbanChaosXbeTrial PRIVATE winhttp shell32 comdlg32 SDL3::SDL3 bcrypt gdi32 uc_native_texture uc_native_preview windowscodecs ole32)
# Generated GPU headers must precede the pinned SDK in every game translation unit.
target_include_directories(UrbanChaosXbeTrial BEFORE PRIVATE src)
target_include_directories(UrbanChaosXbeTrial PRIVATE "'''+ROOT.as_posix()+'''" src/compat src/common)
''')
 clang=Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin')
 deps=['-DFETCHCONTENT_SOURCE_DIR_'+name.upper()+'='+str(AREA/'out/_deps'/(name+'-src')) for name in ('zydis','tomlplusplus','imgui','sdl3')]
 from setup_xbe_libusb import prepare as prepare_libusb
 deps+=prepare_libusb(AREA)
 run('configure-game-msvc',['cmake','-S',AREA,'-B',AREA/'out-msvc','-G','Ninja','-DUC_BURNER_RELEASE='+('ON' if RELEASE else 'OFF'),'-DCMAKE_C_COMPILER='+str(clang/'clang.exe'),'-DCMAKE_CXX_COMPILER='+str(clang/'clang++.exe'),'-DCMAKE_BUILD_TYPE=RelWithDebInfo','-DCMAKE_C_FLAGS=-march=x86-64-v2','-DCMAKE_CXX_FLAGS=-march=x86-64-v2',*deps])
 config=(AREA/'out-msvc/_deps/sdl3-build/include-config-relwithdebinfo/build_config/SDL_build_config.h').read_text()
 assert '#define HAVE_LIBUSB 1' in config,'Switch 2 USB driver would be silently omitted'
 run('build-game-msvc',['cmake','--build',AREA/'out-msvc','--target','UrbanChaosXbeTrial','test_device_refs','test_pc_keyboard','test_pc_camera','test_pc_memory','test_coroutines','test_voice_mode','test_stream_factory','test_io_apc','test_recorded_draws','test_visibility','test_query_resolves','test_query_resolves_gpu','test_inline_draws','test_resource_refs','test_shader_state','test_cursor','test_target60','test_signed_lighting','test_depth_alias','test_audio_rolloff','test_audio_cone','test_audio_factors','test_audio_pitch','test_stream_status','test_audio_loop','test_audio_routing','test_heap_probe','test_graphics_menu_context','test_graphics_input','test_graphics_settings','test_target_resize','test_smooth_fog','-j','4'])
 run('test-window-icon',[sys.executable,ROOT/'scripts/test_xbe_window_icon.py',AREA/'out-msvc/UrbanChaosXbeTrial.exe',ROOT/'launcher/burner/burner.ico'])
 run('build-interface-fixtures',['cmake','--build',AREA/'out-msvc','--target','test_world_textures','test_pistol_spin','test_firearm_cycle','test_release_assets','test_disc_files','test_language','test_audio_config','test_missing_texture','test_release','test_prompt_handoff','test_state_costs','test_event_callback','test_shader_cache','test_perf','test_controls','test_msaa','test_effect_settings','test_receiver_inverse','test_ragdoll_force','test_ragdoll_settings','test_ragdoll_contacts','test_filter','test_intro_skip','test_conversation_skip','test_health_pulse','test_health_upgrade_fade','test_view_layout','test_coop_input','test_coop_controls','test_pause_imgui','test_coop_guest','test_coop_resources','test_coop_body','test_coop_effects','test_coop_cinematics','test_coop_death','test_coop_downed_blur','test_coop_shields','test_coop_progression','test_coop_interactions','test_coop_rewards','test_coop_collectibles','test_coop_ko_rewards','test_coop_turrets','test_coop_turret_assets','test_coop_turret_view','test_health_packs','test_aim_mode','test_weapon_wheel','test_weapon_wheel_time','test_weapon_wheel_ui','test_weapon_wheel_blur_gpu','test_movement_inertia','test_controller_deadzone','test_coop_menu','test_pc_prompts','test_hd_ui_renderer','test_hd_ui_prompts','test_hd_ui_gpu','test_coop_blur_gpu','test_hd_ui','test_hd_ui_restored','test_hd_ui_reconstruct','test_frontend','test_cheats','test_level_details','test_frontend_fonts','test_menu_style','-j','4'])
 run('build-controller-device',['cmake','--build',AREA/'out-msvc','--target','test_controller_device','-j','4'])
 run('test-controller-device',[AREA/'out-msvc/test_controller_device.exe'])
 run('test-language',[AREA/'out-msvc/test_language.exe'])
 run('test-audio-config',[AREA/'out-msvc/test_audio_config.exe'])
 run('test-missing-texture',[AREA/'out-msvc/test_missing_texture.exe'])
 run('test-release',[AREA/'out-msvc/test_release.exe'])
 run('test-release-assets',[AREA/'out-msvc/test_release_assets.exe',AREA/'assets/Default.xbe',ROOT/'game_files/Default.xbe'])
 run('test-disc-files',[AREA/'out-msvc/test_disc_files.exe'])
 run('test-event-callback',[AREA/'out-msvc/test_event_callback.exe'])
 run('build-frame-reuse',['cmake','--build',AREA/'out-msvc','--target','test_frame_reuse','test_descriptor_lifetime','test_readback_reuse','test_draw_reuse','test_shader_lookup','test_sampler_inputs','test_vertex_costs','test_palette_init','test_texture_constants','test_texture_formats','test_draw_batches','test_texture_pages','test_vblank_wait','-j','4'])
 run('test-frame-reuse',[AREA/'out-msvc/test_frame_reuse.exe'])
 run('build-wall-depth',['cmake','--build',AREA/'out-msvc','--target','test_wall_depth'])
 run('test-wall-depth',[AREA/'out-msvc/test_wall_depth.exe'])
 run('test-descriptor-lifetime',[AREA/'out-msvc/test_descriptor_lifetime.exe'])
 run('test-draw-reuse',[AREA/'out-msvc/test_draw_reuse.exe'])
 run('test-shader-lookup',[AREA/'out-msvc/test_shader_lookup.exe'])
 run('build-draw-bindings',['cmake','--build',AREA/'out-msvc','--target','test_draw_bindings','-j','4'])
 run('test-draw-bindings',[AREA/'out-msvc/test_draw_bindings.exe'])
 run('build-helper-costs',['cmake','--build',AREA/'out-msvc','--target','test_simple_state_costs','test_vertex_constant_costs','test_fixed_state','test_uv_scan','test_adler','test_inflate','test_resource_case','test_loading_progress','test_material_chain','test_shadow_pool','test_shadow_constants','test_lighting_bounds','test_sync_downsample','test_target_lookup','test_dirty_epoch','-j','4'])
 run('test-simple-state-costs',[AREA/'out-msvc/test_simple_state_costs.exe'])
 run('test-vertex-constant-costs',[AREA/'out-msvc/test_vertex_constant_costs.exe'])
 run('test-fixed-state',[AREA/'out-msvc/test_fixed_state.exe'])
 run('test-uv-scan',[AREA/'out-msvc/test_uv_scan.exe'])
 run('test-adler',[AREA/'out-msvc/test_adler.exe'])
 run('test-inflate',[AREA/'out-msvc/test_inflate.exe'])
 run('test-resource-case',[AREA/'out-msvc/test_resource_case.exe'])
 run('test-loading-progress',[AREA/'out-msvc/test_loading_progress.exe'])
 run('test-material-chain',[AREA/'out-msvc/test_material_chain.exe'])
 run('test-shadow-constants',[AREA/'out-msvc/test_shadow_constants.exe'])
 run('test-shadow-pool-warp',[AREA/'out-msvc/test_shadow_pool.exe'])
 run('test-shadow-pool-hardware',[AREA/'out-msvc/test_shadow_pool.exe','--hardware'])
 run('test-lighting-bounds',[AREA/'out-msvc/test_lighting_bounds.exe'])
 run('test-sync-downsample-warp',[AREA/'out-msvc/test_sync_downsample.exe'])
 run('test-sync-downsample-hardware',[AREA/'out-msvc/test_sync_downsample.exe','hardware'])
 run('test-target-lookup',[AREA/'out-msvc/test_target_lookup.exe'])
 run('test-dirty-epoch',[AREA/'out-msvc/test_dirty_epoch.exe'])
 run('build-screen-sampling',['cmake','--build',AREA/'out-msvc','--target','test_screen_sampling','-j','4'])
 run('test-screen-sampling',[AREA/'out-msvc/test_screen_sampling.exe'])
 run('test-file-query-efficiency',[sys.executable,ROOT/'scripts/xbe_file_query_efficiency_checks.py','--run','--area',AREA,'--sdk',SDK])
 run('test-sampler-inputs',[AREA/'out-msvc/test_sampler_inputs.exe'])
 run('test-vertex-costs',[AREA/'out-msvc/test_vertex_costs.exe'])
 run('test-palette-init',[AREA/'out-msvc/test_palette_init.exe'])
 run('test-texture-constants',[AREA/'out-msvc/test_texture_constants.exe'])
 run('test-texture-formats',[AREA/'out-msvc/test_texture_formats.exe'])
 run('test-draw-batches',[AREA/'out-msvc/test_draw_batches.exe'])
 run('test-texture-pages-warp',[AREA/'out-msvc/test_texture_pages.exe','warp'])
 run('test-texture-pages-hardware',[AREA/'out-msvc/test_texture_pages.exe','hardware'])
 run('test-readback-reuse',[AREA/'out-msvc/test_readback_reuse.exe'])
 run('test-readback-reuse-hardware',[AREA/'out-msvc/test_readback_reuse.exe','hardware'])
 run('test-shader-cache',[AREA/'out-msvc/test_shader_cache.exe'])
 run('test-pipeline-seed',[AREA/'out-msvc/test_shader_cache.exe','--pipeline-seed',ROOT/'packaging/shader-seed'])
 run('test-perf-disabled',[AREA/'out-msvc/test_perf.exe','disabled'])
 run('test-perf-enabled',[AREA/'out-msvc/test_perf.exe','enabled'])
 run('build-device-busy',['cmake','--build',AREA/'out-msvc','--target','test_device_busy','-j','4'])
 run('test-device-busy',[AREA/'out-msvc/test_device_busy.exe'])
 run('build-depth-clip',['cmake','--build',AREA/'out-msvc','--target','test_depth_clip','-j','4'])
 run('test-depth-clip',[AREA/'out-msvc/test_depth_clip.exe'])
 run('test-controls',[AREA/'out-msvc/test_controls.exe'])
 run('test-msaa',[AREA/'out-msvc/test_msaa.exe'])
 run('test-msaa-hardware',[AREA/'out-msvc/test_msaa.exe','hardware'])
 run('test-effect-settings',[AREA/'out-msvc/test_effect_settings.exe'])
 run('test-receiver-inverse',[AREA/'out-msvc/test_receiver_inverse.exe'])
 run('test-ragdoll-force',[AREA/'out-msvc/test_ragdoll_force.exe'])
 run('build-death-spasm',['cmake','--build',AREA/'out-msvc','--target','test_death_spasm','-j','4'])
 run('test-death-spasm',[AREA/'out-msvc/test_death_spasm.exe',AREA/'assets/ragdoll-recovery/authored.bin'])
 run('build-ragdoll-drag',['cmake','--build',AREA/'out-msvc','--target','test_ragdoll_drag','-j','4'])
 run('test-ragdoll-drag',[AREA/'out-msvc/test_ragdoll_drag.exe'])
 run('build-corpse-shield-impact',['cmake','--build',AREA/'out-msvc','--target','test_corpse_shield_impact','-j','4'])
 run('test-corpse-shield-impact',[AREA/'out-msvc/test_corpse_shield_impact.exe'])
 run('build-corpse-shield',['cmake','--build',AREA/'out-msvc','--target','test_corpse_shield','-j','4'])
 run('test-corpse-shield',[AREA/'out-msvc/test_corpse_shield.exe'])
 run('build-corpse-shield-query',['cmake','--build',AREA/'out-msvc','--target','test_corpse_shield_query','-j','4'])
 run('test-corpse-shield-query',[AREA/'out-msvc/test_corpse_shield_query.exe'])
 run('build-corpse-shield-step',['cmake','--build',AREA/'out-msvc','--target','test_corpse_shield_step','-j','4'])
 run('test-corpse-shield-step',[AREA/'out-msvc/test_corpse_shield_step.exe'])
 run('build-corpse-shield-native',['cmake','--build',AREA/'out-msvc','--target','test_corpse_shield_native','-j','4'])
 run('test-corpse-shield-native',[AREA/'out-msvc/test_corpse_shield_native.exe'])
 run('build-ragdoll-recovery',['cmake','--build',AREA/'out-msvc','--target','test_ragdoll_recovery','-j','4'])
 run('test-ragdoll-recovery',[AREA/'out-msvc/test_ragdoll_recovery.exe',AREA/'assets/Default.xbe',AREA/'assets/ragdoll-recovery/authored.bin'])
 run('build-daniels-spawn',['cmake','--build',AREA/'out-msvc','--target','test_daniels_spawn','-j','4'])
 run('test-daniels-spawn',[AREA/'out-msvc/test_daniels_spawn.exe'])
 run('build-blink',['cmake','--build',AREA/'out-msvc','--target','test_blink','-j','4'])
 run('test-blink',[AREA/'out-msvc/test_blink.exe'])
 run('test-ragdoll-settings',[AREA/'out-msvc/test_ragdoll_settings.exe'])
 run('test-ragdoll-contacts',[AREA/'out-msvc/test_ragdoll_contacts.exe'])
 run('test-filter',[AREA/'out-msvc/test_filter.exe'])
 run('test-intro-skip',[AREA/'out-msvc/test_intro_skip.exe'])
 run('build-fmv-layout',['cmake','--build',AREA/'out-msvc','--target','test_fmv_layout','-j','4'])
 run('test-fmv-layout',[AREA/'out-msvc/test_fmv_layout.exe'])
 run('test-pistol-spin',[AREA/'out-msvc/test_pistol_spin.exe'])
 run('test-firearm-cycle',[AREA/'out-msvc/test_firearm_cycle.exe'])
 run('build-menu-key-taps',['cmake','--build',AREA/'out-msvc','--target','test_menu_key_taps','-j','4'])
 run('test-menu-key-taps',[AREA/'out-msvc/test_menu_key_taps.exe'])
 run('test-conversation-skip',[AREA/'out-msvc/test_conversation_skip.exe'])
 run('test-health-pulse',[AREA/'out-msvc/test_health_pulse.exe'])
 run('test-health-upgrade-fade',[AREA/'out-msvc/test_health_upgrade_fade.exe'])
 run('test-view-layout',[AREA/'out-msvc/test_view_layout.exe'])
 run('test-coop-input',[AREA/'out-msvc/test_coop_input.exe'])
 run('test-coop-controls',[AREA/'out-msvc/test_coop_controls.exe'])
 run('test-pause-imgui',[AREA/'out-msvc/test_pause_imgui.exe'])
 run('test-coop-guest',[AREA/'out-msvc/test_coop_guest.exe'])
 run('test-coop-resources',[AREA/'out-msvc/test_coop_resources.exe'])
 run('build-quiet-coop-fixtures',['cmake','--build',AREA/'out-msvc','--target','test_coop_guest_release','test_coop_resources_release','test_aim_release','-j','4'])
 run('test-coop-guest-release',[AREA/'out-msvc/test_coop_guest_release.exe'])
 run('test-coop-resources-release',[AREA/'out-msvc/test_coop_resources_release.exe'])
 run('test-aim-release',[AREA/'out-msvc/test_aim_release.exe'])
 run('test-coop-body',[AREA/'out-msvc/test_coop_body.exe'])
 run('test-coop-effects',[AREA/'out-msvc/test_coop_effects.exe'])
 run('build-coop-hazards',['cmake','--build',AREA/'out-msvc','--target','test_coop_hazards','-j','4'])
 run('test-coop-hazards',[AREA/'out-msvc/test_coop_hazards.exe'])
 run('build-coop-aim-blur',['cmake','--build',AREA/'out-msvc','--target','test_coop_aim_blur','test_coop_aim_blur_render','test_coop_aim_blur_render_gpu','-j','4'])
 run('test-coop-aim-blur',[AREA/'out-msvc/test_coop_aim_blur.exe'])
 run('test-coop-aim-blur-render',[AREA/'out-msvc/test_coop_aim_blur_render.exe'])
 run('test-coop-aim-blur-gpu',[AREA/'out-msvc/test_coop_aim_blur_render_gpu.exe'])
 run('test-coop-aim-blur-warp',[AREA/'out-msvc/test_coop_aim_blur_render_gpu.exe','--warp'])
 run('build-road-barrier',['cmake','--build',AREA/'out-msvc','--target','test_road_barrier','-j','4'])
 run('test-road-barrier',[AREA/'out-msvc/test_road_barrier.exe',AREA/'src/compat/road_barrier_fixture.bin'])
 run('test-road-barrier-warp',[AREA/'out-msvc/test_road_barrier.exe',AREA/'src/compat/road_barrier_fixture.bin','--warp'])
 run('test-coop-cinematics',[AREA/'out-msvc/test_coop_cinematics.exe'])
 run('build-coop-hostage',['cmake','--build',AREA/'out-msvc','--target','test_coop_hostage','-j','4'])
 run('test-coop-hostage',[AREA/'out-msvc/test_coop_hostage.exe'])
 run('build-coop-hostage-time',['cmake','--build',AREA/'out-msvc','--target','test_coop_hostage_time','-j','4'])
 run('test-coop-hostage-time',[AREA/'out-msvc/test_coop_hostage_time.exe'])
 run('build-coop-spin',['cmake','--build',AREA/'out-msvc','--target','test_coop_spin','-j','4'])
 run('test-coop-spin',[AREA/'out-msvc/test_coop_spin.exe'])
 run('build-coop-pickups',['cmake','--build',AREA/'out-msvc','--target','test_coop_pickups','-j','4'])
 run('test-coop-pickups',[AREA/'out-msvc/test_coop_pickups.exe'])
 run('build-coop-orders',['cmake','--build',AREA/'out-msvc','--target','test_coop_orders','-j','4'])
 run('test-coop-orders',[AREA/'out-msvc/test_coop_orders.exe'])
 run('build-blood-pools',['cmake','--build',AREA/'out-msvc','--target','test_blood_pools','test_blood_creation','-j','4'])
 run('test-blood-pools',[AREA/'out-msvc/test_blood_pools.exe'])
 run('test-blood-creation',[AREA/'out-msvc/test_blood_creation.exe'])
 from analyze_frontend import parse_archive,unpack_entry
 raw,entries=parse_archive(ROOT/'game_files/6-01.ent')
 bank=unpack_entry(raw,next(e for e in entries if e['name'].lower()==r'banks\setpiece\06-01\endofhostage.amp'))
 assert hashlib.sha256(bank).hexdigest()=='991b3ce40255696a366f5fd9c29805c14a52e366c8f52ff099771d27df4e976a'
 (AREA/'tv-audio-fixture.bin').write_bytes(bank)
 run('build-tv-audio',['cmake','--build',AREA/'out-msvc','--target','test_tv_audio','-j','4'])
 run('test-tv-audio',[AREA/'out-msvc/test_tv_audio.exe',AREA/'tv-audio-fixture.bin'])
 run('build-aim-diagnostic',['cmake','--build',AREA/'out-msvc','--target','test_aim_diagnostic','-j','4'])
 run('test-aim-diagnostic-off',['cmake','-E','env','--unset=BURNER_AIM_LOG',AREA/'out-msvc/test_aim_diagnostic.exe','off'])
 run('test-aim-diagnostic-on',['cmake','-E','env','BURNER_AIM_LOG='+str(AREA/'aim-fixture.log'),AREA/'out-msvc/test_aim_diagnostic.exe',AREA/'aim-fixture.log'])
 run('test-coop-death',[AREA/'out-msvc/test_coop_death.exe'])
 run('test-coop-downed-blur',[AREA/'out-msvc/test_coop_downed_blur.exe'])
 run('build-coop-downed-camera',['cmake','--build',AREA/'out-msvc','--target','test_coop_downed_camera','-j','4'])
 run('test-coop-downed-camera',[AREA/'out-msvc/test_coop_downed_camera.exe'])
 run('test-health-packs',[AREA/'out-msvc/test_health_packs.exe'])
 run('test-aim-mode',[AREA/'out-msvc/test_aim_mode.exe'])
 run('test-weapon-wheel',[AREA/'out-msvc/test_weapon_wheel.exe'])
 run('test-weapon-wheel-time',[AREA/'out-msvc/test_weapon_wheel_time.exe'])
 run('build-entity-records',['cmake','--build',AREA/'out-msvc','--target','test_entity_records','-j','4'])
 run('test-entity-records',[AREA/'out-msvc/test_entity_records.exe'])
 run('build-entity-parent',['cmake','--build',AREA/'out-msvc','--target','test_entity_parent','-j','4'])
 run('test-entity-parent',[AREA/'out-msvc/test_entity_parent.exe'])
 run('build-entity-registry',['cmake','--build',AREA/'out-msvc','--target','test_entity_registry','-j','4'])
 run('test-entity-registry',[AREA/'out-msvc/test_entity_registry.exe'])
 run('build-entity-pool',['cmake','--build',AREA/'out-msvc','--target','test_entity_pool','-j','4'])
 run('test-entity-pool',[AREA/'out-msvc/test_entity_pool.exe'])
 run('build-entity-capacity',['cmake','--build',AREA/'out-msvc','--target','test_entity_capacity','-j','4'])
 run('test-entity-capacity',[AREA/'out-msvc/test_entity_capacity.exe'])
 run('build-entity-body',['cmake','--build',AREA/'out-msvc','--target','test_entity_body','-j','4'])
 run('test-entity-body',[AREA/'out-msvc/test_entity_body.exe'])
 run('test-weapon-wheel-ui',[AREA/'out-msvc/test_weapon_wheel_ui.exe'])
 run('build-online-guide',['cmake','--build',AREA/'out-msvc','--target','test_online_guide','-j','4'])
 run('test-online-guide',[AREA/'out-msvc/test_online_guide.exe'])
 run('build-online-session',['cmake','--build',AREA/'out-msvc','--target','test_online_session','-j','4'])
 run('test-online-session',[AREA/'out-msvc/test_online_session.exe'])
 run('build-online-des',['cmake','--build',AREA/'out-msvc','--target','test_online_des','test_online_des_exports','-j','4'])
 run('test-online-des',[AREA/'out-msvc/test_online_des.exe'])
 run('test-online-des-exports',[AREA/'out-msvc/test_online_des_exports.exe'])
 run('build-online-modexp',['cmake','--build',AREA/'out-msvc','--target','test_online_modexp','-j','4'])
 run('test-online-modexp',[AREA/'out-msvc/test_online_modexp.exe'])
 run('build-online-console',['cmake','--build',AREA/'out-msvc','--target','test_online_console','-j','4'])
 run('test-online-console',[AREA/'out-msvc/test_online_console.exe'])
 run('build-online-ethernet',['cmake','--build',AREA/'out-msvc','--target','test_online_ethernet','test_online_guest_net','test_online_peer_route','test_online_nat','test_online_net_diagnostics','-j','4'])
 run('test-online-nat',[AREA/'out-msvc/test_online_nat.exe'])
 run('test-online-net-diagnostics',[AREA/'out-msvc/test_online_net_diagnostics.exe'])
 run('test-online-peer-route',[AREA/'out-msvc/test_online_peer_route.exe'])
 run('test-online-ethernet',[AREA/'out-msvc/test_online_ethernet.exe'])
 run('test-online-guest-net',[AREA/'out-msvc/test_online_guest_net.exe'])
 run('build-online-account-disk',['cmake','--build',AREA/'out-msvc','--target','test_online_account_disk','prepare_online_account_image','-j','4'])
 run('test-online-account-disk',[AREA/'out-msvc/test_online_account_disk.exe'])
 run('build-xnet',['cmake','--build',AREA/'out-msvc','--target','test_xnet_address','test_xnet_registration','-j','4'])
 run('test-xnet-address',[AREA/'out-msvc/test_xnet_address.exe'])
 run('test-xnet-registration',[AREA/'out-msvc/test_xnet_registration.exe'])
 run('build-xrevive-popups',['cmake','--build',AREA/'out-msvc','--target','test_xrevive_popups','-j','4'])
 run('test-xrevive-popups',[AREA/'out-msvc/test_xrevive_popups.exe'])
 run('test-weapon-wheel-blur-gpu',[AREA/'out-msvc/test_weapon_wheel_blur_gpu.exe'])
 run('test-weapon-wheel-blur-warp',[AREA/'out-msvc/test_weapon_wheel_blur_gpu.exe','--warp'])
 run('test-movement-inertia',[AREA/'out-msvc/test_movement_inertia.exe'])
 run('test-controller-deadzone',[AREA/'out-msvc/test_controller_deadzone.exe'])
 run('build-camera-push',['cmake','--build',AREA/'out-msvc','--target','test_camera_push','-j','4'])
 run('test-camera-push',[AREA/'out-msvc/test_camera_push.exe'])
 run('test-coop-shields',[AREA/'out-msvc/test_coop_shields.exe'])
 run('test-coop-progression',[AREA/'out-msvc/test_coop_progression.exe'])
 run('test-coop-progression-assets',[sys.executable,ROOT/'scripts/test_coop_progression_assets.py'])
 run('test-coop-interactions',[AREA/'out-msvc/test_coop_interactions.exe'])
 run('test-coop-rewards',[AREA/'out-msvc/test_coop_rewards.exe'])
 run('test-coop-collectibles',[AREA/'out-msvc/test_coop_collectibles.exe'])
 run('test-coop-ko-rewards',[AREA/'out-msvc/test_coop_ko_rewards.exe'])
 run('test-coop-turrets',[AREA/'out-msvc/test_coop_turrets.exe'])
 run('test-coop-turret-assets',[AREA/'out-msvc/test_coop_turret_assets.exe'])
 run('test-coop-turret-assets-archive',[sys.executable,ROOT/'scripts/test_coop_turret_assets.py'])
 run('test-coop-turret-view',[AREA/'out-msvc/test_coop_turret_view.exe'])
 run('test-coop-menu',[AREA/'out-msvc/test_coop_menu.exe'])
 run('test-pc-prompts',[AREA/'out-msvc/test_pc_prompts.exe'])
 run('test-world-textures',[AREA/'out-msvc/test_world_textures.exe'])
 run('test-arm-mesh',[sys.executable,ROOT/'scripts/test_xbe_arm_mesh.py',AREA/'out-msvc/test_world_textures.exe',ROOT/'game_files'])
 run('test-hd-ui-renderer',[AREA/'out-msvc/test_hd_ui_renderer.exe'])
 run('test-hd-ui-prompts',[AREA/'out-msvc/test_hd_ui_prompts.exe'])
 run('test-hd-ui-hardware',[AREA/'out-msvc/test_hd_ui_gpu.exe'])
 run('test-hd-ui-warp',[AREA/'out-msvc/test_hd_ui_gpu.exe','--warp'])
 run('build-guide-picture-gpu',['cmake','--build',AREA/'out-msvc','--target','test_guide_picture_gpu','-j','4'])
 run('test-guide-picture-hardware',[AREA/'out-msvc/test_guide_picture_gpu.exe'])
 run('test-guide-picture-warp',[AREA/'out-msvc/test_guide_picture_gpu.exe','--warp'])
 run('test-coop-blur-hardware',[AREA/'out-msvc/test_coop_blur_gpu.exe'])
 run('test-coop-blur-warp',[AREA/'out-msvc/test_coop_blur_gpu.exe','--warp'])
 run('test-hd-ui-missing',[AREA/'out-msvc/test_hd_ui.exe','--missing'])
 run('test-hd-ui-assets',[AREA/'out-msvc/test_hd_ui.exe',AREA/'assets','--require-restored'])
 run('test-hd-ui-restored',[AREA/'out-msvc/test_hd_ui_restored.exe'])
 run('test-hd-ui-reconstruct-synthetic',[AREA/'out-msvc/test_hd_ui_reconstruct.exe','--synthetic'])
 run('test-hd-ui-reconstruct-assets',[AREA/'out-msvc/test_hd_ui_reconstruct.exe',AREA/'assets'])
 run('test-prompt-handoff',[AREA/'out-msvc/test_prompt_handoff.exe'])
 run('test-state-costs',[AREA/'out-msvc/test_state_costs.exe'])
 run('test-frontend',[AREA/'out-msvc/test_frontend.exe'])
 run('build-online-menu',['cmake','--build',AREA/'out-msvc','--target','test_online_menu','-j','4'])
 run('test-online-menu',[AREA/'out-msvc/test_online_menu.exe'])
 run('test-cheats',[AREA/'out-msvc/test_cheats.exe'])
 run('test-level-details',[AREA/'out-msvc/test_level_details.exe'])
 run('test-frontend-fonts',[AREA/'out-msvc/test_frontend_fonts.exe'])
 run('test-hd-ui-font-fallback',[AREA/'out-msvc/test_frontend_fonts.exe','--font-fallback'])
 run('test-menu-style',[AREA/'out-msvc/test_menu_style.exe'])
 run('build-coop-preview-fixtures',['cmake','--build',AREA/'out-msvc','--target','test_coop_preview','test_coop_preview_assets','test_coop_preview_render','-j','4'])
 run('test-coop-preview',[AREA/'out-msvc/test_coop_preview.exe'])
 run('test-coop-preview-assets',[AREA/'out-msvc/test_coop_preview_assets.exe',AREA/'assets'])
 run('test-coop-preview-render',[AREA/'out-msvc/test_coop_preview_render.exe',AREA/'assets',AREA/'coop-character-previews.bmp'])
 run('test-graphics-menu-context',[AREA/'out-msvc/test_graphics_menu_context.exe'])
 run('test-graphics-input',[AREA/'out-msvc/test_graphics_input.exe'])
 run('test-graphics-settings',[AREA/'out-msvc/test_graphics_settings.exe'])
 run('test-target-resize',[AREA/'out-msvc/test_target_resize.exe'])
 run('test-smooth-fog',[AREA/'out-msvc/test_smooth_fog.exe'])
 run('test-smooth-fog-hardware',[AREA/'out-msvc/test_smooth_fog.exe','hardware'])
 run('test-depth-alias',[AREA/'out-msvc/test_depth_alias.exe'])
 run('test-signed-lighting',[AREA/'out-msvc/test_signed_lighting.exe'])
 run('test-signed-lighting-hardware',[AREA/'out-msvc/test_signed_lighting.exe','hardware'])
 run('test-target60',[AREA/'out-msvc/test_target60.exe'])
 run('test-vblank-wait',[AREA/'out-msvc/test_vblank_wait.exe'])
 run('test-cursor',[AREA/'out-msvc/test_cursor.exe'])
 run('test-shader-state',[AREA/'out-msvc/test_shader_state.exe'])
 run('test-audio-pitch',[AREA/'out-msvc/test_audio_pitch.exe'])
 run('test-stream-status',[AREA/'out-msvc/test_stream_status.exe'])
 run('test-audio-loop',[AREA/'out-msvc/test_audio_loop.exe'])
 run('test-audio-routing',[AREA/'out-msvc/test_audio_routing.exe'])
 run('build-audio-decode-cache',['cmake','--build',AREA/'out-msvc','--target','test_audio_decode_cache','-j','4'])
 run('test-audio-decode-cache',[AREA/'out-msvc/test_audio_decode_cache.exe'])
 run('build-audio-surround',['cmake','--build',AREA/'out-msvc','--target','test_audio_surround','test_audio_output','-j','4'])
 run('test-audio-surround',[AREA/'out-msvc/test_audio_surround.exe'])
 run('test-audio-output',[AREA/'out-msvc/test_audio_output.exe'])
 run('build-audio-dsp',['cmake','--build',AREA/'out-msvc','--target','test_audio_dsp','test_audio_filter','-j','4'])
 run('test-audio-dsp',[AREA/'out-msvc/test_audio_dsp.exe',AREA/'assets/audiodata.bin'])
 run('test-audio-filter',[AREA/'out-msvc/test_audio_filter.exe'])
 run('test-audio-cone',[AREA/'out-msvc/test_audio_cone.exe'])
 run('test-audio-factors',[AREA/'out-msvc/test_audio_factors.exe'])
 run('test-resource-refs',[AREA/'out-msvc/test_resource_refs.exe'])
 run('test-heap-probe',[AREA/'out-msvc/test_heap_probe.exe'])
 run('test-heap-probe-disabled',[AREA/'out-msvc/test_heap_probe.exe','disabled'])
 run('test-inline-draws',[AREA/'out-msvc/test_inline_draws.exe'])
 run('build-immediate-pack',['cmake','--build',AREA/'out-msvc','--target','test_immediate_pack'])
 run('test-immediate-pack',[AREA/'out-msvc/test_immediate_pack.exe'])
 run('test-audio-rolloff',[AREA/'out-msvc/test_audio_rolloff.exe'])
 run('test-visibility',[AREA/'out-msvc/test_visibility.exe'])
 run('test-query-resolves',[AREA/'out-msvc/test_query_resolves.exe'])
 run('test-query-resolves-hardware',[AREA/'out-msvc/test_query_resolves_gpu.exe'])
 run('test-query-resolves-warp',[AREA/'out-msvc/test_query_resolves_gpu.exe','--warp'])
 run('test-recorded-draws',[AREA/'out-msvc/test_recorded_draws.exe'])
 run('test-io-apc',[AREA/'out-msvc/test_io_apc.exe'])
 run('test-stream-factory',[AREA/'out-msvc/test_stream_factory.exe'])
 run('test-voice-mode',[AREA/'out-msvc/test_voice_mode.exe'])
 run('test-coroutines',[AREA/'out-msvc/test_coroutines.exe'])
 run('test-device-refs',[AREA/'out-msvc/test_device_refs.exe'])
 run('test-pc-keyboard',[AREA/'out-msvc/test_pc_keyboard.exe'])
 run('test-pc-camera',[AREA/'out-msvc/test_pc_camera.exe'])
 run('test-pc-memory',[AREA/'out-msvc/test_pc_memory.exe'])
 run('test-texture-sdk',[sys.executable,ROOT/'scripts/native_texture_sdk_checks/run.py'])
 report['runtime_compiled']=True
 report['runtime_built']=not BUILD_ONLY
 if BUILD_ONLY:report['live_status']='Compiled only; all test execution and live verification deferred by request'
 report['input_diagnostic']=os.environ.get('UCRR_XBE_INPUT_DIAG')=='1'
 report['release_diagnostics_removed']=RELEASE and not report['input_diagnostic']
 report['runtime_sha256']=hashlib.sha256((AREA/'out-msvc/UrbanChaosXbeTrial.exe').read_bytes()).hexdigest()
finally:save()

