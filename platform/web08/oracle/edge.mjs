// Only approved game assets enter this bucket. Never route /api or saves here.
export default {
 async fetch(request,env,ctx){
  const url=new URL(request.url)
  const match=/^\/([a-zA-Z0-9_-]{1,64})\.(png|dgame)$/.exec(url.pathname)
  if(!match||match[1]==='passaro'||!['GET','HEAD'].includes(request.method))return fetch(request)
  const game=match[2]==='dgame'
  const origin=(op,hash='')=>{
   const headers=new Headers({'X-Doodle-Object':op,'X-Doodle-Digest':hash,'Accept-Encoding':'identity','Cache-Control':'no-cache'})
   if(op==='count')for(const k of ['cookie','authorization'])if(request.headers.has(k))headers.set(k,request.headers.get(k))
   return fetch(url,{headers,redirect:'manual',cache:'no-store'})
  }
  const description=await origin('describe')
  if(!description.ok)return description
  const {digest,bytes}=await description.json()
  if(!/^[0-9a-f]{64}$/.test(digest)||!Number.isSafeInteger(bytes)||bytes<=0||bytes>80*1024*1024)return new Response(null,{status:502})
  const key='catalog/'+digest
  let object=await env.GAMES.get(key,{range:request.headers})
  if(!object){
   if(env.FILL!=='yes')return new Response('Arquivo ainda não replicado',{status:503})
   const source=await origin('fill',digest)
   if(source.status!==200||Number(source.headers.get('Content-Length'))!==bytes)return new Response(null,{status:503})
   await env.GAMES.put(key,source.body,{sha256:digest})
   object=await env.GAMES.get(key,{range:request.headers})
  }
  if(!object||object.size!==bytes)return new Response(null,{status:502})
  const h=new Headers({'Content-Type':game?'application/octet-stream':'image/png','X-Content-Type-Options':'nosniff','Accept-Ranges':'bytes','ETag':'"'+digest+'"','Cache-Control':'no-cache'})
  if(game)h.set('Content-Disposition','attachment; filename="'+match[1]+'.dgame"')
  const range=object.range
  if(range&&range.length)h.set('Content-Range','bytes '+range.offset+'-'+(range.offset+range.length-1)+'/'+bytes)
  h.set('Content-Length',String(range?.length||bytes))
  if(game&&request.method==='GET'&&!range?.offset)ctx.waitUntil(origin('count').then(r=>r.body?.cancel()))
  return new Response(request.method==='HEAD'?null:object.body,{headers:h,status:range?.length?206:200})
 }
}
