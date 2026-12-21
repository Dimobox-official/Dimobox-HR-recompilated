// Expand only the generated static mesh, metadata and art. Never execute
// scripts from an archive. The default destination is an isolated profile.
import {readFileSync, writeFileSync, mkdirSync, readdirSync, statSync, renameSync, utimesSync,
        openSync, readSync, closeSync, existsSync} from 'node:fs'
import {basename, join, resolve} from 'node:path'
import {inflateSync, crc32} from 'node:zlib'
import {fileURLToPath} from 'node:url'

function check(ok, msg) { if (!ok) throw Error(msg) }
const uint = n => {const b=Buffer.alloc(4); b.writeUInt32LE(n); return b}
const str = s => Buffer.concat([uint(s.length), Buffer.from(s, 'ascii')])
function checkTexture(tex,name) {
  const reason='Expected a converted DDS texture for '+name
  check(tex?.length>=128 && tex.toString('latin1',0,4)==='DDS ',reason)
  const field=i=>tex.readUInt32LE(i)
  const w=field(16),h=field(12),fmt=tex.toString('latin1',84,88)
  check(w>0 && w<=4096 && h>0 && h<=4096 && field(4)===124 && field(28)>=1 && field(28)<=1+Math.floor(Math.log2(Math.max(w,h))) &&
    field(76)===32 && field(108)===(field(28)>1?0x401008:4096) && field(112)===0,reason)
  if(field(80)===4 && /^DXT[135]$/.test(fmt))
    {
      let length=128
      for(let i=0;i<field(28);i++)length+=Math.ceil(Math.max(1,w>>i)/4)*Math.ceil(Math.max(1,h>>i)/4)*(fmt==='DXT1'?8:16)
      check(tex.length===length,reason)
    }
  else check(field(28)===1 && field(80)===65 && field(88)===32 && field(84)===0 && tex.length===128+w*h*4,reason)
}
function unpack(input, id) {
  const max = 192 * 1024 * 1024
  check(statSync(input).size <= max, 'Map archive too large')
  const b=readFileSync(input), n=b.readUInt32LE()
  check(n>0 && n<=8192, 'Invalid map directory')
  let o=4, total=0
  const rows=[]
  for(let i=0; i<n; ++i) {
    const len=b.readUInt32LE(o)
    check(len>0 && len<256, 'Invalid map key size')
    const key=b.toString('latin1', o+4, o+4+len)
    o+=4+len
    const size=b.readUInt32LE(o), packed=b.readUInt32LE(o+4), start=Number(b.readBigUInt64LE(o+8))
    o+=24
    check(size>0 && (total+=size)<=max && packed<=size, 'Map contents too large')
    rows.push({key, size, packed, start})
  }
  check(b.readUInt32LE(o)===o+4, 'Invalid directory size')
  const files=new Map(), prefix='data/levels/'+id+'/'
  for(const {key,size,packed,start} of rows) {
    const k=key.startsWith(prefix)?key.slice(prefix.length):key
    const end=o+4+start+(packed||size)
    check(end<=b.length && !files.has(k), 'Invalid map entry')
    const bytes=b.subarray(o+4+start, end)
    files.set(k, packed?inflateSync(bytes,{maxOutputLength:size}):bytes)
    check(files.get(k).length===size, 'Bad map entry size')
  }
  return files
}

