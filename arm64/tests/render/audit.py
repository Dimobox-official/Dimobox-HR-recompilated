"""Verify game UI atlas data, D3D11 upload validation and translated rectangle maths on Windows."""
import argparse
from collections import Counter
import csv
import hashlib
import json
from pathlib import Path
import random
import re
import shutil
import struct
import subprocess
import tempfile
import zlib

HERE = Path(__file__).resolve().parent
ARM = HERE.parent.parent
ROOT = ARM.parents[2]
LIFT = ARM.parent / "lift"
CORE = ARM / "core/build"
RUNTIME = ARM / "runtime/src"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def assets(archive, prefixes):
    with (ROOT / archive).open("rb") as f:
        entries = []
        for _ in range(struct.unpack("<I", f.read(4))[0]):
            name = f.read(struct.unpack("<I", f.read(4))[0]).decode("latin1")
            size, packed, offset, _ = struct.unpack("<IIQQ", f.read(24))
            if name.startswith(prefixes):
                entries.append((name, size, packed, offset))
        base = f.tell()
        for name, size, packed, offset in entries:
            f.seek(base + offset + 4)
            raw = f.read(packed or size)
            if packed:
                raw = zlib.decompressobj().decompress(raw)
            require(len(raw) == size, name)
            yield name, raw


def bmf(raw):
    require(raw[:4] == b"BMF\x03", "unexpected BMFont header")
    sections, i = {}, 4
    while i < len(raw):
        key, size = struct.unpack_from("<BI", raw, i)
        i += 5
        sections[key] = raw[i:i+size]
        i += size
    require(i == len(raw), "bad BMFont block length")
    return sections


