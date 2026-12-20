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
 static void Upgrade(){
    string dir=Path.Combine(root,"updates"), temp=Path.Combine(dir,"stage-"+Guid.NewGuid().ToString("N"));
    Safe(dir);
    try{
      var dst=Path.Combine(dir,"Doodle-"+DateTime.UtcNow.ToString("yyyyMMdd-HHmmss"));
      using(var file=File.OpenRead(Path.Combine(dir,"Doodle.zip")))
      using(var sha=SHA256.Create()){
        var hash=BitConverter.ToString(sha.ComputeHash(file)).Replace("-","");
        Check(hash==File.ReadAllText(Path.Combine(dir,"Doodle.sha256")).Trim().ToUpperInvariant(),"SHA-256");
        file.Position=0;
        using(var zip=new ZipArchive(file,ZipArchiveMode.Read)){
          Check(zip.Entries.Count<=20000,"Limite de arquivos");
          long room=2147483648L;string prefix=null;
          foreach(var item in zip.Entries){
            var path=item.FullName;int slash=path.IndexOf('/');
            Check(slash>0&&!path.Contains("\\")&&!path.Contains(":"),"Pasta");
            if(prefix==null)prefix=path.Substring(0,slash);
            Check(prefix==path.Substring(0,slash)&&Regex.IsMatch(prefix,@"^Doodle-[0-9.]+-[UD]$"),"Pacote Doodle");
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
      foreach(string p in new[]{"saves","screenshots","games","transfer"}){
        var newDir=Path.Combine(temp,p);
        if(Directory.Exists(newDir))Directory.Delete(newDir,true);
        CopyTree(Path.Combine(root,p),newDir);
      }
      string feed=Path.Combine(root,"shop/url.txt");
      if(File.Exists(feed)&&File.ReadAllText(feed).Trim()!="http://127.0.0.1:17806/"){Safe(feed);Directory.CreateDirectory(Path.Combine(temp,"shop"));File.Copy(feed,Path.Combine(temp,"shop/url.txt"),true);}
      var catalogTarget=Path.Combine(temp,"catalog");
      if(Directory.Exists(catalog))foreach(var p in Directory.GetDirectories(catalog)){
        var path=Path.Combine(catalogTarget,Path.GetFileName(p));
        if(!Directory.Exists(path))CopyTree(p,path);
      }
      Directory.Move(temp,dst);
      File.WriteAllText(Path.Combine(dir,"installed.txt"),dst);
    }catch(Exception e){File.WriteAllText(Path.Combine(dir,"error.txt"),e.Message);throw;}
    finally{if(Directory.Exists(temp))Directory.Delete(temp,true);}
 }
}