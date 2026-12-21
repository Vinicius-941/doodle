let member={},enabled=false;
const field=(label,name,type='text',more='')=>'<p><label>'+label+'<br><input type="'+type+'" name="'+name+'" required '+more+'></label></p>';
const go=(label,op)=>'<button type="button" data-action="'+esc(op)+'">'+esc(label)+'</button>';
async function api(url,payload){
 const upload=payload instanceof FormData;
 const r=await fetch('/api/'+url,payload?{method:'POST',headers:upload?{}:{'Content-Type':'application/json'},body:upload?payload:JSON.stringify(payload)}:{});
 const data=await r.json();if(!r.ok)throw Error(data.error||'Falha na conexão');return data
}
async function identify(){
 member=await api('me');enabled=true;
 Object.assign(names,{conta:'Minha conta',studio:'Publicar',favoritos:'Meus favoritos',progresso:'Meus saves',vincular:'Vincular Doodle'});
 if(!el('memberbox'))document.querySelector('aside').insertAdjacentHTML('afterbegin','<h2>Comunidade</h2><div id="memberbox" class="links"></div>');
 el('memberbox').innerHTML='<a href="#conta">'+esc(member.username||'Entrar / Cadastrar')+'</a><a href="#favoritos">Favoritos</a><a href="#progresso">Meus saves</a><a href="#vincular">Vincular console</a><a href="#studio">Publicar jogo</a>';
 el('status').textContent='● '+games.length+' jogos disponíveis';
 document.querySelector('.box p').textContent=location.host;document.querySelector('.orange').textContent='Doodle Online';
 document.querySelector('.stamp').innerHTML='<b>www.</b> Doodle<br>CLUBE ONLINE';
 document.querySelector('footer').lastChild.textContent='Doodle Online | Edição 0.2 | Melhor visualizado em 800 × 600'
}
function login(){
 return '<h1>Acesso ao portal</h1><form data-api="account">'+field('Nome de usuário','name','text','minlength="3" maxlength="24" autocomplete="username"')+field('Senha · mínimo de 10 caracteres','password','password','minlength="10" maxlength="128"')+'<p>Código do autenticador ou recuperação (se ativo)<br><input name="otp" autocomplete="one-time-code"></p><button>Entrar</button> <button value="new">Criar conta</button></form><p>Use uma senha exclusiva para esta edição de testes. Seu nome será público nas avaliações e nos jogos enviados.</p>'
}
async function community(page,key){
 if(!enabled)return;
 const hash=location.hash;
 let content='';
 if(page==='jogo'){
  const game=games.find(x=>x.id===key);if(!game)return;
  const info=await api('game/'+key);if(hash!==location.hash)return;
  for(const shot of info.screens||[])main.insertAdjacentHTML('beforeend','<a href="/api/shot/'+key+'/'+shot.slot+'"><img width="146" alt="Captura de tela" src="/api/shot/'+key+'/'+shot.slot+'"></a> ')
  const starred=member.stars?.includes(key)
  main.insertAdjacentHTML('beforeend','<hr>'+info.downloads+' downloads &nbsp; '+(member.id?go(starred?'Remover dos favoritos':'★ Favoritar','star/'+key):'<a href="#conta">Entre para avaliar</a>')+'<h2>Opinião dos leitores</h2>'+info.reviews.map(x=>'<p><b>'+esc(x.username)+'</b> '+('★'.repeat(x.rating))+'<br>'+esc(x.body)+(member.moderator?go('Remover','remove/'+key+'/'+x.username):'')+'</p>').join('')+(member.id?'<form data-api="review/'+key+'"><label>Nota <select name="rating"><option>5</option><option>4</option><option>3</option><option>2</option><option>1</option></select></label>'+field('Comentário','body','text','maxlength="500"')+'<button>Enviar opinião</button></form>':''));return
 }
 if(page==='autor'||page==='console'||page==='ajuda'){
 main.innerHTML='<h1>'+esc(names[page])+'</h1><p>No console 0.8 abra Loja, pressione a tecla A para entrar na loja online e A novamente para atualizar. Para usar esta instalação em outro Doodle, grave <b>'+esc(location.origin)+'/</b> em shop/url.txt se o endereço for HTTPS ou o console estiver neste PC.</p><p>Vincule seu perfil em <a href="#vincular">Vincular console</a>. Os saves são transferidos somente quando você solicitar.</p><p>Para publicar, gere ID.dgame com <code>doo.cmd pack MeuJogo</code> e use o <a href="#studio">painel de desenvolvedores</a>.</p>';return}
 if(!['conta','favoritos','studio','progresso','vincular'].includes(page))return;
 if(!member.id){main.innerHTML=login();return}
 if(page==='conta')content='<p>Olá, <b>'+esc(member.username)+'</b>! '+go('Sair','logout')+'</p><h2>Histórico de downloads</h2>'+member.history.map(x=>'<p>'+esc(x.game)+' · v'+esc(x.version)+' · '+new Date(x.created).toLocaleDateString('pt-BR')+'</p>').join('')+'<h2>Consoles vinculados</h2>'+member.devices.map(d=>'<p>'+esc(d.device)+'</p>').join('')+go('Desvincular todos','devices');
 if(page==='favoritos')content=games.filter(g=>member.stars.includes(g.id)).map(row).join('')||'<p>Abra a ficha de um jogo para favoritar.</p>';
 if(page==='vincular')content='<p>No Doodle, abra Perfil e pressione Start. Digite apenas o código exibido no seu próprio console. Ele expira em cinco minutos.</p><form data-api="pair">'+field('Código de vínculo','code','text','maxlength="10"')+'<button>Autorizar este perfil</button></form>';
 if(page==='progresso')content=games.map(g=>'<h2>'+esc(g.title)+'</h2>'+(member.saves.some(x=>x.game===g.id)?'<p><a href="/api/save/'+g.id+'">Baixar progresso</a></p>':'')+'<form data-api="save/'+g.id+'">'+field('Substituir o save na nuvem','file','file','accept=".dsave"')+'<button>Enviar save</button></form>').join('');
 if(page==='studio'){
 const list=await api('studio');if(hash!==location.hash)return;
 content='<p>Publique gratuitamente. Envie apenas jogos que você tem direito de distribuir. Cada nova versão passa por moderação.</p><form data-api="upload">'+field('Pacote .dgame · até 80 MiB','file','file','accept=".dgame"')+'<button>Enviar para análise</button></form><h2>Envios e versões</h2>'+list.map(x=>'<p><b>'+esc(x.listing.title)+'</b> · '+esc(x.listing.author)+' · v'+esc(x.listing.version)+'<br>'+esc(x.listing.description)+'<br>'+esc(({pending:'Em análise',published:'Publicado',rejected:'Recusado'})[x.status])+(member.moderator&&x.status==='pending'?' '+go('Aprovar','allow/'+x.id)+' '+go('Recusar','deny/'+x.id):'')+'</p>').join('')
 }
 main.innerHTML='<h1>'+esc(names[page])+'</h1>'+content
}
async function refresh(){await identify();games=await (await fetch('catalog.json')).json();render()}
main.addEventListener('submit',async e=>{
 const path=e.target.dataset.api;if(!path)return;e.preventDefault();
 const form=new FormData(e.target),data=Object.fromEntries(form);
 if(path.startsWith('save/')&&!confirm('Substituir o progresso da nuvem?'))return;
 if(data.rating)data.rating=+data.rating;
 if(data.code)data.code=data.code.trim().toUpperCase();
 if(path==='account')data.create=e.submitter?.value==='new';
 try{await api(path,data.file?form:data);if(path==='pair')alert('Perfil autorizado. Volte ao Doodle e confirme o vínculo.');if(data.file)alert('Arquivo recebido.');await refresh()}catch(err){alert(err.message)}
});
main.addEventListener('click',async e=>{
 const act=e.target.dataset.action;if(!act)return;
 const [cmd,key,name]=act.split('/');
 try{
 if(cmd==='star')await api(act,{add:!member.stars.includes(key)});
 else if(cmd==='allow'||cmd==='deny')await api('mod/'+key,{allow:cmd==='allow'});
 else if(cmd==='remove')await api('remove/'+key,{name});
 else await api(cmd,{});
 await refresh()
 }catch(err){alert(err.message)}
});
identify().then(render).catch(()=>{})