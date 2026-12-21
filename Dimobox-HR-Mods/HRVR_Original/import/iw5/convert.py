"""Convert locally supplied MW3 (Steam 64-bit, 2011) SP survival assets to the Redux VR cache.
Only reads unsigned zlib zones. No files are written to the source installation.
"""
import io, math, mmap, re, struct, sys, wave, zipfile, zlib
from pathlib import Path
from struct import unpack_from as u, pack

# title, model, atlas, reload clip, fire sample, foley, magazine, cycle, damage, category
guns="""M4A1 m4_iw5 m4 m4 m4 m4 30 .077 7 3
AK47 ak47_iw5 ak47_iw5 ak47_tac ak47 ak47 30 .095 9 3
ACR remington_acr_iw5 remington_acr acr magpul acr 30 .084 8 3
G36C g36_iw5 g36_iw5 g36 g36 g36c 30 .082 7 3
M16A4 m16_iw5 m16_iw5 m16 m16 m4 30 .092 8 3
SCAR-L scar_iw5 scar_l scar_h scar scar 30 .08 8 3
MK14 m14_iw5 m14_ebr_iw5 m14ebr m14 m14ebr 20 .18 17 3
Type95 type95_iw5 type95 type95 qbz95 type95 30 .083 8 3
CM901 cm901 cm901 cm901 cm901 cm901 30 .09 9 3
MP5 mp5_sp_iw5 mp5_new mp5 mp5 mp5k 30 .075 6 3
UMP45 ump45_iw5 ump45_iw5 ump45 ump45 ump45 32 .08 7 3
P90 p90_sp_iw5 p90_iw5 p90 p90 p90 50 .067 6 3
PP90 pp90m1_sp_iw5 pp90m1 pp90m1 pp90 pp90 36 .066 6 3
DEagle desert_eagle_iw5 desert_eagle_iw5 desert_eagle de de50 8 .24 26 1
USP45 usp45_iw5 usp45 usp colt45 usp 12 .16 12 1
P99 walther_p99_iw5 walther_p99 p99 p99 p99 12 .13 11 1
G18 g18_iw5 g18_iw5 glock glock glock 20 .07 6 1
MP9 mp9_iw5 mp9_iw5 tmp minebea mp9 32 .071 6 1
AA12 aa12_iw5 aa12_iw5 aa12 shotgun aa12 8 .2 15 3
SVD dragunov_iw5 dragunov_iw5 dragunov dragunov dragunov 10 .34 38 3
MSR remington_msr_iw5 remington_msr msr msr msr 5 .77 75 3
RSASS rsass_iw5 rsass rsass rsass rsass 20 .3 24 3
AS50 as50_iw5 as50 as50 aw50 as50 5 .6 62 3
MG36 mg36 mg36 mg36 mg36 mg36 100 .084 7 3
M203 m4_iw5 m4 m4m203_grenade m203 m203 1 .75 45 3"""
def read_zone(src,cache):
    raw=cache/(src.stem+'.raw')
    if not raw.exists() or raw.stat().st_mtime<src.stat().st_mtime:
        data=src.read_bytes()
        if data[:8]!=b'IWffu100': raise ValueError('unsupported zone')
        buf=zlib.decompress(data[21:])
        if len(buf)!=44+u('<I',buf)[0]:raise ValueError(src)
        raw.write_bytes(buf)
    with raw.open('rb') as f:return mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)

