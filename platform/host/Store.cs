using System;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using System.Diagnostics;
partial class Packages {
 public class Listing { public string id,title,author,version,description,sha256,coverHash; public long bytes; }
 static string ShopDir=Path.Combine(root,"shop");
 static string TextField(string value,int limit){
    string s=Regex.Replace(value??"",@"[\p{Cc}\p{Cf}\s]+"," ").Trim();
    Check(s.Length<=limit,"Campo longo");return s;
 }
 static void Shelf(string dir){
    dir=Path.GetFullPath(dir);Safe(dir);
    var offers=new List<Listing>();var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
    foreach(var file in Directory.GetFiles(dir,"*.dgame").OrderBy(x=>x)){
        string key=Unpack(file,null,false);
        Check(Path.GetFileName(file)==key+".dgame"&&seen.Add(key)&&seen.Count<=100,"Use ID.dgame, no máximo 100 jogos.");
        using(var z=ZipFile.OpenRead(file)){
            var m=json.Deserialize<Manifest>(utf.GetString(Read(z.GetEntry("dgame.json"),2097152)));
            var icon=Path.Combine(dir,key+".png");
            var png=Read(z.GetEntry("icon.png"),1048576);
            if(File.Exists(icon))Check(File.ReadAllBytes(icon).SequenceEqual(png),"Já existe uma capa diferente. Mova o PNG antes de gerar outra.");
            else File.WriteAllBytes(icon,png);
            string desc=utf.GetString(Read(z.GetEntry("info.txt"),16384)).Split('\n').FirstOrDefault(x=>x.StartsWith("descricao:"))??"";
            offers.Add(new Listing{id=key,title=TextField(m.title,100),author=TextField(m.author,80),version=TextField(m.version,32),description=TextField(desc.Length>0?desc.Substring(10):"",512),bytes=new FileInfo(file).Length,sha256=Hash(file),coverHash=Hash(icon)});
        }
    }
    Check(offers.Count>0,"Sem pacotes");File.WriteAllText(Path.Combine(dir,"catalog.json"),json.Serialize(offers),utf);
 }
 static Uri Endpoint(){
    string file=Path.Combine(ShopDir,"url.txt");Safe(file);
    Uri u=new Uri(File.ReadAllText(file,utf).Trim().TrimEnd('/')+"/",UriKind.Absolute);
    Check((u.Scheme=="https"||(u.Scheme=="http"&&u.IsLoopback))&&u.UserInfo==""&&u.Query==""&&u.Fragment=="","Use HTTPS ou localhost.");
    return u;
 }
 static void Download(Uri origin,string name,string path,long limit){
    var q=(HttpWebRequest)WebRequest.Create(new Uri(origin,name));q.AllowAutoRedirect=false;
    if(origin.IsLoopback)q.Proxy=null;
    q.Timeout=12000;q.ReadWriteTimeout=15000;q.UserAgent="Doodle/0.9.8b";
    using(var reply=(HttpWebResponse)q.GetResponse()){
        Check(reply.StatusCode==HttpStatusCode.OK&&reply.ContentLength<=limit,"Resposta inválida");
        using(var input=reply.GetResponseStream())using(var output=File.Open(path,FileMode.CreateNew)){
            var buf=new byte[65536];long count=0;var timer=Stopwatch.StartNew();
            for(int n;(n=input.Read(buf,0,buf.Length))>0;){
                count+=n;Check(count<=limit&&timer.Elapsed.TotalSeconds<600,"Limite de download");
                output.Write(buf,0,n);
            }
        }
    }
 }
 static void Online(string game){
    ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
    Safe(ShopDir);var origin=Endpoint();string cache=Path.Combine(ShopDir,"current");
    if(origin.AbsoluteUri=="http://127.0.0.1:17806/"&&File.Exists(Path.Combine(root,"portal.exe"))){
        using(var helper=Process.Start(new ProcessStartInfo(Path.Combine(root,"portal.exe"),"serve"){UseShellExecute=false,CreateNoWindow=true,WorkingDirectory=root})){
            System.Threading.Thread.Sleep(550);
        }
    }
    string stage=Path.Combine(ShopDir,"tmp-"+Guid.NewGuid().ToString("N"));Directory.CreateDirectory(stage);
    try{
        string index=Path.Combine(game==null?stage:cache,"catalog.json");
        if(game==null)Download(origin,"catalog.json",index,524288);
        else Check(File.ReadAllText(Path.Combine(cache,"source.txt"))==origin.AbsoluteUri,"Atualize o catálogo");
        var list=json.Deserialize<Listing[]>(File.ReadAllText(index,utf));Check(list.Length<=100,"Catálogo extenso");
        var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);var rows=new List<string>();
        foreach(var e in list){
            string id=Id(e.id);Check(seen.Add(id)&&e.bytes>0&&e.bytes<=2050000000&&Regex.IsMatch(e.sha256,@"\A[a-f0-9]{64}\z"),"Entrada inválida");
            if(game!=null){
                if(id!=game)continue;
                string path=Path.Combine(stage,id+".dgame");Download(origin,id+".dgame",path,e.bytes);
                Check(new FileInfo(path).Length==e.bytes&&Hash(path)==e.sha256,"Pacote inválido");
                using(var z=ZipFile.OpenRead(path)){
                    var m=json.Deserialize<Manifest>(utf.GetString(Read(z.GetEntry("dgame.json"),2097152)));
                    Check(m.id==id&&m.title==e.title&&m.version==e.version,"Identidade divergente");
                }
                Unpack(path,null,true);File.WriteAllText(Path.Combine(ShopDir,id+".receipt"),origin.AbsoluteUri+"\n"+e.version,utf);return;
            }
            string cover=Path.Combine(stage,id+".png");Download(origin,id+".png",cover,1048576);
            Check(Hash(cover)==e.coverHash,"Capa divergente");
            var png=File.ReadAllBytes(cover);
            Check(png.Length>32&&Hex(png.Take(8).ToArray())=="89504e470d0a1a0a"&&png[16]==0&&png[17]==0&&png[18]<8&&png[20]==0&&png[21]==0&&png[22]<8,"Dimensões inválidas");
            rows.Add(String.Join("\t",new[]{id,TextField(e.title,100),TextField(e.version,32),TextField(e.author,80),TextField(e.description,512),e.bytes.ToString()}));
        }
        Check(game==null,"Jogo ausente");
        File.WriteAllLines(Path.Combine(stage,"list.tsv"),rows,utf);File.WriteAllText(Path.Combine(stage,"source.txt"),origin.AbsoluteUri,utf);
        string backup=cache+".bak";
        if(Directory.Exists(backup)&&Directory.Exists(cache))Directory.Delete(backup,true);
        if(Directory.Exists(cache))Directory.Move(cache,backup);
        try{Directory.Move(stage,cache);}catch{if(!Directory.Exists(cache)&&Directory.Exists(backup))Directory.Move(backup,cache);throw;}
    }finally{if(Directory.Exists(stage))Directory.Delete(stage,true);}
 }
}