def nonblank(data, width, x0, y0, w, h):
    # BC3 stores the eight alpha values' palette separately from RGB.
    for y in range(y0, y0+h):
        row = 128 + (y//4) * ((width+3)//4) * 16
        for x in range(x0, x0+w):
            p = row + (x//4)*16
            a, b = data[p:p+2]
            i = (int.from_bytes(data[p+2:p+8], "little") >> (3*((y%4)*4+x%4))) & 7
            if i < 2:
                alpha = (a,b)[i]
            elif a <= b and i >= 6:
                alpha = 255*(i-6)
            else:
                steps = 7 if a > b else 5
                alpha = ((steps+1-i)*a + (i-1)*b)//steps
            if alpha:
                return True
    return False


def check_assets():
    prefix = "data/fonts_unicode/"
    fonts, textures, uploads, stats = {}, {}, [], Counter()
    for name, raw in assets("pc_arch_level2.bin", (prefix, "data/textures/animatix/output/")):
        if name.endswith(".fnt"):
            fonts[Path(name).stem] = bmf(raw)
        elif name.endswith(".dds"):
            require(raw[:4] == b"DDS ", name)
            h,w = struct.unpack_from("<II", raw, 12)
            mips = max(1,struct.unpack_from("<I", raw, 28)[0])
            if raw[84:88] == b"DXT5":
                fmt = 77
            else:
                require(struct.unpack_from("<7I",raw,80) == (2,0,8,0,0,0,255),name)
                fmt = 65
            if name.startswith(prefix):
                require(fmt == 77, name)
                textures[Path(name).stem] = (w,h,raw)
            stats["font_DXT5" if name.startswith(prefix) else ("ui_DXT5" if fmt==77 else "ui_A8")] += 1
            uploads.append(f"{w} {h} {mips} {fmt} {len(raw)-128}\n")
    require(len(fonts) == 101 and len(textures) == 218, "unexpected font set")
    configs = {Path(n).stem:raw.decode("ascii") for n,raw in assets(
        "pc_arch_scripts.bin", ("data/localisation_unicode/config_en.cfg","data/localisation_unicode/config_ru.cfg"))}
    for key, blocks in fonts.items():
        w,h,count = struct.unpack_from("<HHH",blocks[2],4)
        names = [Path(s.decode("ascii")).stem for s in blocks[3].split(b"\0") if s]
        require(len(names)==count and all(textures[name][:2]==(w,h) for name in names),key)
        alphabet = set()
        for code,x,y,gw,gh,_,_,_,page,_ in struct.iter_unpack("<I4H3hBB",blocks[4]):
            require(page<count and x+gw<=w and y+gh<=h, (key,code,x,y,gw,gh,page))
            alphabet.add(code)
            stats["glyph_rectangles"] += 1
        blocks["alphabet"] = alphabet
        blocks["pages"] = names
    for lang in ("en","ru"):
        config = dict(re.findall(r'(\w+)\s+"([^"]+)"', configs["config_"+lang]))
        required = set(range(65,91)) | set(range(97,123)) | set(range(48,58))
        if lang == "ru":
            required |= set(range(0x410,0x450)) | {0x401,0x451}
        for size in range(int(config["ui_font_size_min"]), int(config["ui_font_size_max"])+1):
            key = f'{config["ui_font"]}_{size}'
            blocks = fonts[key]
            require(required <= blocks["alphabet"], (key,required-blocks["alphabet"]))
            for code,x,y,gw,gh,_,_,_,page,_ in struct.iter_unpack("<I4H3hBB",blocks[4]):
                if code in required:
                    width,_,dds = textures[blocks["pages"][page]]
                    require(nonblank(dds,width,x,y,gw,gh),(key,code))
                    stats[lang+"_nonblank_letters_and_digits"] += 1
    return stats, "".join(uploads).encode("ascii")


def pe_constants():
    binary = (ROOT / "hr.Win32.exe").read_bytes()
    pe, = struct.unpack_from("<I",binary,0x3c)
    count, = struct.unpack_from("<H",binary,pe+6)
    size, = struct.unpack_from("<H",binary,pe+20)
    base, = struct.unpack_from("<I",binary,pe+52)
    def read(va,n):
        for i in range(count):
            rva,length,offset = struct.unpack_from("<III",binary,pe+24+size+i*40+12)
            pos = va-base-rva
            if 0<=pos<=length-n:
                return binary[offset+pos:offset+pos+n]
        raise ValueError(hex(va))
    require(read(0xbb0cd8,2)==b"1\0" and read(0xbb0cdc,29)==b"r_animatix_text_partial_clear", "different CVar")
    data = read(0xbe2d08,4)+read(0xbe3220,16)
    require(struct.unpack("<fdd",data)==(1.5,0.0,4294967296.0), "different arithmetic constants")
    return data


def check_rects(work):
    with (CORE/"functions.tsv").open(encoding="utf-8") as f:
        index = {x["address"]:x for x in csv.DictReader(f, delimiter="\t")}
    def snippet(va, start, end):
        row = index[va]
        path = (CORE / row["source"]).resolve()
        require(row["traps"]=="0" and path.parent==LIFT/"build/generated", va)
        unit = json.loads((LIFT/"build/units"/(path.stem+".json")).read_text())
        require(hashlib.sha256(path.read_bytes()).hexdigest()==unit["sha256"], va)
        body = path.read_text().split(f"void sub_{va}(void) {{",1)[1].split("\n}",1)[0]
        return body[body.index(start):body.index(end,body.index(start))]
    for file,va,start,end in [
        ("rectangle.inc","008AAF20","L_008AB0FE:", "RECOMP_CALL(sub_00A0E6C0)"),
        ("whole.inc","008AAF20","L_008AB272:", "RECOMP_CALL(sub_00A0E6C0)"),
        ("viewport.inc","00A0E6C0","L_00A0E6FF:", "RECOMP_ICALL(")]:
        (work/file).write_text(snippet(va,start,end))
    guard = '#error "This header is the ARM64 runtime model; x86 builds use native/recomp_types.h"'
    header = (LIFT/"deps/host/runtime/recomp_types.h").read_text()
    require(header.count(guard)==1,"review header for Windows")
    (work/"recomp_types.h").write_text(header.replace(guard,"/* isolated PC test */"))
    rng = random.Random(2315)
    cases = []
    for w,h in [(256,256),(512,256),(1024,1024),(854,480),(960,540),(1280,720),(1600,900),(1920,1080)]:
        for partial in (0,1):
            for uv in [(0,0,1,1),(1,1,0,0),(.25,.125,.75,.875),(-1,-1,-.01,-.01),
                       (.5,.5,.5,.5),(1,1,1.1,1.1),*([rng.uniform(-.5,1.5) for _ in range(4)] for _ in range(250))]:
                cases.append(f"{w} {h} {partial} "+" ".join(map(str,uv))+"\n")
    return len(cases), pe_constants()+"".join(cases).encode("ascii")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc",type=Path, default=Path("clang.exe"))
    args = parser.parse_args()
    stats, uploads = check_assets()
    with tempfile.TemporaryDirectory(dir=HERE) as folder:
        work = Path(folder)
        n, tests = check_rects(work)
        shutil.copyfile(RUNTIME/"texture_data.inl",work/"texture_data.inl")
        for filename,compiler,lang,data,total in [
            ("uploads.cpp",args.cc.with_name("clang++.exe"),"c++17",uploads,len(uploads.splitlines())),
            ("rects.c",args.cc,"gnu11",tests,n)]:
            shutil.copyfile(HERE/filename,work/filename)
            program = work/(filename+".exe")
            subprocess.run([compiler.resolve(),"--target=x86_64-w64-windows-gnu","-O1","-std="+lang,"-static",
                "-fno-strict-aliasing","-fwrapv","-ffp-contract=off","-Wno-unknown-attributes",filename,"-o",program],
                cwd=work,check=True)
            count = int(subprocess.check_output([program],input=data,cwd=work,timeout=10))
            require(count==total,(filename,total,count))
            stats["uploads_and_short_reads" if filename=="uploads.cpp" else "clear_and_viewport_cases"] = count
    report = {"host":"Windows x86_64","vulkan_run":False,"counts":dict(stats)}
    (HERE/"report.json").write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report))


if __name__=="__main__":
    main()
