"""Build the Android host and SDL entry against the freshly translated ARM64 core."""
import argparse, concurrent.futures, hashlib, importlib.util, json, os, re, subprocess, sys
from pathlib import Path
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
from raw_input import patch_input
from audit_runtime import read_shims
root=here.parents[3]
deps=here/'deps'
host=deps/'win32/host'
runtime=deps/'win32/runtime'
dx=deps/'dxvk/native'
local=here/'src'
sdl=deps/'sdl/include'
old=root/'HRMOD_recomp/android/app/src/main/jniLibs/arm64-v8a'
work=here/'.cache'
out=here/'build'
ap=argparse.ArgumentParser()
ap.add_argument('--core',type=Path,default=here.parent/'core/build')
ap.add_argument('--ndk',type=Path,default=Path(os.environ.get('HR_NDK','android-ndk')))
ap.add_argument('--jobs',type=int,choices=range(1,7),default=3)
ap.add_argument('--compile-only',action='store_true')
ap.add_argument('--without-audio',action='store_true')
ap.add_argument('--verify',action='store_true')
a=ap.parse_args()
tool=a.ndk/'toolchains/llvm/prebuilt/windows-x86_64/bin'
clang=tool/'clang.exe'
cxx=tool/'clang++.exe'
target='--target=aarch64-linux-android26'
names=['libhr_runtime_check.so','libhr_dxvk_check.so']
lib=out/names[0]
bridge=out/names[1]
core=a.core/'libhrredux_lifted.a'
for d in (work,out):d.mkdir(parents=True,exist_ok=True)
def require(cond,why):
    if not cond: raise RuntimeError(why)
def digest(path):
    with open(path,'rb') as f: return hashlib.file_digest(f,'sha256').hexdigest()
def run(*cmd):
    result=subprocess.run(cmd,capture_output=True,encoding='utf8',errors='replace')
    if result.returncode or result.stderr:
        print(result.stderr[:4500],flush=True)
    require(not result.returncode,'Error in '+str(cmd[-1]))
    return result.stdout
def write(name,text):
    file=work/name
    if not file.exists() or file.read_text('utf8')!=text:
        file.write_text(text,'utf8',newline='\n')
    return file
def replace(text,find,new):
    require(text.count(find)==1,'Expected one edit site: '+find)
    return text.replace(find,new)
def plugin():
    path=here.parent/'audio/build.py'
    sys.path.insert(0,str(path.parent))
    spec=importlib.util.spec_from_file_location('hraudio_build',path)
    mod=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod
def index():
    # Build inputs are actual imports from the installed executable.
    info=json.loads((here.parents[1]/'lift/build/imports.json').read_text('utf8'))
    return sorted(set((dll.lower(),str(name)) for dll,name in info.values()))
