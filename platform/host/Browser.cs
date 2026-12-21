using System;
using System.Windows.Forms;
using System.Drawing;
using System.IO;
using System.Diagnostics;
using System.Threading.Tasks;
using System.Runtime.InteropServices;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;
class Browser:Form {
 const string origin="https://omniconvert.tech";
 WebView2 view=new WebView2();
 TextBox address=new TextBox();
 Label info=new Label();
 string mode,folder;
 Process parent;
 Timer timer=new Timer();
 int old;
 bool busy;
 [StructLayout(LayoutKind.Sequential)] struct Pad{public uint serial;public ushort keys;public byte lt,rt;public short a,b,c,d;}
 [DllImport("xinput1_4.dll")] static extern int XInputGetState(int index,out Pad state);
 [STAThread]static void Main(string[] args){
   Application.EnableVisualStyles();Directory.SetCurrentDirectory(AppDomain.CurrentDomain.BaseDirectory);
   if(args.Length==2)Application.Run(new Browser(args[0],Process.GetProcessById(int.Parse(args[1]))));
 }
 Browser(string m,Process p){
   parent=p;mode=m;Text="Doodle • Internet";BackColor=Color.FromArgb(255,229,109);
   StartPosition=FormStartPosition.Manual;Bounds=Screen.FromHandle(p.MainWindowHandle).WorkingArea;
   var h=p.MainWindowHandle;Rect r;
   if(h!=IntPtr.Zero&&GetWindowRect(h,out r)){Bounds=new Rectangle(r.x,r.y,r.right-r.x,r.bottom-r.y);FormBorderStyle=FormBorderStyle.None;}
   var bar=new Panel{Dock=DockStyle.Top,Height=38};
   var back=new Button{Text="B   Voltar",Dock=DockStyle.Right,Width=104};back.Click+=(s,e)=>Back();
   bar.Controls.Add(back);info.Text="Conectando…";info.Dock=DockStyle.Fill;info.TextAlign=ContentAlignment.MiddleLeft;
   address.Dock=DockStyle.Fill;address.Font=new Font("Segoe UI",13);
   address.KeyDown+=(s,e)=>{if(e.KeyCode==Keys.Enter){e.SuppressKeyPress=true;Uri url;var text=address.Text.Trim();if(Uri.TryCreate(text.StartsWith("https://")?text:"https://"+text,UriKind.Absolute,out url)&&url.Scheme=="https")view.Source=url;view.Focus();}};
   if(m=="browse"){var exit=new Button{Text="Sair",Dock=DockStyle.Right};exit.Click+=(s,e)=>Close();bar.Controls.Add(exit);bar.Controls.Add(address);address.BringToFront();}
   else {bar.Controls.Add(info);info.BringToFront();}
   view.Dock=DockStyle.Fill;Controls.Add(view);Controls.Add(bar);Shown+=Open;
   timer.Interval=50;timer.Tick+=Tick;timer.Start();
   FormClosed+=(s,e)=>{timer.Stop();view.Dispose();};
 }
 [StructLayout(LayoutKind.Sequential)]struct Rect{public int x,y,right,bottom;}
 [DllImport("user32.dll")]static extern bool GetWindowRect(IntPtr h,out Rect r);
 void Back(){if(mode=="browse"&&view.CanGoBack)view.GoBack();else Close();}
 protected override bool ProcessCmdKey(ref Message msg,Keys k){if(k==Keys.Escape){Back();return true;}return base.ProcessCmdKey(ref msg,k);}
 async void Tick(object sender,EventArgs e){
   if(parent.HasExited){Close();return;}
   if(!ContainsFocus)return;
   Pad pad;if(XInputGetState(0,out pad)!=0)return;
   int tap=pad.keys&~old;old=pad.keys;
   if((tap&8192)!=0){Back();return;}
   if(view.CoreWebView2==null||tap==0)return;
   if(address.Focused&&(tap&4096)!=0){SendKeys.Send("{ENTER}");return;}
   if((tap&15)!=0&&mode=="browse"&&address.Focused){view.Focus();return;}
   if((tap&15)!=0&&(tap&5)!=0&&mode=="browse"&&!view.Focused){address.Focus();return;}
   if((tap&4096)!=0){SendKeys.Send("{ENTER}");return;}
   if((tap&15)==0)return;
   try{string result=await view.ExecuteScriptAsync(@"(()=>{const a=[...document.querySelectorAll('a[href],button:not(:disabled),input,select,textarea,[tabindex=""0""]')].filter(n=>n.getClientRects().length);let i=a.indexOf(document.activeElement)+"+((tap&5)!=0?"-1":"1")+@";if(i<0||i>=a.length)return false;a[i].focus();return true})()");
   if(result=="false"&&mode=="browse")address.Focus();}catch{}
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
   core.NavigationStarting+=(s,e)=>{Uri url;if(!Uri.TryCreate(e.Uri,UriKind.Absolute,out url)||url.Scheme!="https"||(mode!="browse"&&url.GetLeftPart(UriPartial.Authority)!=origin))e.Cancel=true;};
   core.PermissionRequested+=(s,e)=>e.State=CoreWebView2PermissionState.Deny;
   core.DownloadStarting+=(s,e)=>e.Cancel=true;
   core.NewWindowRequested+=(s,e)=>{e.Handled=true;if(mode=="browse"&&e.Uri.StartsWith("https://"))core.Navigate(e.Uri);};
   core.SourceChanged+=(s,e)=>address.Text=core.Source;
   view.KeyDown+=(s,e)=>{if(e.KeyCode==Keys.Escape){e.Handled=true;BeginInvoke((Action)Back);}};
   core.WebMessageReceived+=async(s,e)=>{
     if(busy||!opts.IsWebMessageEnabled||new Uri(e.Source).GetLeftPart(UriPartial.Path)!=origin+"/console.html"||e.WebMessageAsJson!="\"authorized\"")return;
     busy=true;info.Text="Vinculando…";try{if(await Cloud(16)){Close();return;}}catch{}info.Text="Falha ao vincular. Volte e tente novamente.";busy=false;
   };
   string path=mode=="browse"?"/":mode=="account"?"/online.html":"/console.html#mode="+mode;
   if(opts.IsWebMessageEnabled){core.CookieManager.DeleteAllCookies();if(!await Cloud(15))throw new IOException("Servidor indisponível");path+="&code="+File.ReadAllText("saves/link.txt").Trim();}
   info.Text="Doodle   /   Conta     •     omniconvert.tech";core.Navigate(origin+path);view.Focus();
  }catch(Exception ex){info.Text="Não foi possível abrir o navegador.";MessageBox.Show(this,ex.Message,"Doodle • WebView2");Close();}
 }
}
