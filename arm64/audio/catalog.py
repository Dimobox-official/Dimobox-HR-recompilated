"""Read the installed game data. No audio bytes are copied into the library."""
import collections
import json
import re
import struct
from pathlib import Path
import zlib

BASE=Path(__file__).resolve().parent
ROOT=BASE.parents[3]
ARCHIVE='pc_arch_level2.bin'

def entries():
    with (ROOT/ARCHIVE).open('rb') as f:
        idx={}
        for _ in range(struct.unpack('<I',f.read(4))[0]):
            name=f.read(struct.unpack('<I',f.read(4))[0]).decode('latin1').lower()
            us,cs,offset,_=struct.unpack('<IIQQ',f.read(24))
            if name.endswith(('.fsb','.fev')):
                idx[name.rsplit('/',1)[1]]=(offset,us,cs)
        start=f.tell()+4
        for name,(offset,us,cs) in idx.items():
            f.seek(start+offset)
            if name.endswith('.fsb'):
                assert not cs
                head=f.read(64)
                size=(48+struct.unpack_from('<I',head,8)[0] if head[:4]==b'FSB4'
                      else 64+sum(struct.unpack_from('<II',head,12)))
                assert 48<=size<=us
                f.seek(start+offset)
                yield name,start+offset,us,f.read(size)
            else:
                data=f.read(cs or us)
                if cs: data=zlib.decompress(data)
                assert len(data)==us
                yield name,start+offset,us,data

def bank(data,base,limit):
    def u(o):return struct.unpack_from('<I',data,o)[0]
    def h(o):return struct.unpack_from('<H',data,o)[0]
    def text(o):return data[o:o+64].split(b'\0')[0].decode('latin1').lower()
    if data[:4]==b'FSB4':
        p,off=48,0
        for _ in range(u(4)):
            off=(off+31)&~31
            size=u(p+36)
            mode=u(p+48)
            codec=11 if mode&512 else 7 if mode&0x400000 else 2 if mode&16 else 0
            yield text(p+2)[:30],base+48+u(8)+off,size,codec,u(p+52),h(p+62),u(p+32)
            p+=h(p) or 80
            off+=size
    elif data[:4]==b'FSB5':
        p=60 if u(4)==1 else 64
        names=p+u(12)
        records=[]
        for i in range(u(8)):
            bits=u(p)+(u(p+4)<<32)
            p+=8
            ch=(1,2,6,8)[(bits>>5)&3]
            rate=(4000,8000,11000,11025,16000,22050,24000,32000,44100,48000,96000)[(bits>>1)&15]
            next_=bits&1
            while next_:
                extra=u(p)
                p+=4
                next_=extra&1
                if extra>>25==1:ch=data[p]
                elif extra>>25==2:rate=u(p)
                p+=(extra>>1)&0xffffff
            name=text(names+u(names+4*i)) if u(16) else ''
            records.append((name,((bits>>7)&0x7ffffff)*32,rate,ch,bits>>34))
        for i,(name,off,rate,ch,frames) in enumerate(records):
            end=records[i+1][1] if i+1<len(records) else u(20)
            yield name,base+names+u(16)+off,end-off,u(24),rate,ch,frames
    else: raise ValueError(data[:8])

