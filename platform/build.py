"""Build Linux guest, Windows host and offline Doo compiler from source."""
import os, sys, subprocess, shutil, concurrent.futures, pathlib
P=pathlib.Path
root=P(__file__).resolve().parents[1]
os.chdir(root)
tools=root.parent/'v03-tools'
out=root/'out'
out.mkdir(exist_ok=True)
gcc=P(os.getenv('MINGW64','C:/msys64/mingw64'))
os.environ['PATH']=str(gcc/'bin')+os.pathsep+os.environ['PATH']
zig=tools/'zig-windows-x86_64-0.13.0/zig.exe'
common=['-std=c++17','-Isdk','-Ivm-runtime','-Iengine','-Idoo-compiler','-Isimulator','-Iplatform','-Iplatform/host','-Iplatform/guest']
guest=[zig,'c++','-target','x86-linux-musl','-mcpu=pentium4','-Os','-static','-s']+common
win=[gcc/'bin/g++.exe','-O2','-static-libstdc++','-static-libgcc','-DNOMINMAX','-DWIN32_LEAN_AND_MEAN','-DSDL_MAIN_HANDLED','-I'+str(gcc/'include/SDL2')]+common
vm=['vm-runtime/'+x+'.cpp' for x in ['vm','stdlib','bytecode']]
def run(args):
    subprocess.run(args,check=True)
def build(name,src,libs=()):
    args=guest if name=='init' else win
    def compile(src):
        obj=out/((('linux-' if name=='init' else 'win-')+src.replace('/','-'))+'.o')
        deps=[P(src),P(__file__)]
        dep=obj.with_suffix('.d')
        if dep.exists():
            for f in dep.read_text().replace('\\\n',' ').split(': ',1)[-1].split():
                if P(f).is_file():deps.append(P(f))
        if not obj.exists() or any(f.stat().st_mtime > obj.stat().st_mtime for f in deps):
            print('Compiling',src,flush=True)
            run(args+['-MMD','-MF',dep,'-c',src,'-o',obj])
        return obj
    with concurrent.futures.ThreadPoolExecutor(4) as workers:
        objs=list(workers.map(compile,src))
    run(args+objs+list(libs)+['-o',out/name])
    print(name,(out/name).stat().st_size,flush=True)
import json
versions=json.loads(P('platform/versions.json').read_text())
header=''.join('#define DOODLE_'+k.upper()+' '+json.dumps(v)+'\n' for k,v in versions.items())
vp=P("platform/doodle_versions.h")
if not vp.exists() or vp.read_text()!=header:vp.write_text(header)
targets=sys.argv[1:] or ['init','host','sdk']
if 'init' in targets:
    build('init',vm+['sdk/physics.cpp','sdk/save.cpp','sdk/texto.cpp','platform/ram/game_ram.cpp','platform/guest/init.cpp','platform/guest/game.cpp','platform/guest/ui.cpp'])
    run([sys.executable,'platform/linux/initramfs.py','out/init','out/doodle.cpio'])
if 'host' in targets:
    import hashlib,urllib.request,zipfile,pathlib
    z=pathlib.Path('out/webview-1.0.2903.40.zip')
    if not z.exists():urllib.request.urlretrieve('https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.2903.40/microsoft.web.webview2.1.0.2903.40.nupkg',z)
    if hashlib.sha256(z.read_bytes()).hexdigest().upper()!='EF128016DD1E51C59178C827ED5B8AA3322C57AFA8675D930F8109505542AD74':raise ValueError('WebView2')
    with zipfile.ZipFile(z) as arc:arc.extractall('out/webview')
    for part in ['Core','WinForms']:__import__('shutil').copy2('out/webview/lib/net462/Microsoft.Web.WebView2.'+part+'.dll','out')
    run(['C:/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe','/nologo','/target:winexe','/platform:x64','/out:out/browser.exe','/r:out/Microsoft.Web.WebView2.Core.dll','/r:out/Microsoft.Web.WebView2.WinForms.dll','/r:System.Windows.Forms.dll','/r:System.Drawing.dll','/r:System.Web.Extensions.dll',r'platform\host\Browser.cs'])
    run(['C:/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe','/nologo','/target:winexe',r'/out:out\portal.exe',r'platform\host\Portal.cs'])
    run(['C:/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe','/nologo',r'/out:out\packages.exe',r'/resource:platform\host\release.pub,release.pub','/r:System.Web.Extensions.dll','/r:System.IO.Compression.dll','/r:System.IO.Compression.FileSystem.dll',r'platform\host\Packages.cs',r'platform\host\Upgrade.cs',r'platform\host\Store.cs',r'platform\host\Cloud.cs',r'platform\host\Live.cs','/r:System.Security.dll'])
    run([gcc/'bin/windres.exe','-Isimulator','simulator/doodle.rc','out/icon.o'])
    build('doodle.exe',vm+['sdk/obj.cpp','sdk/wav.cpp','simulator/linux_audio.cpp','simulator/linux_render3d.cpp','platform/host/qemu_link.cpp','platform/host/disk.cpp','platform/host/gpu.cpp','platform/host/main.cpp'],['out/icon.o','-municode','-lwlanapi','-lbthprops','-lshell32','-lws2_32','-lbcrypt','-lopengl32','-lSDL2_image','-lSDL2_ttf','-lSDL2'])
if 'sdk' in targets:
    run(['C:/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe','/nologo','/nowarn:0649',r'/out:out\gltf.exe','/r:System.Web.Extensions.dll',r'/r:C:\Windows\Microsoft.NET\Framework64\v4.0.30319\WPF\WindowsBase.dll',r'/r:C:\Windows\Microsoft.NET\Framework64\v4.0.30319\WPF\PresentationCore.dll',r'platform\sdk\Gltf.cs'])
    build('doo-tool.exe',vm+['sdk/physics.cpp','doo-compiler/compiler.cpp','tools/doo_tool.cpp'],['-municode','-static'])
