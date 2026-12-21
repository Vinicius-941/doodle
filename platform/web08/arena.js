// Quadrado: authoritative fixed-step arena, four seats, 20 snapshots/sec.
const {randomInt}=require('node:crypto')
module.exports=function arena(room,send,record,expire){
 const seats=Array(4).fill(null)
 let target=[160,90],winner=-1,roundAt=0,tick=0,idle=0
 function spawn(i,name){return {name,x:i%2?277:23,y:i<2?31:129,score:0,dir:0,until:0,away:0,seq:-1}}
 function pick(){
  for(let attempt=0;attempt<64;attempt++){
   const x=randomInt(22,299),y=randomInt(38,143)
   if(seats.every(p=>!p||Math.hypot(p.x+10-x,p.y+10-y)>36)){target=[x,y];return}
  }
  target=[160,90]
 }
 const active=()=>seats.filter(p=>p&&!p.away).length
 function reset(){
  seats.forEach((p,i)=>{if(p&&!p.away)seats[i]=spawn(i,p.name);else seats[i]=null})
  winner=-1;pick()
 }
 const interval=setInterval(()=>{
  const now=Date.now();tick++
  if(!room.users.size){if(!idle)idle=now;if(now-idle>30000){clearInterval(interval);expire()}return}
  idle=0
  seats.forEach((p,i)=>{if(p&&p.away&&now-p.away>30000)seats[i]=null})
  if(winner!==-1&&now>=roundAt)reset()
  const count=active()
  if(winner===-1&&count>=2){
   for(const p of seats){
    if(!p||p.away||now>p.until)continue
    const dx=Number(!!(p.dir&2))-Number(!!(p.dir&1)),dy=Number(!!(p.dir&8))-Number(!!(p.dir&4))
    const speed=6/Math.max(1,Math.hypot(dx,dy))
    p.x=Math.max(0,Math.min(300,p.x+dx*speed))
    p.y=Math.max(25,Math.min(138,p.y+dy*speed))
   }
   for(let j=0;j<4;j++){
    const i=(j+tick)%4,p=seats[i]
    if(!p||p.away||Math.hypot(p.x+10-target[0],p.y+10-target[1])>15)continue
    if(++p.score===5){
     winner=i;roundAt=now+4000
     record(p.name).catch(e=>console.error('arena result',e.code))
    }else pick()
    break
   }
  }
  const positions=seats.flatMap(p=>!p||p.away?[-1,-1,0]:[Math.round(p.x),Math.round(p.y),p.score])
  for(const ws of room.users)send(ws,{type:'arena',values:[ws.seat,count,...target,winner,...positions]})
 },50)
 interval.unref()
 return {
  available(name){return seats.some(p=>!p||p.name===name)},
  join(ws){
   let i=seats.findIndex(p=>p?.name===ws.name)
   if(i<0)i=seats.findIndex(p=>!p)
   if(i<0)throw Error()
   const p=seats[i]??=spawn(i,ws.name)
   ws.seat=i;p.away=0;p.seq=-1;p.dir=0
  },
  leave(ws){const p=seats[ws.seat];if(p){p.away=Date.now();p.dir=0}},
  input(ws,d){
   if(d?.channel!=='move'||typeof d.value!=='string'||!/^\d{1,10}:\d{1,2}$/.test(d.value))throw Error()
   const [seq,mask]=d.value.split(':').map(Number),p=seats[ws.seat]
   if(!p||p.name!==ws.name||seq<=p.seq||mask>15)throw Error()
   p.seq=seq;p.dir=mask;p.until=Date.now()+200
  }
 }
}