def legacy_events(project,b,banks):
    """Version 0x00400000 keeps length-prefixed names inline, without STRR."""
    def u(p):return struct.unpack_from('<I',b,p)[0]
    def h(p):return struct.unpack_from('<H',b,p)[0]
    def f(p):return struct.unpack_from('<f',b,p)[0]
    def text(p):
        n=u(p)
        if not 1<n<=512 or p+4+n>len(b) or b[p+3+n]!=0:
            raise ValueError(f'{project}: invalid FEV1 text at {p:#x}')
        return b[p+4:p+3+n].decode('latin1').lower(),p+4+n
    # Discover the sound-definition array by its count and the length-prefixed
    # slash paths, then parse every definition consecutively. A definition is
    # not accepted merely because its WAV name resembles an event name.
    candidates=[m.start()-4 for m in re.finditer(rb'/[\x20-\x7e]+\x00',b)
                if m.start()>=8 and u(m.start()-4)==len(m.group())]
    if not candidates or u(candidates[0]-4)!=len(candidates):return
    boundary=p=candidates[0]
    defs=[]
    for location in candidates:
        if p!=location:raise ValueError(f'{project}: FEV1 sound definition boundary at {p:#x}')
        label,p=text(p)
        count=u(p+4)
        p+=8
        if count>=1024:raise ValueError(f'{project}: unexpected sound definition length')
        variants=[]
        for _ in range(count):
            kind=u(p)
            if kind==2:  # silence/delay marker, carries no file
                p+=8
                continue
            if kind!=0:raise ValueError(f'{project}: FEV1 entry type {kind} at {p:#x}')
            wav,p=text(p+8)
            bank_name,p=text(p)
            index=u(p)
            p+=8
            rows=banks.get(bank_name,[])
            basename=wav.replace('\\','/').rsplit('/',1)[-1]
            if not basename.endswith('.wav') or index>=len(rows):continue
            sample=rows[index]
            # FSB4 truncates names at 29 characters. Preserve the FEV bank index
            # to distinguish variants sharing the same prefix.
            if sample[0] and sample[0]==basename[:-4][:29]:
                variants.append(sample)
        defs.append((label,variants))
    category_re=rb'(master|music|player|ambient|footstep|footsteps|gui|weapon|hits|placeable|placeable_ambient|creature|creature_boss|explosion|guivo|vo|foley|combat)\x00'
    for m in re.finditer(rb'[\x08\x10]\x00\x00\x00',b[:boundary-180]):
        p=m.start()
        size=u(p+4)
        if not (1<size<=120 and p+size+180<boundary and
                re.fullmatch(rb'[\x20-\x7e]+\x00',b[p+8:p+8+size])):continue
        event,_=text(p+4)
        base=p+size
        gain=f(base+24)
        mode=u(base+52)
        if not (0<gain<=6 and u(base+48)==10000 and mode&24 in (8,16)
                and 0<u(base+156)<=128):continue
        if u(p)==16:
            ix=u(base+160)
        else:
            if h(base+160)!=2 or not h(base+166):continue
            ix=h(base+170)
        if ix>=len(defs):continue
        label,variants=defs[ix]
        if not variants:continue
        category='master'
        for item in re.finditer(category_re,b[base+176:boundary],re.I):
            if u(base+176+item.start()-4)==len(item.group()):
                category=item.group(1).decode().lower()
                break
        yield event,label,gain,variants,p,category,mode,f(base+60)



def events(project,b,banks):
    if b[:8]==b'FEV1\x00\x00\x40\x00':
        yield from legacy_events(project,b,banks)
        return
    def u(p):return struct.unpack_from('<I',b,p)[0]
    def h(p):return struct.unpack_from('<H',b,p)[0]
    def fl(p):return struct.unpack_from('<f',b,p)[0]
    def name(o):return b[o:b.index(0,o)].decode('latin1').lower()
    off=b.find(b'STRR')+8
    if off<8:return
    count=u(off)
    base=off+4+4*count
    strings=[name(base+u(off+4+4*i)) for i in range(count)]
    refs=[m for m in re.finditer(rb'[\x20-\x7e]+\.wav\x00',b[:off],re.I)]
    if not refs:return
    boundary=refs[0].start()
    names=[s for s in re.findall(rb'[\w-]+\x00',b[:boundary]) if s[:-1].decode('ascii').lower() in banks]
    names=list(dict.fromkeys(s[:-1].decode().lower() for s in names))
    indices={}
    for i,m in enumerate(refs):
        p=m.start()
        if u(p-4)!=m.end()-p:continue
        sid,n=u(p-24),u(p-16)
        if not(0<sid<count and strings[sid].startswith('/') and 0<n<=len(refs)-i):continue
        reg=indices.setdefault(sid,[])
        for w in refs[i:i+n]:
            bn,idx=struct.unpack_from('<II',b,w.end())
            key=w.group()[:-5].rsplit(b'/',1)[-1].decode('latin1').lower()
            samples=banks.get(names[bn],[])if bn<len(names)else []
            if idx<len(samples) and samples[idx][0] and key.startswith(samples[idx][0]):
                reg.append(samples[idx])
            else:
                possible=[s for nm in names for s in banks[nm] if s[0] and key.startswith(s[0])]
                if len(possible)==1:reg+=possible
    paths=[k for k in strings if k.startswith('/')]
    if not paths:return
    sid0=strings.index(paths[0])
    for m in re.finditer(rb'[\x08\x10]\x00\x00\x00',b[:boundary-180]):
        o=m.start()
        i=u(o+4)
        if not (0<i<sid0 and 0<fl(o+24)<=6 and u(o+48)in(10000,5000,1000,1,100)):continue
        if not(0<u(o+168)<=128):continue
        ix=u(o+172) if u(o)==16 else h(o+182)
        sid=sid0+ix
        if sid not in indices:continue
        categories=rb'(master|music|player|ambient|footstep|footsteps|gui|weapon|hits|placeable|creature|creature_boss|explosion|guivo|vo)'
        category='master'
        for item in re.finditer(categories+rb'\x00',b[o+184:boundary],re.I):
            if u(o+184+item.start()-4)==len(item.group()):
                category=item.group(1).decode().lower()
                break
        yield strings[i],strings[sid],fl(o+24),indices[sid],o,category,u(o+52),fl(o+60)

