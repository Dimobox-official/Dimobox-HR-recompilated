"""Compile individual AArch64 units with a content-addressed object cache."""
from concurrent.futures import ThreadPoolExecutor, as_completed
import argparse
from hashlib import sha256
import os
from pathlib import Path
import subprocess
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
LIFT = HERE.parents[1] / "lift/build"
LEGACY = ROOT / "HRMOD_recomp"
BIN = Path(os.environ.get("HR_NDK","android-ndk")) / "toolchains/llvm/prebuilt/windows-x86_64/bin"
RUNTIME = HERE.parents[1] / "lift/deps/host/runtime"
FLAGS = ["--target=aarch64-linux-android26","-std=gnu11","-fPIC","-fno-strict-aliasing",
         "-fwrapv","-ffp-contract=off","-Wno-unknown-attributes","-Wno-empty-body",
         "-Werror=implicit-function-declaration"]
CHANGED = {2,4,74,79,81,89,91,202,210,211,212,239,247,264,266,288,291,293}


# Include the geometry and physics code active for the first few seconds.
SCENE_UNITS = frozenset({14,15,82,87,117,118,121,128,130,146,152,153,154,155,175,178,189})
PLAIN_UNITS = SCENE_UNITS | {*range(68,79),*range(92,100),208,210,239,247,237,240,243}
FAST_UNITS = SCENE_UNITS | {0,1,2,3,4,5,6,7,9,10,16,17,19,22,23,25,*range(68,79),*range(92,100),*range(198,264)}
def compile_all(sources, output, includes, compiler, jobs, opt, cache=False):
    output.mkdir(exist_ok=True,parents=True)
    if cache:
        fingerprint = sha256(compiler.read_bytes())
        fingerprint.update(str(FLAGS).encode())
        fingerprint.update((RUNTIME/"recomp_types.h").read_bytes())
        fingerprint.update((LIFT/"generated/recomp_funcs.h").read_bytes())
        fingerprint.update(opt.encode())
        cache_root = HERE / ".cache" / fingerprint.hexdigest()
        cache_root.mkdir(exist_ok=True,parents=True)
    def build(src):
        obj=output/(src.stem+".o")
        fast=src.stem.startswith("unit_") and int(src.stem[5:]) in FAST_UNITS
        args=[compiler,*FLAGS,opt]
        if fast:
            args=[compiler,*FLAGS,"-O2","-DRECOMP_LOCAL_REGS","-DRECOMP_PLAIN_STACK"]
            if int(src.stem[5:]) in PLAIN_UNITS:
                args.append("-DRECOMP_PLAIN_MEMORY")
        if cache:
            identity=src.read_bytes()
            if fast: identity+=repr(args).encode()
            target=cache_root/(src.stem+"-"+sha256(identity).hexdigest()+".o")
            if target.is_file():
                return target
        for folder in includes:
            args.extend(["-I",folder])
        cmd=subprocess.run([*args,"-c",src,"-o",obj],capture_output=True)
        if cmd.returncode:
            raise RuntimeError(cmd.stderr.decode(errors="replace")[:2000])
        if cache:
            obj.replace(target)
            return target
        return obj
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        start=time.monotonic()
        work={pool.submit(build,src):src for src in sources}
        results={}
        for i,job in enumerate(as_completed(work),1):
            results[work[job]]=job.result()
            if i==8 or i%20==0 or i==len(work):
                print(f"{opt} {i}/{len(work)} {time.monotonic()-start:.1f} s", flush=True)
    return [results[s] for s in sources]


def clean_units():
    return [p for p in sorted((LIFT/"generated").glob("unit_*.c")) if int(p.stem[5:]) not in CHANGED]


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--jobs",default=6,type=int,choices=range(1,7))
    args=parser.parse_args()
    compile_all(clean_units(),HERE/".cache/precompile",[RUNTIME],BIN/"clang.exe",args.jobs,"-O1",True)
