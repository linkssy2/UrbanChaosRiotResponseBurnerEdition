"""Stage/run actual direct-ISO runtime fixtures without compiling the game.

Use scripts/run_animation_resume.ps1 -Script scripts/xbe_direct_iso_checks.py
for the native checks. No game process, graphics device, or user save is used.
"""
from pathlib import Path
import argparse
import datetime
import json
import os
import shutil
import subprocess
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
import prepare_xbe_release_assets as patch

ROOT=Path(__file__).resolve().parents[1]
SDK=ROOT/'build/upstream-review-xboxxbe-20261014'
AREA=ROOT/'build/xbe-full-integration-20261014'


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run',action='store_true')
    args=parser.parse_args()
    args.run=args.run or os.environ.get('UCRR_SERVICES_HEAVY_MUTEX')=='owned'
    if args.run and os.environ.get('UCRR_SERVICES_HEAVY_MUTEX')!='owned':
        raise RuntimeError('Use scripts/run_animation_resume.ps1; no compilation while the game is running')
    stamp=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%d-%H%M%S-%f')
    out=ROOT/'build/xbe-direct-iso-checks'/stamp
    compat=out/'src/compat';common=out/'src/common'
    compat.mkdir(parents=True);common.mkdir(parents=True)
    source=(AREA/'src/compat/files.cpp').read_text()
    (compat/'files.cpp').write_text(source)
    for name in ('xbe_language.h','xbe_custom_language.h','xbe_spanish.h'):
        shutil.copyfile(ROOT/'scripts'/name,common/name)
    patch.prepare(SDK,out)
    fixed=(compat/'files.cpp').read_text()
    assert patch.patch_files(fixed)==fixed
    assert fixed.count('f->read_only = t.read_only;')==3
    assert fixed.index('trial_language::Override')<fixed.index('if(IsPreparedArchive(parts))')
    result={'source_checks':True,'compiled_and_executed':False,'steps':[],
            'limitations':['No live gameplay or Proton execution is established by these Windows file-service fixtures.']}
    try:
        if args.run:
            vc=Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/MSVC/14.44.35207')
            compiler=Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin/clang-cl.exe')
            kit=Path('C:/Program Files (x86)/Windows Kits/10');version='10.0.26100.0'
            env={k.upper():v for k,v in os.environ.items() if not k.upper().startswith('UCRR_')}
            env['INCLUDE']=';'.join(map(str,[vc/'include']+[kit/'Include'/version/p for p in ('ucrt','shared','um','winrt')]))
            env['LIB']=';'.join(map(str,[vc/'lib/x64',kit/'Lib'/version/'um/x64',kit/'Lib'/version/'ucrt/x64']))
            env['PATH']=str(vc/'bin/Hostx64/x64')+os.pathsep+env.get('PATH','')
            def run(name,cmd):
                proc=subprocess.run(list(map(str,cmd)),cwd=out,env=env,capture_output=True,text=True,timeout=60)
                (out/(name+'.log')).write_text(proc.stdout+proc.stderr,encoding='utf-8')
                result['steps'].append({'name':name,'exit':proc.returncode})
                if proc.returncode:raise RuntimeError((proc.stdout+proc.stderr)[-6000:])
                if not name.startswith('compile'):print(proc.stdout.strip())
            for name in ('release_assets','disc_files'):
                exe=out/(name+'.exe')
                cmd=[compiler,'/nologo','/std:c++20','/EHsc','/MD','/O1','/D_CRT_SECURE_NO_WARNINGS',
                     '/DNOMINMAX',f'/I{SDK/"runtime"}',f'/I{AREA/"generated/game"}',
                     compat/('test_'+name+'.cpp'),compat/'disc.cpp']
                if name=='release_assets':cmd.extend([SDK/'runtime/kernel/crypto.cpp'])
                cmd.append(f'/Fe{exe}');run('compile-'+name,cmd)
                run(name,[exe,*([AREA/'assets/Default.xbe',ROOT/'game_files/Default.xbe'] if name=='release_assets' else [])])
            result['compiled_and_executed']=True
    finally:
        (out/'results.json').write_text(json.dumps(result,indent=2)+'\n')
        print(out/'results.json')


if __name__=='__main__':main()
