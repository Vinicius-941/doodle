using System;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using System.Text.RegularExpressions;

class Portal {
 const int port=17806;
 static string root=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"portal");
 static Semaphore slots=new Semaphore(12,12);
 static void Send(NetworkStream stream,string s){var b=Encoding.ASCII.GetBytes(s);stream.Write(b,0,b.Length);}
 static void Serve(object state){
  try{using(var client=(TcpClient)state){
    client.ReceiveTimeout=5000;client.SendTimeout=15000;
    using(var stream=client.GetStream()){
      var data=new byte[8192];int count=0;
      while(count<data.Length){
        int b=stream.ReadByte();if(b<0)return;data[count++]=(byte)b;
        if(count>=4&&data[count-4]==13&&data[count-3]==10&&data[count-2]==13&&b==10)break;
      }
      var head=Encoding.ASCII.GetString(data,0,count);
      var request=head.Split('\r')[0].Split(' ');
      if(request.Length!=3||(request[0]!="GET"&&request[0]!="HEAD")||!Regex.IsMatch(head,@"\r\nHost: (127\.0\.0\.1|localhost):17806\r\n",RegexOptions.IgnoreCase))return;
      string name=request[1].Split('?')[0];if(name=="/")name="/index.html";
      if(!Regex.IsMatch(name,@"\A/[A-Za-z0-9_-]{1,64}\.(html|css|js|png|dgame|json)\z")){Send(stream,"HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");return;}
      name=name.Substring(1);string path=Path.Combine(root,name);
      if(!File.Exists(path)||(File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0){Send(stream,"HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");return;}
      var ext=Path.GetExtension(path);
      string type=ext==".html"?"text/html; charset=utf-8":ext==".css"?"text/css":ext==".js"?"text/javascript":ext==".json"?"application/json":ext==".png"?"image/png":"application/octet-stream";
      using(var f=File.OpenRead(path)){
       Send(stream,"HTTP/1.1 200 OK\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nContent-Security-Policy: default-src 'self'; frame-ancestors 'none'; base-uri 'none'; object-src 'none'\r\nContent-Type: "+type+"\r\nContent-Length: "+f.Length+"\r\n"+(ext==".dgame"?"Content-Disposition: attachment; filename=\""+name+"\"\r\n":"")+"\r\n");
       if(request[0]=="GET")f.CopyTo(stream);
      }
    }
  }}catch(IOException){}catch(SocketException){}catch(UnauthorizedAccessException){}finally{slots.Release();}
 }
 [STAThread] static int Main(string[] a){
  try{
   if(a.Length==0&&File.Exists(Path.Combine(root,"../shop/url.txt"))&&File.ReadAllText(Path.Combine(root,"../shop/url.txt")).Trim()=="https://omniconvert.tech/"){
     System.Diagnostics.Process.Start("https://omniconvert.tech/");return 0;
   }
   if(a.Length==0){
     try{
       var request=(HttpWebRequest)WebRequest.Create("http://127.0.0.1:17808/catalog.json");
       request.Proxy=null;request.Timeout=1500;request.AllowAutoRedirect=false;
       using(var response=(HttpWebResponse)request.GetResponse()){
         if(response.StatusCode==HttpStatusCode.OK){
           System.Diagnostics.Process.Start("http://127.0.0.1:17808/");return 0;
         }
       }
     }catch(WebException){}
   }
   bool first;
   using(var stop=new EventWaitHandle(false,EventResetMode.ManualReset,@"Local\DoodlePortal17806",out first)){
    if(a.Length>0&&a[0]=="stop"){stop.Set();return 0;}
    if(!first){if(a.Length==0)System.Diagnostics.Process.Start("http://127.0.0.1:17806/");return 0;}
    var listener=new TcpListener(IPAddress.Loopback,port);listener.ExclusiveAddressUse=true;listener.Start(16);
    try{
      if(a.Length==0)System.Diagnostics.Process.Start("http://127.0.0.1:17806/");
      while(!stop.WaitOne(35)){
        while(listener.Pending()){
          var c=listener.AcceptTcpClient();if(!slots.WaitOne(0))c.Close();else ThreadPool.QueueUserWorkItem(Serve,c);
        }
      }
    }finally{listener.Stop();}
   }return 0;
  }catch(Exception e){File.WriteAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"portal-error.log"),e.Message);return 1;}
 }
}
