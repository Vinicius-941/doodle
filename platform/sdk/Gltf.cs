using System;
using System.IO;
using System.Windows.Media.Media3D;
using System.Globalization;
using System.Web.Script.Serialization;
class Gltf {
 public class Buf {public string uri;public int byteLength;}
 public class View {public int buffer,byteOffset,byteLength,byteStride;}
 public class Acc {public int bufferView=-1,byteOffset,count,componentType;public string type;public object sparse;}
 public class Attr {public int POSITION=-1,JOINTS_0=-1,WEIGHTS_0=-1,NORMAL=-1,TEXCOORD_0=-1;}
 public class Prim {public Attr attributes;public int mode=4,indices=-1;}
 public class Mesh { public Prim[] primitives; }
 public class Node {public int mesh=-1,skin=-1,parent=-1;public int[] children;public double[] translation,rotation,scale,matrix;}
 public class Skin {public int[] joints;public int inverseBindMatrices=-1;}
 public class Target {public int node;public string path;}
 public class Channel {public Target target;public int sampler;}
 public class Sampler {public int input,output;public string interpolation="LINEAR";}
 public class Clip {public Channel[] channels;public Sampler[] samplers;}
 public class Document {public Node[] nodes;public Skin[] skins;public Clip[] animations;public Buf[] buffers;public View[] bufferViews;public Acc[] accessors;public Mesh[] meshes;}
 static Document doc;static byte[][] buffers;
 static void Need(bool v){if(!v)throw new InvalidDataException("glTF invalido ou formato nao suportado");}
 class Data {
  public int count;
  int start,stride,kind,width;byte[] bytes;
  public Data(int i,int n){
   Acc a=doc.accessors[i];View v=doc.bufferViews[a.bufferView];bytes=buffers[v.buffer];
   count=a.count;kind=a.componentType;
   Need(a.sparse==null&&count>0&&count<=1572864&&a.type==(n==1?"SCALAR":n==16?"MAT4":"VEC"+n));
   Need(n==4?(kind==5121||kind==5123||kind==5126):n==1?(kind==5121||kind==5123||kind==5125):kind==5126);
   width=kind==5121?1:kind==5123?2:4;stride=v.byteStride==0?width*n:v.byteStride;
   start=checked(v.byteOffset+a.byteOffset);
   Need(v.byteOffset>=0&&a.byteOffset>=0&&stride>=width*n&&(long)v.byteOffset+v.byteLength<=bytes.Length&&a.byteOffset+(long)(count-1)*stride+width*n<=v.byteLength);
  }
  public double At(int i,int j){
   int o=checked(start+i*stride+j*width);
   if(kind==5126){float f=BitConverter.ToSingle(bytes,o);Need(!float.IsNaN(f)&&!float.IsInfinity(f));return f;}
   if(kind==5125)return BitConverter.ToUInt32(bytes,o);
   return kind==5123?BitConverter.ToUInt16(bytes,o):bytes[o];
  }
 }
 static Matrix3D Matrix(double[] m){
  return new Matrix3D(m[0],m[1],m[2],m[3],m[4],m[5],m[6],m[7],m[8],m[9],m[10],m[11],m[12],m[13],m[14],m[15]);
 }
 static Quaternion Q(double[] v){return new Quaternion(v[0],v[1],v[2],v[3]);}
 static Vector3D V(double[] v){return new Vector3D(v[0],v[1],v[2]);}
 static Matrix3D World(int id){
  var result=Matrix3D.Identity;
  for(int d=0;id>=0;d++){
   Need(d<128);Node n=doc.nodes[id];var m=Matrix3D.Identity;
   if(n.matrix!=null)m=Matrix(n.matrix);
   else{
    if(n.scale!=null)m.Scale(V(n.scale));
    if(n.rotation!=null)m.Rotate(Q(n.rotation));
    if(n.translation!=null)m.Translate(V(n.translation));
   }
   result.Append(m);id=n.parent;
  }
  return result;
 }
 static Matrix3D[] Pose(int mesh,int clip,double time){
  int skin=-1;
  for(int i=0;i<doc.nodes.Length;i++){
   Node n=doc.nodes[i];if(n.mesh==mesh&&n.skin>=0)skin=n.skin;
   if(n.children!=null)foreach(int c in n.children)doc.nodes[c].parent=i;
  }
  Clip anim=doc.animations[clip];
  foreach(Channel ch in anim.channels){
   var s=anim.samplers[ch.sampler];Need(s.interpolation=="LINEAR"||s.interpolation=="STEP");
   var target=doc.nodes[ch.target.node];string path=ch.target.path;
   int size=path=="rotation"?4:3;
   var keys=new Data(s.input,1);var values=new Data(s.output,size);Need(keys.count==values.count);
   int i=0;while(i+1<keys.count&&keys.At(i+1,0)<=time)i++;
   int j=Math.Min(i+1,keys.count-1);
   double t=i==j||s.interpolation=="STEP"?0:Math.Max(0,(time-keys.At(i,0))/(keys.At(j,0)-keys.At(i,0)));
   var a=new double[size];var b=new double[size];
   for(int k=0;k<size;k++){a[k]=values.At(i,k);b[k]=values.At(j,k);}
   if(size==4){var q=Quaternion.Slerp(Q(a),Q(b),t);target.rotation=new[]{q.X,q.Y,q.Z,q.W};}
   else{
    for(int k=0;k<size;k++)a[k]+=(b[k]-a[k])*t;
    if(path=="scale")target.scale=a;else{Need(path=="translation");target.translation=a;}
   }
  }
  var sk=doc.skins[skin];var bones=new Matrix3D[sk.joints.Length];
  var bind=sk.inverseBindMatrices<0?null:new Data(sk.inverseBindMatrices,16);
  for(int i=0;i<bones.Length;i++){
   var m=Matrix3D.Identity;
   if(bind!=null){Need(i<bind.count);var a=new double[16];for(int k=0;k<16;k++)a[k]=bind.At(i,k);m=Matrix(a);}
   m.Append(World(sk.joints[i]));bones[i]=m;
  }
  return bones;
 }
 static int Main(string[] args){
  System.Threading.Thread.CurrentThread.CurrentCulture=CultureInfo.InvariantCulture;
  try{
   var file=Path.GetFullPath(args[0]);var folder=Path.GetDirectoryName(file);
   string dest=Path.ChangeExtension(file,".obj");Need(new FileInfo(file).Length<=134217728);
   string json;byte[] bin=null;
   if(Path.GetExtension(file).ToLowerInvariant()==".glb"){
    using(var r=new BinaryReader(File.OpenRead(file))){
     Need(r.ReadUInt32()==0x46546c67&&r.ReadInt32()==2&&r.ReadInt32()==r.BaseStream.Length);
     int size=r.ReadInt32();Need(size>0&&size<=16777216&&r.ReadUInt32()==0x4e4f534a);
     json=System.Text.Encoding.UTF8.GetString(r.ReadBytes(size));
     size=r.ReadInt32();Need(size>=0&&size<=134217728&&r.ReadUInt32()==0x004e4942);bin=r.ReadBytes(size);
    }
   }else{Need(Path.GetExtension(file).ToLowerInvariant()==".gltf");json=File.ReadAllText(file);}
   doc=new JavaScriptSerializer{MaxJsonLength=134217728}.Deserialize<Document>(json);
   buffers=new byte[doc.buffers.Length][];long total=0;
   for(int i=0;i<buffers.Length;i++){
    var b=doc.buffers[i];total+=b.byteLength;Need(b.byteLength>=0&&total<=134217728);
    if(b.uri==null)buffers[i]=bin;
    else if(b.uri.StartsWith("data:")&&b.uri.Contains(";base64,"))buffers[i]=Convert.FromBase64String(b.uri.Substring(b.uri.IndexOf(',')+1));
    else{
     Need(Path.GetFileName(b.uri)==b.uri&&b.uri.IndexOf(':')<0&&b.uri.EndsWith(".bin",StringComparison.OrdinalIgnoreCase));
     string path=Path.Combine(folder,b.uri);Need(new FileInfo(path).Length==b.byteLength&&(File.GetAttributes(path)&FileAttributes.ReparsePoint)==0);buffers[i]=File.ReadAllBytes(path);
    }
    Need(buffers[i]!=null&&buffers[i].Length>=b.byteLength);
   }
   int index=args.Length>1?int.Parse(args[1]):0;
   Matrix3D[] bones=null;
   if(args.Length>=4&&args[2]!=""){
    int clip=int.Parse(args[2]),ms=int.Parse(args[3]);Need(ms>=0);
    bones=Pose(index,clip,ms/1000.0);
    dest=Path.ChangeExtension(file,"."+index+"-"+clip+"-"+ms+".obj");Need(!File.Exists(dest));
   }
   Need(!File.Exists(dest));var tmp=dest+"."+Guid.NewGuid().ToString("N");
   try{
    using(var output=new StreamWriter(tmp,false,new System.Text.UTF8Encoding(false))){
     int vo=1,to=1,no=1,triangles=0;
     foreach(var p in doc.meshes[index].primitives){
      Need(p.mode==4);var a=p.attributes;
      var pos=new Data(a.POSITION,3);var uv=a.TEXCOORD_0<0?null:new Data(a.TEXCOORD_0,2);var normals=a.NORMAL<0?null:new Data(a.NORMAL,3);
      var joints=bones==null?null:new Data(a.JOINTS_0,4);var weights=bones==null?null:new Data(a.WEIGHTS_0,4);
      Need(bones==null||(joints.count==pos.count&&weights.count==pos.count));
      var ids=p.indices<0?null:new Data(p.indices,1);
      int count=ids==null?pos.count:ids.count;
      triangles+=count/3;Need(triangles<=524288&&count%3==0&&vo+pos.count<=1572865&&(uv==null||uv.count==pos.count)&&(normals==null||normals.count==pos.count));
      for(int j=0;j<pos.count;j++){
       var pt=new Point3D(pos.At(j,0),pos.At(j,1),pos.At(j,2));
       var normal=normals==null?new Vector3D():new Vector3D(normals.At(j,0),normals.At(j,1),normals.At(j,2));
       if(bones!=null){
        double sum=0;var xyz=new Vector3D();var n=new Vector3D();
        for(int k=0;k<4;k++){
         double w=weights.At(j,k);if(w<=0)continue;
         var m=bones[checked((int)joints.At(j,k))];sum+=w;
         xyz+=(Vector3D)m.Transform(pt)*w;n+=m.Transform(normal)*w;
        }
        Need(sum>0);pt=(Point3D)(xyz/sum);if(n.Length>0)n.Normalize();normal=n;
       }
       output.WriteLine("v {0:R} {1:R} {2:R}",pt.X,pt.Y,pt.Z);
       if(uv!=null)output.WriteLine("vt {0:R} {1:R}",uv.At(j,0),1-uv.At(j,1));
       if(normals!=null)output.WriteLine("vn {0:R} {1:R} {2:R}",normal.X,normal.Y,normal.Z);
      }
      for(int j=0;j<count;j++){
       int k=ids==null?j:checked((int)ids.At(j,0));Need(k>=0&&k<pos.count);
       output.Write((j%3==0?"f ":" ")+(vo+k));
       if(uv!=null||normals!=null)output.Write("/"+(uv==null?"":(to+k).ToString()));
       if(normals!=null)output.Write("/"+(no+k));if(j%3==2)output.WriteLine();
      }
      vo+=pos.count;if(uv!=null)to+=pos.count;if(normals!=null)no+=pos.count;
     }
     Need(triangles>0);
    }
    File.Move(tmp,dest);
   }finally{if(File.Exists(tmp))File.Delete(tmp);}
   Console.WriteLine(dest);return 0;
  }catch(Exception ex){Console.Error.WriteLine(ex.Message);return 1;}
 }
}