def compile_sources():
    units=[]
    audio=None if a.without_audio else plugin()
    flags=[target,'-O2','-fPIC','-fno-strict-aliasing','-fwrapv','-ffp-contract=off',
           '-Wno-unknown-attributes','-Werror=return-type','-I',runtime,'-I',host,'-I',local]
    if audio: flags+=['-DHR_AUDIO']
    for name in ('perf','strings','zipmount','kernel32','argv','compat','crt_compat','system','win32_extra',
                 'system_parameters','network','bstr','user32','imm32','input','xinput','com','main'):
        src=host/(name+'.c')
        text=src.read_text('utf8')
        if name=='perf':
            src=write('perf.c',text+"""
void hr_load_io(int start) {
    static uint64_t last[4],prev[4];
    for(int i=0;i<4;i++){
        uint64_t time=atomic_load(&perf_ns[i]),bytes=atomic_load(&perf_bytes[i]);
        if (!start) void_log("[load] %s %.2f ms %.1f MiB",perf_names[i],(time-last[i])/1.e6,(bytes-prev[i])/1048576.);
        last[i]=time;prev[i]=bytes;
    }
}
""")
        if name=='input':
            src=write('input.c',patch_input(text))
        if name in ('kernel32','user32'):
            src=write(name+'.c',f'#include "{src.as_posix()}"\n#include "{name}_extra.inc"\n')
        if name in ('system','win32_extra'):
            if name=='system':
                start=text.index('WINAPI_EXPORT(DBG, SymInitialize,')
                end=text.index('WINAPI_EXPORT(DBG, SymGetModuleInfo64,',start)
                text=text[:start]+'#include "guest_symbols.inc"\nWINAPI_EXPORT(DBG, SymGetLineFromAddr64, 5) { return hr_sym_fail(50); }\n'+text[end:]
            if name=='win32_extra':
                text=replace(text,'WINAPI_EXPORT("d3d11.dll", D3D11CreateDevice, 10) { return 0x80004005u; }','')
            for symbol in (('DeleteObject','SelectObject') if name=='system' else ('CreateCompatibleDC','DeleteDC')):
                line=next(l for l in text.splitlines() if l.startswith('WINAPI_EXPORT(GDI, '+symbol+','))
                text=replace(text,line,'')
            src=write(name+'.c',text)
        if name=='main':
            text=replace(text,'    if (!void_modules_start()) return 68;', '''#ifdef HR_AUDIO
    extern void hr_audio_set_game(const char*);
    if(!selftest) hr_audio_set_game(game);
#endif
    void_log("[arm64] translated functions %u",recomp_dispatch_count);
    if (!void_modules_start()) return 68;''')
            src=write('main.c',text)
        units.append(('host_'+name,src,['-DPORT_ANDROID_APP'] if name=='main' else []))
    for name in ['headless','win32_extra','version','subscriptions','bitmaps','graphics_check','jni_check','startup_check','native_check','media','fastmemory','fastinflate','fastbounds','fastfrustum','fastlookup']:
        src=local/(name+'.c')
        if name=='win32_extra' and audio:
            src=write('hr_win32_extra.c',audio.prepare(src.read_text('utf8')))
        units.append(('hr_'+name,src,[]))
    for name in ['dxgi_bridge','d3d11_bridge']:
        units.append((name,local/(name+'.cpp'),['-I',dx,'-I',dx/'windows','-I',dx/'directx']))
    if audio:
        units.append(('movie_audio',local/'movie_audio.cpp',['-I',here.parents[1]/'port/app/src/main/cpp']))
    units.append(('sdl_entry',local/'dxvk_check.cpp',['-I',sdl]))
    # No mtime-only cache hits after compiler, header or input changes.
    h=hashlib.sha256()
    for path in [a.ndk/'source.properties',Path(__file__)]+sorted(f for f in here.glob('**/*') if f.is_file() and f.suffix in ('.h','.inc','.inl','.hpp')):
        h.update(path.read_bytes())
    common=h.digest()
    def compile_one(item):
        name,src,extra=item
        pp=src.suffix=='.cpp'
        dest=work/(name+'.o')
        args=[cxx if pp else clang,*flags,'-std=c++17' if pp else '-std=gnu11',*extra]
        if not pp: args.append('-Werror=implicit-function-declaration')
        tag=hashlib.sha256(common+repr(args).encode()+src.read_bytes()).hexdigest()
        stamp=dest.with_suffix('.sha256')
        if not dest.exists() or not stamp.exists() or stamp.read_text()!=tag:
            stamp.unlink(missing_ok=True)
            run(*args,'-c',src,'-o',dest)
            stamp.write_text(tag)
            print('NDK',name,flush=True)
        return dest
    with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as pool:
        objs=list(pool.map(compile_one,units))
    entry=objs.pop()
    opts=[]
    if audio:
        sound,opts=audio.build()
        objs.extend(sound)
    return objs,entry,opts
def link(path,inputs):
    run(cxx,target,'-shared','-static-libstdc++','-Wl,--no-undefined,-z,relro,-z,now,-z,noexecstack,-z,max-page-size=16384',
        '-Wl,-soname,'+path.name,'-Wl,--build-id=sha1',*inputs,'-llog','-lz','-lm','-ldl','-o',path)
