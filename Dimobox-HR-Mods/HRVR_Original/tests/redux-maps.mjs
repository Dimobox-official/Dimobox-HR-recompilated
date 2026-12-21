// Read-only regression check against the two locally imported Redux maps.
import {readFileSync} from 'node:fs'
import {join} from 'node:path'
import assert from 'node:assert/strict'

const root=process.argv[2] || 'ModsGame'
function scan(map,visit) {
  const file=join(root,'data','levels',map,map)
  const meta=readFileSync(file+'.metabin'), mesh=readFileSync(file+'.rhm')
  const count=meta.readUInt32LE(36),nv=meta.readUInt32LE(32),ni=meta.readUInt32LE(28)
  const start=16+32*nv
  assert.equal(mesh.length,start+ni*2)
  let pos=40,indices=0
  for(let i=0;i<count;i++) {
    const n=meta.readUInt32LE(pos),name=meta.toString('ascii',pos+4,pos+4+n)
    pos+=4+n
    const box=Array.from({length:6},(_,k)=>meta.readFloatLE(pos+4*k))
    const base=meta.readUInt32LE(pos+24),end=indices+3*meta.readUInt32LE(pos+32)
    assert.equal(meta.readUInt32LE(pos+28),indices)
    const next=pos+44
    const limit=i+1===count?nv:meta.readUInt32LE(next+4+meta.readUInt32LE(next)+24)
    assert.ok(base<limit && limit<=nv)
    const point=()=>{
      const index=base+mesh.readUInt16LE(start+2*indices++)
      assert.ok(index<limit,name+' index outside section')
      return [0,1,2].map(k=>{
        const x=mesh.readFloatLE(16+32*index+4*k)
        assert.ok(x>=box[k]-.001 && x<=box[k+3]+.001,name+' outside bounds')
        return x
      })
    }
    const triangles=[]
    while(indices<end)triangles.push([point(),point(),point()])
    visit(name,triangles)
    pos=next
  }
  assert.equal(indices,ni)
  assert.equal(meta.readUInt32LE(pos),count)
}

let sheets=0,area=0
scan('gm_flatgrass',(name,triangles)=>{
  if(name!=='dmfg_grass_0')return
  sheets++
  for(const [a,b,c] of triangles)
    area+=((b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]))/2
})
assert.equal(sheets,1,'playable grass must be culled together')
assert.ok(Math.abs(area-607299)<2,'incorrect grass area after reindexing')

const sides=[[0,-146.147,-1],[0,34.295,1],[1,-33.752,-1],[1,224.718,1]]
const seen=sides.map(()=>[false,false])
scan('gm_construct',(name,triangles)=>{
  const background=name==='dmgm_concrete_21'
  if(!background && !name.startsWith('dmgm_wall_'))return
  for(const tri of triangles) sides.forEach(([axis,plane,sign],i)=>{
    const d=tri.map(p=>(p[axis]-plane)*sign)
    if(Math.max(...d)-Math.min(...d)>.001)return
    if(background) {
      assert.ok(Math.abs(d[0])>.01,'coplanar background on side '+i)
      if(d[0]>.6 && d[0]<.7)seen[i][1]=true
    } else if(Math.abs(d[0])<.001)seen[i][0]=true
  })
})
assert.ok(seen.every(pair=>pair.every(Boolean)),'missing wall or backdrop '+JSON.stringify(seen))
console.log('Verified map bounds, indices, grass area and all four perimeter walls')
