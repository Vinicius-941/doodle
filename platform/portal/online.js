'use strict'
const $=id=>document.getElementById(id),main=$('conteudo')
const e=v=>String(v??'').replace(/[&<>"']/g,x=>'&#'+x.charCodeAt()+';')
const lines=(arr,fn)=>arr.map(x=>'<p>'+fn(x)+'</p>').join('')||'<p>Nenhum registro.</p>'
const input=(n,title,t='text',v='')=>'<label>'+e(title)+'<br><input name="'+n+'" type="'+t+'" value="'+e(v)+'"></label><br>'
const form=(action,fields,label)=>'<form data-path="'+e(action)+'">'+fields+'<button>'+e(label)+'</button></form>'
const say=t=>$('msg').textContent=t
async function api(path,data){
 const pick=localStorage.getItem('doodle-slot')||'0'
 const res=await fetch('/api/'+path+'?player='+encodeURIComponent(pick),data instanceof FormData?{method:'POST',body:data}:data?{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(data)}:{})
 const j=await res.json();if(!res.ok)throw Error(j.error||'Serviço indisponível');return j
}
let ws,me,c,games,room=''
function connect(){
 ws=new WebSocket(location.origin.replace(/^http/,'ws')+'/online')
 ws.onclose=()=>$('status').textContent='Offline • Recarregue para conectar'
 ws.onmessage=ev=>{
  const a=JSON.parse(ev.data)
  if(a.type==='ready')$('status').textContent=a.name+' • Online'
  if(a.type==='room')room='Sala '+a.id+' • '+a.users.join(', ')
  if(a.type==='left')room='Você saiu da sala.'
  if(a.type==='error')say(a.message)
  if($('room'))$('room').textContent=room
 }
}
async function render(){
 const page=location.hash.slice(1)||'central'
 me=await api('me')
 if(!me.username){main.innerHTML='<h1>Central Online</h1><a href="index.html#conta">Entre ou crie uma conta no portal</a><h2>Recuperar senha</h2>'+form('reset',input('name','Usuário')+input('secret','Código de recuperação de senha','password')+input('password','Nova senha','password'),'Recuperar');return}
 if(!ws)connect()
 const security=await api('security'),icons=['🐤','🎮','🌻','🎧','🌎','🌄','⏰','⚙️']
 c=await api('center');$('admin').hidden=!me.moderator
 $('news').innerHTML=lines(c.notices,x=>e(x.message))
 const p=c.profile||{},select='<select name="game">'+games.map(g=>'<option value="'+e(g.id)+'">'+e(g.title)+'</option>').join('')+'</select>'
 let h=''
 if(page==='central'){
  h='<h1>'+icons[security.avatar]+' Olá, '+e(p.displayName||me.username)+'</h1><h2>Conquistas</h2>'+lines(c.earned,x=>e(x.label)+' • '+x.amount+'/'+x.goal)+'<h2>Histórico de saves</h2>'
  const active=Number(localStorage.getItem('doodle-slot')||0),account=await api('console')
  h=form('pick','<select name="slot">'+Array.from({length:8},(_,i)=>'<option value="'+i+'" '+(active===i?'selected':'')+'>Perfil '+(i+1)+' '+e(account.players.find(x=>x.slot===i)?.nickname||'')+'</option>').join('')+'</select>','Trocar perfil')+h
  for(const g of me.saves){
   const rows=await api('revisions/'+g.game)
   h+='<h3>'+e(g.game)+'</h3>'+lines(rows,x=>e(x.slot)+' • '+new Date(x.created).toLocaleString('pt-BR')+' <a href="/api/archive/'+x.id+'?player='+active+'">Baixar</a>'+(rows.find(y=>y.slot===x.slot)===x?'':form('restore/'+x.id,input('base','','hidden',rows.find(y=>y.slot===x.slot).digest),'Restaurar')))
  }
  if(!me.saves.length)h+='<p>Envie uma partida pelo menu Progresso.</p>'
 }else if(page==='jogos'){
  h='<h1>Minha biblioteca</h1>'+lines(games,g=>{
   const owned=c.library.some(x=>x.game===g.id)
   return '<b>'+e(g.title)+'</b> • <a href="'+e(g.id)+'.dgame">Baixar</a>'+form('library/'+g.id,owned?input('remove','','hidden','1'):'',owned?'Remover da biblioteca':'Adicionar à biblioteca')
  })+form('ranking',select+input('board','Ranking'),'Consultar')+'<div id="scores"></div>'
 }else if(page==='amigos'){
  const name=input('name','Nome de usuário')
  h='<h1>Amigos</h1>'+form('contact/add',name,'Enviar convite')+lines(c.incoming,x=>form('contact/add',input('name','','hidden',x.username),'Aceitar '+x.username))+lines(c.friends,x=>e(x.username)+' • '+(x.online?'Online':({blocked:'Bloqueado',pending:'Aguardando',friends:'Offline'})[x.state])+form('contact/remove',input('name','','hidden',x.username),'Remover'))+form('contact/block',name,'Bloquear')
 }else if(page==='salas'){
  h='<h1>Salas para até 4 jogadores</h1><p id="room">'+e(room)+'</p>'+form('ws/match',select,'Procurar partida pública')+form('ws/create',select,'Criar sala privada')+form('ws/join',select+input('id','Código da sala'),'Entrar')+form('ws/leave','','Sair')+'<p>O lobby reúne participantes. O jogo precisa de integração própria para iniciar uma partida.</p>'
  h+=form('invite',select+input('room','Código da sala')+input('name','Nome do amigo'),'Convidar')+lines(security.invites,x=>e(x.username)+' • '+e(x.game)+' • '+e(x.room))
 }else if(page==='conta'){
  const password=input('password','Senha atual','password')
  h='<h1>Perfil e segurança</h1>'+form('profile',input('displayName','Nome público','text',p.displayName)+input('bio','Sobre mim','text',p.bio)+input('region','Região','text',p.region)+input('language','Idioma','text',p.language)+'<label><input type="checkbox" name="visible" '+(p.visible?'checked':'')+'>Mostrar presença aos amigos e participar de rankings</label><br>','Salvar')+form('password',password+input('next','Nova senha','password'),'Alterar senha e encerrar outras sessões')+(c.otp?'<p>Autenticador ativo.</p>':form('otp/start',password,'Configurar autenticador'))+'<div id="otp"></div>'
  h+=form('avatar','<select name="icon">'+icons.map((icon,i)=>'<option value="'+i+'" '+(security.avatar===i?'selected':'')+'>'+icon+'</option>').join('')+'</select>','Usar avatar')
  h+='<h2>Dispositivos e sessões</h2>'+lines(security.sessions,x=>e(x.device||'Navegador')+' • '+new Date(x.expires).toLocaleString('pt-BR')+(x.active?' • Atual':form('revoke',input('sid','','hidden',x.sid),'Desconectar')))
  h+=form('recovery-code',password,'Gerar código de recuperação de senha')+'<h2>Excluir conta</h2><p>Os saves online e o perfil serão removidos. Cópias de segurança anteriores podem permanecer.</p>'+form('delete-account',password+input('confirm','Repita seu nome de usuário'),'Excluir conta')
 }else if(page==='studio'){
  h='<h1>Estúdio</h1>'+lines(await api('developer'),g=>e(g.id)+' • '+g.downloads+' downloads'+form('badge/'+g.id,input('code','Código')+input('label','Nome da conquista')+input('goal','Meta','number'),'Cadastrar conquista'))
  for(const g of await api('developer')){
   const info=await api('releases/'+g.id)
   h+='<h2>'+e(g.id)+'</h2>'+form('shot/'+g.id,input('slot','Posição da imagem (1 a 5)','number')+input('file','PNG até 2 MiB','file'),'Enviar captura')
   h+='<h3>Versões</h3>'+lines(info.history,x=>e(x.version)+' • '+new Date(x.created).toLocaleDateString()+form('rollback/'+g.id,input('version','','hidden',x.version),'Republicar'))
   h+='<h3>Downloads diários</h3>'+lines(info.days,x=>new Date(x.day_key).toLocaleDateString()+' • '+x.total)
  }
 }else if(page==='admin'&&me.moderator){
  const a=await api('dashboard')
  h='<h1>Servidor</h1><p>'+a.accounts+' contas • '+a.clients+' conexões</p><p>'+Math.floor(a.ram/1048576)+' MiB em RAM • '+Math.floor(a.free/1048576)+' MiB livres em disco</p><p>Ativo há '+Math.floor(a.uptime/60)+' min</p><h2>Denúncias</h2>'+lines(a.reports,x=>e(x.subject)+' • '+e(x.reason)+form('resolve/'+x.id,'','Resolver'))
 }else h='<h1>Denúncia</h1>'+form('report',input('subject','Jogo ou conta')+input('reason','Motivo'),'Enviar para moderação')
 main.innerHTML=h
}
main.onsubmit=async ev=>{
 ev.preventDefault()
 try{
  const f=ev.target,a=f.dataset.path,d=Object.fromEntries(new FormData(f))
  if(a==='pick'){localStorage.setItem('doodle-slot',d.slot);return render()}
  if(a.startsWith('ws/'))return ws.send(JSON.stringify({...d,type:a.slice(3)}))
  if(a==='ranking')return $('scores').innerHTML=lines(await api('ranking/'+d.game+'/'+encodeURIComponent(d.board)),x=>e(x.username)+' • '+x.score)
  if(a.startsWith('restore/')&&!confirm('Tornar esta versão a atual?'))return
  if(a.startsWith('badge/'))d.goal=Number(d.goal)
  if((a==='delete-account'||a.startsWith('rollback/'))&&!confirm('Confirma esta alteração permanente?'))return
  let result
  if(a.startsWith('shot/')){let body=new FormData();body.append('file',d.file);result=await api(a+'/'+Number(d.slot),body)}
  else result=await api(a,d)
  if(a==='reset'){location.href='index.html#conta';return}
  if(a==='delete-account'){location.href='index.html';return}
  if(result.secret){f.reset();$('otp').innerHTML='<p>Cadastre esta chave no autenticador e confirme o código.</p><code>'+e(result.secret)+'</code>'+form('otp/enable',input('secret','','hidden',result.secret)+input('password','Confirme a senha','password')+input('token','Código do aplicativo'),'Ativar');return}
  if(a==='recovery-code')alert('Guarde este código único de recuperação da senha fora do console. '+result.recovery)
  else if(result.recovery)alert('Guarde o código de recuperação fora do console. O uso desativa o segundo fator. '+result.recovery)
  say('Operação concluída.');await render()
 }catch(err){say(err.message)}
}
window.onhashchange=()=>render().catch(err=>say(err.message))
fetch('catalog.json').then(r=>r.json()).then(j=>{games=j;return render()}).catch(err=>say(err.message))
