"""Verify archive decompression with synthetic and installed game data."""
from pathlib import Path
import argparse, os, shutil, struct, subprocess, tempfile, zlib

here=Path(__file__).resolve().parent
p=argparse.ArgumentParser()
p.add_argument('--cc',default='clang.exe')
p.add_argument('--zlib',type=Path,default=Path('zlib1.dll'))
p.add_argument('--ndk',type=Path,default=Path(os.environ.get('HR_NDK','android-ndk')))
args=p.parse_args()
headers=args.ndk/'toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include'
with tempfile.TemporaryDirectory(dir=here,prefix='inflate_') as folder:
    tmp=Path(folder)
    for path in [headers/'zlib.h',headers/'zconf.h',here.parent/'runtime/src/fastinflate.c',
                 here/'fastinflate_test.c',args.zlib]:
        shutil.copy(path,tmp/path.name)
    (tmp/'host.h').write_text('#include <pthread.h>\n','utf8')
    with (here.parents[3]/'pc_arch_level2.bin').open('rb') as f, (tmp/'cases').open('wb') as out:
        selected={}
        for i in range(struct.unpack('<I',f.read(4))[0]):
            name=f.read(struct.unpack('<I',f.read(4))[0]).decode('latin1')
            size,packed,offset,_=struct.unpack('<IIQQ',f.read(24))
            key=(name.split('.')[-1],size.bit_length())
            if packed and size<4000000 and packed<4000000 and key not in selected:
                selected[key]=(size,packed,offset)
        base=f.tell()
        for size,packed,offset in selected.values():
            f.seek(base+4+offset)
            data=f.read(packed)
            decoded=zlib.decompressobj().decompress(data)
            assert len(decoded)==size
            out.write(struct.pack('<III',packed,size,zlib.crc32(decoded))+data)
    subprocess.run([args.cc,'--target=x86_64-w64-windows-gnu','-std=gnu11','-O2','-static',
                    '-I.','fastinflate_test.c',args.zlib.name,'-lpthread','-o','test.exe'],
                   cwd=tmp,check=True)
    subprocess.run([tmp/'test.exe'],cwd=tmp,timeout=30,check=True)