// The engine finds textures by basename using a shipped list, not by walking
// every directory on each startup. Extend copies of the local tables. Keep
// the original archive read-only and preserve unrelated table contents.
const tableNames=['files_list_header.cache','files_list_data.cache']
function readTables(archive) {
  const fd=openSync(archive,'r')
  try {
    const read=(offset,length)=>{
      const b=Buffer.alloc(length)
      check(readSync(fd,b,0,length,offset)===length,'Short read from base archive')
      return b
    }
    const index=read(0,8*1024*1024), n=index.readUInt32LE(), tables=new Map()
    check(n>0 && n<=131072,'Invalid base directory')
    let o=4
    for(let i=0;i<n;++i) {
      const length=index.readUInt32LE(o)
      check(length>0 && length<=1024,'Invalid base file name')
      const name=index.toString('latin1',o+4,o+4+length)
      o+=length+4
      tables.set(name,o)
      o+=24
    }
    check(index.readUInt32LE(o)===o+4,'Bad base directory size')
    return tableNames.map(name=>{
      const start=tables.get('data/'+name)
      check(start!==undefined, 'Missing Redux texture list')
      const size=index.readUInt32LE(start), packed=index.readUInt32LE(start+4)
      check(size>0 && size<=16*1024*1024 && packed<=size,'Invalid texture index size')
      const raw=read(o+4+Number(index.readBigUInt64LE(start+8)),packed||size)
      const bytes=packed?inflateSync(raw,{maxOutputLength:size}):raw
      check(bytes.length===size,'Bad texture index size')
      return bytes
    })
  } finally { closeSync(fd) }
}
function extendTables(archive,profile,output) {
  const [header,data]=readTables(archive)
  // These DDS assets have one mip level. Redux can display distant surfaces
  // as black while waiting for lower mip levels on its streaming path.
  const files=readdirSync(join(profile,'data/textures/nostream/dimobox'))
    .filter(x=>/^dm(?:fg|gm|sky)[a-z0-9_]*\.dds$/.test(x)).sort()
  const extra=Buffer.concat(files.map(x=>str('data\\textures\\nostream\\dimobox\\'+x)))
  let o=4,insert=-1
  const word=()=>{
    const len=header.readUInt32LE(o)
    o+=4+len
    return header.toString('latin1',o-len,o)
  }
  for(let i=0;i<header.readUInt32LE();i++) {
    const directory=word(), ext=word()
    const count=header.readUInt32LE(o+9), position=header.readUInt32LE(o+13)
    if(insert>=0)header.writeUInt32LE(position+extra.length,o+13)
    if(directory==='data\\' && ext==='*.dds' && header[o]===1) {
      check(insert<0,'Duplicate DDS table')
      insert=position
      for(let j=0;j<count;j++)insert+=4+data.readUInt32LE(insert)
      header.writeUInt32LE(count+files.length,o+9)
    }
    o+=17
  }
  check(insert>0 && insert<=data.length && o===header.length,'Invalid texture list')
  output(tableNames[1], Buffer.concat([data.subarray(0,insert),extra,data.subarray(insert)]))
  output(tableNames[0],header)
}

