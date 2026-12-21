// Doodle browser (0.9.8c). WebView2 does the rendering; everything around it is Doodle:
// cream bar, honey focus with an ink ring, button legend, and a controller keyboard so a page
// (including account sign-up) can be used with the d-pad, A and B only.
using System;
using System.Windows.Forms;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.IO;
using System.Diagnostics;
using System.Threading.Tasks;
using System.Runtime.InteropServices;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;

static class Ds {
 public static readonly Color Paper=Color.FromArgb(0xff,0xfd,0xf6),Ink=Color.FromArgb(0x38,0x25,0x10),Detail=Color.FromArgb(0x75,0x51,0x23),
   Shade=Color.FromArgb(0xff,0xef,0xc0),Selected=Color.FromArgb(0xff,0xd2,0x4a),Accent=Color.FromArgb(0xff,0xc3,0x21);
 static PrivateFontCollection fonts;
 public static Font Font(float px,bool bold){
   try{ if(fonts==null){fonts=new PrivateFontCollection();fonts.AddFontFile(Path.GetFullPath("font/Nunito.ttf"));}
        return new Font(fonts.Families[0],px,bold?FontStyle.Bold:FontStyle.Regular,GraphicsUnit.Pixel);}
   catch{ return new Font("Segoe UI",px,bold?FontStyle.Bold:FontStyle.Regular,GraphicsUnit.Pixel); }
 }
 public static GraphicsPath Round(RectangleF r,float rad){
   var p=new GraphicsPath();rad=Math.Min(rad,Math.Min(r.Width,r.Height)/2);float d=rad*2;
   if(d<=0){p.AddRectangle(r);return p;}
   p.AddArc(r.X,r.Y,d,d,180,90);p.AddArc(r.Right-d,r.Y,d,d,270,90);p.AddArc(r.Right-d,r.Bottom-d,d,d,0,90);p.AddArc(r.X,r.Bottom-d,d,d,90,90);p.CloseFigure();return p;
 }
 public static void Pill(Graphics g,RectangleF r,float rad,Color c,bool ring=false){
   if(ring)using(var b=new SolidBrush(Ink))using(var p=Round(RectangleF.Inflate(r,3,3),rad+3))g.FillPath(b,p);
   using(var b=new SolidBrush(c))using(var p=Round(r,rad))g.FillPath(b,p);
 }
 public static void Text(Graphics g,string t,Font f,Color c,RectangleF r,StringAlignment h=StringAlignment.Center){
   using(var b=new SolidBrush(c))using(var sf=new StringFormat{Alignment=h,LineAlignment=StringAlignment.Center,Trimming=StringTrimming.EllipsisCharacter,FormatFlags=StringFormatFlags.NoWrap})g.DrawString(t,f,b,r,sf);
 }
 public static float Key(Graphics g,float x,float y,string letter,string label,Font f,bool danger=false){
   Pill(g,new RectangleF(x,y,26,26),10,danger?Ink:Selected);
   Text(g,letter,f,danger?Paper:Ink,new RectangleF(x,y,26,26));
   var w=g.MeasureString(label,f).Width;
   Text(g,label,f,Ink,new RectangleF(x+34,y,w+4,26),StringAlignment.Near);
   return 34+w+4;
 }
}

