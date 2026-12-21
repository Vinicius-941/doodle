const fs=require('node:fs'),path=require('node:path'),os=require('node:os')
module.exports=({app,db,q,one,auth,browser,admin,limit,check,game,store,base,sha,pass,rand,upload,verify})=>{
 const id=r=>r.user.id, text=(v,n)=>String(v||'').trim().slice(0,n)
 const code=v=>{check(/^[a-zA-Z0-9_-]{1,32}$/.test(v||''));return v}
 const notify=(m,msg)=>q('INSERT INTO notices(member,message) VALUES(?,?)',m,msg.slice(0,240))
 const peer=async(r)=>{let u=await one('SELECT id FROM members WHERE username=?',text(r.body.name,24));check(u&&u.id!==id(r),'Usuário inválido');return u.id}
 const pwd=async r=>{let u=await one('SELECT pass FROM members WHERE id=?',id(r));check(typeof r.body.password==='string'&&await pass(r.body.password,u.pass.split(':')[0])===u.pass,'Senha inválida',403)}
 const post=(name,fn,guard=browser)=>app.post('/api/'+name,guard,limit(30),async(r,s)=>s.json(await fn(r)||{ok:true}))
 const get=(name,fn,guard=auth)=>app.get('/api/'+name,guard,async(r,s)=>s.json(await fn(r)))
 const transaction=async fn=>{let c=await db.getConnection();try{await c.beginTransaction();let result=await fn(async(sql,...args)=>(await c.execute(sql,args))[0]);await c.commit();return result}catch(e){await c.rollback();throw e}finally{c.release()}}
 async function saveRevision(m,g,slot,digest,expected){
  return transaction(async run=>{
   await run('SELECT id FROM members WHERE id=? FOR UPDATE',m<0?Math.floor(-m/8):m)
   let [previous]=await run('SELECT digest FROM save_log WHERE member=? AND game=? AND slot=? ORDER BY id DESC LIMIT 1',m,g,slot)
   if(expected!==undefined&&expected!==(previous?.digest||'new'))return {affectedRows:0}
   if(previous?.digest!==digest){
    if(!previous)check((await run("SELECT COUNT(*) n FROM save_log WHERE member=? AND game=? AND slot<>'default' GROUP BY slot",m,g)).length<7||slot==='default','Limite de slots')
    await run('INSERT INTO save_log(member,game,slot,digest) VALUES(?,?,?,?)',m,g,slot,digest)
    let rows=await run('SELECT id FROM save_log WHERE member=? AND game=? AND slot=? ORDER BY id DESC LIMIT 10',m,g,slot)
    if(rows.length===10)await run('DELETE FROM save_log WHERE member=? AND game=? AND slot=? AND id<?',m,g,slot,rows[9].id)
   }
   if(slot==='default')await run('REPLACE INTO progress VALUES(?,?,?,NOW())',m,g,digest)
   return {affectedRows:1}
  })
 }
 get('revisions/:game',async r=>q('SELECT id,slot,digest,created FROM save_log WHERE member=? AND game=? ORDER BY id DESC',r.actor,r.params.game))
 app.get('/api/archive/:rev',auth,async(r,s)=>{
  let a=await one('SELECT * FROM save_log WHERE member=? AND id=?',r.actor,Number(r.params.rev))
  check(a,'Versão ausente',404);s.download(path.join(store,a.digest),a.game+'.dsave')
 })
 post('restore/:rev',async r=>{
  let a=await one('SELECT * FROM save_log WHERE member=? AND id=?',r.actor,Number(r.params.rev))
  check(a&&r.body.base);check((await saveRevision(r.actor,a.game,a.slot,a.digest,r.body.base)).affectedRows,'Versão modificada',409)
 })
 app.post('/api/slot/:game/:slot',auth,limit(12),upload(33),async(r,s)=>{
  let f=r.file?.path;check(f)
  try{
   let g=await game(r.params.game),slot=code(r.params.slot),prior=r.get('X-Doodle-Base')
   check(prior);await verify(f,g.id)
   const digest=sha(fs.readFileSync(f))
   if(!fs.existsSync(path.join(store,digest)))fs.copyFileSync(f,path.join(store,digest))
   check((await saveRevision(r.actor,g.id,slot,digest,prior)).affectedRows,'Conflito',409);s.json({digest})
  }finally{fs.rmSync(f,{force:true})}
 })
 post('profile',async r=>{
  let a=r.body;await q('REPLACE INTO profiles VALUES(?,?,?,?,?,?)',id(r),text(a.displayName,40),text(a.bio,300),text(a.region,8),text(a.language,8),!!a.visible)
 })
 post('password',async r=>{
  await pwd(r);check(typeof r.body.next==='string'&&r.body.next.length>=10&&r.body.next.length<=128)
  await transaction(async run=>{await run('UPDATE members SET pass=? WHERE id=?',await pass(r.body.next),id(r));await run('DELETE FROM sessions WHERE member=? AND token<>?',id(r),r.token);await run('DELETE FROM recovery_codes WHERE member=?',id(r))})
 })
 post('otp/start',async r=>{await pwd(r);return {secret:require('otplib').generateSecret()}})
 post('otp/enable',async r=>{
  await pwd(r);let {token,secret}=r.body
  check(/^[A-Z2-7]{24,64}$/.test(secret)&&/^\d{6}$/.test(token)&&(await require('otplib').verify({secret,token})).valid,'Código inválido')
  let recovery=rand().slice(0,32)
  await transaction(async run=>{await run('INSERT INTO factors VALUES(?,?,?,?)',id(r),secret,sha(recovery),Math.floor(Date.now()/30000));await run('DELETE FROM sessions WHERE member=? AND token<>?',id(r),r.token)})
  return {recovery}
 })
 post('contact/:action',async r=>{
  const a=id(r),b=await peer(r),op=r.params.action
  await transaction(async run=>{
   await run('SELECT id FROM members WHERE id IN (?,?) ORDER BY id FOR UPDATE',a,b)
   if(op==='remove'||op==='block'){
    await run("DELETE FROM contacts WHERE (member=? AND peer=?) OR (member=? AND peer=? AND state<>'blocked')",a,b,b,a)
    if(op==='block')await run("INSERT INTO contacts VALUES(?,?,'blocked')",a,b)
    return
   }
   let [other]=await run('SELECT state FROM contacts WHERE member=? AND peer=?',b,a)
   check(op==='add'&&(!other||other.state==='pending'),'Indisponível')
   if(other)await run("UPDATE contacts SET state='friends' WHERE member=? AND peer=?",b,a)
   await run('INSERT INTO contacts VALUES(?,?,?)',a,b,other?'friends':'pending')
   await run('INSERT INTO notices(member,message) VALUES(?,?)',b,r.user.username+(other?' aceitou a amizade':' enviou um pedido de amizade'))
  })
 })
 post('library/:game',async r=>{let g=await game(r.params.game);await q(r.body.remove?'DELETE FROM library WHERE member=? AND game=?':'INSERT IGNORE INTO library VALUES(?,?,NOW())',id(r),g.id)})
 post('report',async r=>{check(r.body.reason);await q('INSERT INTO reports(member,subject,reason) VALUES(?,?,?)',id(r),text(r.body.subject,80),text(r.body.reason,500))})
 post('resolve/:id',async r=>{await q('UPDATE reports SET closed=1 WHERE id=?',Number(r.params.id));await q('INSERT INTO audit(member,event) VALUES(?,?)',id(r),'report '+Number(r.params.id))},admin)
 get('dashboard',async r=>{
  const disk=fs.statfsSync(base)
  return {uptime:Math.floor(process.uptime()),ram:process.memoryUsage().rss,free:disk.bavail*disk.bsize,load:os.loadavg()[0],clients:clients.size,accounts:(await one('SELECT COUNT(*) n FROM members')).n,reports:await q('SELECT * FROM reports WHERE closed=0 LIMIT 100')}
 },admin)
 get('developer',r=>q('SELECT id,downloads,changed,listing FROM games WHERE owner=?',id(r)))
 post('badge/:game',async r=>{
  const g=await game(r.params.game),a=r.body
  check(g.owner===id(r)||r.user.moderator);check(Number.isSafeInteger(a.goal)&&a.goal>0)
  await q('REPLACE INTO badges VALUES(?,?,?,?)',g.id,code(a.code),text(a.label,80),a.goal)
 })
 post('play/:game',async r=>{
  check(r.device);const g=await game(r.params.game),a=r.body
  check(Number.isSafeInteger(a.value)&&a.value>=0&&a.value<=2147483647)
  if(a.badge){
   const b=await one('SELECT * FROM badges WHERE game=? AND code=?',g.id,code(a.badge));check(b)
   await q('INSERT INTO earned VALUES(?,?,?,?,NOW()) ON DUPLICATE KEY UPDATE amount=GREATEST(amount,?)',r.actor,g.id,b.code,Math.min(a.value,b.goal),Math.min(a.value,b.goal))
  }else if(g.id==='quadrado'&&String(a.board).toLowerCase()==='arena_wins')check(false,'Ranking reservado ao servidor',403)
  else await q('INSERT INTO scores VALUES(?,?,?,?,NOW()) ON DUPLICATE KEY UPDATE score=GREATEST(score,?)',r.actor,g.id,code(a.board),a.value,a.value)
 },auth)
 get('ranking/:game/:board',r=>q('SELECT IF(pl.slot IS NULL OR pl.slot=0,username,CONCAT(username,0x20,pl.nickname)) username,score FROM scores LEFT JOIN players pl ON pl.actor=scores.member JOIN members ON members.id=COALESCE(pl.owner,scores.member) JOIN profiles p ON p.member=members.id WHERE p.visible=1 AND game=? AND board=? ORDER BY score DESC,scores.updated LIMIT 100',r.params.game,r.params.board))
 get('center',async r=>{
  const a=id(r)
  let friends=await q("SELECT username,state,visible FROM contacts c JOIN members m ON m.id=c.peer LEFT JOIN profiles p ON p.member=c.peer WHERE c.member=?",a)
  for(let f of friends)f.online=!!(f.visible&&f.state==='friends'&&clients.has(f.username))
  return {friends,incoming:await q("SELECT username FROM contacts JOIN members ON member=id WHERE peer=? AND state='pending'",a),profile:await one('SELECT * FROM profiles WHERE member=?',a),otp:!!await one('SELECT member FROM factors WHERE member=?',a),library:await q('SELECT game FROM library WHERE member=?',a),notices:await q('SELECT message FROM notices WHERE member=? ORDER BY id DESC LIMIT 20',a),earned:await q('SELECT game,label,amount,goal FROM earned JOIN badges USING(game,code) WHERE member=?',r.actor)}
 })
 get('inbox',async r=>({rooms:await q('SELECT game,room FROM invites WHERE peer=? AND expires>NOW()',id(r))}))
 get('security',async r=>({
  avatar:(await one('SELECT icon FROM avatars WHERE member=?',id(r)))?.icon||0,
  sessions:await q("SELECT LEFT(token,24) AS sid,device,expires,token=? AS active FROM sessions WHERE member=? AND expires>NOW()",r.token,id(r)),
  invites:await q('SELECT username,room,game FROM invites JOIN members ON member=id WHERE peer=? AND expires>NOW()',id(r))
 }),browser)
 post('revoke',async r=>{
  check(/^[a-f0-9]{24}$/.test(r.body.sid))
  await q('DELETE FROM sessions WHERE member=? AND LEFT(token,24)=? AND token<>?',id(r),r.body.sid,r.token)
 })
 post('avatar',async r=>{
  let n=Number(r.body.icon);check(Number.isInteger(n)&&n>=0&&n<8)
  await q('REPLACE INTO avatars VALUES(?,?)',id(r),n)
 })
 post('recovery-code',async r=>{
  await pwd(r);let recovery=rand()
  await q('REPLACE INTO recovery_codes VALUES(?,?,NOW())',id(r),sha(recovery))
  return {recovery}
 })
 app.post('/api/reset',limit(5),async(r,s)=>{
  const {name,secret,password}=r.body
  check(typeof password==='string'&&password.length>=10&&password.length<=128&&/^[0-9a-f]{64}$/.test(secret),'Dados inválidos')
  const u=await one('SELECT id FROM members WHERE username=?',text(name,24))
  check(u,'Dados inválidos')
  await transaction(async run=>{
   check((await run('DELETE FROM recovery_codes WHERE member=? AND digest=?',u.id,sha(secret))).affectedRows===1,'Dados inválidos')
   await run('UPDATE members SET pass=? WHERE id=?',await pass(password),u.id)
   await run('DELETE FROM sessions WHERE member=?',u.id)
  });s.json({ok:true})
 })
 post('delete-account',async r=>{
  await pwd(r);let m=id(r)
  check(!r.user.moderator&&r.body.confirm===r.user.username,'Confira o nome ou transfira a moderação primeiro')
  await transaction(async run=>{
   check(!(await run('SELECT id FROM games WHERE owner=? FOR UPDATE',m)).length,'Transfira os jogos publicados antes de excluir a conta')
   for(let t of ['sessions','stars','reviews','history','progress','proposals','profiles','contacts','save_log','earned','scores','library','notices','reports','recovery_codes','avatars','factors','invites'])await run('DELETE FROM '+t+' WHERE member=?',m)
   await run('DELETE FROM contacts WHERE peer=?',m);await run('DELETE FROM invites WHERE peer=?',m)
   for(const table of ['earned','scores','progress','save_log'])await run('DELETE FROM '+table+' WHERE member IN (SELECT actor FROM players WHERE owner=?)',m)
   await run('DELETE FROM players WHERE owner=?',m)
   await run('DELETE FROM members WHERE id=?',m)
  })
  clients.get(r.user.username)?.terminate()
 })
 post('invite',async r=>{
  let b=await peer(r),g=await game(r.body.game),room=r.body.room
  check(clients.get(r.user.username)?.inRoom(g.id,room)&&/^[a-f0-9]{16}$/.test(room)&&await one("SELECT member FROM contacts WHERE member=? AND peer=? AND state='friends'",id(r),b))
  await q('REPLACE INTO invites VALUES(?,?,?,?,DATE_ADD(NOW(),INTERVAL 10 MINUTE))',id(r),b,g.id,room)
  await notify(b,r.user.username+' convidou você para '+g.listing.title)
 })
 async function owner(r){
  const g=await game(r.params.game);check(g.owner===id(r)||r.user.moderator,'Sem permissão',403);return g.id
 }
 get('releases/:game',async r=>{
  let g=await owner(r)
  return {history:await q('SELECT version,created FROM versions WHERE game=? ORDER BY created DESC',g),days:await q('SELECT day_key,total FROM daily_downloads WHERE game=? ORDER BY day_key DESC LIMIT 30',g)}
 },browser)
 post('rollback/:game',async r=>{
  let g=await owner(r)
  await transaction(async run=>{
   const [v]=await run('SELECT listing FROM versions WHERE game=? AND version=?',g,text(r.body.version,32));check(v)
   await run('UPDATE games SET listing=?,changed=NOW() WHERE id=?',JSON.stringify(v.listing),g)
   await run('INSERT INTO audit(member,event) VALUES(?,?)',id(r),'rollback '+g+' '+v.listing.version)
  })
 })
 app.get('/api/shot/:game/:slot',async(r,s)=>{
  let row=await one('SELECT digest FROM screenshots WHERE game=? AND slot=?',r.params.game,Number(r.params.slot));check(row,'Ausente',404)
  s.type('png').sendFile(path.join(store,row.digest))
 })
 app.post('/api/shot/:game/:slot',browser,limit(6),upload(2),async(r,s)=>{
  let f=r.file?.path;check(f)
  try{
   const g=await owner(r),n=Number(r.params.slot),b=fs.readFileSync(f)
   check(Number.isInteger(n)&&n>=1&&n<=5&&b.length>=33&&b.subarray(0,8).toString('hex')==='89504e470d0a1a0a'&&b.readUInt32BE(16)<=1920&&b.readUInt32BE(20)<=1080,'Use PNG até 1920×1080')
   const digest=sha(b);fs.copyFileSync(f,path.join(store,digest));await q('REPLACE INTO screenshots VALUES(?,?,?)',g,n,digest)
   s.json({ok:true})
  }finally{fs.rmSync(f,{force:true})}
 })
 const clients=new Map()
 const realtime=require('./rooms')({one,q,sha,clients})
 return {realtime,saveRevision}
}