// BSP sky faces are intentionally omitted by the mesh importer. Supply an
// inward-facing dome, with an unlit daylight gradient and no Havok collider.
function skyDome() {
  const w=512,h=256,tex=Buffer.alloc(128+w*h*4)
  tex.write('DDS ')
  for(const [offset,value] of [[4,124],[8,0x100f],[12,h],[16,w],[20,w*4],[28,1],
    [76,32],[80,65],[88,32],[92,0xff0000],[96,0xff00],[100,0xff],[104,0xff000000],[108,0x1000]])
    tex.writeUInt32LE(value,offset)
  for(let j=0;j<h;j++) {
    const z=Math.cos(Math.PI*j/(h-1))
    const gradient=Math.max(0,z)**0.56
    const base=[214-145*gradient,229-98*gradient,242-44*gradient]
    for(let i=0;i<w;i++) {
      const lon=i*2*Math.PI/w
      let n=0
      for(let k=1;k<=32;k*=2)
        n+=Math.sin(lon*4*k+Math.sin(k*17*z))*Math.cos(29*k*z+Math.sin(lon*3*k))/(k**0.72)
      const cloud=Math.min(1,Math.max(0,2*n-0.15))*Math.max(0,z*(1-z))*2.2
      const off=128+(j*w+i)*4
      for(let c=0;c<3;c++)tex[off+2-c]=Math.round(base[c]+(250-base[c])*cloud)
      tex[off+3]=255
    }
  }
  const cols=48,rows=24, radius=2400
  const nv=(cols+1)*(rows+1),vb=Buffer.alloc(32*nv),idx=[]
  const uv=new Float16Array(2)
  const pack=(x,y,z)=>[x,y,z].reduce((a,c,i)=>a+(Math.round((1+c)*511.5)<<(10*i)),0xc0000000)>>>0
  for(let j=0;j<=rows;j++)for(let i=0;i<=cols;i++){
    const point=j*(cols+1)+i,o=point*32
    const yaw=2*Math.PI*i/cols,pitch=Math.PI*j/rows
    const x=Math.cos(yaw)*Math.sin(pitch), y=Math.sin(yaw)*Math.sin(pitch), z=Math.cos(pitch)
    vb.writeFloatLE(radius*x,o); vb.writeFloatLE(radius*y,o+4); vb.writeFloatLE(radius*z,o+8)
    vb.writeUInt32LE(pack(-Math.sin(yaw),Math.cos(yaw),0),o+12)
    vb.writeUInt32LE(0xffffffff,o+16); vb.writeUInt32LE(pack(-x,-y,-z),o+20)
    uv[0]=i/cols;uv[1]=0.005+0.99*j/rows
    vb.set(new Uint8Array(uv.buffer),o+24)
    if(i===cols || j===rows)continue
    if(j>0)idx.push(point,point+1,point+cols+1)
    if(j+1<rows)idx.push(point+1,point+cols+2,point+cols+1)
  }
  const bounds=Buffer.alloc(24)
  for(let i=0;i<6;i++)bounds.writeFloatLE(i<3?-radius:radius,i*4)
  return {vb,ib:Buffer.from(new Uint16Array(idx).buffer),tex,bounds,nv,ni:idx.length}
}

