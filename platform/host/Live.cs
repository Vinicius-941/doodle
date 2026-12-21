using System;
using System.IO;
using System.Net;
using System.Net.WebSockets;
using System.Threading;
using System.Threading.Tasks;
using System.Text;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;
using System.Collections.Concurrent;
using System.Linq;

partial class Packages {
 static object gate=new object();
 static void Event(string type,string data){
    lock(gate){Console.WriteLine(type+"\t"+Regex.Replace(data??"",@"[\r\n\t]"," "));Console.Out.Flush();}
 }
 static async Task Receive(ClientWebSocket ws){
    var b=new byte[8192];
    var decoder=new JavaScriptSerializer();
    try{while(true){
       int used=0;
       WebSocketReceiveResult r;
       do{
         r=await ws.ReceiveAsync(new ArraySegment<byte>(b,used,b.Length-used),CancellationToken.None);
         if(r.MessageType!=WebSocketMessageType.Text)return;
         used+=r.Count;Check(used<b.Length,"size");
       }while(!r.EndOfMessage);
       string raw=utf.GetString(b,0,used);
       var m=decoder.Deserialize<Dictionary<string,object>>(raw);
       string t=(string)m["type"];
       if(t=="arena"){
          var values=((System.Collections.IEnumerable)m["values"]).Cast<object>().Select(x=>Convert.ToInt32(x).ToString()).ToArray();
          if(values.Length==17)Event("arena",String.Join(" ",values));
          continue;
       }
       if(t=="ready")Event("user",(string)m["name"]);
       if(t=="room")Event("room",(string)m["id"]);
       if(t=="left")Event("room","");
       if(t=="pong")Event("ping","ok");
       Event("event",raw);
    }}catch{}finally{Event("offline","");ws.Abort();}
 }
 static void Submit(string path,string token,object payload){
    var q=(HttpWebRequest)WebRequest.Create(new Uri(Endpoint(),"api/"+path));
    q.Method="POST";q.AllowAutoRedirect=false;q.Timeout=6000;q.ReadWriteTimeout=6000;
    q.ContentType="application/json";q.Headers["Authorization"]="Bearer "+token;q.Headers["X-Doodle-Profile"]=ActiveSlot();
    byte[] b=utf.GetBytes(json.Serialize(payload));q.ContentLength=b.Length;
    using(var dst=q.GetRequestStream())dst.Write(b,0,b.Length);
    using(var response=q.GetResponse()){}
 }
 static string PendingDir(string dir,string token,string game){
    string folder=Path.Combine(dir,"pending-"+SyncHash(utf.GetBytes(token)).Substring(0,16),Id(game));Directory.CreateDirectory(folder);Safe(folder);return folder;
 }
 static void RecordScore(string folder,string op,string key,int amount){
    Id(key);Check(amount>=0&&key.Length<=32,"score");
    string path=Path.Combine(folder,(op=="leaderboard_submit"?"score-":"badge-")+key+".txt");
    if(!File.Exists(path)&&Directory.GetFiles(folder,"*.txt").Length>=128)throw new IOException();
    int old=0;if(File.Exists(path))int.TryParse(File.ReadAllText(path),out old);
    File.WriteAllText(path,Math.Max(old,op=="achievement_unlock"?int.MaxValue:amount).ToString());
 }
 static void FlushScores(string folder,string id,string token){
    foreach(string path in Directory.GetFiles(folder,"*.txt")){
       string item=Path.GetFileNameWithoutExtension(path);var value=File.ReadAllText(path);
       string key=Id(item.Substring(6));
       var payload=new Dictionary<string,object>{{item.StartsWith("score-")?"board":"badge",key},{"value",int.Parse(value)}};
       try{Submit("play/"+id,token,payload);if(File.Exists(path)&&File.ReadAllText(path)==value)File.Delete(path);Event("sent",key);}
       catch(WebException ex){if(ex.Response==null)return;ex.Response.Close();}
    }
 }
 static int Live(string id){
    Console.InputEncoding=new UTF8Encoding(false);Console.OutputEncoding=new UTF8Encoding(false);
    ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
    var dir=IdentityDir();var auth=AccountPath("account.key");ActiveSlot();
    var token=ReadKey(auth);Check(token.Length==64,"Vincule a conta");
    var endpoint=Endpoint();Id(id);
    var uri=new UriBuilder(new Uri(endpoint,"online"));uri.Scheme=endpoint.Scheme=="https"?"wss":"ws";uri.Port=endpoint.Port;
    using(var ws=new ClientWebSocket()){
       ws.Options.SetRequestHeader("Authorization","Bearer "+token);ws.Options.SetRequestHeader("X-Doodle-Profile",ActiveSlot());
       ws.ConnectAsync(uri.Uri,new CancellationTokenSource(6000).Token).GetAwaiter().GetResult();
       var receiving=Receive(ws);
       var work=new BlockingCollection<string[]>(32);
       var folder=PendingDir(dir,token,id);
       var sender=Task.Run(()=>{
        try{FlushScores(folder,id,token);}catch{}
        foreach(var a in work.GetConsumingEnumerable()){
         try{
          var op=a[0];var key=Id(a[1]);int n=int.Parse(a[2]);Check(n>=0,"score");
          if(op=="leaderboard_read"){
            Event("ranking",utf.GetString(RequestCloud("ranking/"+id+"/"+key,token,"",null)));continue;
          }
          RecordScore(folder,op,key,n);FlushScores(folder,id,token);
         }catch{Event("error","Falha ao sincronizar");}
        }
       });
       string line;
       while(!receiving.IsCompleted&&(line=Console.ReadLine())!=null){
        try{
         var a=line.Split('\t');var op=a[0];
         if(op=="close")break;
         if(op=="achievement_progress"||op=="achievement_unlock"||op=="leaderboard_submit"||op=="leaderboard_read"){
          if(!work.TryAdd(a))Event("error","Fila cheia");continue;
         }
         string kind=op=="room_create"?"create":op=="room_join"?"join":op=="room_match"?"match":op=="room_leave"?"leave":op=="room_list"?"list":op=="network_send"?"data":"ping";
         var pack=new JavaScriptSerializer().Serialize(new{type=kind,game=id,id=kind=="join"?a[1]:"",data=kind=="data"?new{channel=a[1],value=a[2]}:null});
         ws.SendAsync(new ArraySegment<byte>(utf.GetBytes(pack)),WebSocketMessageType.Text,true,new CancellationTokenSource(2500).Token).GetAwaiter().GetResult();
        }catch{Event("error","Falha na sala");}
       }
       work.CompleteAdding();sender.Wait(5000);
    }
    return 0;
 }
}
