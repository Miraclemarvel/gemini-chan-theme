"""Build the x64 GUI executable with Visual Studio 2022 and the Windows SDK."""
import os
import subprocess
import tempfile
import sys
import json
import shutil
from pathlib import Path

root = Path(__file__).resolve().parent
pf = Path(os.environ['ProgramFiles(x86)'])
where = pf / 'Microsoft Visual Studio/Installer/vswhere.exe'
vs = Path(subprocess.check_output([
    where, '-latest', '-products', '*', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
    '-property', 'installationPath', '-utf8'
], encoding='utf8').strip())
def version(path):
    return tuple(map(int, path.name.split('.')))
tools = max((vs/'VC/Tools/MSVC').glob('14.*'), key=version)
sdk = pf/'Windows Kits/10'
inc = max((d for d in (sdk/'Include').glob('10.*') if (d/'cppwinrt/winrt/Windows.Data.Json.h').exists()),key=version)
lib = sdk/'Lib'/inc.name
compiler = tools/'bin/Hostx64/x64/cl.exe'
env = dict(os.environ)
env['INCLUDE'] = os.pathsep.join(map(str, [tools/'include',inc/'ucrt',inc/'shared',inc/'um',inc/'cppwinrt',inc/'winrt']))
env['LIB'] = os.pathsep.join(map(str, [tools/'lib/x64',lib/'ucrt/x64',lib/'um/x64']))
env['PATH'] = str(compiler.parent)+os.pathsep+env['PATH']
test = '--test' in sys.argv
with tempfile.TemporaryDirectory(prefix='geminichan-') as temp:
    src=root/('tests.cpp' if test else 'main.cpp')
    dst=Path(temp)/'tests.exe' if test else root/'GeminiChan.exe'
    subprocess.run([compiler, '/nologo','/std:c++17','/utf-8','/O2','/MT','/EHsc','/W4','/permissive-',
                    '/DUNICODE','/D_UNICODE','/guard:cf',src,'/Fe:'+str(dst),
                    'user32.lib','advapi32.lib','ole32.lib','oleaut32.lib','windowsapp.lib','shell32.lib',
                    '/link','/SUBSYSTEM:'+('CONSOLE' if test else 'WINDOWS'),'/DYNAMICBASE','/NXCOMPAT','/OPT:REF','/OPT:ICF'],
                   cwd=temp,env=env,check=True)
    if test:
        rel=Path('.gemini/config/plugins/gemini-chan-theme')
        dest=Path(temp)/rel
        for filename in ['assets/gallery/manifest.json', *['themes/'+f.name for f in (Path.home()/rel/'themes').glob('0?-*.json')]]:
            (dest/filename).parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(Path.home()/rel/filename,dest/filename)
        for row in json.loads((dest/'assets/gallery/manifest.json').read_text('utf8'))['outfits']:
            if row['id'].isascii() and row['id'].isalnum():
                for mode in ('dark','light'):
                    file=f"assets/gallery/{row['id']}-{mode}.webp"
                    shutil.copyfile(Path.home()/rel/file,dest/file)
                    col=row[mode].get('chatColumn')
                    if col==f"assets/chat-column-{row['id']}-{mode}.svg" and (Path.home()/rel/col).is_file():
                        shutil.copyfile(Path.home()/rel/col,dest/col)
        (dest/'.state').mkdir()
        (dest/'.state/gallery_state.json').write_text('{"last_id":"original","bag":[]}',encoding='utf8')
        (Path(temp)/'Antigravity').mkdir()
        args=[s for s in sys.argv if s in ('--live-quota','--window')]
        result=subprocess.run([dst,*args],cwd=temp,creationflags=subprocess.CREATE_NO_WINDOW,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=110)
        print(result.stdout.decode('utf8','replace').strip())
        if result.returncode:
            print(result.stderr.decode('utf8','replace')[:800])
            result.check_returncode()
        if '--window' in args:
            sys.exit(0)
        if '--preview' in sys.argv:
            shutil.copyfile(Path(temp)/'quota-preview.png',root/'quota-preview.png')
        print('PASS: 100 single-load draws, original WebP, matched decoration, no late rewrite, bounded assets, fixed presets, custom column, startup repair and rollback')
        from xml.etree import ElementTree as ET
        previews=list(Path(temp).glob('preview-*.svg'))
        assert len(previews)==40
        for preview in previews:
            _,mode,previous,next_id=preview.stem.split('-')
            images=ET.parse(preview).findall('.//{http://www.w3.org/2000/svg}image')
            new=ET.parse(dest/'assets'/f'chat-column-{next_id}-{mode}.svg').findall('.//{http://www.w3.org/2000/svg}image')
            assert [el.get('href') for el in images]==[el.get('href') for el in new]
            assert [el.get('class') for el in images]==[el.get('class') for el in new]
            if any(el.get('class')=='chibi-eye-closed' for el in new):
                xml=preview.read_text(encoding='utf8')
                assert 'animation: chibiEyeHalf' in xml and 'animation: chibiEyeClosed' in xml
        print('PASS: 40 pairings, destination art only, maximum',max(p.stat().st_size for p in previews),'bytes')