// Optional ground navigation. Sample the highest walkable outdoor surface
// at the corners and centre of each grid cell. Reject steep steps, walls,
// low ceilings and small disconnected patches. Redux constructs waypoint
// links for this v1 mesh itself. Multiple stacked floors are not modelled.
function navigation(id,rh,parts,vc) {
  const flat=id==='gm_flatgrass'
  const coordinate=(n,axis)=>flat?
    [18,49][axis]+Math.sign(n)*(Math.min(14,Math.abs(n))*2+Math.max(0,Math.abs(n)-14)*18):
    [-57,96][axis]+n*2.5
  const r=flat?34:52, size=2*r
  const coords=[0,1].map(axis=>Array.from({length:size+1},(_,i)=>coordinate(i-r,axis)))
  const [xs,ys]=coords
  const grid=Array.from({length:size*size},()=>[])
  const point=idx=>[0,4,8].map(k=>rh.readFloatLE(16+32*idx+k))
  const orient=(a,b,x,y)=>(b[0]-a[0])*(y-a[1])-(b[1]-a[1])*(x-a[0])
  let visits=0
  for(const {v0,t0,ni} of parts)for(let t=t0;t<t0+ni;t+=3) {
    const [a,b,c]=[0,1,2].map(j=>point(v0+rh.readUInt16LE(16+vc*32+(t+j)*2)))
    const lower=Math.min(a[2],b[2],c[2]),upper=Math.max(a[2],b[2],c[2])
    if(upper<126 || lower>154)continue
    const x0=Math.min(a[0],b[0],c[0]),x1=Math.max(a[0],b[0],c[0])
    const y0=Math.min(a[1],b[1],c[1]),y1=Math.max(a[1],b[1],c[1])
    const area=orient(a,b,c[0],c[1])
    const tr={a,b,c,area,lower,upper}
    for(let j=0;j<size && ys[j]<=y1;j++) {
      if(ys[j+1]<y0)continue
      for(let i=0;i<size && xs[i]<=x1;i++) {
        if(xs[i+1]<x0)continue
        check(++visits<=3000000,'Navigation geometry too complex')
        grid[j*size+i].push(tr)
      }
    }
  }
  function height(list,x,y) {
    let z=-Infinity,ceiling=Infinity
    for(const {a,b,c,area} of list) {
      if(Math.abs(area)<1e-6)continue
      const u=orient(b,c,x,y)/area,v=orient(c,a,x,y)/area,w=1-u-v
      if(Math.min(u,v,w)<-1e-5)continue
      const h=u*a[2]+v*b[2]+w*c[2]
      if(area>0 && h>=126 && h<=151)z=Math.max(z,h)
      if(area<0 && h>z && h>126)ceiling=Math.min(ceiling,h)
    }
    return ceiling>z && ceiling-z<1.9?-Infinity:z
  }
  const corners=new Float32Array((size+1)**2).fill(-Infinity)
  const valid=new Uint8Array(size**2)
  const index=(x,y)=>y*(size+1)+x
  for(let y=0;y<=size;y++)for(let x=0;x<=size;x++) {
    const list=grid[Math.min(y,size-1)*size+Math.min(x,size-1)]
    corners[index(x,y)]=height(list,xs[x],ys[y])
  }
  for(let y=0;y<size;y++)for(let x=0;x<size;x++) {
    const cell=y*size+x,list=grid[cell],a=index(x,y)
    const center=height(list,(xs[x]+xs[x+1])/2,(ys[y]+ys[y+1])/2)
    if(!Number.isFinite(center) || [a,a+1,a+size+1,a+size+2].some(k=>Math.abs(corners[k]-center)>0.72))continue
    if(list.some(t=>Math.abs(t.area)<1e-5 && t.upper>center+0.38 && t.lower<center+1.85))continue
    valid[cell]=1
  }
  const verts=[],triangles=[]
  for(let seed=0;seed<valid.length;seed++) {
    if(!valid[seed])continue
    const queue=[seed]
    valid[seed]=0
    for(let k=0;k<queue.length;k++) {
      const curr=queue[k],x=curr%size
      for(const next of [x===0?-1:curr-1,x===size-1?-1:curr+1,curr-size,curr+size])
        if(valid[next]){valid[next]=0;queue.push(next)}
    }
    if(queue.length<8)continue
    const lookup=new Map()
    const vertex=(x,y)=>{
      const key=index(x,y)
      if(!lookup.has(key)) {
        lookup.set(key,verts.length/3)
        verts.push(xs[x],ys[y],corners[key]+0.09)
      }
      return lookup.get(key)
    }
    for(const cell of queue) {
      const x=cell%size,y=Math.floor(cell/size)
      const a=vertex(x,y),b=vertex(x+1,y),c=vertex(x+1,y+1),d=vertex(x,y+1)
      triangles.push(a,b,c,a,c,d)
    }
  }
  check(triangles.length>0 && triangles.length/3<32768 && verts.length/3<32768,'Invalid navigation mesh')
  const bytes=Buffer.alloc(8+verts.length*4+triangles.length*2)
  bytes.writeUInt32LE(1)
  bytes.writeUInt16LE(verts.length/3,4)
  verts.forEach((v,i)=>bytes.writeFloatLE(v,6+i*4))
  const o=6+verts.length*4
  bytes.writeUInt16LE(triangles.length/3,o)
  triangles.forEach((v,i)=>bytes.writeUInt16LE(v,o+2+i*2))
  return bytes
}

