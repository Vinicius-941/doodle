using System;
using System.IO;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Text.RegularExpressions;
using System.Collections.Generic;
partial class Packages {
 static void CopyTree(string source,string target){
    if(!Directory.Exists(source))return;
    Safe(source);Directory.CreateDirectory(target);
    foreach(var p in Directory.EnumerateFileSystemEntries(source)){
        Safe(p);var dst=Path.Combine(target,Path.GetFileName(p));
        if(Directory.Exists(p))CopyTree(p,dst);else File.Copy(p,dst,true);
    }
 }
 static string Edition(){return Directory.Exists(Path.Combine(root,"sdk"))?"D":"U";}
 static string[] ReleaseManifest(string filename){
    string[] p=File.ReadAllText(filename).Trim().Split('|');
    Check(p.Length==4&&p[1]==Edition()&&Regex.IsMatch(p[0],@"^\d+\.\d+\.\d+[a-z]?$")&&Regex.IsMatch(p[2],"^[A-F0-9]{64}$"),"Manifesto inválido");
    using(var rsa=new RSACryptoServiceProvider())
    using(var stream=new StreamReader(typeof(Packages).Assembly.GetManifestResourceStream("release.pub"))){
       rsa.PersistKeyInCsp=false;rsa.FromXmlString(stream.ReadToEnd());
       Check(rsa.VerifyData(utf.GetBytes(p[0]+"|"+p[1]+"|"+p[2]),"SHA256",Convert.FromBase64String(p[3])),"Assinatura inválida");
    }
    return p;
 }
 static Version PatchVersion(string raw){
    char suffix=raw[raw.Length-1];
    bool patch=suffix>='a'&&suffix<='z';
    return new Version((patch?raw.Substring(0,raw.Length-1):raw)+"."+(patch?suffix-'a'+1:0));
 }
 static string LocalVersion(){
    return (string)json.Deserialize<Dictionary<string,object>>(File.ReadAllText(Path.Combine(root,"versions.json")))["console"];
 }
 static string Updating(string name){return Path.Combine(root,"updates",name);}
 static void CheckFeed(){
    System.Net.ServicePointManager.SecurityProtocol=System.Net.SecurityProtocolType.Tls12;
    var temp=Updating(Guid.NewGuid().ToString("N"));
    try{
      Download(Endpoint(),"updates/"+Edition()+".manifest",temp,4096);
      var p=ReleaseManifest(temp);
      bool newer=PatchVersion(p[0])>PatchVersion(LocalVersion());
      File.WriteAllText(Updating("status.txt"),newer?p[0]:"current",utf);
      File.WriteAllText(Updating("checked.txt"),DateTime.Now.ToString("dd/MM HH:mm"),utf);
    }catch{File.WriteAllText(Updating("status.txt"),"offline",utf);throw;}
    finally{File.Delete(temp);}
 }
 static int ApplySigned(int parent){
    var app=Path.GetFullPath(Path.Combine(root,"..",".."));
    string original=root;root=app+Path.DirectorySeparatorChar;catalog=Path.Combine(root,"catalog");
    var exe=Path.Combine(root,"doodle.exe");
    var journal=Updating("pending.log");string staging=null;
    try{
      try{using(var p=System.Diagnostics.Process.GetProcessById(parent)){if(!p.WaitForExit(60000))return 1;}}catch(ArgumentException){}
      if(File.Exists(journal)){RevertJournal(journal);throw new IOException("Interrupted update");}
      string version=ReleaseManifest(Updating("Doodle.manifest"))[0];
      Check(PatchVersion(version)>PatchVersion(LocalVersion()),"Versão já instalada");
      Upgrade(true);
      staging=File.ReadAllText(Updating("installed.txt"));
      var backup=Updating("rollback-"+Guid.NewGuid().ToString("N"));Directory.CreateDirectory(backup);
      File.WriteAllText(journal,backup+Environment.NewLine,utf);
      foreach(var file in Directory.GetFiles(staging,"*",SearchOption.AllDirectories)){
        string rel=file.Substring(staging.Length+1);
        var top=rel.Split(Path.DirectorySeparatorChar)[0].ToLowerInvariant();
        if(Array.IndexOf(new[]{"saves","games","screenshots","transfer","updates","shop","browser-data","projects"},top)>=0)continue;
        var dst=Path.Combine(root,rel);var prev=Path.Combine(backup,rel);
        Directory.CreateDirectory(Path.GetDirectoryName(dst));Directory.CreateDirectory(Path.GetDirectoryName(prev));
        var folder=new DirectoryInfo(Path.GetDirectoryName(dst));
        while(folder!=null&&folder.FullName.Length>=root.Length){Safe(folder.FullName);folder=folder.Parent;}
        bool had=File.Exists(dst);if(had){Safe(dst);File.Copy(dst,prev);}
        File.AppendAllText(journal,(had?"1":"0")+rel+Environment.NewLine,utf);
        if(had)File.Replace(file,dst,null);else File.Move(file,dst);
      }
      Check(LocalVersion()==version,"Versão divergente");
      File.Delete(Updating("scheduled"));File.Delete(Updating("status.txt"));File.Delete(Updating("install-error"));
      File.Delete(Updating("boot-ok"));
      using(var child=System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(exe,"--updated"){WorkingDirectory=root,UseShellExecute=false})){
        for(int i=0;i<240&&!child.HasExited&&!File.Exists(Updating("boot-ok"));i++)System.Threading.Thread.Sleep(250);
        if(child.HasExited&&!File.Exists(Updating("boot-ok")))throw new IOException("Falha ao reiniciar");
        if(!File.Exists(Updating("boot-ok")))return 1;
      }
      File.Move(journal,Path.Combine(backup,"transaction.log"));
      File.WriteAllText(Updating("installed.txt"),root,utf);
      return 0;
    }catch(Exception e){
      File.WriteAllText(Updating("install-error"),e.Message,utf);File.Delete(Updating("scheduled"));
      if(File.Exists(journal))RevertJournal(journal);
      System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(exe){WorkingDirectory=root,UseShellExecute=false});return 1;
    }finally{root=original;}
 }
 static void RevertJournal(string journal){
    var lines=File.ReadAllLines(journal,utf);string backup=lines[0];
    Check(Path.GetFullPath(backup).StartsWith(Path.GetFullPath(Updating("rollback-")),StringComparison.OrdinalIgnoreCase),"Backup inválido");
    for(int i=lines.Length-1;i>0;i--){
       string rel=lines[i].Substring(1);Check(!Path.IsPathRooted(rel)&&!rel.Contains("..")&&!rel.Contains(":"),"Caminho inválido");
       if(lines[i][0]=='1')File.Copy(Path.Combine(backup,rel),Path.Combine(root,rel),true);
       else if(lines[i][0]=='0')File.Delete(Path.Combine(root,rel));
    }
    File.Move(journal,Path.Combine(backup,"failed.log"));
 }
 static void FetchUpdate(){
    System.Net.ServicePointManager.SecurityProtocol=System.Net.SecurityProtocolType.Tls12;
    string dir=Path.Combine(root,"updates");Safe(dir);
    var temp=Path.Combine(dir,Guid.NewGuid().ToString("N"));
    Directory.CreateDirectory(temp);
    try{
      var meta=Path.Combine(temp,"Doodle.manifest");var zip=Path.Combine(temp,"Doodle.zip");
      Download(Endpoint(),"updates/"+Edition()+".manifest",meta,4096);
      var p=ReleaseManifest(meta);
      var local=json.Deserialize<Dictionary<string,object>>(File.ReadAllText(Path.Combine(root,"versions.json")));
      if(PatchVersion(p[0])<=PatchVersion((string)local["console"]))return;
      Download(Endpoint(),"updates/Doodle-"+p[0]+"-"+p[1]+"-Windows.zip",zip,512L*1024*1024);
      using(var file=File.OpenRead(zip))using(var algo=SHA256.Create())Check(Hex(algo.ComputeHash(file)).ToUpperInvariant()==p[2],"Download incompleto");
      foreach(var name in new[]{"Doodle.zip","Doodle.manifest"}){
         var src=Path.Combine(temp,name);var dst=Path.Combine(dir,name);
         if(File.Exists(dst))File.Replace(src,dst,dst+".bak");else File.Move(src,dst);
      }
    }finally{if(Directory.Exists(temp))Directory.Delete(temp,true);}
 }
 static void Upgrade(bool stageOnly=false){
    string dir=Path.Combine(root,"updates"), temp=Path.Combine(dir,"stage-"+Guid.NewGuid().ToString("N"));
    Safe(dir);
    try{
      var dst=Path.Combine(dir,"Doodle-"+DateTime.UtcNow.ToString("yyyyMMdd-HHmmss"));
      using(var file=File.OpenRead(Path.Combine(dir,"Doodle.zip")))
      using(var sha=SHA256.Create()){
        var hash=BitConverter.ToString(sha.ComputeHash(file)).Replace("-","");
        var release=ReleaseManifest(Path.Combine(dir,"Doodle.manifest"));Check(hash==release[2],"SHA-256");
        file.Position=0;
        using(var zip=new ZipArchive(file,ZipArchiveMode.Read)){
          Check(zip.Entries.Count<=20000,"Limite de arquivos");
          long room=2147483648L;string prefix=null;
          foreach(var item in zip.Entries){
            var path=item.FullName;int slash=path.IndexOf('/');
            Check(slash>0&&!path.Contains("\\")&&!path.Contains(":"),"Pasta");
            if(prefix==null)prefix="Doodle-"+release[0]+"-"+release[1];
            Check(prefix==path.Substring(0,slash)&&Regex.IsMatch(prefix,@"^Doodle-[0-9.]+[a-z]?-[UD]$"),"Pacote Doodle");
            string rel=path.Substring(slash+1);
            if(rel.EndsWith("/")||rel.Length==0)continue;
            foreach(var part in rel.Split('/'))Check(part.Length>0&&part.TrimEnd(' ','.')==part&&part.IndexOfAny(Path.GetInvalidFileNameChars())<0&&!Regex.IsMatch(part,@"^(con|aux|nul|prn|com[0-9]|lpt[0-9])(\.|$)",RegexOptions.IgnoreCase),"Nome");
            Check((room-=item.Length)>=0,"Limite de bytes");
            var dest=Path.Combine(temp,rel);
            Directory.CreateDirectory(Path.GetDirectoryName(dest));
            item.ExtractToFile(dest);
          }
        }
      }
      foreach(string p in new[]{"doodle.exe","os/doodle.cpio","os/vmlinuz","packages.exe"})Check(File.Exists(Path.Combine(temp,p)),p);
      if(Directory.Exists(Path.Combine(root,"sdk")))Check(File.Exists(Path.Combine(temp,"sdk/doo-tool.exe")),"Use o pacote D");
      if(!stageOnly)foreach(string p in new[]{"saves","screenshots","games","transfer"}){
        var newDir=Path.Combine(temp,p);
        if(Directory.Exists(newDir))Directory.Delete(newDir,true);
        CopyTree(Path.Combine(root,p),newDir);
      }
      string feed=Path.Combine(root,"shop/url.txt");
      if(File.Exists(feed)&&File.ReadAllText(feed).Trim()!="http://127.0.0.1:17806/"){Safe(feed);Directory.CreateDirectory(Path.Combine(temp,"shop"));File.Copy(feed,Path.Combine(temp,"shop/url.txt"),true);}
      var catalogTarget=Path.Combine(temp,"catalog");
      if(!stageOnly&&Directory.Exists(catalog))foreach(var p in Directory.GetDirectories(catalog)){
        var path=Path.Combine(catalogTarget,Path.GetFileName(p));
        if(!Directory.Exists(path))CopyTree(p,path);
      }
      Directory.Move(temp,dst);
      File.WriteAllText(Path.Combine(dir,"installed.txt"),dst);
    }catch(Exception e){File.WriteAllText(Path.Combine(dir,"error.txt"),e.Message);throw;}
    finally{if(Directory.Exists(temp))Directory.Delete(temp,true);}
 }
}