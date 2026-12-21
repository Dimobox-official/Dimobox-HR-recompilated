"""VR-only local rig cache. Input is a user's loose hlvr directory."""
import struct
from pathlib import Path
import numpy as np
from convert import field, cstring, VVD_VERTEX, ensure, clean
import re

NAMES = ['pistol','357','smg','irifle','shotgun','crossbow','rocket_launcher',
         'grenade','crowbar','physcannon','bugbait']
ITEMS = ['clip','reloader','clip','clip','shell','rebar','missile']
BASIS = np.array([[-1,0,0],[0,0,1],[0,1,0]])
XBOW = np.array([[0,1,0],[0,0,1],[1,0,0]])

def bones(d):
    result = {}
    for t in range(field(d,160),field(d,160)+216*field(d,156),216):
        m=np.eye(4)
        m[:3]=np.frombuffer(d,'<f4',count=12,offset=t+96).reshape(3,4)
        result[cstring(d,t+field(d,t))]=np.linalg.inv(m)
    return result

def attachments(d):
 for t in range(field(d,244),field(d,244)+92*field(d,240),92):
  b=field(d,160)+216*field(d,t+8)
  m=np.eye(4);m[:3]=np.frombuffer(d,'<f4',count=12,offset=b+96).reshape(3,4)
  yield cstring(d,t+field(d,t)),np.linalg.inv(m)@np.vstack((np.frombuffer(d,'<f4',count=12,offset=t+12).reshape(3,4),[0,0,0,1]))

