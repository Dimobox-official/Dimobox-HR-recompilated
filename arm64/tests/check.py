"""Build and run the four actual generated C bodies with the native-check test cases on Windows."""
from argparse import ArgumentParser
from collections import Counter
import csv
from hashlib import sha256
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

HERE=Path(__file__).resolve().parent
ARM=HERE.parent
CORE=ARM/"core/build"
LIFT=ARM.parent/"lift"
SOURCE=ARM/"runtime/src/native_check.c"
HEADER=LIFT/"deps/host/runtime/recomp_types.h"
EXPECTED={"005B39F0":66,"005E2C30":66,"005B6680":8,"005B68A0":8}


def require(ok,why):
    if not ok:
        raise ValueError(why)


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument("--cc",type=Path,required=True)
    args=parser.parse_args()
    compiler=args.cc.resolve()
    summary=json.loads((CORE/"summary.json").read_text())
    with (CORE/"functions.tsv").open(encoding="utf-8") as file:
        rows=list(csv.DictReader(file,delimiter="\t"))
    dispatch=(CORE/"recomp_dispatch.c").read_text()
    entries=re.findall(r"^\s*\{0x([\dA-F]{8})u, sub_\1\},",dispatch,re.M)
    require(len(entries)==summary["functions"] and entries==sorted(set(entries))==[r["address"] for r in rows],
            "dispatch table differs from the generated index")
    require(digest(HEADER)==summary["runtime_header_sha256"],"different runtime header")
    snippets={}
    details={}
    for row in rows:
        va=row["address"]
        if va not in EXPECTED:
            continue
        path=(CORE/row["source"]).resolve()
        require(path.parent==(LIFT/"build/generated").resolve() and row["traps"]=="0","unexpected source for "+va)
        unit=json.loads((LIFT/"build/units"/(path.stem+".json")).read_text())
        require(unit["sha256"]==digest(path),"generated source digest mismatch "+path.name)
        text=path.read_text(encoding="utf-8")
        matches=list(re.finditer(r"^void sub_"+va+r"\(void\) \{.*?^\}",text,re.M|re.S))
        require(len(matches)==1 and text.count("\n",0,matches[0].start())+1==int(row["line"]),"source index mismatch")
        snippets[va]=matches[0][0]
        details[va]={"source":row["source"],"line":int(row["line"]),
                     "body_sha256_lf":sha256(snippets[va].encode()).hexdigest()}
    require(set(snippets)==set(EXPECTED),"missing C definitions")
    header=HEADER.read_text(encoding="utf-8")
    guard='#error "This header is the ARM64 runtime model; x86 builds use native/recomp_types.h"'
    require(header.count(guard)==1,"review new runtime for test compatibility")
    table=["const recomp_dispatch_entry_t recomp_dispatch_table[] = {"]
    table.extend(f"    {{0x{a}u, sub_{a}}}," for a in sorted(snippets))
    table.extend(["};","const uint32_t recomp_dispatch_count = 4;"])
    with tempfile.TemporaryDirectory(dir=HERE,prefix="pc_") as folder:
        work=Path(folder)
        for file in [HERE/"host.h",HERE/"fixture.c",SOURCE]:
            shutil.copyfile(file,work/file.name)
        (work/"recomp_types.h").write_text(header.replace(guard,"/* Windows test copy, four leaf routines only */"),
                                           encoding="utf-8")
        (work/"functions.c").write_text('#define RECOMP_GENERATED_CODE\n#include "host.h"\n'+
                    "\n".join([*snippets.values(),*table])+"\n",encoding="utf-8")
        flags=["--target=x86_64-w64-windows-gnu","-O1","-std=gnu11","-static","-fno-strict-aliasing","-fwrapv",
               "-ffp-contract=off","-Werror=implicit-function-declaration","-Wno-unknown-attributes"]
        subprocess.run([compiler,*flags,"fixture.c","functions.c","native_check.c","-o","check.exe"],
                       cwd=work,check=True)
        result=subprocess.run([work/"check.exe"],cwd=work,capture_output=True,text=True,timeout=10)
        require(result.returncode==0 and "math and list checks 148/148" in result.stderr,result.stderr)
        calls=result.stdout.splitlines()
        require(all(re.fullmatch(r"[A-F0-9]{8}\t\d+\t\d+",s) for s in calls),"unexpected trace data")
        counts=Counter(s.split("\t")[0] for s in calls)
        require(counts==EXPECTED,"unexpected per-address counts")
        for a,count in counts.items():
            details[a]["passed"]=count
        stats=dict(host="Windows x86_64",target_executed=False,compiler=subprocess.check_output(
            [compiler,"--version"],text=True).splitlines()[0],native_check_sha256=digest(SOURCE),
            dispatch_entries_checked_statically=len(entries),dispatch_entries_executed=len(counts),
            total_calls=len(calls),passed=len(calls),functions=details)
        (HERE/"calls.tsv").write_text("address\tinput_u32\treturn_eax\n"+"\n".join(calls)+"\n",encoding="utf-8")
        (HERE/"report.json").write_text(json.dumps(stats,indent=2)+"\n",encoding="utf-8")
        print(f"Windows x64: {len(calls)}/148 generated C calls passed, 4 functions, {len(entries)} dispatch addresses checked statically")


if __name__=="__main__":
    main()
