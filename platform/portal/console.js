'use strict'
const query=new URLSearchParams(location.hash.slice(1)),code=query.get('code')
let page=query.get('mode')||'login'
const form=document.querySelector('form'),nav=document.querySelector('nav'),title=document.querySelector('h1'),msg=document.getElementById('state')
async function api(op,payload){
 const response=await fetch('/api/'+op,payload?{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(payload)}:{})
 const value=await response.json();if(!response.ok)throw Error(value.error||'Serviço indisponível');return value
}
function action(name,fn){const b=document.createElement('button');b.textContent=name;b.onclick=fn;nav.appendChild(b)}
function field(label,name,type,auto){
 const l=document.createElement('label');l.textContent=label
 const i=document.createElement('input');i.type=type;i.name=name;i.autocomplete=auto;i.required=name!=='otp';i.maxLength=name==='name'?24:128
 if(type==='password'&&name==='password')i.minLength=10
 l.appendChild(i);form.appendChild(l)
}
async function show(){
 form.hidden=true;form.replaceChildren();nav.replaceChildren()
 const u=await api('me')
 if(u.username&&code&&page!=='recover')page='confirm'
 title.textContent=({create:'Criar sua conta',recover:'Recuperar senha',confirm:'Conectar ao Doodle',login:'Entrar'})[page]
 msg.textContent=page==='confirm'?'Vincular '+u.username+' a todos os perfis deste console?':page==='recover'?'Use seu código de recuperação de senha.':'Use uma senha com pelo menos 10 caracteres.'
 if(page!=='confirm'){
  field('Nome de usuário','name','text','username')
  if(page==='recover')field('Código de recuperação','secret','password','off')
  field(page==='recover'?'Nova senha':'Senha','password','password',page==='login'?'current-password':'new-password')
  if(page==='login')field('Autenticador, se ativo','otp','text','one-time-code')
 }
 const b=document.createElement('button');b.textContent=({login:'Entrar',create:'Criar conta',recover:'Alterar senha',confirm:'Vincular console'})[page];form.appendChild(b);form.hidden=false
 if(page==='confirm')action('Outra conta',async()=>{await api('logout',{});page='login';show()})
 else for(const [id,label] of Object.entries({login:'Entrar',create:'Criar conta',recover:'Recuperar senha'}))if(id!==page)action(label,()=>{page=id;show()})
 form.elements[0].focus()
}
form.onsubmit=async ev=>{
 ev.preventDefault()
 const data=Object.fromEntries(new FormData(form));form.querySelector('button').disabled=true
 try{
  if(page==='confirm'){
   await api('pair',{code});form.reset();form.hidden=true;nav.replaceChildren();msg.textContent='Conta autorizada. Retornando ao console…'
   if(window.chrome?.webview)window.chrome.webview.postMessage('authorized')
   return
  }
  if(page==='recover'){await api('reset',data);page='login';await show();msg.textContent='Senha atualizada. Entre com a nova senha.';return}
  await api('account',{...data,create:page==='create'})
  form.reset()
  if(!code){location.href='/online.html';return}
  page='confirm';await show()
 }catch(e){msg.textContent=e.message;form.querySelector('button').disabled=false}
}
show().catch(e=>msg.textContent=e.message)
