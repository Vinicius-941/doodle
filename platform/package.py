import tempfile,json
import subprocess as sp, pathlib,sys,os,re,shutil,zipfile
P=pathlib.Path
root=P(__file__).resolve().parents[1]
os.chdir(root)
tools=root.parent/'v03-tools'
versions=json.loads(P('platform/versions.json').read_text())
version=versions['console'].removesuffix('.0')
dist=root.parents[1]/('outputs/Doodle-'+version)
dist.mkdir(exist_ok=True,parents=True)
stage=tempfile.TemporaryDirectory(dir='out')
u=P(stage.name)/'U'
d=P(stage.name)/'D'
for p in ('updates','shop','transfer','os','firmware','catalog','games','licenses'): (u/p).mkdir(parents=True,exist_ok=True)
def cp(src,dest):
    if P(src).is_dir():shutil.copytree(src,dest,dirs_exist_ok=True)
    else:shutil.copy2(src,dest)
cp(tools/'qemu',u/'qemu')
cp(tools/'linux/vmlinuz-doodle',u/'os/vmlinuz')
cp(tools/'linux/GPL-2.0.txt',u/'licenses')
for f in ('linux','qemu'):
    cp('platform/'+f+('/README.md' if f=='linux' else '/ORIGEM.md'),u/'licenses'/(f+'.md'))
cp('out/doodle.cpio',u/'os')
cp('platform/versions.json',u)
cp('out/doodle.exe',u)
cp('out/packages.exe',u)
for item in ('browser.exe','Microsoft.Web.WebView2.Core.dll','Microsoft.Web.WebView2.WinForms.dll','webview/runtimes/win-x64/native/WebView2Loader.dll'):cp('out/'+item,u)
for item in ['LICENSE.txt','NOTICE.txt']:cp('out/webview/'+item,u/'licenses'/('WebView2-'+item))
cp('platform/host/font',u/'font')
cp('firmware/icons',u/'firmware/icons')
cp('firmware/doodle.png',u/'firmware')
mingw=P('C:/msys64/mingw64')
seen=set()
def deps(path):
    data=sp.check_output([mingw/'bin/objdump.exe','-p',path])
    for dep in re.findall(rb'DLL Name: ([^\r\n]+)',data):
        lib=mingw/'bin'/dep.decode().strip()
        if not lib.exists() or lib in seen:continue
        seen.add(lib);cp(lib,u);deps(lib)
deps(u/'doodle.exe')
for lic in (mingw/'share/licenses').iterdir():
    if any(lic.name.lower().replace('lib','') in f.name.lower() for f in seen):cp(lic,u/'licenses'/lic.name)
for src in P('games').iterdir():
    if not (src/'main.doo').exists():continue
    dst=u/'catalog'/src.name
    dst.mkdir(exist_ok=True)
    for f in src.iterdir():
        if f.suffix not in ['.md','.doo','.sav']:cp(f,dst/f.name)
    if not re.search(r'(?m)^versao:',(dst/'info.txt').read_text('utf8')):raise ValueError(src.name+' precisa de versao em info.txt')
    sp.run(['out/doo-tool.exe','--build',src,dst/'jogo.doobc','.'],check=True)
    sp.run(['powershell','-NoProfile','-ExecutionPolicy','Bypass','-File','platform/host/manifest.ps1','-Directory',dst],check=True)
    if src.name!='doo-craft':cp(dst,u/'games'/src.name)
if '--stage' in sys.argv:sys.exit()
cp('platform/LEIA-ME.md',u)
cp('out/portal.exe',u)
cp('platform/portal',u/'portal')
cp('firmware/doodle.png',u/'portal/passaro.png')
for game in (u/'catalog').iterdir():
    if game.is_dir():sp.run(['out/packages.exe','pack',game,game.name,u/'portal'/(game.name+'.dgame')],check=True)
sp.run(['out/packages.exe','shelf',u/'portal'],check=True)
(u/'shop/url.txt').write_text('https://omniconvert.tech/',encoding='ascii')
cp('platform/Loja.md',u/'shop')
(u/'transfer'/'LEIA-ME.txt').write_text('ID.dsave - L2 / R2 em Progresso. Veja LEIA-ME.md.',encoding='utf8')
(u/'updates'/'LEIA-ME.txt').write_text('Doodle.zip + Doodle.manifest\nConsulte LEIA-ME.md antes de instalar.',encoding='utf8')
cp(u,d)
cp('platform/sdk',d/'sdk')
for file in P('platform/web08').iterdir():
    if file.name!="Sign-Release.ps1" and file.is_file() and file.suffix in ('.js','.sql','.md','.json','.ps1') and not file.name.startswith('.'):
        (d/'web08').mkdir(exist_ok=True)
        cp(file,d/'web08')
cp('platform/sdk/doo.cmd',d)
cp('sdk/prefabs',d/'sdk/prefabs')
cp('out/doo-tool.exe',d/'sdk')
cp('out/gltf.exe',d/'sdk')
cp('platform/host/manifest.ps1',d/'sdk')
server=u.parent/'Server'
server.mkdir()
for file in ('google-cloud.sh','google.yaml','edge.mjs','wrangler.toml','Dockerfile','compose.yaml','manage.sh','.dockerignore','LEIA-ME.md'):
    cp(P('platform/web08/oracle')/file,server/file)
cp(d/'web08',server/'web08')
cp('platform/portal',server/'portal')
(server/'seed').mkdir()
for file in (u/'portal').iterdir():
    if file.suffix in ('.json','.dgame','.png'):cp(file,server/'seed'/file.name)
for folder in (u,d,server):
    name='Doodle-'+version+'-'+folder.name
    with zipfile.ZipFile(dist/(name+('-Linux.zip' if folder==server else '-Windows.zip')),'w',zipfile.ZIP_DEFLATED,compresslevel=2) as z:
        for f in folder.rglob('*'):
            if f.is_file() and f.suffix not in ['.log','.sav','.cfg','.bak']:z.write(f,name+'/'+f.relative_to(folder).as_posix())
    import hashlib
    archive=dist/(name+('-Linux.zip' if folder==server else '-Windows.zip'))
    archive.with_suffix('.sha256').write_text(hashlib.sha256(archive.read_bytes()).hexdigest(),encoding='ascii')
    print(name,flush=True)
