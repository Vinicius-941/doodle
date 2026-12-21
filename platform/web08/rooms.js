const {WebSocketServer}=require('ws'),crypto=require('node:crypto')
module.exports=({one,q,sha,clients})=>http=>{
 const wss=new WebSocketServer({noServer:true,maxPayload:4096,perMessageDeflate:false}),rooms=new Map()
 const send=(ws,obj)=>{if(ws.readyState===1&&ws.bufferedAmount<65536)ws.send(JSON.stringify(obj))}
 const online=hash=>one('SELECT username,id FROM sessions JOIN members ON member=id WHERE token=? AND expires>NOW()',hash)
 http.on('upgrade',async(r,s,head)=>{
  try{
   s.on('error',()=>s.destroy())
   const key=r.headers.authorization?.match(/^Bearer ([a-f0-9]{64})$/)?.[1]
   if(!key&&!['https://omniconvert.tech','https://doodle.omniconvert.tech','http://127.0.0.1:17808','http://localhost:17808'].includes(r.headers.origin))return s.destroy()
   const token=key||r.headers.cookie?.match(/(?:^|; )doodle=([a-f0-9]{64})/)?.[1]
   if(!token||r.url!='/online'||clients.size>=256)return s.destroy()
   const hash=sha(token),u=await online(hash)
   if(!u)return s.destroy()
   wss.handleUpgrade(r,s,head,ws=>{
    const slot=Number(r.headers['x-doodle-profile']||0)
    if(!Number.isInteger(slot)||slot<0||slot>7)return ws.close(1008)
    const name=u.username+(slot?'#'+(slot+1):'')
    ws.actor=slot?-(u.id*8+slot):u.id
    const prior=clients.get(name)
    if(prior?.device&&!key){ws.close(1000);return}
    prior?.detach?.();prior?.terminate();ws.device=!!key;clients.set(name,ws)
    let room=null,count=0,alive=true
    function emit(obj){if(room)for(const c of room.users)send(c,obj)}
    function roster(){if(room)emit({type:'room',id:room.id,game:room.game,users:[...room.users].map(c=>c.name)})}
    function leave(){if(room){room.arena?.leave(ws);room.users.delete(ws);if(!room.users.size&&!room.arena)rooms.delete(room.id);else roster();room=null}}
    ws.detach=leave;ws.name=name;ws.inRoom=(g,code)=>room&&room.id===code&&room.game===g;ws.on('error',()=>ws.terminate());ws.on('pong',()=>alive=true)
    const timer=setInterval(async()=>{try{if(!alive||!(await online(hash)))return ws.terminate();alive=false;ws.ping()}catch{ws.terminate()}},30000)
    const reset=setInterval(()=>count=0,1000)
    ws.on('close',()=>{clearInterval(timer);clearInterval(reset);leave();if(clients.get(name)===ws)clients.delete(name)})
    ws.on('message',data=>{
     try{
      if(clients.get(name)!==ws||++count>40)return ws.close(1008)
      const a=JSON.parse(data)
      if(a.type==='leave'){leave();return send(ws,{type:'left'})}
      if(a.type==='ping')return send(ws,{type:'pong',time:Date.now()})
      if(a.type==='data'&&room&&room.arena)return room.arena.input(ws,a.data)
      if(a.type==='data'&&room)return emit({type:'data',from:name,data:a.data})
      if(a.type==='list')return send(ws,{type:'list',rooms:[...rooms.values()].filter(x=>x.open&&x.game===a.game).map(x=>({id:x.id,count:x.users.size}))})
      if(a.type==='join'||a.type==='create'||a.type==='match'){
       if(room||typeof a.game!=='string'||!/^[a-z0-9_-]{1,64}$/i.test(a.game))throw Error()
       if(a.game==='quadrado'&&!key)return send(ws,{type:'error',message:'Entre na arena pelo Quadrado no console.'})
       let target=a.type==='join'?rooms.get(a.id):a.type==='match'?[...rooms.values()].find(x=>x.open&&x.game===a.game&&x.users.size<4&&(!x.arena||x.arena.available(name))):null
       if(!target&&a.type!=='join'){
        target={game:a.game,id:crypto.randomBytes(8).toString('hex'),open:a.type==='match'||a.open===true,users:new Set()}
        if(rooms.size>=512)throw Error()
        if(a.game==='quadrado')target.arena=require('./arena')(target,send,username=>q("INSERT INTO scores(member,game,board,score) VALUES(?,'quadrado','arena_wins',1) ON DUPLICATE KEY UPDATE score=score+1",clients.get(username)?.actor||0),()=>rooms.delete(target.id))
        rooms.set(target.id,target)
       }
       if(!target||target.game!==a.game||target.users.size>=4)throw Error()
       target.arena?.join(ws);room=target;room.users.add(ws);return roster()
      }
      throw Error()
     }catch{send(ws,{type:'error',message:'Operação ou sala indisponível'})}
    })
    send(ws,{type:'ready',name})
   })
  }catch{s.destroy()}
 })
}
