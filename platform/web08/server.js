const express=require('express'),mysql=require('mysql2/promise'),fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),multer=require('multer'),helmet=require('helmet'),{rateLimit}=require('express-rate-limit')
const {verify,sha,valid}=require('./verify')
const base=process.env.DOODLE_HOME||path.join(process.env.LOCALAPPDATA,'Doodle08')
const store=path.join(base,'storage'),portal=path.resolve(__dirname,'../portal'),bundle=path.join(base,'public')
fs.mkdirSync(store,{recursive:true})
const cloud=!!process.env.DOODLE_SOCKET
const db=mysql.createPool(cloud?{socketPath:process.env.DOODLE_SOCKET,user:'doodle',database:'doodle08',password:fs.readFileSync('/run/secrets/db','utf8').trim(),connectionLimit:8}:{host:'127.0.0.1',port:3307,serverPublicKey:fs.readFileSync(path.join(base,'db/public_key.pem'),'utf8'),user:'doodle',password:fs.readFileSync(path.join(base,'app.key'),'utf8').trim(),database:'doodle08',connectionLimit:8})
const q=async(sql,...p)=>(await db.execute(sql,p))[0],one=async(...p)=>(await q(...p))[0]
const rand=()=>crypto.randomBytes(32).toString('hex')
const pass=async(s,salt=rand())=>salt+':'+(await require('node:util').promisify(crypto.scrypt)(s,salt,32)).toString('hex')
function check(ok,msg='Dados inválidos',status=400){if(!ok)throw Object.assign(Error(msg),{status,public:true})}
const app=express()
app.get('/api/health',async(r,s)=>{try{await q('SELECT 1');s.json({ok:true,api:'0.3.0'})}catch{s.status(503).json({ok:false})}})
app.disable('x-powered-by')
app.use(helmet({strictTransportSecurity:false,contentSecurityPolicy:{directives:{upgradeInsecureRequests:null,frameAncestors:["'none'"],scriptSrc:["'self'"]}}}))
app.use((r,s,next)=>{
 const remote=['omniconvert.tech','doodle.omniconvert.tech'].includes(r.headers.host)
 const origin='https://'+r.headers.host
 if(!remote&&!['127.0.0.1:17808','localhost:17808'].includes(r.headers.host))return s.sendStatus(403)
 r.remoteSite=remote
 if(remote&&r.headers['x-forwarded-proto']!=='https'){
   if(['GET','HEAD'].includes(r.method))return s.redirect(308,origin+r.originalUrl)
   return s.sendStatus(403)
 }
 if(r.method!=='GET'&&r.method!=='HEAD'&&r.get('Origin')!==(remote?origin:'http://'+r.headers.host)&&!/^Bearer [a-f0-9]{64}$/.test(r.get('authorization')||''))return s.sendStatus(403)
 s.set('Cache-Control','no-store');next()
})
const limit=n=>rateLimit({windowMs:60000,limit:n,keyGenerator:r=>r.remoteSite?r.get('cf-connecting-ip')||'edge':'pc',validate:false})
app.use((r,s,next)=>{if(r.path.startsWith('/api/'))s.set('Cache-Control','private, no-store');next()})
app.use(limit(360),express.json({limit:'8kb'}),async(r,s,next)=>{
 r.device=!!r.get('authorization');const tok=r.device?r.get('authorization').slice(7):r.headers.cookie?.match(/(?:^|; )doodle=([a-f0-9]{64})/)?.[1]
 if(tok){r.token=sha(tok);r.user=await one('SELECT id,username,moderator FROM members JOIN sessions ON members.id=sessions.member WHERE token=? AND expires>NOW() AND (device IS NOT NULL)=?',r.token,Number(r.device))}
 if(r.user){
  const slot=String(r.get('X-Doodle-Profile')||r.query.player||'0')
  check(/^[0-7]$/.test(slot),'Perfil inválido')
  r.slot=Number(slot);r.actor=r.slot?-(r.user.id*8+r.slot):r.user.id
  if(r.slot)await q('INSERT IGNORE INTO players(owner,slot,actor,nickname) VALUES(?,?,?,?)',r.user.id,r.slot,r.actor,'P'+(r.slot+1))
 }
 next()
})
function auth(r,s,next){check(r.user,'Entre na sua conta',401);next()}
function browser(r,s,next){check(!r.device,'Use o navegador',403);auth(r,s,next)}
function admin(r,s,next){check(!r.device&&r.user?.moderator,'Apenas moderação',403);next()}
async function game(id){check(valid(id));let g=await one('SELECT * FROM games WHERE id=?',id);check(g&&g.id===id,'Jogo ausente',404);return g}
app.post('/api/account',limit(12),async(r,s)=>{
 const {name,password,create}=r.body
 check(typeof name==='string'&&/^[a-zA-Z0-9_-]{3,24}$/.test(name)&&typeof password==='string'&&password.length>=10&&password.length<=128,'Use nome de 3 a 24 letras sem acento, números, _ ou - e senha de 10 a 128 caracteres')
 if(create)await q('INSERT INTO members(username,pass) VALUES(?,?)',name,await pass(password))
 const user=await one('SELECT * FROM members WHERE username=?',name)
 const candidate=await pass(password,user?.pass.split(':')[0])
 check(user&&crypto.timingSafeEqual(Buffer.from(candidate),Buffer.from(user.pass)),'Login inválido',401)
 const factor=await one('SELECT * FROM factors WHERE member=?',user.id)
 if(factor){
  const token=String(r.body.otp||'').trim()
  if(token.length===32){
   check((await q('DELETE FROM factors WHERE member=? AND recovery=?',user.id,sha(token))).affectedRows===1,'Código inválido',401)
   await q('DELETE FROM sessions WHERE member=?',user.id)
  }else{
   const step=Math.floor(Date.now()/30000)
   check(/^\d{6}$/.test(token)&&(await require('otplib').verify({secret:factor.secret,token})).valid&&
   (await q('UPDATE factors SET lastStep=? WHERE member=? AND lastStep<?',step,user.id,step)).affectedRows,'Informe o código atual do autenticador',401)
  }
 }
 const token=rand();await q('INSERT INTO sessions VALUES(?,?,NULL,DATE_ADD(NOW(),INTERVAL 14 DAY))',sha(token),user.id)
 s.cookie('doodle',token,{httpOnly:true,sameSite:'lax',secure:r.remoteSite,maxAge:1209600000});s.json({ok:true})
})
app.post('/api/logout',auth,async(r,s)=>{await q('DELETE FROM sessions WHERE token=?',r.token);s.clearCookie('doodle');s.json({ok:true})})
const {realtime,saveRevision}=require('./online')({app,db,q,one,auth,browser,admin,limit,check,game,store,base,sha,pass,rand,upload,verify})
app.get('/api/console',auth,async(r,s)=>{
 const label=String(r.get('X-Doodle-Name')||'')
 if(r.device&&/^[a-zA-Z0-9_-]{1,100}$/.test(label)){
  const name=Buffer.from(label,'base64url').toString('utf8').replace(/[\x00-\x1f]/g,'').slice(0,32)
  if(name)await q('INSERT INTO players(owner,slot,actor,nickname) VALUES(?,?,?,?) ON DUPLICATE KEY UPDATE nickname=?',r.user.id,r.slot,r.actor,name,name)
 }
 const info=await one('SELECT displayName,region,language FROM profiles WHERE member=?',r.user.id)
 const stats=await one("SELECT COUNT(*) devices FROM sessions WHERE member=? AND device IS NOT NULL AND expires>NOW()",r.user.id)
 s.json({username:r.user.username,...info,...stats,players:await q('SELECT slot,nickname FROM players WHERE owner=? ORDER BY slot',r.user.id)})
})
app.get('/api/me',async(r,s)=>{
 if(!r.user)return s.json({})
 const id=r.user.id;s.json({...r.user,stars:(await q('SELECT game FROM stars WHERE member=?',id)).map(x=>x.game),history:await q('SELECT game,version,created FROM history WHERE member=? ORDER BY created DESC',id),saves:await q('SELECT game,updated FROM progress WHERE member=?',r.actor),devices:await q('SELECT device,expires FROM sessions WHERE member=? AND device IS NOT NULL AND expires>NOW()',id)})
})
app.post('/api/devices',browser,async(r,s)=>{await q('DELETE FROM sessions WHERE member=? AND device IS NOT NULL',r.user.id);s.json({ok:true})})
const pairs=new Map()
app.get('/api/pair',limit(10),(r,s)=>{
 const code=crypto.randomBytes(5).toString('hex').toUpperCase(),key=rand()
 pairs.set(code,{key});setTimeout(()=>pairs.delete(code),300000).unref();s.json({code,key})
})
app.post('/api/pair',browser,(r,s)=>{
 let p=pairs.get(r.body.code);check(p&&!p.member,'Código expirado ou usado');p.member=r.user.id;s.json({ok:true})
})
app.get('/api/device/:code',async(r,s)=>{
 let p=pairs.get(r.params.code);check(p&&p.key===r.get('x-device-key'),'Código expirado')
 if(!p.member)return s.json({waiting:true})
 pairs.delete(r.params.code);const key=rand();await q('INSERT INTO sessions VALUES(?,?,?,DATE_ADD(NOW(),INTERVAL 90 DAY))',sha(key),p.member,'Doodle '+r.params.code.slice(-4));s.json({key})
})
async function releaseFor(r,l){
 if(l.id!=='quadrado'||l.version!=='0.6.0'||!/^Doodle\/(0\.8|0\.9\.[0-7])$/.test(r.get('User-Agent')||''))return l
 const prior=await one("SELECT listing FROM versions WHERE game='quadrado' AND version IN ('0.5','0.5.0') ORDER BY created DESC LIMIT 1")
 return prior?.listing||l
}
app.get('/catalog.json',async(r,s)=>s.vary('User-Agent').set('Cache-Control','no-store').json(await Promise.all((await q('SELECT listing FROM games ORDER BY id')).map(x=>releaseFor(r,x.listing)))))
app.get('/api/game/:id',async(r,s)=>{
 const g=await game(r.params.id);s.json({screens:await q('SELECT slot FROM screenshots WHERE game=? ORDER BY slot',g.id),downloads:g.downloads,reviews:await q('SELECT username,rating,body FROM reviews JOIN members ON member=id WHERE game=? ORDER BY reviews.created DESC LIMIT 60',g.id)})
})
app.post('/api/star/:id',browser,async(r,s)=>{
 const g=await game(r.params.id);await q(r.body.add?'INSERT IGNORE INTO stars VALUES(?,?)':'DELETE FROM stars WHERE member=? AND game=?',r.user.id,g.id);s.json({ok:true})
})
app.post('/api/review/:id',browser,async(r,s)=>{
 const g=await game(r.params.id),{rating,body}=r.body
 check(Number.isInteger(rating)&&rating>=1&&rating<=5&&typeof body==='string'&&body.length<=500)
 await q('REPLACE INTO reviews VALUES(?,?,?,?,NOW())',r.user.id,g.id,rating,body);s.json({ok:true})
})
app.post('/api/remove/:id',admin,async(r,s)=>{await q('DELETE FROM reviews WHERE game=? AND member=(SELECT id FROM members WHERE username=?)',r.params.id,r.body.name);s.json({ok:true})})
app.get(/^\/([a-zA-Z0-9_-]+)\.(png|dgame)$/,async(r,s,next)=>{
 if(r.params[0]==='passaro'&&r.params[1]==='png')return next()
 s.vary('User-Agent').set('Cache-Control','no-store')
 const g=await game(r.params[0]),l=await releaseFor(r,g.listing),pkg=r.params[1]==='dgame'
 const digest=pkg?l.sha256:l.coverHash
 if(r.get('X-Doodle-Object')==='describe'){
  check(/^[a-f0-9]{64}$/.test(digest))
  const bytes=fs.statSync(path.join(store,digest)).size
  return s.set('Cache-Control','no-store').json({digest,bytes})
 }
 if(pkg&&r.method==='GET'&&r.get('X-Doodle-Object')!=='fill'){await q('UPDATE games SET downloads=downloads+1 WHERE id=?',g.id);await q('INSERT INTO daily_downloads VALUES(?,UTC_DATE(),1) ON DUPLICATE KEY UPDATE total=total+1',g.id);if(r.user)await q('REPLACE INTO history VALUES(?,?,?,NOW())',r.user.id,g.id,l.version)}
 if(r.get('X-Doodle-Object')==='count')return s.status(204).end()
 if(r.get('X-Doodle-Object')==='fill'&&r.get('X-Doodle-Digest')!==digest)return s.sendStatus(409)
 if(pkg)s.attachment(g.id+'.dgame');else s.type('png')
 s.sendFile(path.join(store,pkg?l.sha256:l.coverHash))
})
function upload(mb){return multer({dest:store,limits:{files:1,fields:0,fileSize:mb*1024*1024}}).single('file')}
app.post('/api/upload',browser,limit(4),upload(80),async(r,s)=>{
 const file=r.file?.path;check(file)
 try{
 const {icon,listing:l}=await verify(file,false);l.author=r.user.username
 check(!['passaro','catalog','index','portal'].includes(l.id.toLowerCase()))
 const g=await one('SELECT * FROM games WHERE id=?',l.id)
 check(!g||(g.owner===r.user.id&&g.id===l.id&&g.listing.version!==l.version),'ID reservado ou versão repetida')
 check((await one("SELECT COUNT(*) AS n FROM proposals WHERE member=? AND status='pending'",r.user.id)).n<5,'Limite de propostas pendentes')
 fs.copyFileSync(file,path.join(store,l.sha256));fs.writeFileSync(path.join(store,l.coverHash),icon)
 await q('INSERT INTO proposals(member,game,listing) VALUES(?,?,?)',r.user.id,l.id,JSON.stringify(l));s.json({ok:true})
 }finally{fs.rmSync(file,{force:true})}
})
app.get('/api/studio',browser,async(r,s)=>s.json(await q("SELECT id,listing,status FROM proposals WHERE member=? OR (?=1 AND status='pending') ORDER BY id DESC LIMIT 100",r.user.id,r.user.moderator)))
app.post('/api/mod/:id',admin,async(r,s)=>{
 const p=await one("SELECT * FROM proposals WHERE id=? AND status='pending'",r.params.id);check(p)
 if(r.body.allow){
 await q('INSERT IGNORE INTO versions SELECT id,listing->>\'$.version\',listing,changed FROM games WHERE id=?',p.game)
 const old=await one('SELECT owner FROM games WHERE id=?',p.game)
 if(old){check(old.owner===p.member);await q('UPDATE games SET listing=?,changed=NOW() WHERE id=? AND owner=?',JSON.stringify(p.listing),p.game,p.member)}
 else{check((await one('SELECT COUNT(*) AS n FROM games')).n<100);await q('INSERT INTO games(id,owner,listing) VALUES(?,?,?)',p.game,p.member,JSON.stringify(p.listing))}
 }
 if(r.body.allow)await q('INSERT IGNORE INTO versions(game,version,listing) VALUES(?,?,?)',p.game,p.listing.version,JSON.stringify(p.listing))
 await q('INSERT INTO audit(member,event) VALUES(?,?)',r.user.id,(r.body.allow?'publish ':'reject ')+p.id)
 await q('UPDATE proposals SET status=? WHERE id=?',r.body.allow?'published':'rejected',p.id);s.json({ok:true})
})
app.post('/api/sync/:id',auth,limit(12),upload(33),async(r,s)=>{
 const file=r.file?.path;check(file)
 try{
  const g=await game(r.params.id),base=r.get('X-Doodle-Base')
  check(/^[a-f0-9]{64}$/.test(base||''));await verify(file,g.id)
  const hash=sha(fs.readFileSync(file));fs.copyFileSync(file,path.join(store,hash))
  const result=await saveRevision(r.actor,g.id,'default',hash,base)
  check(result.affectedRows===1,'Conflito de saves',409);s.json({ok:true})
 }finally{fs.rmSync(file,{force:true})}
})
app.post('/api/save/:id',auth,limit(12),upload(33),async(r,s)=>{
 const file=r.file?.path;check(file)
 try{const g=await game(r.params.id);await verify(file,g.id)
 const hash=sha(fs.readFileSync(file));fs.copyFileSync(file,path.join(store,hash))
 await saveRevision(r.actor,g.id,'default',hash);s.json({ok:true})
 }finally{fs.rmSync(file,{force:true})}
})
app.get('/api/head/:id',auth,async(r,s)=>{
 const row=await one('SELECT digest FROM progress WHERE member=? AND game=?',r.actor,r.params.id)
 check(row,'Save ausente',404);s.json(row)
})
app.get('/api/save/:id',auth,async(r,s)=>{
 const row=await one('SELECT digest FROM progress WHERE member=? AND game=?',r.actor,r.params.id);check(row&&valid(r.params.id),'Save ausente',404)
 s.download(path.join(store,row.digest),r.params.id+'.dsave')
})
app.get(/^\/updates\/([UD]\.manifest|Doodle-\d+\.\d+\.\d+[a-z]?-[UD]-Windows\.zip)$/, (r,s)=>{
 const f=path.join(base,'updates',r.params[0])
 if(!fs.existsSync(f))return s.sendStatus(404)
 s.set('Cache-Control','no-store').sendFile(f)
})
app.get('/passaro.png',(r,s)=>s.sendFile(path.join(bundle,'passaro.png')))
app.get(['/','/console.css','/console.html','/console.js','/online.html','/online.js','/index.html','/portal.css','/accounts.js','/portal.js'],(r,s)=>s.sendFile(path.join(portal,r.path==='/'?'index.html':r.path.slice(1))))
app.use((e,r,s,next)=>{if(s.headersSent)return next(e);s.status(e.public?e.status:400).json({error:e.public?e.message:e.code==='ER_DUP_ENTRY'?'Nome ou ID já utilizado':'Operação recusada. Confira o arquivo e os dados.'})})
async function start(){
 for(const sql of fs.readFileSync(path.join(__dirname,'schema.sql'),'utf8').split(';'))if(sql.trim())await q(sql)
 await q("INSERT INTO save_log(member,game,slot,digest,created) SELECT p.member,p.game,'default',p.digest,p.updated FROM progress p WHERE NOT EXISTS (SELECT 1 FROM save_log l WHERE l.member=p.member AND l.game=p.game AND l.slot='default')")
 await q("INSERT IGNORE INTO versions SELECT id,JSON_UNQUOTE(JSON_EXTRACT(listing,'$.version')),listing,changed FROM games")
 const backups=require('./backup')
 if(process.argv[2]==='backup'){await backups.snapshot(db,base,true);return db.end()}
 if(process.argv[2]==='restore'){await backups.restore(db,base,process.argv[3]);return db.end()}
 if(process.argv[2]==='moderator'){const result=await q('UPDATE members SET moderator=1 WHERE username=?',process.argv[3]);console.log(result.affectedRows);return db.end()}
 for(const entry of JSON.parse(fs.readFileSync(path.join(bundle,'catalog.json')))){
 for(const [ext,digest] of [['.png',entry.coverHash],['.dgame',entry.sha256]]){
 const bytes=fs.readFileSync(path.join(bundle,entry.id+ext));check(sha(bytes)===digest);fs.writeFileSync(path.join(store,digest),bytes)}
 await q('INSERT IGNORE INTO games(id,owner,listing) VALUES(?,0,?)',entry.id,JSON.stringify(entry))
 }
 let saving=false
 async function maintain(){
   if(saving)return
   saving=true
   try{await q('DELETE FROM invites WHERE expires<NOW()');await q('DELETE FROM sessions WHERE expires<NOW()');await backups.snapshot(db,base)
    const cutoff=Date.now()-86400000
    for(const entry of await fs.promises.readdir(store,{withFileTypes:true})){
     if(!entry.isFile()||!(/^[a-f0-9]{32}$/.test(entry.name)))continue
     const file=path.join(store,entry.name)
     if((await fs.promises.stat(file)).mtimeMs<cutoff)await fs.promises.unlink(file)
    }
   }
   catch(e){console.error(new Date().toISOString(),'snapshot error',e.code||e.message)}
   finally{saving=false}
 }
 setInterval(maintain,3600000).unref();void maintain()
 const http=app.listen(Number(process.env.DOODLE_PORT||17808),cloud?'0.0.0.0':'127.0.0.1',()=>console.log('Doodle API 0.2 online'))
 realtime(http)
}
start().catch(e=>{console.error(e.code||e.message);process.exit(1)})
