// Daily snapshots. Keep referenced blobs outside the live upload directory.
const fs=require('node:fs/promises'),path=require('node:path'),crypto=require('node:crypto')
const {createReadStream}=require('node:fs')
const tables=['members','games','proposals','stars','reviews','history','progress','profiles','factors','contacts','library','save_log','notices','reports','badges','earned','scores','audit','recovery_codes','avatars','screenshots','versions','daily_downloads','players']
async function digest(file){
 const h=crypto.createHash('sha256')
 for await(const b of createReadStream(file))h.update(b)
 return h.digest('hex')
}
function blobs(data){
 const set=new Set(data.progress.concat(data.save_log||[]).map(x=>x.digest))
 for(const row of data.screenshots||[])set.add(row.digest)
 for(const x of [...data.games,...data.proposals,...(data.versions||[])]){
  const m=typeof x.listing==='string'?JSON.parse(x.listing):x.listing
  set.add(m.sha256);set.add(m.coverHash)
 }
 return set
}
async function snapshot(db,base,manual=false){
 const dir=path.join(base,'backups'),date=new Date().toISOString().slice(0,10)+(manual?'-'+Date.now():'')
 await fs.mkdir(dir,{recursive:true})
 const output=path.join(dir,date+'.json')
 try{await fs.access(output);return}catch{}
 const connection=await db.getConnection(),data={}
 try{
  await connection.query('SET TRANSACTION ISOLATION LEVEL REPEATABLE READ')
  await connection.query('START TRANSACTION WITH CONSISTENT SNAPSHOT')
  for(const table of tables)data[table]=(await connection.query({sql:'SELECT * FROM '+table,dateStrings:true}))[0]
  await connection.commit()
 }catch(e){await connection.rollback();throw e}finally{connection.release()}
 const archive=path.join(dir,'files')
 await fs.mkdir(archive,{recursive:true})
 for(const id of blobs(data)){
  if(!/^[0-9a-f]{64}$/.test(id))throw Error('Invalid blob ID')
  const copy=path.join(archive,id)
  try{if(await digest(copy)===id)continue}catch{}
  await fs.copyFile(path.join(base,'storage',id),copy+'.part')
  if(await digest(copy+'.part')!==id)throw Error('Invalid snapshot content')
  await fs.rename(copy+'.part',copy)
 }
 await fs.writeFile(output+'.part',JSON.stringify({schema:1,date,data}),{mode:0o600})
 await fs.rename(output+'.part',output)
 if(manual)console.log(date)
}
async function restore(db,base,date){
 if(!/^\d{4}-\d\d-\d\d(-\d{13})?$/.test(date))throw Error('Use YYYY-MM-DD')
 const folder=path.join(base,'backups')
 const {schema,data}=JSON.parse(await fs.readFile(path.join(folder,date+'.json'),'utf8'))
 if(schema!==1)throw Error('Unknown schema')
 const conn=await db.getConnection()
 try{
  await conn.beginTransaction()
  for(const t of [...tables,'sessions'])if((await conn.query('SELECT 1 FROM '+t+' LIMIT 1'))[0].length)throw Error('Restore requires empty database')
  for(const id of blobs(data)){
   if(!/^[0-9a-f]{64}$/.test(id)||await digest(path.join(folder,'files',id))!==id)throw Error('Missing content')
   await fs.copyFile(path.join(folder,'files',id),path.join(base,'storage',id))
  }
  for(const t of tables)for(const row of (data[t]||[])){
   if(row.listing&&typeof row.listing!=='string')row.listing=JSON.stringify(row.listing)
   await conn.query('INSERT INTO '+t+' SET ?',row)
  }
  await conn.commit()
 }catch(e){await conn.rollback();throw e}finally{conn.release()}
}
module.exports={snapshot,restore}