// The bar and the legend are drawn by hand so they follow the console's design system.
class Chrome:Panel {
 public string Title="Doodle • Internet",Address="",Status="",Hint="";
 public bool AddressFocus,Bottom;
 public Chrome(){DoubleBuffered=true;}
 protected override void OnPaint(PaintEventArgs e){
   var g=e.Graphics;g.SmoothingMode=SmoothingMode.AntiAlias;g.TextRenderingHint=TextRenderingHint.AntiAliasGridFit;
   using(var bg=new LinearGradientBrush(ClientRectangle,Bottom?Ds.Paper:Ds.Shade,Bottom?Ds.Shade:Ds.Paper,90f))g.FillRectangle(bg,ClientRectangle);
   if(Bottom){
     using(var f=Ds.Font(17,false)){float x=24;var y=(Height-26)/2f;
       foreach(var part in Hint.Split('|')){if(part.Length<2)continue;x+=Ds.Key(e.Graphics,x,y,part.Substring(0,1),part.Substring(1),f)+22;}
       var back="Voltar";var w=g.MeasureString(back,f).Width;Ds.Key(g,Width-24-34-w-4,y,"B",back,f);}
     return;
   }
   Ds.Pill(g,new RectangleF(16,8,40,40),16,Color.White);
   try{using(var icon=Image.FromFile(Path.GetFullPath("firmware/icons/globe.png")))g.DrawImage(icon,22,14,28,28);}catch{}
   var box=new RectangleF(70,10,Width-70-240,36);
   Ds.Pill(g,box,18,AddressFocus?Ds.Selected:Color.White,AddressFocus);
   using(var f=Ds.Font(17,false))Ds.Text(g,Address,f,Ds.Ink,RectangleF.Inflate(box,-16,0),StringAlignment.Near);
   using(var f=Ds.Font(16,false))Ds.Text(g,Status,f,Ds.Detail,new RectangleF(Width-226,8,210,40),StringAlignment.Far);
 }
}

// Controller keyboard: same layout as the console (four rows of ten, then ABC / accents / space / delete / OK).
class Keyboard:Panel {
 public string Value="",Label="";public bool Secret,Upper;public int Mode,Row=1,Col;
 static readonly string[][] Sets={
   new[]{"1234567890","qwertyuiop","asdfghjklç","zxcvbnm,.-"},new[]{"1234567890","QWERTYUIOP","ASDFGHJKLÇ","ZXCVBNM@:_"},
   new[]{"áàâãäéèêëí","óòôõöúùûüç","ÁÀÂÃÉÊÍÓÔÕ","ÚÜÇñÑ¿¡ºª°"},new[]{"!@#$%&*()?","-_=+/\\|~^`","[]{}<>'\";:","€£¥§¬¹²³.,"}};
 public Action<string> Done;public Action Cancel;
 public Keyboard(){DoubleBuffered=true;Height=300;Dock=DockStyle.Bottom;Visible=false;}
 string Line(int r){return Sets[Mode==1?2:Mode==2?3:Upper?1:0][r];}
 public void Open(string label,string value,bool secret,Action<string> done){Label=label;Value=value??"";Secret=secret;Done=done;Mode=0;Row=1;Col=0;Upper=false;Visible=true;BringToFront();Invalidate();}
 public void Pad(int tap){
   if((tap&8192)!=0){Visible=false;if(Cancel!=null)Cancel();return;}
   int dy=((tap&2)!=0?1:0)-((tap&1)!=0?1:0),dx=((tap&8)!=0?1:0)-((tap&4)!=0?1:0);
   if(dy!=0){int before=Row;Row=(Row+dy+5)%5;if(Row==4&&before!=4)Col=Math.Min(4,Col/2);else if(before==4&&Row!=4)Col=Math.Min(9,Col*2);}
   if(dx!=0)Col=(Col+dx+(Row==4?5:10))%(Row==4?5:10);
   if((tap&4096)!=0){
     if(Row<4){var line=Line(Row);if(Value.Length<256)Value+=line[Col];if(Upper&&Mode==0)Upper=false;}
     else if(Col==0){Upper=!Upper;Mode=0;}
     else if(Col==1)Mode=(Mode+1)%3;
     else if(Col==2)Value+=" ";
     else if(Col==3){if(Value.Length>0)Value=Value.Substring(0,Value.Length-1);}
     else {Visible=false;if(Done!=null)Done(Value);return;}
   }
   Invalidate();
 }
 protected override void OnPaint(PaintEventArgs e){
   var g=e.Graphics;g.SmoothingMode=SmoothingMode.AntiAlias;g.TextRenderingHint=TextRenderingHint.AntiAliasGridFit;
   g.Clear(Ds.Paper);
   float scale=Math.Min(Width/640f,1.6f),ox=(Width-640*scale)/2;
   g.TranslateTransform(ox,0);g.ScaleTransform(scale,scale);
   using(var label=Ds.Font(16,false))Ds.Text(g,Label,label,Ds.Detail,new RectangleF(28,6,584,22),StringAlignment.Near);
   Ds.Pill(g,new RectangleF(28,30,584,38),19,Color.White,true);
   var shown=Secret?new string('•',Value.Length):Value;
   using(var f=Ds.Font(20,true))Ds.Text(g,shown+"_",f,Ds.Ink,new RectangleF(46,30,560,38),StringAlignment.Near);
   using(var f=Ds.Font(20,true)){
     for(int r=0;r<4;r++)for(int i=0;i<10;i++){var on=Row==r&&Col==i;var rect=new RectangleF(24+i*60,80+r*42,52,36);
       Ds.Pill(g,rect,10,on?Ds.Selected:Ds.Shade,on);Ds.Text(g,Line(r)[i].ToString(),f,Ds.Ink,rect);}
     string[] names={Upper?"ABC":"abc",Mode==0?"áé":Mode==1?"#&":"abc","Espaço","Apagar","OK"};float[] xs={24,120,216,408,504},ws={88,88,184,88,112};
     for(int i=0;i<5;i++){var on=Row==4&&Col==i;var rect=new RectangleF(xs[i],248,ws[i],36);var ok=i==4;
       Ds.Pill(g,rect,10,on?Ds.Selected:ok?Ds.Ink:Ds.Shade,on);Ds.Text(g,names[i],f,on||!ok?Ds.Ink:Ds.Paper,rect);}
   }
 }
}