def music_groups(b,records):
    """Resolve repeated amb1..amb5 and pre1/pre2 leaves using parent group records."""
    off=b.find(b'STRR')+8
    u=lambda o:struct.unpack_from('<I',b,o)[0]
    n=u(off)
    base=off+4+4*n
    group='music'
    remaining=0
    result={}
    for event,label,gain,variants,start,category,mode,distance in sorted(records,key=lambda e:e[4]):
        if not remaining:
            i,a,b2,num=struct.unpack_from('<4I',b,start-16)
            if 0<i<n and not a and not b2 and 0<num<=128:
                loc=base+u(off+4+4*i)
                group=b[loc:b.index(0,loc)].decode('latin1').lower()
                remaining=num
            else:group='music'
        result[start]=group
        if remaining:remaining-=1
    return result

def generate(path):
    raw=list(entries())
    banks={}
    samples={}
    setups={}
    groups={}
    play_mode={}
    definitions=(ROOT/'HR_recovery/oneshot/port/app/src/main/cpp/fsb_vorbis_setup.h').read_text(encoding='utf-8')
    known={int(v,16) for v in re.findall(r'\{0x([0-9a-f]+)u',definitions)}
    for key,base,size,b in raw:
        if not key.endswith('.fsb'): continue
        data=list(bank(b,base,size))
        if b[:4]==b'FSB5' and struct.unpack_from('<I',b,24)[0]==15 and key!='gui_movie.fsb':
            # Validate the inline Vorbis setup ID for each packet stream.
            p=60 if struct.unpack_from('<I',b,4)[0]==1 else 64
            for sample in data:
                more=b[p]&1
                p+=8
                crc=None
                while more:
                    flags=struct.unpack_from('<I',b,p)[0]
                    p+=4
                    if flags>>25==11:crc=struct.unpack_from('<I',b,p)[0]
                    more=flags&1
                    p+=(flags>>1)&0xffffff
                if sample[0]=='menu-music-combined' and crc!=0x20591e7a:
                    raise ValueError(f'Unsupported menu Vorbis setup {crc!r}')
                if crc in known:setups[sample[1]]=crc
        for sample in data:
            nm,off,sz,codec,rate,ch,total=sample
            assert base<=off<=off+sz<=base+size, (key,sample)
            supported=(codec in (2,7,11) and ch in (1,2)) or (
                codec==15 and off in setups and ch in (1,2,6,8))
            if supported and sz and total and 4000<=rate<=96000:
                samples[sample]=key[:-4]
        banks[key[:-4]]=data
    table=[]
    for key,_,_,b in raw:
        if key.endswith('.fev'):
            records=list(events(key[:-4],b,banks))
            if key=='music.fev':groups=music_groups(b,records)
            for event,group,vol,items,offset,category,mode,distance in records:
                # First sound instance. The two event layouts have different
                # fixed headers. The older layout also stores the name inline.
                kind,length=struct.unpack_from('<II',b,offset)
                base=offset+(length-12 if b[:4]==b'FEV1' else 0)
                policy=struct.unpack_from('<I',b,base+(186 if kind==16 else 196))[0]
                if policy not in (0,1,2):raise ValueError(f'{key}: unknown event play mode at {offset:#x}')
                play_mode[key[:-4],offset]=policy
                for s in items:
                    if s in samples:
                        table.append((key[:-4],event,group,vol,samples[s],s,offset,category,mode,distance))
    table=list(dict.fromkeys(table))
    lines=[]
    for project,event,path_,gain,bnk,s,o,category,mode,distance in table:
        name,off,size,codec,rate,ch,frames=s
        strings=','.join(json.dumps(x) for x in (project,event,path_,category))
        parent=groups.get(o,'') if project=='music' else ''
        lines.append('{%s,%.8fF,%du,%du,%du,%du,%du,%du,%du,%.6fF,0x%08xu,%s,%du},'%(strings,gain,off,size,codec,rate,ch,frames,mode,distance if 0<distance<=10000 else 40,setups.get(off,0),json.dumps(parent),play_mode[project,o]))
    path.write_text('\n'.join(lines)+'\n',encoding='utf-8')
    report=path.with_suffix('.tsv')
    report.write_text('project\tevent\tsound_def\tgain\tbank\tsample\tcodec\tfev_offset\tevent_group\tplay_mode\n'+''.join(
        f'{p}\t{e}\t{g}\t{vol:.5f}\t{k}\t{s[0]}\t{s[3]}\t{o:x}\t{groups.get(o,"") if p=="music" else ""}\t{play_mode[p,o]}\n'
        for p,e,g,vol,k,s,o,*_ in table),encoding='utf-8')
    print(f'{len(banks)} FSB, {len(samples)} supported samples, {len(set((r[0],r[6]) for r in table))} event records, {len(lines)} variants in {len(set(r[0] for r in table))} projects')
if __name__=='__main__':generate(BASE/'events.inc')
