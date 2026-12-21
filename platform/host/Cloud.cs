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
 static string AccountPath(string f){return Path.Combine(root,"saves",f);}
 static string profileSlot;
 static string ActiveSlot(){
    if(profileSlot==null){
       var n=new DirectoryInfo(IdentityDir()).Name;
       profileSlot=n=="saves"?"0":n.Substring(1);
    }
    return profileSlot;
 }
 static void RefreshAccount(){
    string status=AccountPath("account.status");
    if(!File.Exists(AccountPath("account.key"))){File.Delete(status);return;}
    try{
      ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
      var body=RequestCloud("console",ReadKey(AccountPath("account.key")),"",null);
      var view=json.Deserialize<Dictionary<string,object>>(utf.GetString(body));
      string result=view["username"].ToString();
      foreach(var field in new[]{"displayName","region","language","devices"})result+="|"+(view.ContainsKey(field)?Regex.Replace(Convert.ToString(view[field]),@"[\r\n|]"," "):"");
      File.WriteAllText(status,result,utf);
    }catch(WebException e){
      var http=e.Response as HttpWebResponse;
      File.WriteAllText(status,http!=null&&http.StatusCode==HttpStatusCode.Unauthorized?"!expired":"!offline",utf);
    }catch{File.WriteAllText(status,"!offline",utf);}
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
    var q=(HttpWebRequest)WebRequest.Create(new Uri(endpoint,"api/"+path));q.AllowAutoRedirect=false;q.Timeout=path.StartsWith("head/")?1800:12000;q.ReadWriteTimeout=q.Timeout;
    if(endpoint.IsLoopback)q.Proxy=null;
    if(token!=""){
      q.Headers["Authorization"]="Bearer "+token;
      q.Headers["X-Doodle-Profile"]=ActiveSlot();
      if(path=="console"){
       var profile=AccountPath("identity"+ActiveSlot()+".cfg");
       if(File.Exists(profile)){var bytes=Payload(profile);if(bytes.Length>2)q.Headers["X-Doodle-Name"]=Convert.ToBase64String(bytes,2,bytes.Length-2).TrimEnd('=').Replace('+','-').Replace('/','_');}
      }
    }
    if(key!="")q.Headers[path.StartsWith("sync/")?"X-Doodle-Base":"X-Device-Key"]=key;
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
 static string SyncHash(byte[] bytes){
    using(var h=SHA256.Create())return BitConverter.ToString(h.ComputeHash(bytes)).Replace("-","").ToLowerInvariant();
 }
 static void Cloud(string op,string game){
    ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
    var dir=IdentityDir();var auth=AccountPath("account.key");var code=AccountPath("link.txt");var pending=AccountPath("pair.key");ActiveSlot();
    if(op=="26"){FetchUpdate();return;}
    if(op=="24"){
       string tokenNow=ReadKey(auth);Check(tokenNow.Length==64,"Sem vínculo");
       var view=json.Deserialize<Dictionary<string,object>>(utf.GetString(RequestCloud("center",tokenNow,"",null)));
       var lines=new List<string>();
       foreach(string section in new[]{"friends","incoming","earned","notices"}){
        foreach(var item in (System.Collections.IEnumerable)view[section]){
         var row=(Dictionary<string,object>)item;
         if(section=="friends")lines.Add("0"+row["username"]+"   "+((bool)row["online"]?"Online":row["state"].ToString()=="friends"?"Offline":row["state"]));
         if(section=="incoming")lines.Add("0+ "+row["username"]);
         if(section=="earned")lines.Add("1"+row["label"]+"   "+row["amount"]+"/"+row["goal"]);
         if(section=="notices")lines.Add("2"+row["message"]);
        }
       }
       var invites=json.Deserialize<Dictionary<string,object>>(utf.GetString(RequestCloud("inbox",tokenNow,"",null)));
       foreach(var o in (System.Collections.IEnumerable)invites["rooms"]){
        var v=(Dictionary<string,object>)o;lines.Add("2"+v["game"]+" • "+v["room"]);
       }
       foreach(string path in Directory.GetFiles(dir,"*.sync.conflict"))lines.Add("3"+Path.GetFileName(path).Split('.')[0]);
       File.WriteAllLines(Path.Combine(dir,"online.txt"),lines.ConvertAll(x=>Regex.Replace(x,@"[\r\n\t]"," ")).ToArray(),utf);return;
    }
    if(op=="15"){
       var p=json.Deserialize<Dictionary<string,string>>(utf.GetString(RequestCloud("pair","","",null)));
       Check(Regex.IsMatch(p["code"],"^[0-9A-F]{10}$"),"Código inválido");
       File.WriteAllText(code,p["code"],utf);WriteKey(pending,p["key"]);return;
    }
    if(op=="16"){
       var p=json.Deserialize<Dictionary<string,object>>(utf.GetString(RequestCloud("device/"+File.ReadAllText(code), "",ReadKey(pending),null)));
       Check(p.ContainsKey("key"),"Aguardando autorização");WriteKey(auth,(string)p["key"]);RefreshAccount();File.Delete(code);File.Delete(pending);return;
    }
    if(op=="19"){File.Delete(AccountPath("account.status"));File.Delete(auth);File.Delete(pending);File.Delete(code);return;}
    var flag=AccountPath("auto-sync");
    if(op=="off"){File.Delete(flag);return;}
    string token=ReadKey(auth);Check(token.Length==64,"Perfil sem vínculo");Id(game);
    if(op=="on"){File.WriteAllText(flag,"1");return;}
    string stamp=Path.Combine(dir,game+"."+SyncHash(utf.GetBytes(token)).Substring(0,16)+".sync");
    string tmp=Path.Combine(dir,Guid.NewGuid().ToString("N")+".dsave");
    try{
       if(op.StartsWith("pull")){
          if(!File.Exists(flag)||!File.Exists(stamp)||Path.GetFullPath(dir)!=Path.GetFullPath(Path.Combine(root,"saves",op.Substring(4))))return;
          var prior=File.ReadAllLines(stamp);if(prior.Length!=2)return;
          string local=Path.Combine(dir,game+".sav");
          if(!File.Exists(local))return;
          var head=json.Deserialize<Dictionary<string,string>>(utf.GetString(RequestCloud("head/"+game,token,"",null)));
          if(head["digest"]==prior[0])return;
          if(SyncHash(Payload(local))!=prior[1]){File.WriteAllText(stamp+".conflict","Conflito. Exporte uma copia e escolha a versao em Progresso.");return;}
          byte[] remote=RequestCloud("save/"+game,token,"",null);
          Check(SyncHash(remote)==head["digest"]&&SyncHash(Payload(local))==prior[1],"Save alterado");
          File.WriteAllBytes(tmp,remote);
          Save(new[]{"save","import",game,tmp,"default","--replace"},dir);
          File.WriteAllLines(stamp,new[]{head["digest"],SyncHash(Payload(local))});
          File.Delete(stamp+".conflict");return;
       }
       if(op.StartsWith("auto")){
          if(!File.Exists(flag)||!File.Exists(stamp)||Path.GetFullPath(dir)!=Path.GetFullPath(Path.Combine(root,"saves",op.Substring(4))))return;
          var prior=File.ReadAllLines(stamp);if(prior.Length!=2)return;
          var raw=Payload(Path.Combine(dir,game+".sav"));var digest=SyncHash(raw);
          if(digest==prior[1])return;
          Save(new[]{"save","export",game,tmp,"default"},dir);
          Check(IdentityDir()==dir,"Perfil alterado");
          RequestCloud("sync/"+game,token,prior[0],tmp);
          File.WriteAllLines(stamp,new[]{SyncHash(File.ReadAllBytes(tmp)),digest});return;
       }
       if(op=="17"){Save(new[]{"save","export",game,tmp,"default"},dir);RequestCloud("save/"+game,token,"",tmp);}
       else if(op=="18"){File.WriteAllBytes(tmp,RequestCloud("save/"+game,token,"",null));Save(new[]{"save","import",game,tmp,"default","--replace"},dir);}
       if(op=="17"||op=="18")File.Delete(stamp+".conflict");
       if(op=="17"||op=="18")File.WriteAllLines(stamp,new[]{SyncHash(File.ReadAllBytes(tmp)),SyncHash(Payload(Path.Combine(dir,game+".sav")))});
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