def verify_elf(path):
    dyn=run(tool/'llvm-readelf.exe','-dhWl',path)
    require('AArch64' in dyn and 'ELF64' in dyn and 'TEXTREL' not in dyn,'Not an ARM64 PIC library')
    aligns=[int(s.split()[-1],0) for s in dyn.splitlines() if s.lstrip().startswith('LOAD ')]
    require(aligns and min(aligns)>=16384,'Unaligned loads')
    require(not re.search(r'GNU_STACK.*RWE',dyn),'Executable stack')
    exports=set(l.split()[-1] for l in run(tool/'llvm-nm.exe','-D','--defined-only',path).splitlines() if len(l.split())>=3)
    needed=re.findall(r'Shared library: \[([^\]]+)\]',dyn)
    return exports,dict(bytes=path.stat().st_size,sha256=digest(path),load_alignment=aligns,needs=needed)
def verify():
    e0,r0=verify_elf(lib)
    e1,r1=verify_elf(bridge)
    for symbol in ['void_host_main','hr_startup_check','hr_arm64_checks','recomp_dispatch_count','Java_com_dimobox_hrrecomp_RuntimeCheckActivity_nativeCheck']:
        require(symbol in e0,'Missing '+symbol)
    for symbol in ['SDL_main',*['Java_com_dimobox_hrrecomp_DxvkCheckActivity_'+m for m in ['scene','input','takeMovie','skipLoadingMovie','setMouseCapture']]]:
        require(symbol in e1,'Missing '+symbol)
    if 'hr_audio_set_game' in e0:
        require('Java_com_dimobox_hrrecomp_ClipSound_render' in e0,'Missing movie decoder')
    require(lib.name in r1['needs'] and 'libSDL2.so' in r1['needs'],'Unlinked SDL bridge')
    registry=read_shims(lib)
    imports=index()
    missing=[dll+'!'+name for dll,name in imports if not registry[dll,name]]
    duplicates=[dll+'!'+name for dll,name in imports if registry[dll,name]>1]
    require(not duplicates,'Ambiguous Win32 registration '+str(duplicates))
    known=[f for f in e0 if re.fullmatch('sub_[0-9A-Fa-f]{8}',f)]
    report=json.loads((a.core/'summary.json').read_text('utf8'))
    require(report['includes_win32_core'] and int(report['functions'])>=32948,'Stale or incomplete core')
    require(report['input_sha256']==digest(root/'hr.Win32.exe'),'Input mismatch')
    require(len(known)>=32948,'Missing translated code symbols')
    require(digest(lib)!=digest(old/lib.name),'Old runtime')
    data=dict(core_sha256=digest(core),original_sha256=report['input_sha256'],functions=int(report['functions']),
              arm64_function_exports=len(known),audio='hr_audio_set_game' in e0,system_vulkan=True,
              renderer='D3D11 with DXVK Native',build_runs_device_test=False,registered=len(imports)-len(missing),total_imports=len(imports),
              unresolved=missing,duplicates=duplicates,libraries={lib.name:r0,bridge.name:r1})
    if a.verify:
        require(json.loads((out/'report.json').read_text('utf8'))==data,'Runtime changed since build')
    else:
        (out/'report.json').write_text(json.dumps(data,indent=2)+'\n','utf8')
    print('ARM64:',data['functions'],'entries,',len(known),'translated exports, audio=',data['audio'],
          'imports=',data['registered'],'/',len(imports),'missing=',len(missing))
if __name__=='__main__':
    if not a.verify:
        objs,entry,opts=compile_sources()
        if a.compile_only: sys.exit(0)
        require(core.is_file(),'Build core first')
        r=work/lib.name
        b=work/bridge.name
        link(r,['-Wl,-Bsymbolic-functions','-Wl,--wrap=sub_0058C370,--wrap=sub_00589A60,--wrap=sub_00563FD0',
                '-Wl,--wrap=sub_00A08260,--wrap=sub_00A0E820,--wrap=sub_00AF31B0',
                *objs,'-Wl,--whole-archive',core,'-Wl,--no-whole-archive',*opts])
        link(b,[entry,'-L',work,'-L',old,'-lhr_runtime_check','-lSDL2'])
        for src in (r,b):
            run(tool/'llvm-strip.exe','--strip-unneeded',src)
            src.replace(out/src.name)
    verify()
