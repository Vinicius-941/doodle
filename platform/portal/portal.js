"use strict";
const el=id=>document.getElementById(id),main=el('conteudo');
el('hoje').textContent=new Date().toLocaleDateString('pt-BR',{dateStyle:'long'});
const esc=s=>String(s??'').replace(/[&<>"']/g,x=>'&#'+x.charCodeAt(0)+';');
const clean=s=>s.normalize('NFD').replace(/[\u0300-\u036f]/g,'').toLowerCase();
let games=[];
const names={inicio:'Principal',downloads:'Downloads',acao:'Ação e aventura',construcao:'Construção',demos:'Demonstrações',console:'Meu Doodle',autor:'Desenvolvedores',ajuda:'Dúvidas',mapa:'Mapa do site',busca:'Busca'};
const cat={'doo-craft':'construcao','test-3d':'acao',quadrado:'demos'};
function size(g){return (g.bytes/1024).toLocaleString('pt-BR',{maximumFractionDigits:1})+' KB'}
const title=g=>'<a href="#jogo/'+g.id+'">'+esc(g.title)+'</a>';
const down=g=>'<a class="down" href="'+g.id+'.dgame" download>↓ Baixar .dgame</a>';
function row(g){return '<div class="row"><a href="#jogo/'+g.id+'"><img alt="" src="'+g.id+'.png"></a><div><b>'+title(g)+'</b><p>'+esc(g.description)+'</p><small>v'+esc(g.version)+' &nbsp;|&nbsp; '+size(g)+' &nbsp;|&nbsp; Grátis</small></div></div>'}
const pages={
 console:'<ol><li>Deixe este servidor aberto no computador. Abra <b>doodle.exe</b> no pacote 0.7.</li><li>Selecione Loja e confirme com Z. Pressione a tecla A (botão X do console) para abrir o catálogo online e novamente para sincronizar.</li><li>Escolha o jogo com as setas e confirme com Z. O console baixa e instala o pacote. X no teclado volta.</li></ol><h2>Outro Doodle no mesmo PC</h2><p>Na versão 0.6 ou posterior, grave <code>http://127.0.0.1:17806/</code> no arquivo <code>shop/url.txt</code>. A 0.5 aceita o arquivo ID.dgame diretamente na pasta catalog com o console fechado.</p>',
 autor:'<p>Esta página funciona no seu computador. Para incluir um jogo, use a edição D do Doodle.</p><ol><li>Execute <code>doo.cmd pack MeuJogo</code> no terminal do SDK.</li><li>Copie o arquivo ID.dgame gerado em .doodle para a pasta <b>portal</b> da instalação que está servindo o site.</li><li>Na pasta da instalação, execute <code>packages.exe shelf portal</code>. Ao atualizar uma capa, mova o PNG anterior antes de gerar o catálogo.</li><li>Recarregue esta página e sincronize o console.</li></ol><p>Nenhum arquivo é enviado a um serviço externo.</p>',
 ajuda:'<h3>Preciso estar na internet?</h3><p>Não. O site e o catálogo funcionam neste PC, mesmo com o Wi-Fi desligado.</p><h3>Onde estão os jogos?</h3><p>Abra <a href="#downloads">Downloads</a> para ver a lista. Para instalar diretamente no console, veja <a href="#console">Meu Doodle</a>.</p><h3>Como encerro o servidor?</h3><p>Use <b>portal.exe stop no terminal</b>. Fechar a aba não encerra o servidor. Se houver duas cópias do Doodle, só a primeira serve o catálogo até você encerrá-la.</p>'
};
function render(){
 let [p,k]=location.hash.slice(1).split('/');p=p||'inicio';
 let g=games.find(x=>x.id===k),name=names[p]||(g?g.title:'Página não encontrada'),html='';
 if(p==='jogo'&&g){html='<img class="cover" src="'+g.id+'.png" alt=""><p>'+esc(g.description)+'</p><p>Versão '+esc(g.version)+' | '+size(g)+' | Gratuito</p>'+(g.author?'<p>Por '+esc(g.author)+'</p>':'')+down(g)+' &nbsp; <a href="#console">Como instalar?</a><p>SHA-256<br><code>'+esc(g.sha256)+'</code></p>'}
 else if(Object.hasOwn(pages,p))html=pages[p];
 else if(p==='mapa')html=Object.keys(names).filter(n=>n!=='busca').map(n=>'<p><a href="#'+n+'">'+names[n]+'</a></p>').join('');
 else{
 let list=games;
 if(p==='inicio'&&games.length){
 let f=games.find(x=>x.id==='doo-craft')||games[0];
 html='<div class="lead"><img src="'+f.id+'.png" alt=""><div class="flag">EM DESTAQUE</div><h3>'+title(f)+'</h3><p>'+esc(f.description)+'</p>'+down(f)+'</div><h2>Central de downloads</h2>';name='Bem-vindo ao Doodle Online!'}
 else if(p==='busca'){let q='';try{q=decodeURIComponent(k||'')}catch{}el('q').value=q;list=games.filter(x=>clean([x.title,x.description,x.author].join(' ')).includes(clean(q)));html='<p>Resultados para <b>'+esc(q)+'</b></p>'}
 else if(p!=='downloads')list=games.filter(x=>cat[x.id]===p);
 html+=list.map(row).join('')||'<p>Nenhum resultado. <a href="#downloads">Ver todos</a></p>'}
 el('onde').textContent=name;document.title=name+' - Doodle Online';main.innerHTML='<h1>'+esc(name)+'</h1>'+html;
 if(typeof community==='function')community(p,k).catch(e=>alert(e.message));
 document.querySelectorAll('nav a').forEach(a=>a.classList.toggle('on',a.hash==='#'+p));
}
el('buscar').onsubmit=e=>{e.preventDefault();location.hash='busca/'+encodeURIComponent(el('q').value.trim());render()};
fetch('catalog.json').then(r=>r.json()).then(list=>{games=list.filter(x=>/^[a-z0-9_-]{1,64}$/i.test(x.id)).sort((a,b)=>a.title.localeCompare(b.title,'pt-BR'));el('lista').innerHTML=games.map(title).join('');el('status').textContent='● '+games.length+' jogos disponíveis';window.onhashchange=render;render()}).catch(()=>{el('status').textContent='Indisponível';main.textContent='Falha ao abrir catalog.json. Regenere o índice com packages.exe shelf portal.'});