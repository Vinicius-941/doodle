const zip=require('yauzl'),crypto=require('node:crypto'),fs=require('node:fs'),{promisify}=require('node:util')
const sha=b=>crypto.createHash('sha256').update(b).digest('hex')
const valid=id=>typeof id==='string'&&/^[a-zA-Z0-9_-]{1,64}$/.test(id)&&!/^(aux|con|nul|prn|com\d|lpt\d)$/i.test(id)
function must(v){if(!v)throw Object.assign(Error('Pacote inválido'),{status:400})}
async function verify(path,save){
 const z=await promisify(zip.open)(path,{lazyEntries:true,strictFileNames:true})
 const files=new Map(),unique=new Set(),keep={},cap=save?33554432:134217728
 let total=0
 try{
 await new Promise((resolve,reject)=>{
 z.on('error',reject).on('end',resolve).on('entry',e=>{
 ;(async()=>{
 const name=e.fileName
 must(files.size<4096&&!unique.has(name.toLowerCase())&&name.length<=220&&!/[\x00-\x1f\\:*?"<>|]|(^|\/)\.{1,2}(\/|$)|[ .]($|\/)|\.(exe|bat|cmd|dll|ps1|doo|sav|lnk|so|scr|com)$/i.test(name)&&!e.isEncrypted()&&(e.externalFileAttributes>>>28)!==10)
 unique.add(name.toLowerCase())
 const chunks=[],hash=crypto.createHash('sha256');let n=0
 const load=['dgame.json','dsave.json','icon.png','info.txt','manifesto.sha256','jogo.doobc'].includes(name)
 const limit=name==='jogo.doobc'?12582912:name==='icon.png'?1048576:name==='info.txt'?16384:load?2097152:cap
 must(e.uncompressedSize<=limit&&total+e.uncompressedSize<=cap+2097152)
 const stream=await promisify(z.openReadStream.bind(z))(e)
 for await(const b of stream){n+=b.length;total+=b.length;must(n<=limit&&total<=cap+2097152);hash.update(b);if(load)chunks.push(b)}
 must(n===e.uncompressedSize);files.set(name,{bytes:n,sha256:hash.digest('hex')});if(load)keep[name]=Buffer.concat(chunks)
 z.readEntry()
 })().catch(reject)
 });z.readEntry()
 })
 }finally{z.close()}
 if(save){
 const s=JSON.parse(keep['dsave.json']),p=files.get('payload')
 must(files.size===2&&s.id===save&&s.format===1&&s.schema===1&&p.bytes===s.bytes&&p.sha256===s.sha256&&s.bytes<=cap)
 return
 }
 const m=JSON.parse(keep['dgame.json']),icon=keep['icon.png']
 must(valid(m.id)&&m.format===1&&m.runtime==='0.5'&&m.width===640&&m.height===360&&m.entry==='jogo.doobc'&&m.bytecode===1&&m.cover==='icon.png'&&JSON.stringify(m.permissions)==='["save"]')
 must(keep['jogo.doobc'].subarray(0,8).toString('hex')==='444f4f4243000100'&&icon.subarray(0,8).toString('hex')==='89504e470d0a1a0a'&&icon.readUInt32BE(16)<2048&&icon.readUInt32BE(20)<2048)
 files.delete('dgame.json');must(Object.keys(m.files).length===files.size)
 for(const [k,v] of files)must(m.files[k]?.bytes===v.bytes&&m.files[k]?.sha256===v.sha256)
 files.delete('manifesto.sha256')
 for(const line of keep['manifesto.sha256'].toString().trimEnd().split(/\r?\n/)){const k=line.slice(66);must(files.has(k)&&line===files.get(k).sha256+'  '+k);files.delete(k)}
 must(!files.size)
 const info=keep['info.txt'].toString().split(/\r?\n/),field=k=>(info.find(l=>l.startsWith(k+':'))||'').slice(k.length+1).trim()
 must(m.title===field('titulo')&&m.version===field('versao')&&m.title&&m.version&&m.title.length<=100&&m.version.length<=32&&!/[\t\r\n]/.test(m.title+m.version))
 return {icon,listing:{id:m.id,title:m.title,version:m.version,description:field('descricao').slice(0,512),coverHash:sha(icon),bytes:fs.statSync(path).size,sha256:sha(fs.readFileSync(path))}}
}
module.exports={verify,sha,valid}