def group(model,accessory=False):
    name=b'viewmodel_'+model.encode()
    o=b.find(name+b'10\0')
    j=b.rfind(name+b'\0',o-150000,o)
    if o<48 or (j<0 and not accessory):raise ValueError('model missing')
    q=j+len(name)+1
    n=u('<H',b,o-32)[0]
    if not 0<n<=64:raise ValueError('invalid parts')
    p=o+len(name)+3
    d=p+n*88
    groups=[]
    for i in range(n):
        a=p+i*88
        v,t=u('<HH',b,a+2)
        lst=u('<I',b,a+48)[0]
        if lst>64 or not v or not t:break
        blend=u('<4H',b,a+24)
        if any(blend):break
        inline=lambda a:u('<q',b,a)[0] in (-1,-2)
        verts=[]
        if inline(a+40):
            for x in range(v):
                # IW5 stores the two texture coordinates as little-endian V, U.
                xx,yy,zz,tv,tu,nx,ny,nz=u('<3f8x2e3B',b,d+x*32)
                if not all(abs(s)<1024 for s in (xx,yy,zz,tu,tv)):raise ValueError('invalid vertex')
                verts.append((-yy*.0254,zz*.0254,-xx*.0254,(127-ny)/127,(nz-127)/127,(127-nx)/127,tu,tv))
            d+=32*v
        if not inline(a+56):break
        bones=[]
        for x in range(lst):
            k,v1,tc,t1,ptr=u('<4HQ',b,d);d+=16
            if ptr or k%64 or k>64*96: raise ValueError('unsupported surface')
            ix=u('<H',b,q+2*(k//64))[0]
            bone=b'optic' if accessory else strings[ix] if ix<len(strings) else b''
            bones.append((bone.decode(errors='replace'),tc,t1))
        if inline(a+16):
            indices=u('<%dH'%(t*3),b,d);d+=6*t
        elif (v,t) in shared:
            indices=shared[v,t]
        else:continue
        if not verts:continue
        if max(indices)>=v:raise ValueError('invalid face')
        for bone,tc,t1 in bones:
            if tc+t1>t:raise ValueError('invalid triangle range')
            groups.append((i,bone,[verts[k] for k in indices[tc*3:(tc+t1)*3]]))
    return groups

def texture(name):
    key='images/weapon_'+name+'_col.iwi'
    if key not in imgs:raise ValueError(key)
    data=imgs[key].read(key)
    kind,_,w,h=u('<BBHH',data,8)
    if data[:4]!=b'IWi\x08' or kind not in (11,13) or w*h>4096**2:raise ValueError('texture '+str(kind))
    # The IWI file ends in the highest resolution image. Preserve the
    # authored smaller levels so distant surfaces do not sparkle in VR.
    levels=[]
    end=len(data)
    x,y=w,h
    while x>=4 and y>=4:
        size=x*y//(2 if kind==11 else 1)
        if x%4 or y%4 or end-size<32:raise ValueError('invalid mip chain '+key)
        if len(levels)<4 and u('<I',data,16+4*len(levels))[0]!=end:
            raise ValueError('unexpected mip offset '+key)
        levels.append(data[end-size:end])
        end-=size
        x//=2;y//=2
    if not levels:raise ValueError('empty texture '+key)
    return pack('<4I',w,h,13 if kind==11 else 15,len(levels))+b''.join(levels)

def anim_track(name):
    """Sample IW5's short-key viewmodel tracks into rigid poses at the authored frame rate."""
    pos=names.get(name)
    if pos is None:return pack('<If',0,0.)
    nb,ns,nf,rb,ri,frames=u('<6H',b,pos-128)
    identity,q2,q4,fixed2,fixed4,b8,b16,constant,zero,count,notify=b[pos-115:pos-104]
    short_count=u('<I',b,pos-100)[0]
    fps=u('<f',b,pos-92)[0]
    if not (0<frames<256 and 1<=fps<=240 and q2+q4+fixed2+fixed4+identity==count and
            b8+b16+constant+zero==count and not ri):return pack('<If',0,0.)
    p=b.find(b'\0',pos)+1
    bones=[strings[k].decode() for k in u('<%dH'%count,b,p)]
    p+=count*2+8*notify
    keys=b[p:p+nb];p+=nb
    ints=u('<%dH'%ns,b,p);p+=ns*2
    values=u('<%df'%nf,b,p);p+=nf*4
    shorts=u('<%dh'%short_count,b,p);p+=short_count*2
    bytes8=b[p:p+rb]
    bi=si=fi=qi=wi=0
    curves={}
    for i in range(q2+q4):
        k=ints[si]+1;si+=1
        size=2 if i<q2 else 4
        points=[shorts[j:j+size] for j in range(qi,qi+k*size,size)]
        if size==2:points=[(0,0,x,y) for x,y in points]
        curves[bones[i+identity],1]=list(zip(keys[bi:bi+k],points))
        bi+=k;qi+=k*size
    si+=fixed2*2+fixed4*4
    for i in range(count):
        bone=bones[keys[bi]];bi+=1
        if i<b8+b16:
            k=ints[si]+1;si+=1
            base=values[fi:fi+3];scale=values[fi+3:fi+6];fi+=6
            if i<b8:raw=bytes8[wi:wi+3*k];wi+=3*k
            else:raw=shorts[qi:qi+3*k];qi+=3*k
            points=[tuple(base[c]+scale[c]*(raw[j+c]&65535) for c in range(3)) for j in range(0,k*3,3)]
            curves[bone,0]=list(zip(keys[bi:bi+k],points))
            bi+=k
        elif i<b8+b16+constant:fi+=3
    if (bi,si,fi,qi,wi)!=(nb,ns,nf,short_count,rb):return pack('<If',0,0.)
    def mul(a,b):
        x,y,z,w=a;i,j,k,t=b
        return (w*i+x*t+y*k-z*j,w*j+y*t+z*i-x*k,w*k+z*t+x*j-y*i,w*t-x*i-y*j-z*k)
    def sample(bone,t,rot):
        keys=curves.get((bone,rot))
        if not keys:return (0,0,0,1) if rot else (0,0,0)
        a,v=keys[0]
        for c,h in keys[1:]:
            if c>=t:
                k=(t-a)/max(1,c-a)
                if rot and sum(x*y for x,y in zip(v,h))<0:k2=-k
                else:k2=k
                v=tuple((1-k)*x+k2*y for x,y in zip(v,h));break
            a,v=c,h
        if rot:
            length=math.sqrt(sum(x*x for x in v))
            if length<.1:return (0,0,0,1)
            x,y,z,w=(x/length for x in v)
            return (-y,z,-x,w)
        x,y,z=v
        return (-y*.0254,z*.0254,-x*.0254)
    def select(group):
        return next((k for k in group if (k,0) in curves or (k,1) in curves),group[0])
    joints=['tag_weapon',select(['tag_clip','tag_mag','j_grenade_m203']),select(['j_bolt','j_reload','j_bolt2','j_slider_m203'])]
    data=bytearray(pack('<If',frames+1,fps))
    for t in range(frames+1):
        for bone in joints:
            x,y,z,w=sample(bone,0,1)
            quat=mul(sample(bone,t,1),(-x,-y,-z,w))
            offset=[q-r for q,r in zip(sample(bone,t,0),sample(bone,0,0))]
            if any(not abs(x)<3.0 for x in offset):return pack('<If',0,0.)
            data.extend(pack('<7f',*offset,*quat))
    return data

def clip(name):
    i=names.get(name,-1)
    if i<128:return
    frames=u('<H',b,i-118)[0];fps=u('<f',b,i-92)[0]
    if not 1<=frames<1000 or not 1<=fps<=240:return
    p=b.find(b'\0',i)+1+2*b[i-106]
    events={}
    for k in range(b[i-105]):
        tag,at=u('<H2xf',b,p+k*8)
        if tag>=len(strings) or not 0<=at<=1:continue
        s=strings[tag].decode(errors='replace')
        for action in ('clipin','clipout','chamber','bolt'):
            if action in s:events[action]=at
    return (frames/fps,events)

def sounds():
    clips={}
    for m in re.finditer(rb'(?:weapons|foley)/[a-zA-Z0-9_./-]{1,140}\.wav\0',audio):
        at=m.start()
        codec,channels,hz,rate,align,bits=u('<HHIIHH',audio,at-56)
        length=u('<I',audio,at-32)[0]
        if codec!=1 or channels not in (1,2) or bits!=16 or not 8000<=hz<=96000 or length>1048000 or length<128:continue
        clips[m.group()[:-1].decode().lower()]=(channels,hz,m.end(),length)
    return clips

def prepare(mw,cache):
    global b,audio,strings,imgs,wavs,names
    cache.mkdir(exist_ok=True,parents=True)
    loc=next((mw/'zone').glob('*/common_survival.ff'))
    b=read_zone(loc,cache)
    audio=read_zone(loc.with_name('common.ff'),cache)
    count=u('<I',b,44)[0]; start=76+8*count
    strings=[b'']+b[start:start+count*96].split(b'\0')[:count-1]
    imgs={}
    for file in sorted((mw/'main').glob('iw_*.iwd')):
        z=zipfile.ZipFile(file)
        for k in z.namelist():
            if k.startswith('images/weapon_'):imgs[k]=z
    names={m.group()[10:-1].decode():m.start() for m in re.finditer(rb'viewmodel_[a-z0-9_]+\0',b)}
    wavs=sounds()

def centre(v):
    return tuple((min(a)+max(a))/2 for a in zip(*[p[:3] for p in v]))
def chunk(data):
    return pack('<I',len(data))+data
def sample(key):
    channels,hz,start,n=wavs[key]
    out=io.BytesIO()
    with wave.open(out,'wb') as f:
        f.setparams((channels,2,hz,0,'NONE','not compressed'))
        f.writeframes(audio[start:start+n])
    return out.getvalue()
def assemble(row):
    tag,model,tex,anim,fire,foley,cap,speed,damage,base=row.split()
    small=base=='1'
    groups=group(model)
    key=b'viewmodel_'+model.encode()+b'\0'
    o=b.find(key);q=o+len(key);n=b[o-408]
    if not 3<=n<=96:raise ValueError('unsupported XModel')
    mat=q+3*n+21*(n-1)
    tags={}
    for i in range(n):
        joint=u('<H',b,q+2*i)[0]
        if joint>=len(strings):raise ValueError('invalid tag')
        x,y,z=u('<3f',b,mat+32*i+16)
        tags.setdefault(strings[joint],(-y*.0254,z*.0254,-x*.0254))
    mount=tags.get(b'tag_m203',(0,-.025,-.18))
    mag=[];bolt=[];parts=[]
    for i,bone,verts in groups:
        if not verts or bone in ('tag_peq','tag_acog_2','tag_red_dot','j_dial','tag_clip2','tag_foregrip','tag_eotech','tag_hamr_hybrid'):continue
        if bone.startswith("tag_reticle"):continue
        kind=5 if bone=="tag_sight_on" else 6 if bone=="tag_sight_off" else 0
        if bone=='tag_clip':
            mag.extend(verts);kind=1
        elif bone in ('j_bolt','j_bolt2','j_reload','j_reload_end'):
            bolt.extend(verts);kind=2
        parts.append((kind,verts))
    launcher=tag=='M203'
    textures=[texture(tex)]
    if launcher:
        textures.extend([texture('m203'),texture('m203_grenade')])
        parts=[(k if k>=5 else 0,v) for k,v in parts]
        for _,bone,v in group('m203'):
            kind=2 if bone=='j_slider_m203' else 1 if bone=='j_grenade_m203' else 4
            chunkVerts=[(x+mount[0],y+mount[1],z+mount[2]+(.314 if kind==1 else 0),*r) for x,y,z,*r in v]
            if kind==1:mag=chunkVerts
            if kind==2:bolt=chunkVerts
            parts.append((kind,chunkVerts))
    if not mag or not bolt:raise ValueError('no magazine or bolt '+model)
    # Poses use grip-relative metres. Keep separate pivots for the loose magazine.
    port=centre(mag)
    slide=centre(bolt)
    muzzle=min(v[2] for k,vs in parts if k==0 for v in vs)
    tip=tags.get(b'tag_flash',(0,.015 if small else .046,muzzle))
    if launcher:tip=(mount[0],mount[1],mount[2]-.25)
    front=(0,.002,max(-.274,muzzle*.62))
    offset=(0,.016 if small else .013,0)
    def shift(v):return tuple(v[i]+offset[i] for i in range(3))
    mounts=[]
    for j,key in enumerate((b'tag_red_dot',b'tag_eotech',b'tag_acog_2',b'tag_thermal_scope',b'tag_heartbeat')):
        xyz=tags.get(key)
        if xyz is None:
            xyz=(0,(.05 if small else .105)-(.054 if j==4 else 0),.018 if small else -.09)
        mounts+=shift(xyz)
    def record(kind,v):
        origin=[-x for x in port] if kind==3 else offset
        idx=(2 if kind in (1,3) else 1 if kind in (2,4) else 0) if launcher else 0
        return pack('<III',kind if kind!=4 else 0,idx,len(v))+b''.join(pack('<8f',x+origin[0],y+origin[1],z+origin[2],*rest) for x,y,z,*rest in v)
    parts.append((3,mag))
    rig=pack('<12fII',*shift(tip),*shift(port),*shift(slide),*front,len(textures),len(parts))+b"".join(textures)
    rig+=b''.join(record(kind,v) for kind,v in parts)
    names=[anim+'_reload_empty',anim+'_reload_empty_alt',anim+'_reload',anim+'_reload_alt']
    timing=next((v for v in map(clip,names) if v),None)
    seconds,events=timing or (2.1,{})
    out=events.get('clipout',.19);ins=events.get('clipin',.58);pull=events.get('chamber',events.get('bolt',.79))
    if not .01<out<ins<.95:out,ins=.19,.58
    if not ins<pull<.98:pull=ins+(1-ins)*.55
    shot=next(k for k in wavs if k.startswith('weapons/'+fire+'/') and (tag!='AA12' or 'aa12' in k))
    def effect(name):
        if launcher:
            sub={'clipout':'chamber_open','clipin':'load','chamber':'chamber_close'}[name]
            return next(k for k in wavs if 'wpfoly_m203_'+sub in k)
        return next((k for k in wavs if k.startswith('foley/wpfoly_'+foley) and name in k),next(k for k in wavs if 'wpfoly_m4reload_'+name in k))
    audioBytes=b''.join(chunk(sample(k)) for k in (shot,effect('clipout'),effect('clipin'),effect('chamber')))
    clips=[]
    for suffix in ('fire','sprint_loop','reload','reload_empty','pullout','sprint_in','sprint_out'):
        name=anim+'_'+suffix
        if name not in names and name+'_alt' in names:name+='_alt'
        clips.append(anim_track(name))
    print(tag,round(seconds,2),[u('<I',c)[0] for c in clips])
    return pack('<8sII4f',tag.encode(),int(base),int(cap),seconds,out,ins,pull)+pack('<15f',*mounts)+chunk(rig)+audioBytes+b"".join(clips)

def fittings():
    global shared
    # IW5 shares triangle buffers between skins. Resolve the common accessory
    # layouts by their topology once, including all vertices and index bounds.
    shared={}
    goals={(1116,964),(2295,2138),(1230,1090),(1113,808),(244,184),(448,474)}
    for m in re.finditer(rb'\x00\x00\x01\x00\x02\x00',b):
        ix=m.start()
        if not goals:break
        if ix+13000>=len(b) or max(u('<12H',b,ix))>12:continue
        for n,t in list(goals):
            last=u('<12H',b,ix+t*6-24)
            if max(last)>=n or max(last)<n-45:continue
            val=u('<%dH'%(t*3),b,ix)
            if max(val)==n-1 and len(set(val))==n:
                shared[n,t]=val;goals.remove((n,t))
    kinds=[('reflex_iw5','red_dot_sight_iw5'),('eotech_2','eotech_2'),('acog_2','acog_2'),
           ('thermal_scope_2','thermal_scope_iw5'),('heartbeat_iw5','heartbeat_iw5')]
    parts=[];maps=[]
    for j,(model,atlas) in enumerate(kinds):
        maps.append(texture(atlas))
        items=group(model,True)
        vertices=[v for _,_,vs in items for v in vs]
        if len(vertices)<1000:raise ValueError('incomplete accessory '+model)
        parts.append(pack('<III',7+j,j,len(vertices))+b''.join(pack('<8f',*v) for v in vertices))
    return pack('<12fII',*([0.0]*12),5,5)+b''.join(maps+parts)

def convert(mw,out,cache):
    prepare(mw,cache)
    rows=guns.splitlines()
    with out.open('wb') as stream:
        stream.write(pack('<4sI',b'IW54',len(rows)))
        stream.write(chunk(fittings()))
        for row in rows:stream.write(assemble(row))
    b.close();audio.close()
if __name__=='__main__':
    import tempfile
    if len(sys.argv)!=3:raise SystemExit('convert.py MW3_DIRECTORY OUTPUT_FILE')
    dest=Path(sys.argv[2])
    with tempfile.TemporaryDirectory(dir=dest.parent) as temp:
        tmp=Path(temp)/'iw5.dat'
        convert(Path(sys.argv[1]),tmp,Path(temp))
        tmp.replace(dest)