def image(data):
    ensure(data[:4]==b'VTF\0' and field(data,4)==7,'Invalid VTF')
    minor,pos,w,h,flags,frames=struct.unpack_from('<IIHHIH',data,8)
    fmt,mips,lofmt,tw,th=struct.unpack_from('<IBIBB',data,52)
    ensure(fmt in (0,12,13,15) and frames==1 and not flags&0x4000 and
           max(w,h)<=4096 and min(w,h)>0 and 1<=mips<=14, 'Unsupported VTF layout')
    def length(x,y,kind):
        if kind in (0,12):
            return x*y*4
        return ((x+3)//4)*((y+3)//4)*(8 if kind==13 else 16)
    pos+=length(tw,th,lofmt)
    entries=field(data,68) if minor>=3 else 0
    ensure(0<=entries<=32,'Invalid VTF resource table')
    if entries:
        pos=next(field(data,84+8*i) for i in range(entries) if field(data,80+8*i,'I')&0xffffff==0x30)
    for lod in range(mips-1,0,-1):
        pos+=length(max(1,w>>lod),max(1,h>>lod),fmt)
    size=length(w,h,fmt)
    ensure(0<=pos<=len(data)-size,'Invalid image extent')
    return struct.pack('<3I',w,h,fmt)+data[pos:pos+size]

def surfaces(d,vvd,x):
    ensure(d[:4]==b'IDST' and field(d,4)==48 and field(d,76)==len(d) and
           vvd[:4]==b'IDSV' and field(vvd,4)==4 and field(x,0)==7 and
           field(d,8)==field(vvd,8)==field(x,16),'Invalid VR model set')
    ensure(field(vvd,12)==1 and field(vvd,48)==0 and
           0<field(d,232)==field(x,28)<=8,'Unsupported LOD layout')
    v=np.frombuffer(vvd,VVD_VERTEX,count=field(vvd,16),offset=field(vvd,56))
    skin=np.frombuffer(d,'<u2',count=field(d,220),offset=field(d,228))
    for bi in range(field(d,232)):
        # Variant zero contains the complete group. Do not overlay variants.
        body=field(d,236)+16*bi
        model=body+field(d,body+12)
        total,offset,verts,first=struct.unpack_from('<4i',d,model+72)
        ensure(0<total<=64 and first%48==0 and 0<=first//48<=len(v)-verts,'Bad body')
        top=field(x,32)+8*bi
        obj=top+field(x,top+4)
        lod=obj+field(x,obj+4)
        ensure(field(x,lod)==total,'Unexpected mesh count')
        for i in range(total):
            slot,_,n,start=struct.unpack_from('<4i',d,model+offset+i*116)
            ensure(0<=slot<len(skin) and 0<=start<=verts-n,'Bad material slot')
            mesh=lod+field(x,lod+4)+i*9
            ensure(0<field(x,mesh)<=64,'Invalid strip count')
            for g in range(field(x,mesh)):
                group=mesh+field(x,mesh+4)+25*g
                nv,vo,ni,io,ns,so=struct.unpack_from('<6i',x,group)
                ensure(0<nv<=65536 and 0<ni<=180000 and ni%3==0 and 0<ns<=512,'Invalid strip')
                for k in range(ns):
                    ensure(x[group+so+27*k+18]==1,'Expected a triangle list')
                ids=np.ndarray((nv,),dtype='<u2',buffer=x,offset=group+vo+4,strides=(9,))
                ix=np.frombuffer(x,'<u2',count=ni,offset=group+io)
                ensure(ids.max()<n and ix.max()<nv,'Invalid vertex')
                yield int(skin[slot]),v[first//48+start+ids[ix].astype(np.int32)]

class Rig:
    def __init__(self,root,idx):
        self.root=root
        self.idx=idx
        self.textures={}
        self.parts=[]
        self.stem=NAMES[idx-1]
        self.base=self.read('')
        self.joints=bones(self.base)
        self.at=dict(attachments(self.base))
        self.axes=XBOW if idx==6 else BASIS
        if idx==9:
            self.axes=np.array([[-1,0,0],[0,-1,0],[0,0,-1]])
        self.grip=self.at['grip'][:3,3]
        if idx==1:
            # The Source pistol's hand bone is at the trigger. Fletcher's
            # OpenXR fist is centred in the palm, further down the grip.
            self.grip=.35*self.grip+.65*self.at['clip'][:3,3]

    def read(self,suffix,ext='mdl'):
        return (self.root/'models/weapons'/('vr_'+self.stem+suffix+'.'+ext)).read_bytes()

    def material(self,d,slot):
        ensure(0<=slot<field(d,204),'Invalid material')
        base=field(d,208)+64*slot
        name=cstring(d,base+field(d,base))
        if name.endswith(('_rtscope','_glow','_lens','_reflexsight')):
            return None
        folder=cstring(d,field(d,field(d,216)))
        def local(key,ext):
            key=clean(key)
            ensure(re.fullmatch('[a-z0-9_/]+',key) and not key.startswith('/'),'Invalid material path')
            return self.root/'materials'/(key+ext)
        text=local(folder+name,'.vmt').read_text('latin1')
        path=re.search(r'(?i)\$basetexture"?\s+"?([^"\r\n]+)',text)
        ensure(path is not None,'Missing base texture')
        key=local(path[1],'.vtf')
        if key not in self.textures:
            self.textures[key]=image(key.read_bytes())
        return list(self.textures).index(key)

    def mesh(self,suffix='',part=0,merge=None):
        d=self.read(suffix)
        joints=bones(d)
        axes=self.axes
        offset=-self.grip
        if merge:
            key=next(k for k in joints if k.endswith('.'+merge))
            transform=self.joints[key]@np.linalg.inv(joints[key])
            offset=offset+transform[:3,3]
            axes=axes@transform[:3,:3]
        elif part==3:
            axes=BASIS
            offset=-dict(attachments(d))['grip'][:3,3]
        for slot,v in surfaces(d,self.read(suffix,'vvd'),self.read(suffix,'dx90.vtx')):
            tex=self.material(d,slot)
            if tex is None:continue
            groups=np.full(len(v),part)
            if not suffix:
                for i,name in enumerate(joints):
                    joint=name.split('.')[-1]
                    kind=0
                    if (self.idx==5 and joint=='foregrip') or (self.idx==4 and joint=='bolt'):kind=2
                    if self.idx==2:
                        if joint in ('cylinder','hinge'):kind=4
                        if joint=='shells':kind=5
                        if joint.startswith('bullet'):kind=6
                    if kind:groups[v['ids'][:,0]==i]=kind
            data=np.empty((len(v),8),dtype='<f4')
            data[:,:3]=(v['p']@axes.T+offset@self.axes.T)*.0254 if merge else (v['p']+offset)@axes.T*.0254
            data[:,3:6]=v['n']@axes.T
            data[:,6:]=v['uv']
            ensure(np.isfinite(data).all(),'Invalid mesh values')
            groups=groups.reshape(-1,3)[:,0]
            for kind in np.unique(groups):
                vertices=data.reshape(-1,3,8)[groups==kind]
                self.parts.append(struct.pack('<3I',kind,tex,vertices.size//8)+vertices.tobytes())

    def build(self):
        self.mesh()
        if self.idx==5:self.mesh('_foregrip',2,'foregrip')
        if self.idx==1:self.mesh('_slide',2,'slide')
        if self.idx==3:
            self.mesh('_charginghandle',2,'charginghandle')
            self.mesh('_foregrip',0,'foregrip')
        if self.idx<=7:
            item=ITEMS[self.idx-1]
            self.mesh('_'+item,3)
            if self.idx not in (2,5):self.mesh('_'+item,1,item)
        def point(name):
            if name in self.at:p=self.at[name]
            else:p=next((v for k,v in self.joints.items() if k.endswith('.'+name)),None)
            if p is None:return np.zeros(3)
            return self.axes@(p[:3,3]-self.grip)*.0254
        slide={2:'cylinder',4:'bolt',5:'foregrip'}.get(self.idx,'slide')
        meta=np.stack([point(k) for k in ('muzzle','reloadpoint',slide,'foregrip')]).astype('<f4')
        if self.idx==6:
            # The crossbow exposes a rail anchor in place of a muzzle.
            meta[0]=point('rebar')
            meta[0,2]-=.268
        if self.idx==7:
            # The stock effect point is under the tube, at the laser unit.
            meta[0]=point('reloadpoint')
        return (meta.tobytes()+struct.pack('<2I',len(self.textures),len(self.parts))+
                b''.join(self.textures.values())+b''.join(self.parts))

def build(root,output):
    with output.open('xb') as f:
        f.write(b'HRV1')
        for i in range(1,len(NAMES)+1):
            data=Rig(root,i).build()
            print(NAMES[i-1],len(data))
            f.write(struct.pack('<I',len(data)))
            f.write(data)