// Source renders its miniature skyline in a separate pass. In Redux the
// backdrop and the playable perimeter share a depth buffer. Move the former
// outwards together with its trim. Leave indoor scenery and all colliders put.
function expandBackdrop(rh, v, nv, bounds) {
  // Construct's perimeter in Pad coordinates. Ramp to the full clearance
  // inside the boundary, then translate rigidly to keep the outer seams shut.
  const sides=[[-146.147,34.295],[-33.752,224.718]]
  for(let axis=0;axis<2;axis++) {
    const [lo,hi]=sides[axis]
    const adjust=(buf,p)=>{
      const x=buf.readFloatLE(p)
      const delta=Math.max(-1,Math.min(0,(x-lo-4)/4))
                 +Math.max(0,Math.min(1,(x-hi+4)/4))
      buf.writeFloatLE(x+.65*delta,p)
    }
    for(let i=v;i<v+nv;i++)adjust(rh,16+32*i+4*axis)
    adjust(bounds,4*axis)
    adjust(bounds,12+4*axis)
  }
}

// Use the original Pad spawn so its built-in player setup is usable in
// either map. Terrain coordinates in the stock archive remain untouched.
export function convert(input, profile, archive=join(profile,'pc_arch_level2.bin'), navmesh=false) {
  const id=basename(input).match(/^pc_arch_dimobox_(gm_construct|gm_flatgrass)\.bin$/i)?.[1]?.toLowerCase()
  check(id, 'Expected a converted Dimobox gm_construct or gm_flatgrass archive')
  check(existsSync(archive),'Missing pc_arch_level2.bin for Redux texture index')
  const files=unpack(input,id), rh=files.get(id+'.rhm'), mh=files.get(id+'.metabin')
  const spawn=files.get('data/scripts/gameplay/levels/'+id+'/level.nut')?.toString('ascii')
    .match(/Position\s*=\s*::Vector\(\s*([-0-9., e]+)\s*\)/)?.[1].split(',').map(Number)
  check(spawn?.length===3 && spawn.every(x=>Number.isFinite(x) && Math.abs(x)<1024),'Invalid start')
  const offset=[5.03403,63.8855,140.617].map((x,i)=>x-spawn[i])
  const ic=mh.readUInt32LE(28),vc=mh.readUInt32LE(32),n=mh.readUInt32LE(36)
  check(rh.toString('latin1',0,4)==='RHM ' && ic>0 && vc>0 && ic%3===0 && rh.length===16+vc*32+ic*2 &&
    n>0 && n<=32000, 'Invalid mesh')
  mh.fill(0,16,28)
  rh.fill(0,12,16)
  const position=(b,p)=>{
    for(let i=0;i<3;i++) {
      const x=b.readFloatLE(p+4*i)
      check(Number.isFinite(x) && Math.abs(x)<=8192,'Invalid position')
      b.writeFloatLE(x+offset[i],p+4*i)
    }
  }
  for(let v=0;v<vc;v++) position(rh,16+v*32)
  rh.writeUInt32LE(3,4)
  mh.write('MTBI')
  mh.writeUInt32LE(1,4)
  const mats=[], objects=[], records=[], resources=new Map()
  const sky=skyDome()
  const parts=[]
  const segments=[]
  let o=40,v=0,t=0
  for(let i=0;i<n;++i) {
    const len=mh.readUInt32LE(o), name=mh.toString('latin1',o+4,o+4+len)
    check(len<=96 && /^dm(fg|gm)p?_[a-z0-9_]+$/.test(name),'Invalid material ID')
    o+=4+len
    position(mh,o);position(mh,o+12)
    // Thin walls can have zero-volume bounds. Pad the render/culling bounds only.
    for(let k=0;k<12;k+=4){
      mh.writeFloatLE(mh.readFloatLE(o+k)-.06,o+k)
      mh.writeFloatLE(mh.readFloatLE(o+12+k)+.06,o+12+k)
    }
    const nv=mh.readUInt32LE(o+36), ni=3*mh.readUInt32LE(o+32)
    check(v===mh.readUInt32LE(o+24) && t===mh.readUInt32LE(o+28) && nv>=3 && nv<=65535 &&
      ni>=3 && v+nv<=vc && t+ni<=ic,
      'Invalid mesh segment')
    for(let k=t;k<t+ni;k++) check(rh.readUInt16LE(16+32*vc+k*2)<nv,'Invalid mesh index')
    mh.writeUInt32LE(0xdeaddead,o+40)
    const material=files.get('materials/'+name+'.mat')
    check(material?.length>0 && material.length<=8192, 'Missing or invalid material '+name)
    const source=material.toString('ascii')
    const solid=!/^PhysicsCollisionGroup\s*=\s*"0"/m.test(source)
    const bounds=mh.subarray(o,o+24)
    if(id==='gm_construct' && !solid)expandBackdrop(rh,v,nv,bounds)
    const grass=id==='gm_flatgrass' && solid && name.startsWith('dmfg_grass_')
    segments.push({name,len,o,bounds,nv,ni,source,solid,grass,v,t})
    v+=nv; t+=ni; o+=44
  }
  check(o===mh.length && v===vc && t===ic,'Mesh metadata mismatch')

  // BSP leaves interleave the field with parts of the spawn platform.
  // Group the field first so even isolated patches stay visible at grazing
  // angles. Keep each vertex/index pair together and preserve winding.
  if(id==='gm_flatgrass') {
    segments.sort((a,b)=>Number(b.grass)-Number(a.grass))
    const original=Buffer.from(rh), split=16+32*vc
    v=0; t=0
    for(const s of segments) {
      original.copy(rh,16+32*v,16+32*s.v,16+32*(s.v+s.nv))
      original.copy(rh,split+2*t,split+2*s.t,split+2*(s.t+s.ni))
      mh.writeUInt32LE(v,s.o+24)
      mh.writeUInt32LE(t,s.o+28)
      v+=s.nv; t+=s.ni
    }
  }
  let batch=null
  v=0; t=0
  for(const {name,len,o,bounds,nv,ni,source,solid,grass} of segments) {
    mh.writeUInt32LE(vc+sky.nv-v,o+36)
    if(grass && batch?.name===name && v+nv-batch.v<=65535) {
      for(let k=t;k<t+ni;k++) {
        const p=16+32*vc+k*2
        rh.writeUInt16LE(rh.readUInt16LE(p)+v-batch.v,p)
      }
      for(let k=0;k<24;k+=4) {
        const merge=k<12?Math.min:Math.max
        batch.bounds.writeFloatLE(merge(batch.bounds.readFloatLE(k),bounds.readFloatLE(k)),k)
      }
      mh.writeUInt32LE((t+ni-batch.t)/3,batch.o+32)
      if(navmesh)parts.at(-1).ni+=ni
      v+=nv; t+=ni
      continue
    }
    batch=grass?{name,v,t,o,bounds}:null
    records.push(mh.subarray(o-4-len,o+44))
    if(navmesh && solid && !/^Name\s*=\s*"water"/m.test(source))parts.push({v0:v,t0:t,ni})
    v+=nv; t+=ni
    // Stock level MTBI records carry diffuse texture bindings separately
    // from the .mat shader parameters. A section is one cullable object.
    const diffuse=name+'_d',normal=name+'_n'
    const tex=files.get('textures/'+diffuse+'.dds')
    checkTexture(tex,name)
    resources.set('textures/nostream/dimobox/'+diffuse+'.dds',tex)
    const bindings=[str('Diffuse'),str(diffuse)]
    const bump=files.get('textures/'+normal+'.dds')
    if(bump) {
      checkTexture(bump,normal)
      resources.set('textures/nostream/dimobox/'+normal+'.dds',bump)
      bindings.push(str('Normal'),str(normal))
    }
    // Whitelist converter flags only. Never copy a .mat text file to Redux.
    const options=['[Options]']
    if(!solid)options.push('PhysicsCollisionGroup = 0','ShadowCasterLocal = 0','ShadowCaster = 0')
    if(/^Lighting\s*=\s*"0"/m.test(source))options.push('Lighting = 0')
    options.push('[Shader]','Name = "opaque"','fSpecularMultiplier = 0.09')
    if(/^CustomParams\s*=\s*"USE_ALPHA_TEST"/m.test(source))
      options.push('CustomParams = "USE_ALPHA_TEST"','fAlphaTest = 0.45')
    resources.set('levels/'+id+'/materials/'+name+'.mat',Buffer.from(options.join('\r\n')+'\r\n'))
    bindings.push(str('Material'),str(name))
    mats.push(Buffer.alloc(10),uint(bindings.length/2),...bindings)
    // A # prefix excludes decorative skybox islands from the Havok bake.
    objects.push(str((solid?'':'#')+'dm_'+(records.length-1)),bounds,uint(records.length-1),uint(1),uint(0))
  }
  const skyName='sky_mid3',skyDiffuse='dmsky_day_d'
  resources.set('textures/nostream/dimobox/'+skyDiffuse+'.dds',sky.tex)
  resources.set('levels/'+id+'/materials/'+skyName+'.mat',Buffer.from(
    '[Options]\r\nLighting = 0\r\nShadowCaster = 0\r\nShadowCasterLocal = 0\r\nFogReceiver = 0\r\n'+
    'BlockSunShafts = 0\r\nPhysicsCollisionGroup = 0\r\n[Shader]\r\nName = "opaque"\r\n'))
  mats.push(Buffer.alloc(10),uint(2),str('Diffuse'),str(skyDiffuse),str('Material'),str(skyName))
  objects.push(str('#dm_sky'),sky.bounds,uint(records.length),uint(1),uint(0))
  const skyTag=Buffer.concat([str(skyName),sky.bounds,uint(vc),uint(ic),uint(sky.ni/3),uint(sky.nv),uint(0xdeaddead)])
  const split=16+32*vc
  const meshData=Buffer.concat([rh.subarray(0,split),sky.vb,rh.subarray(split),sky.ib])
  meshData.writeUInt32LE(crc32(meshData.subarray(16)),8)
  mh.writeUInt32LE(ic+sky.ni,28);mh.writeUInt32LE(vc+sky.nv,32);mh.writeUInt32LE(records.length+1,36)
  const output=(relative,data)=>{
    const dst=join(profile,'data',relative)
    mkdirSync(join(dst,'..'),{recursive:true})
    const tmp=dst+'.'+process.pid+'.tmp'
    writeFileSync(tmp,data,{flag:'wx'})
    renameSync(tmp,dst)
    return dst
  }
  const root='levels/'+id+'/'+id
  if(navmesh)resources.set(root+'.navmesh',navigation(id,rh,parts,vc))
  for(const [key,data] of resources) output(key,data)
  const mesh=output(root+'.rhm',meshData)
  const stamp=Date.UTC(2026,0,1)/1000
  utimesSync(mesh,stamp,stamp)
  mh.writeBigUInt64LE((BigInt(stamp)+11644473600n)*10000000n,8)
  output(root+'.metabin', Buffer.concat([mh.subarray(0,40),...records,skyTag,uint(records.length+1),...mats,uint(records.length+1),...objects,Buffer.alloc(1)]))
  extendTables(archive,profile,output)
  return {mesh:'data/'+root, spawn:[5.03403,63.8855,140.617], vertices:vc+sky.nv,
    triangles:(ic+sky.ni)/3, sections:records.length+1, navmesh}
}

if (process.argv[1] && resolve(process.argv[1])===fileURLToPath(import.meta.url)) {
  const args=process.argv.slice(2)
  const [input,profile,archive]=args.filter(v=>v!=='--navmesh')
  check(input && profile,'node redux_maps.mjs <pc_arch_dimobox_gm_*.bin> <ModsGame profile> [pc_arch_level2.bin] [--navmesh]')
  console.log(JSON.stringify(convert(input,profile,archive,args.includes('--navmesh'))))
}
