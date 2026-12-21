using System;
using System.IO;
using System.IO.Compression;
using System.Text;
using System.Text.RegularExpressions;
using System.Collections.Generic;
using System.Security.Cryptography;
using System.Linq;
using System.Diagnostics;
using System.Web.Script.Serialization;

partial class Packages {
 static string root=AppDomain.CurrentDomain.BaseDirectory;
 static string catalog=Path.Combine(root,"catalog");
 static UTF8Encoding utf=new UTF8Encoding(false,true);
 static JavaScriptSerializer json=new JavaScriptSerializer{MaxJsonLength=2097152,RecursionLimit=10};
 static void Check(bool ok,string message){if(!ok)throw new InvalidDataException(message);}
 static string Id(string s){Check(Regex.IsMatch(s,@"\A[A-Za-z0-9_-]{1,64}\z"),"ID inválido");PathOK(s);return s;}
 static void Safe(string p){Check((File.GetAttributes(p)&FileAttributes.ReparsePoint)==0,"Link recusado");}
 static void PathOK(string s){
   Check(s.Length>0&&s.Length<=220&&s.IsNormalized(),"Nome inválido");
   foreach(string x in s.Split('/'))Check(x.Length>0&&x.TrimEnd(' ','.')==x&&x.IndexOfAny(Path.GetInvalidFileNameChars())<0&&
    !Regex.IsMatch(x,@"^(con|aux|nul|prn|conin\$|conout\$|com[0-9¹²³]|lpt[0-9¹²³]) *(\.|$)",RegexOptions.IgnoreCase),"Caminho recusado");
   Check(!Regex.IsMatch(s,@"\.(exe|dll|com|bat|cmd|ps1|so|dylib|scr|sav|dsave|du|doo|lnk)$",RegexOptions.IgnoreCase),"Tipo proibido");
 }
 static string Hex(byte[] hash){return BitConverter.ToString(hash).Replace("-","").ToLowerInvariant();}
 static string Hash(string path){using(var h=SHA256.Create())using(var f=File.OpenRead(path))return Hex(h.ComputeHash(f));}
 static IEnumerable<string> Files(string dir){
   Safe(dir);foreach(string p in Directory.GetFileSystemEntries(dir)){Safe(p);if(Directory.Exists(p)){foreach(var f in Files(p))yield return f;}else yield return p;}
 }
 static string Field(string dir,string key,string fallback){
   var f=Path.Combine(dir,"info.txt");Check(new FileInfo(f).Length<=16384,"info.txt grande");
   foreach(var l in File.ReadAllLines(f,utf))if(l.StartsWith(key+":"))return l.Substring(key.Length+1).Trim();
   return fallback;
 }
 public class Item{public long bytes;public string sha256;}
 public class Manifest{
   public string id,title,author,version;
   public int format,bytecode,width,height;
   public string runtime,entry,cover;
   public string[] languages,permissions;
   public Dictionary<string,Item> files;
 }
 static void Write(ZipArchive z,string name,byte[] b){using(var f=z.CreateEntry(name).Open())f.Write(b,0,b.Length);}
 static void Pack(string dir,string id,string output){
   dir=Path.GetFullPath(dir).TrimEnd('\\');Id(id);
   var m=new Manifest{id=id,title=Field(dir,"titulo",""),author=Field(dir,"autor",""),version=Field(dir,"versao",""),format=1,bytecode=1,width=640,height=360,runtime="0.5",entry="jogo.doobc",cover="icon.png",languages=Field(dir,"idiomas","pt-BR").Split(','),permissions=new[]{"save"},files=new Dictionary<string,Item>()};
   string tmp=output+"."+Guid.NewGuid().ToString("N");
   try{
    using(var z=ZipFile.Open(tmp,ZipArchiveMode.Create)){
     foreach(var p in Files(dir).OrderBy(x=>x,StringComparer.Ordinal)){
      string rel=p.Substring(dir.Length+1).Replace('\\','/');
      PathOK(rel);m.files.Add(rel,new Item{bytes=new FileInfo(p).Length,sha256=Hash(p)});
      z.CreateEntryFromFile(p,rel);
     }
     Write(z,"dgame.json",utf.GetBytes(json.Serialize(m)));
    }
    Unpack(tmp,null,false);
    if(File.Exists(output))File.Replace(tmp,output,null);else File.Move(tmp,output);
   }finally{if(File.Exists(tmp))File.Delete(tmp);}
 }
 static byte[] Read(ZipArchiveEntry e,int limit){
   Check(e!=null&&e.Length<=limit,"Metadados inválidos");
   using(var f=e.Open()){var b=new byte[(int)e.Length];int at=0;while(at<b.Length){int n=f.Read(b,at,b.Length-at);Check(n>0,"Truncado");at+=n;}Check(f.ReadByte()==-1,"Tamanho incorreto");return b;}
 }
 static void ConsoleCheck(string mode,string id){
   var p=new ProcessStartInfo(Path.Combine(root,"doodle.exe"),mode+" "+id){WorkingDirectory=root,UseShellExecute=false,CreateNoWindow=true};
   using(var run=Process.Start(p)){run.WaitForExit();Check(run.ExitCode==0,"Console recusou o pacote. Consulte failure.log");}
 }
 static string Unpack(string path,string expected,bool install){
   Directory.CreateDirectory(catalog);Safe(catalog);
   string stage=Path.Combine(root,".import-"+Guid.NewGuid().ToString("N"));
   Directory.CreateDirectory(stage);
   try{
    Safe(path);Check(new FileInfo(path).Length<=2050000000,"Arquivo grande demais");
    Manifest m;
    using(var z=ZipFile.OpenRead(path)){
     Check(z.Entries.Count<=8192,"Muitas entradas");
     m=json.Deserialize<Manifest>(utf.GetString(Read(z.GetEntry("dgame.json"),2097152)));
     Id(m.id);Check(expected==null||expected==m.id,"ID diferente do nome do arquivo");
     Check(m.format==1&&m.bytecode==1&&m.entry=="jogo.doobc"&&m.cover=="icon.png"&&m.runtime=="0.5"&&m.width==640&&m.height==360&&m.permissions.SequenceEqual(new[]{"save"})&&m.files.Count+1==z.Entries.Count,"Formato incompatível");
     var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
     long total=0;
     foreach(var e in z.Entries){
      string rel=e.FullName;PathOK(rel);
      Check(seen.Add(rel)&&((e.ExternalAttributes>>16)&0xf000)!=0xa000&&(e.ExternalAttributes&1024)==0,"Link ou nome duplicado");
      if(rel=="dgame.json")continue;
      Item it=m.files[rel];Check(it.bytes==e.Length&&e.Length<=2048000000-total,"Tamanho inválido");total+=e.Length;
      string dest=Path.Combine(stage,rel);Directory.CreateDirectory(Path.GetDirectoryName(dest));
      using(var i=e.Open())using(var o=File.Open(dest,FileMode.CreateNew,FileAccess.Write)){
       byte[] buf=new byte[65536];long left=e.Length;
       for(int n;(n=i.Read(buf,0,buf.Length))!=0;){Check(n<=left,"Expansão inválida");o.Write(buf,0,n);left-=n;}
       Check(left==0,"Arquivo truncado");
      }
      Check(Hash(dest)==it.sha256,"Falha de integridade");
     }
    }
    Check(m.title.Length>0&&m.version.Length>0&&Field(stage,"titulo","")==m.title&&Field(stage,"versao","")==m.version,"Dados divergentes");
    string bc=Path.Combine(stage,"jogo.doobc");
    Check(new FileInfo(bc).Length<=12582912,"Bytecode grande demais");
    using(var f=new BinaryReader(File.OpenRead(bc)))Check(Hex(f.ReadBytes(8))=="444f4f4243000100","Bytecode inválido");
    Check(File.Exists(Path.Combine(stage,"icon.png")),"Falta capa");
    var manifest=File.ReadAllLines(Path.Combine(stage,"manifesto.sha256"),utf);
    var names=new HashSet<string>(StringComparer.Ordinal);
    foreach(var line in manifest){string name=line.Substring(66);Check(names.Add(name)&&name!="manifesto.sha256"&&line==m.files[name].sha256+"  "+name,"Manifesto inválido");}
    Check(names.Count==m.files.Count-1,"Manifesto incompleto");
    if(expected!=null||install){
     string dest=Path.Combine(catalog,m.id),old=stage+".old";
     bool exists=Directory.Exists(dest);
     if(exists){Safe(dest);if(expected!=null)throw new Exception("ID já existe no catálogo. Use install para atualizar.");Directory.Move(dest,old);}
     try{Directory.Move(stage,dest);if(install)ConsoleCheck("--install",m.id);}
     catch{if(Directory.Exists(dest))Directory.Move(dest,stage);if(exists)Directory.Move(old,dest);throw;}
     if(exists)Directory.Delete(old,true);
    }
    return m.id;
   }finally{if(Directory.Exists(stage))Directory.Delete(stage,true);}
 }
 static ulong Sum(byte[] b){unchecked{ulong h=14695981039346656037UL;foreach(byte v in b)h=(h^v)*1099511628211UL;return h;}}
 static byte[] Payload(string file){
   Safe(file);Check(new FileInfo(file).Length<=33554440,"Save grande demais");
   using(var f=new BinaryReader(File.OpenRead(file))){ulong h=f.ReadUInt64();var b=f.ReadBytes(33554432);Check(h==Sum(b),"Save danificado");return b;}
 }
 static void Save(string[] a,string expectedDir=null){
   var id=Id(a[2]);string file=Path.GetFullPath(a[3]);string dir=Path.Combine(root,"saves");Directory.CreateDirectory(dir);Safe(dir);
   string player=Path.Combine(dir,"player.cfg");
   if(File.Exists(player)){
     byte[] data;try{data=Payload(player);}catch{data=Payload(player+".bak");}
     Check(data.Length==1&&data[0]>='0'&&data[0]<='7',"Perfil inválido");
     if(data[0]!='0'){dir=Path.Combine(dir,"p"+(char)data[0]);Directory.CreateDirectory(dir);Safe(dir);}
   }
   Check(expectedDir==null||expectedDir==dir,"Perfil alterado");
   string slot=a.Length>4?Id(a[4]):"default";
   string path=Path.Combine(dir,id+(slot=="default"?"":"."+slot)+".sav");
   Check(file.EndsWith(".dsave",StringComparison.OrdinalIgnoreCase),"Use .dsave");
   if(a[1]=="export"){
    byte[] b;try{b=Payload(path);}catch{b=Payload(path+".bak");}
    string folder=Path.Combine(root,"games",id);string version=File.Exists(Path.Combine(folder,"info.txt"))?Field(folder,"versao",""):"";
    using(var z=ZipFile.Open(file,ZipArchiveMode.Create)){
     Write(z,"payload",b);
     using(var sha=SHA256.Create())Write(z,"dsave.json",utf.GetBytes(json.Serialize(new{format=1,schema=1,id,slot,version,bytes=b.Length,sha256=Hex(sha.ComputeHash(b))})));
    }
   }else{
    Check(a[1]=="import","Use export ou import");
    Safe(file);Check(new FileInfo(file).Length<=34000000,"Arquivo grande demais");
    using(var z=ZipFile.OpenRead(file)){
     Check(z.Entries.Count==2,"Save inválido");
     var m=json.Deserialize<Dictionary<string,object>>(utf.GetString(Read(z.GetEntry("dsave.json"),16384)));
     byte[] b=Read(z.GetEntry("payload"),33554432);
     using(var sha=SHA256.Create())Check((string)m["id"]==id&&(int)m["format"]==1&&(int)m["schema"]==1&&(int)m["bytes"]==b.Length&&Hex(sha.ComputeHash(b))==(string)m["sha256"],"Save incompatível ou corrompido");
     if(a.Length<=4&&Id((string)m["slot"])!="default")path=Path.Combine(dir,id+"."+Id((string)m["slot"])+".sav");
     bool exists=File.Exists(path);
     if(exists){Safe(path);Check(a.Length==6&&a[5]=="--replace","Slot ocupado. Informe o slot e --replace para confirmar.");}
     string tmp=path+"."+Guid.NewGuid().ToString("N");
     try{
      using(var w=new BinaryWriter(File.Open(tmp,FileMode.CreateNew))){w.Write(Sum(b));w.Write(b);}
      Check(Payload(tmp).SequenceEqual(b),"Gravação incompleta");
      if(exists)File.Replace(tmp,path,path+".bak");else File.Move(tmp,path);
     }finally{if(File.Exists(tmp))File.Delete(tmp);}
    }
   }
 }
 static int Main(string[] a){
   if(a.Length==2&&a[0]=="apply-signed"){try{return ApplySigned(int.Parse(a[1]));}catch{return 1;}}
   if(a.Length==1&&a[0]=="check-feed"){try{CheckFeed();return 0;}catch{return 1;}}
   if(a.Length==1&&a[0]=="fetch-signed"){try{FetchUpdate();return 0;}catch{return 1;}}
   if(a.Length==1&&a[0]=="session"){RefreshAccount();return 0;}
   if(a.Length==2&&a[0]=="live"){try{return Live(a[1]);}catch{return 1;}}
   try{
    using(var guard=new System.Threading.Mutex(false,@"Local\DoodlePackages05")){
     Check(guard.WaitOne(0),"Outra operação em andamento");
     try{
      switch(a[0]){
       case "cloud":Cloud(a[1],a[2]);break;
       case "online":Online(a.Length==2?a[1]:null);if(a.Length==1&&File.Exists(Path.Combine(ShopDir,"automatic.cfg")))RefreshInstalled();break;
       case "shelf":Shelf(a[1]);break;
       case "upgrade":Upgrade();break;
       case "pack":Pack(a[1],a[2],a[3]);break;
       case "verify":case "install":Console.WriteLine(Unpack(a[1],null,a[0]=="install"));break;
       case "save":Save(a);break;
       case "scan":foreach(var p in Directory.GetFiles(catalog,"*.dgame")){
         try{Unpack(p,Id(Path.GetFileNameWithoutExtension(p)),false);File.Move(p,p+".imported");}
         catch(Exception e){Console.Error.WriteLine(e.Message);}
        }break;
       default:throw new Exception("Comando inválido");
      }
     }finally{guard.ReleaseMutex();}
    }
    return 0;
   }catch(Exception e){if(a.Length>0&&a[0]=="online")try{File.WriteAllText(Path.Combine(ShopDir,"error.txt"),e.Message);}catch{}Console.Error.WriteLine(e.Message);return 1;}
 }
}