class Browser:Form {
 const string origin="https://omniconvert.tech";
 WebView2 view=new WebView2();
 Chrome bar=new Chrome{Dock=DockStyle.Top,Height=56},legend=new Chrome{Dock=DockStyle.Bottom,Height=44,Bottom=true};
 Keyboard keys=new Keyboard();
 string mode,folder;
 Process parent;
 Timer timer=new Timer();
 int old;
 bool busy,onAddress;
 [StructLayout(LayoutKind.Sequential)] struct Pad{public uint serial;public ushort keys;public byte lt,rt;public short a,b,c,d;}
 [DllImport("xinput1_4.dll")] static extern int XInputGetState(int index,out Pad state);
 [STAThread]static void Main(string[] args){
   Application.EnableVisualStyles();Directory.SetCurrentDirectory(AppDomain.CurrentDomain.BaseDirectory);
   if(args.Length==2)Application.Run(new Browser(args[0],Process.GetProcessById(int.Parse(args[1]))));
 }
 Browser(string m,Process p){
   parent=p;mode=m;Text="Doodle • Internet";BackColor=Ds.Paper;KeyPreview=true;
   StartPosition=FormStartPosition.Manual;Bounds=Screen.FromHandle(p.MainWindowHandle).WorkingArea;
   var h=p.MainWindowHandle;Rect r;
   if(h!=IntPtr.Zero&&GetWindowRect(h,out r)){Bounds=new Rectangle(r.x,r.y,r.right-r.x,r.bottom-r.y);FormBorderStyle=FormBorderStyle.None;}
   bar.Status=m=="browse"?"Internet":"Conta Doodle";
   view.Dock=DockStyle.Fill;Controls.Add(view);Controls.Add(keys);Controls.Add(bar);Controls.Add(legend);
   keys.Cancel=()=>{UpdateHint();view.Focus();};
   Shown+=Open;bar.Click+=(s,e)=>EditAddress();
   timer.Interval=40;timer.Tick+=Tick;timer.Start();UpdateHint();
   FormClosed+=(s,e)=>{timer.Stop();view.Dispose();};
 }
 [StructLayout(LayoutKind.Sequential)]struct Rect{public int x,y,right,bottom;}
 [DllImport("user32.dll")]static extern bool GetWindowRect(IntPtr h,out Rect r);
 void UpdateHint(){
   legend.Hint=keys.Visible?"ADigitar":onAddress?"AEditar endereço":"ASelecionar|LRolar";
   bar.AddressFocus=onAddress&&!keys.Visible;legend.Invalidate();bar.Invalidate();
 }
 void Back(){
   if(keys.Visible){keys.Visible=false;UpdateHint();return;}
   if(mode=="browse"&&view.CanGoBack)view.GoBack();else Close();
 }
 protected override bool ProcessCmdKey(ref Message msg,Keys k){if(k==Keys.Escape){Back();return true;}return base.ProcessCmdKey(ref msg,k);}
 void EditAddress(){
   if(mode!="browse")return;
   keys.Open("Endereço do site",bar.Address.StartsWith("https://")?bar.Address.Substring(8):bar.Address,false,v=>{
     Uri url;var text=v.Trim();
     if(Uri.TryCreate(text.StartsWith("https://")?text:"https://"+text,UriKind.Absolute,out url)&&url.Scheme=="https")view.Source=url;
     onAddress=false;UpdateHint();view.Focus();});
   UpdateHint();
 }
 async Task Activate(){
   // A on a text field opens the keyboard with its value; on anything else it clicks.
   var info=await view.ExecuteScriptAsync(@"(()=>{const e=document.activeElement;if(!e||e===document.body)return '';const t=(e.type||'').toLowerCase();
     if(e.tagName==='TEXTAREA'||(e.tagName==='INPUT'&&!['button','submit','checkbox','radio','reset','file','image'].includes(t)))
       return JSON.stringify({t:t,v:e.value||'',l:(e.labels&&e.labels[0]?e.labels[0].innerText:'')||e.placeholder||e.name||''});
     e.click();return '';})()");
   var json=info.Trim('"');if(json.Length==0)return;
   var obj=new System.Web.Script.Serialization.JavaScriptSerializer().Deserialize<System.Collections.Generic.Dictionary<string,string>>(System.Text.RegularExpressions.Regex.Unescape(json));
   keys.Open(obj["l"],obj["v"],obj["t"]=="password",async v=>{
     var arg=new System.Web.Script.Serialization.JavaScriptSerializer().Serialize(v);
     await view.ExecuteScriptAsync("(()=>{const e=document.activeElement;if(!e)return;const d=Object.getOwnPropertyDescriptor(Object.getPrototypeOf(e),'value');d.set.call(e,"+arg+");e.dispatchEvent(new Event('input',{bubbles:true}));e.dispatchEvent(new Event('change',{bubbles:true}));})()");
     UpdateHint();view.Focus();});
   UpdateHint();
 }
 async void Tick(object sender,EventArgs e){
   if(parent.HasExited){Close();return;}
   if(!ContainsFocus)return;
   Pad pad;if(XInputGetState(0,out pad)!=0)return;
   int tap=pad.keys&~old;old=pad.keys;
   if(tap==0)return;
   if(keys.Visible){keys.Pad(tap);if(!keys.Visible)UpdateHint();return;}
   if((tap&8192)!=0){Back();return;}
   if(view.CoreWebView2==null)return;
   try{
     if((tap&(256|512))!=0){await view.ExecuteScriptAsync("window.scrollBy(0,"+((tap&512)!=0?"innerHeight*.8":"-innerHeight*.8")+")");return;}
     if(onAddress){
       if((tap&4096)!=0){EditAddress();return;}
       if((tap&2)!=0){onAddress=false;UpdateHint();view.Focus();}
       return;
     }
     if((tap&4096)!=0){await Activate();return;}
     if((tap&15)==0)return;
     string result=await view.ExecuteScriptAsync(@"(()=>{const a=[...document.querySelectorAll('a[href],button:not(:disabled),input:not([type=hidden]),select,textarea,[tabindex=""0""]')].filter(n=>n.getClientRects().length);let i=a.indexOf(document.activeElement)+"+((tap&5)!=0?"-1":"1")+@";if(i<0||i>=a.length)return false;a[i].focus();a[i].scrollIntoView({block:'center'});return true})()");
     if(result=="false"&&mode=="browse"&&(tap&5)!=0){onAddress=true;UpdateHint();}
   }catch{}
 }
 Task<bool> Cloud(int op){return Task.Run(()=>{using(var p=Process.Start(new ProcessStartInfo("packages.exe","cloud "+op+" profile"){UseShellExecute=false,CreateNoWindow=true})){p.WaitForExit();return p.ExitCode==0;}});}
 async void Open(object sender,EventArgs args){
  try{
   folder=Path.GetFullPath("saves/web/"+(mode=="browse"?"public":"account"));
   var env=await CoreWebView2Environment.CreateAsync(null,folder);
   await view.EnsureCoreWebView2Async(env);
   var core=view.CoreWebView2;var opts=core.Settings;
   opts.AreDevToolsEnabled=false;opts.IsPasswordAutosaveEnabled=false;opts.IsGeneralAutofillEnabled=false;opts.AreDefaultContextMenusEnabled=false;
   opts.IsWebMessageEnabled=mode=="create"||mode=="login";
   // Focus looks the same as on the console: honey fill and an ink ring.
   await core.AddScriptToExecuteOnDocumentCreatedAsync(@"addEventListener('DOMContentLoaded',()=>{const s=document.createElement('style');s.textContent=':focus{outline:3px solid #382510!important;outline-offset:2px!important;box-shadow:0 0 0 7px #ffd24a!important;border-radius:6px}';document.head.appendChild(s)})");
   core.NavigationStarting+=(s,e)=>{Uri url;if(!Uri.TryCreate(e.Uri,UriKind.Absolute,out url)||url.Scheme!="https"||(mode!="browse"&&url.GetLeftPart(UriPartial.Authority)!=origin))e.Cancel=true;else{bar.Status="Carregando…";bar.Invalidate();}};
   core.NavigationCompleted+=(s,e)=>{bar.Status=e.IsSuccess?(mode=="browse"?"Internet":"Conta Doodle"):"Página indisponível";bar.Invalidate();};
   core.PermissionRequested+=(s,e)=>e.State=CoreWebView2PermissionState.Deny;
   core.DownloadStarting+=(s,e)=>e.Cancel=true;
   core.NewWindowRequested+=(s,e)=>{e.Handled=true;if(mode=="browse"&&e.Uri.StartsWith("https://"))core.Navigate(e.Uri);};
   core.SourceChanged+=(s,e)=>{bar.Address=core.Source;bar.Invalidate();};
   view.KeyDown+=(s,e)=>{if(e.KeyCode==Keys.Escape){e.Handled=true;BeginInvoke((Action)Back);}};
   core.WebMessageReceived+=async(s,e)=>{
     if(busy||!opts.IsWebMessageEnabled||new Uri(e.Source).GetLeftPart(UriPartial.Path)!=origin+"/console.html"||e.WebMessageAsJson!="\"authorized\"")return;
     busy=true;bar.Status="Vinculando…";bar.Invalidate();try{if(await Cloud(16)){Close();return;}}catch{}bar.Status="Falha ao vincular";bar.Invalidate();busy=false;
   };
   string path=mode=="browse"?"/":mode=="account"?"/online.html":"/console.html#mode="+mode;
   if(opts.IsWebMessageEnabled){core.CookieManager.DeleteAllCookies();if(!await Cloud(15))throw new IOException("Servidor indisponível");path+="&code="+File.ReadAllText("saves/link.txt").Trim();}
   core.Navigate(origin+path);view.Focus();
  }catch(Exception ex){bar.Status="Não foi possível abrir";bar.Invalidate();MessageBox.Show(this,ex.Message,"Doodle • WebView2");Close();}
 }
}
