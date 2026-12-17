"""Build the native audio objects and expose a non-mutating integration hook."""
import os
from pathlib import Path
import subprocess,importlib.util,re
from concurrent.futures import ThreadPoolExecutor

HERE=Path(__file__).resolve().parent
PORT=HERE.parents[1]/'port/app/src/main/cpp'
REC=HERE.parents[2]
ROOT=REC.parent
HOST=HERE.parent/'runtime/deps/win32'
BIN = Path(os.environ.get("HR_NDK","android-ndk")) / "toolchains/llvm/prebuilt/windows-x86_64/bin"
VORBIS=HERE.parents[1]/'port/pc/third_party/stb/stb_vorbis.c'
COUNTS={
'fmodex.dll': [9,4,2,3,3,2,6,2,2,5,2,2,3,3,6,2,8,2,3,6,3,2,3,5],
'fmod_event.dll':[4,6,2,1,2,4,2,1,3,3,4,2,2,3,4,4,3,3,2,1,2,2,2,4,2,4,2,4,2,4,2,4,3,5,2,1,2,2]
}
def prepare(source_text:str)->str:
    if '/* FMOD Ex.' not in source_text:return source_text
    a=source_text.index('/* FMOD Ex.')
    b=source_text.index('/* Media Foundation.',a)
    assert source_text[a:b].count('WINAPI_EXPORT')==10
    return source_text[:a]+source_text[b:]
def write(path,s):
    if not path.exists() or path.read_text(encoding='utf-8')!=s:
        path.write_text(s,encoding='utf-8')
def arm64_mp2(source):
    """Adapt only the local ARM64 copy. Check all insertion sites before writing."""
    loop='''                    for (int a = 0; a < 64; a++) {
                        float s = 0;
                        for (int m = 0; m < 32; m++) s += tb.N[a][m] * smp[ch][k][m];
                        vv[a] = s;
                    }'''
    entry='bool decodeMp2('
    table='    const Tables& tb = T();'
    if any(source.count(key)!=1 for key in (entry,table,loop)):
        raise ValueError('Shared MP2 decoder changed. Check the ARM64 synthesis adapter.')
    rows=(HERE/'synthesis.inc').read_text(encoding='utf-8')
    return (source.replace(entry,rows+'\n'+entry)
            .replace(table,table+'\n    static const SynthesisRows rows(tb);')
            .replace(loop,'                    rows.apply(smp[ch][k], vv);'))
def generate():
    # Keep the music decoder's C symbols separate from other users of stb_vorbis.
    symbols=re.findall(r'^extern [^\n(]*?\b(stb_vorbis_\w+)\s*\(',VORBIS.read_text(encoding='utf-8'),re.M)
    assert 'stb_vorbis_open_memory' in symbols and 'stb_vorbis_close' in symbols
    write(HERE/'vorbis_api.inc',''.join(f'#define {name} hr_menu_{name}\n' for name in sorted(set(symbols))))
    lines=(REC/'Win32/imports.tsv').read_text(encoding='utf-8').splitlines()[1:]
    imports=[]
    for dll,counts in COUNTS.items():
        rows=[l.split('\t')for l in lines if '\t'+dll+'\t' in l]
        assert len(rows)==len(counts)
        for (addr,lib,symbol),argc in zip(rows,counts):
            args=','.join(f'ARG({i})'for i in range(argc))
            imports.append(f'WINAPI_EXPORT_AS("{dll}", hr_{addr}, "{symbol}", 0, {argc})'
                +'{const uint32_t a[]={' + args + '};return dispatch(0x'+addr+'u,a);}')
    write(HERE/'imports.inc','\n'.join(imports)+'\n')
    src=(PORT/'audio.cpp').read_text(encoding='utf-8')
    write(HERE/'ima.inc','// From port/app/src/main/cpp/audio.cpp, dimobox\n'+
        src[src.index('static const int IMA_STEP'):src.index('const Pcm* SoundLib::decode')])
    cat=HERE/'catalog.py'
    event=HERE/'events.inc'
    if not event.exists() or event.stat().st_mtime<max(cat.stat().st_mtime,(ROOT/'pc_arch_level2.bin').stat().st_mtime):
        spec=importlib.util.spec_from_file_location('hr_aacat',cat)
        mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
        mod.generate(event)
def build():
    generate()
    out=HERE/'objects';out.mkdir(exist_ok=True)
    mp2=out/'mp2.cpp'
    write(mp2,arm64_mp2((PORT/'mp2.cpp').read_text(encoding='utf-8')))
    flags=['--target=aarch64-linux-android26','-fPIC','-Wno-unknown-attributes',
           '-I'+str(PORT),'-I'+str(HOST/'runtime'),'-I'+str(HOST/'host'),'-I'+str(ROOT/'HRMOD_recomp/host')]
    def compile(source):
        cpp=source.suffix=='.cpp'
        compiler=BIN/('clang++.exe'if cpp else 'clang.exe')
        # Preserve the original decoder's multiply and add rounding.
        opt=['-O3','-ffp-contract=off'] if source==mp2 else ['-O2']
        obj=out/(source.stem+'.o')
        deps=[source,Path(__file__),PORT/'mp2.h']
        if source.name=='engine.cpp':deps+=[p for p in HERE.glob('*.inc') if p.name!='synthesis.inc']+[HERE/'menu_vorbis.hpp',VORBIS,PORT/'fsb_vorbis_setup.h']
        if not cpp:deps+=[HERE/'imports.inc',HOST/'host/host.h']
        if not obj.exists() or max(x.stat().st_mtime_ns for x in deps)>obj.stat().st_mtime_ns:
            subprocess.run([compiler,*flags,*opt,'-std=c++17'if cpp else '-std=gnu11','-c',source,'-o',obj],check=True)
        return obj
    with ThreadPoolExecutor(3) as pool:
        objects=list(pool.map(compile,[HERE/'bridge.c',HERE/'engine.cpp',mp2]))
    return objects,['-laaudio']
if __name__=='__main__':
    print(build())
