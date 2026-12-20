using System;
using System.IO;
using System.Net;
using System.Text;
using System.Security.Cryptography;
using System.Collections.Generic;
using System.Text.RegularExpressions;

partial class Packages {
 static string IdentityDir(){
    var dir=Path.Combine(root,"saves");string file=Path.Combine(dir,"player.cfg");
    if(File.Exists(file)){
      byte[] data;try{data=Payload(file);}catch{data=Payload(file+".bak");}
      Check(data.Length==1&&data[0]>='0'&&data[0]<='7',"Perfil inválido");
      if(data[0]!='0')dir=Path.Combine(dir,"p"+(char)data[0]);
    }
    Directory.CreateDirectory(dir);Safe(dir);return dir;
 }
 static string ReadKey(string file){
    if(!File.Exists(file))return "";
    return utf.GetString(ProtectedData.Unprotect(File.ReadAllBytes(file),utf.GetBytes(Endpoint().AbsoluteUri),DataProtectionScope.CurrentUser));
 }
 static void WriteKey(string file,string token){
    File.WriteAllBytes(file,ProtectedData.Protect(utf.GetBytes(token),utf.GetBytes(Endpoint().AbsoluteUri),DataProtectionScope.CurrentUser));
 }
 static byte[] RequestCloud(string path,string token,string key,string upload){
    var endpoint=Endpoint();
    var q=(HttpWebRequest)WebRequest.Create(new Uri(endpoint,"api/"+path));q.AllowAutoRedirect=false;q.Timeout=22000;q.ReadWriteTimeout=22000;
    if(endpoint.IsLoopback)q.Proxy=null;
    if(token!="")q.Headers["Authorization"]="Bearer "+token;
    if(key!="")q.Headers["X-Device-Key"]=key;
    if(upload!=null){
       string sep="doodle"+Guid.NewGuid().ToString("N");
       byte[] start=utf.GetBytes("--"+sep+"\r\nContent-Disposition: form-data; name=\"file\"; filename=\"game.dsave\"\r\nContent-Type: application/octet-stream\r\n\r\n"),end=utf.GetBytes("\r\n--"+sep+"--\r\n");
       q.Method="POST";q.ContentType="multipart/form-data; boundary="+sep;
       q.ContentLength=start.Length+new FileInfo(upload).Length+end.Length;
       using(var output=q.GetRequestStream())using(var file=File.OpenRead(upload)){output.Write(start,0,start.Length);file.CopyTo(output);output.Write(end,0,end.Length);}
    }
    using(var reply=(HttpWebResponse)q.GetResponse())using(var stream=reply.GetResponseStream())using(var data=new MemoryStream()){
       Check(reply.StatusCode==HttpStatusCode.OK,"Servidor indisponível");
       var buf=new byte[32768];for(int n;(n=stream.Read(buf,0,buf.Length))>0;){Check(data.Length+n<=34000000,"Arquivo grande demais");data.Write(buf,0,n);}return data.ToArray();
    }
 }
 static void Cloud(string op,string game){
    ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
    var dir=IdentityDir();var auth=Path.Combine(dir,"account.key");var code=Path.Combine(dir,"link.txt");var pending=Path.Combine(dir,"pair.key");
    if(op=="15"){
       var p=json.Deserialize<Dictionary<string,string>>(utf.GetString(RequestCloud("pair","","",null)));
       Check(Regex.IsMatch(p["code"],"^[0-9A-F]{10}$"),"Código inválido");
       File.WriteAllText(code,p["code"],utf);WriteKey(pending,p["key"]);return;
    }
    if(op=="16"){
       var p=json.Deserialize<Dictionary<string,object>>(utf.GetString(RequestCloud("device/"+File.ReadAllText(code), "",ReadKey(pending),null)));
       Check(p.ContainsKey("key"),"Aguardando autorização");WriteKey(auth,(string)p["key"]);File.Delete(code);File.Delete(pending);return;
    }
    if(op=="19"){File.Delete(auth);File.Delete(pending);File.Delete(code);return;}
    string token=ReadKey(auth);Check(token.Length==64,"Perfil sem vínculo");Id(game);
    string tmp=Path.Combine(dir,Guid.NewGuid().ToString("N")+".dsave");
    try{
       if(op=="17"){Save(new[]{"save","export",game,tmp,"default"});RequestCloud("save/"+game,token,"",tmp);}
       else if(op=="18"){File.WriteAllBytes(tmp,RequestCloud("save/"+game,token,"",null));Save(new[]{"save","import",game,tmp,"default","--replace"});}
    }finally{File.Delete(tmp);}
 }
 static void RefreshInstalled(){
    string current=Path.Combine(ShopDir,"current");
    var list=json.Deserialize<Listing[]>(File.ReadAllText(Path.Combine(current,"catalog.json"),utf));
    foreach(var offer in list){
      var id=Id(offer.id);var receipt=Path.Combine(ShopDir,id+".receipt");
      var folder=Path.Combine(root,"games",id);
      if(!Directory.Exists(folder)||!File.Exists(receipt))continue;
      string prior=Field(folder,"versao","");Version before,after;
      if(File.ReadAllText(receipt)==Endpoint().AbsoluteUri+"\n"+prior&&Version.TryParse(prior,out before)&&Version.TryParse(offer.version,out after)&&after>before)Online(id);
    }
 }
}