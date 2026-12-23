using System;
using System.IO;
using System.Drawing;
using System.Diagnostics;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;
using System.Collections.Generic;
using System.Web.Script.Serialization;

class LauncherFixtureForm : BurnerLauncher {
    protected override bool ShowWithoutActivation { get { return true; } }
}
class LauncherChecks {
    static object Field(BurnerLauncher form,string name){return typeof(BurnerLauncher).GetField(name,BindingFlags.Instance|BindingFlags.NonPublic).GetValue(form);}
    static void Status(BurnerLauncher form,bool ready,string data,string mode="iso"){
        typeof(BurnerLauncher).GetMethod("ApplyStatus",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(form,new object[]{new Dictionary<string,object>{{"ready",ready},{"data",data},{"source_mode",mode},{"message",ready?"Verified":"ISO moved or missing"}}});
    }
    static void Check(bool value,string message){if(!value)throw new Exception(message);}
    static void Until(Func<bool> condition){var timer=Stopwatch.StartNew();while(!condition()){Check(timer.ElapsedMilliseconds<10000,"UI worker timed out");Application.DoEvents();Thread.Sleep(5);}}
    static IEnumerable<Control> Descendants(Control parent){foreach(Control child in parent.Controls){yield return child;foreach(Control descendant in Descendants(child))yield return descendant;}}
    static Button ButtonNamed(Control parent,string text){
        foreach(Control control in Descendants(parent)){var button=control as Button;if(button!=null&&String.Equals(button.Text,text,StringComparison.OrdinalIgnoreCase))return button;}
        throw new Exception("Missing launcher action: "+text);
    }
    static void Show(BurnerLauncher form,string page){typeof(BurnerLauncher).GetMethod("ShowPage",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(form,new[]{Field(form,page)});}
    static void Reachable(BurnerLauncher form){
        form.PerformLayout();Application.DoEvents();
        var actions=new List<Control>();
        foreach(Control control in Descendants(form))if(control.Visible&&(control is Button||control is ComboBox)){
            actions.Add(control);
            for(Control parent=control.Parent;parent!=null&&parent!=form;parent=parent.Parent){var scroll=parent as ScrollableControl;if(scroll!=null&&scroll.AutoScroll)scroll.ScrollControlIntoView(control);}
            Application.DoEvents();
            Check(control.Width>0&&control.Height>0,"Empty action bounds: "+control.Text);
            for(Control parent=control.Parent;parent!=null&&parent!=form;parent=parent.Parent){
                var bounds=parent.RectangleToClient(control.RectangleToScreen(control.ClientRectangle));
                var scroll=parent as ScrollableControl;
                Check(parent.ClientRectangle.Contains(bounds),"Action clipped after scrolling: "+control.Text+" bounds="+bounds+" in "+parent.GetType().Name+" name="+parent.Name+" parentBounds="+parent.Bounds+" client="+parent.ClientRectangle+" display="+parent.DisplayRectangle+" scroll="+(scroll==null?"none":scroll.AutoScrollPosition.ToString())+" form="+form.Size+" dpi="+form.CurrentAutoScaleDimensions);
            }
            if(control is Button)Check(TextRenderer.MeasureText(control.Text,control.Font,new Size(Math.Max(1,control.ClientSize.Width-control.Padding.Horizontal-8),Int32.MaxValue),TextFormatFlags.WordBreak).Height<=control.ClientSize.Height-control.Padding.Vertical,"Action label clipped: "+control.Text);
            if(control.Enabled)Check(control.TabStop&&control.CanSelect,"Action cannot receive keyboard focus: "+control.Text);
        }
        var tabbed=new HashSet<Control>();form.ActiveControl=null;
        for(int i=0;i<200;i++){if(!form.SelectNextControl(form.ActiveControl,true,true,true,true))break;if(!tabbed.Add(form.ActiveControl))break;}
        foreach(Control action in actions)if(action.Enabled)Check(tabbed.Contains(action),"Action missing from keyboard navigation: "+action.Text);
    }
    static void LayoutChecks(){
        // Explicit scaling exercises layout arithmetic; live monitor-DPI acceptance is separate.
        foreach(float scale in new[]{1f,1.25f,1.5f})using(var form=new LauncherFixtureForm()){
            form.ShowInTaskbar=false;form.StartPosition=FormStartPosition.Manual;form.Location=new Point(-32000,-32000);form.Show();
            if(scale!=1f)form.Scale(new SizeF(scale,scale));
            foreach(var size in new[]{new Size(880,680),new Size(1056,779)}){
                form.Size=new Size((int)Math.Round(size.Width*scale),(int)Math.Round(size.Height*scale));
                Status(form,true,AppDomain.CurrentDomain.BaseDirectory);
                Show(form,"home");Reachable(form);
                var homePlay=(Button)Field(form,"play");var homeManage=ButtonNamed((Control)Field(form,"home"),"MANAGE");
                Check(homePlay.Height==homeManage.Height&&Math.Abs(homePlay.Width-homeManage.Width)<=1,"Home actions differ in size: PLAY="+homePlay.Size+" MANAGE="+homeManage.Size+" form="+form.Size+" scale="+scale);
                foreach(Control control in Descendants((Control)Field(form,"home")))
                    Check(!control.Text.Contains("SKIP INTRO VIDEOS")&&!control.Text.Contains("Mission videos still play."),"Startup controls belong in Manage only");
                homeManage.PerformClick();
                var manage=(Control)Field(form,"manage");Check(manage.Visible,"Manage navigation did not open");
                string[] names={"Settings","Game files","Add-ons","DLC / Prototypes","Updates","Support"};
                var sections=(TableLayoutPanel[])Field(form,"manageSections");Check(sections.Length==names.Length,"Manage navigation lost a section");
                string[][] grouped={new[]{"language","translations","rescan","skipStartup"},new[]{"verify","folder","saves"},new[]{"downloadTextures","textures","voices"},new[]{"rollCallMay","rollCallOctober","mayAssets","octoberAssets"},new[]{"updates"},new[]{"diagnostics"}};
                for(int i=0;i<names.Length;i++){
                    ButtonNamed(manage,names[i]).PerformClick();
                    if(names[i]=="Settings"){
                        Check(ButtonNamed(manage,"OPEN TRANSLATIONS FOLDER").Enabled&&ButtonNamed(manage,"RESCAN").AccessibleName=="Rescan translations",
                              "Translation controls unavailable or inaccessible");
                        var startup=(Button)Field(form,"skipStartup");
                        Check(startup.Visible&&startup.Enabled&&startup.Text=="SKIP INTRO VIDEOS: OFF"&&startup.AccessibleName==startup.Text,
                              "Intro setting must be accessible in Manage settings");
                    }
                    for(int j=0;j<sections.Length;j++)Check(sections[j].Visible==(i==j),"Manage section selection is inconsistent: "+names[i]);
                    foreach(string field in grouped[i])Check(sections[i].Contains((Control)Field(form,field)),"Action moved outside its group: "+field);
                    Reachable(form);
                    if(names[i]=="DLC / Prototypes"){
                        var heading=sections[i].GetControlFromPosition(0,0);
                        Check(heading!=null&&heading.Visible&&heading.Text.Contains("EARLY PREVIEW"),"Roll Call preview notice missing");
                        Check(TextRenderer.MeasureText(heading.Text,heading.Font).Width<=heading.ClientSize.Width,"Roll Call preview notice clipped");
                    }
                    var expectedNavigationSize=ButtonNamed(manage,names[0]).Size;
                    foreach(string name in names){var navigationButton=ButtonNamed(manage,name);Check(navigationButton.Size==expectedNavigationSize,"Navigation button stretched: "+name+" size="+navigationButton.Size+" expected="+expectedNavigationSize+" form="+form.Size+" scale="+scale);}
                }
                foreach(string label in new[]{"BROWSE FOR MAY ISO","BROWSE FOR OCTOBER ISO"}){
                    var button=ButtonNamed(sections[3],label);
                    Check(button.Enabled&&button.AccessibleName==label,"Roll Call import unavailable or inaccessible");
                }
                Check(ButtonNamed(sections[5],"OPEN LOGS").Enabled,"Support lost the logs action");
                ButtonNamed(manage,"BACK").PerformClick();Check(((Control)Field(form,"home")).Visible,"Manage Back did not return Home");
                Status(form,false,AppDomain.CurrentDomain.BaseDirectory);((Button)Field(form,"select")).PerformClick();
                var source=(Control)Field(form,"source");Check(source.Visible,"Select Game did not open source choices");
                foreach(string action in new[]{"USE ISO DIRECTLY","INSTALL FROM ISO","IMPORT GAME FOLDER","USE EXISTING INSTALL"})Check(ButtonNamed(source,action).Enabled,"Source choice unavailable: "+action);
                Reachable(form);
                ButtonNamed(source,"BACK").PerformClick();Check(((Control)Field(form,"home")).Visible,"Source Back did not return Home");
                Show(form,"manage");ButtonNamed(manage,"Game files").PerformClick();ButtonNamed(manage,"SELECT GAME / REPAIR").PerformClick();Check(source.Visible,"Repair did not reach source choices");
            }
            form.Close();
        }
    }
    [STAThread] static int Main(string[] args){try{return Run(args);}catch(Exception error){Console.Error.WriteLine(error);return 1;}}
    static int Run(string[] args){
        Console.OutputEncoding=new UTF8Encoding(false);
        if(args.Length>2&&args[0]=="-B"){
            string root=Directory.GetParent(Path.GetDirectoryName(args[1])).FullName;
            string startup=Path.Combine(root,"startup-choice");
            if(args[2]=="verify"&&File.Exists(Path.Combine(root,"fail-verify"))){Console.WriteLine("{\"message\":\"Fixture verification failed; select your source again.\"}");return 3;}
            if(args[2]=="startup"){
                Check(args.Length>4&&args[3]=="--skip-startup","Startup option not forwarded");
                File.WriteAllText(startup,args[4]);
            }
            if(args[2]=="textures"||args[2]=="download-textures"){
                int cancelIndex=Array.IndexOf(args,"--cancel");
                Check(cancelIndex>=3&&cancelIndex+1<args.Length,"Texture operation lost cancellation");
                if(args[2]=="download-textures")Check(cancelIndex==3,"Download action unexpectedly requires a local ZIP");
                else Check(args[3]=="--pack"&&args[4]=="fixture.zip","Local texture ZIP was not forwarded");
                File.WriteAllText(Path.Combine(root,"texture-action"),args[2]);
                Console.WriteLine("{\"message\":\"HD texture pack installed. Enable HD game textures in Graphics.\"}");return 0;
            }
            if(args[2]=="roll-call"){
                bool assets=args.Length==7&&args[5]=="--cancel";
                Check(args[3]=="--edition"&&(assets||(args.Length==9&&args[5]=="--iso"&&args[6]=="Roll Call disc.iso"&&args[7]=="--cancel")),"Roll Call ISO arguments or cancellation missing");
                Console.WriteLine(new JavaScriptSerializer().Serialize(new Dictionary<string,object>{{"message","Converted "+args[4]+(assets?" from assets":"")}}));return 0;
            }
            if(args[2]=="launch"){
                Check(args.Length==5&&args[3]=="--language","Launch did not forward the language ID");
                File.WriteAllText(Path.Combine(root,"launched-language"),args[4]);
            }
            if(args[2]=="language"){
                if(args.Length==4&&args[3]=="--open-folder"){
                    Console.WriteLine("{\"message\":\"Translation folder is unavailable.\"}");return 1;
                }
                File.WriteAllText(Path.Combine(root,"language-check-started"),"");
                var timer=Stopwatch.StartNew();while(!File.Exists(Path.Combine(root,"language-check-release"))){if(timer.ElapsedMilliseconds>10000)return 2;Thread.Sleep(5);}
                string fixture=Path.Combine(root,"language-fixture");
                if(File.Exists(fixture)){Console.WriteLine(File.ReadAllText(fixture));return 0;}
            }
            Console.WriteLine(new JavaScriptSerializer().Serialize(new Dictionary<string,object>{{"ready",true},{"data",root},{"language",0},{"spanish_available",true},{"skip_startup",File.Exists(startup)&&File.ReadAllText(startup)=="on"},{"message","Verified"}}));return 0;
        }
        if(args.Length>0&&args[0]=="echo"){Console.WriteLine(new JavaScriptSerializer().Serialize(args));return 0;}
        Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
        using(var form=new LauncherFixtureForm()){
            Exception failure=null;
            form.ShowInTaskbar=false;form.StartPosition=FormStartPosition.Manual;form.Location=new Point(-32000,-32000);
            form.Shown+=(s,e)=>form.BeginInvoke(new Action(()=>{
            try{
            var play=(Button)Field(form,"play");var select=(Button)Field(form,"select");
            var downloadTextures=(Button)Field(form,"downloadTextures");
            Check(select.Visible&&!play.Visible&&!((Button)Field(form,"textures")).Enabled&&!downloadTextures.Enabled,"Unprepared source exposed Play or add-ons");
            Check(!((Button)Field(form,"translations")).Enabled&&!((Button)Field(form,"rescan")).Enabled,"Unprepared installation exposed translation actions");
            Check(!((Button)Field(form,"rollCallMay")).Enabled&&!((Button)Field(form,"rollCallOctober")).Enabled,"Roll Call requires a game installation");
            Check(downloadTextures.Text=="DOWNLOAD HD TEXTURE PACK"&&downloadTextures.AccessibleName==downloadTextures.Text,"Texture download label or accessible name missing");
            Check(((Button)Field(form,"diagnostics")).Text.EndsWith("OFF"),"Diagnostics must default off");
            var skipStartup=(Button)Field(form,"skipStartup");
            Check(skipStartup.Text=="SKIP INTRO VIDEOS: OFF","Startup skipping must default off");
            Check(((Button)Field(form,"updates")).Text=="CHECK FOR UPDATES"&&((Button)Field(form,"updates")).Enabled,"Updates must be available without a disc import");
            typeof(BurnerLauncher).GetMethod("ApplyStatus",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(form,new object[]{new Dictionary<string,object>{{"ready",false},{"diagnostic_logging",true},{"skip_startup",true}}});
            var diagnostics=(Button)Field(form,"diagnostics");
            Check(diagnostics.Text.EndsWith("ON")&&diagnostics.Enabled&&diagnostics.AccessibleName==diagnostics.Text,"Saved diagnostics unavailable before setup or misreported to accessibility");
            Check(skipStartup.Text=="SKIP INTRO VIDEOS: ON"&&skipStartup.Enabled&&skipStartup.AccessibleName==skipStartup.Text,"Saved startup choice unavailable before setup");
            var manage=(TableLayoutPanel)Field(form,"manage");
            LayoutChecks();
            Show(form,"home");
            select.PerformClick();Check(((Control)Field(form,"source")).Visible,"Select Game did not open source choices");
            Show(form,"home");
            Status(form,true,AppDomain.CurrentDomain.BaseDirectory);
            Check(play.Visible&&play.Enabled&&!select.Visible,"Verified source did not enable Play");
            Check(downloadTextures.Enabled&&((Button)Field(form,"textures")).Enabled,"Verified source did not enable both texture actions");
            Check(((Label)Field(form,"description")).Text.Contains("Keep it in place"),"Direct ISO retention guidance missing");
            Status(form,true,AppDomain.CurrentDomain.BaseDirectory,"extracted");
            Check(((Label)Field(form,"description")).Text.Contains("No ISO is needed"),"Import-once guidance missing");
            typeof(BurnerLauncher).GetField("busy",BindingFlags.Instance|BindingFlags.NonPublic).SetValue(form,true);
            typeof(BurnerLauncher).GetMethod("SetEnabled",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(form,null);
            Check(!play.Enabled&&!((Control)Field(form,"pages")).Enabled&&!downloadTextures.Enabled&&!((Button)Field(form,"textures")).Enabled,"Setup must prevent overlapping actions");
            typeof(BurnerLauncher).GetField("busy",BindingFlags.Instance|BindingFlags.NonPublic).SetValue(form,false);
            Status(form,false,AppDomain.CurrentDomain.BaseDirectory);
            Check(!play.Visible&&select.Visible&&((Label)Field(form,"status")).Text.Contains("missing"),"Missing ISO should offer recovery, not Play");
            // Stall the actual awaited language child to exercise the post-operation race.
            string root=AppDomain.CurrentDomain.BaseDirectory,tools=Path.Combine(root,"tools"),python=Path.Combine(tools,"python");
            Check(!Directory.Exists(tools),"Use a fresh fixture directory, not a real package");Directory.CreateDirectory(python);
            string started=Path.Combine(root,"language-check-started"),release=Path.Combine(root,"language-check-release");
            try{
                File.Copy(Application.ExecutablePath,Path.Combine(python,"python.exe"));
                foreach(string operation in new[]{"Operation","Play"}){
                    File.Delete(started);File.Delete(release);Status(form,true,root);
                    var method=typeof(BurnerLauncher).GetMethod(operation,BindingFlags.Instance|BindingFlags.NonPublic);
                    var task=(Task)method.Invoke(form,operation=="Operation"?new object[]{"verify",""}:null);
                    Until(()=>File.Exists(started));
                    Check(!play.Enabled&&!((Control)Field(form,"pages")).Enabled,"Controls reopened during awaited language refresh");
                    var cancel=(Button)Field(form,"cancel");
                    Check(operation=="Operation"?cancel.Enabled&&cancel.Text=="CANCEL":!cancel.Enabled,"Cancel/exit availability did not follow worker ownership");
                    File.WriteAllText(release,"");Until(()=>task.IsCompleted);task.GetAwaiter().GetResult();
                    Check(play.Enabled,"Controls did not recover after operation");
                }
                foreach(string action in new[]{"download-textures","textures"}){
                    Show(form,"manage");ButtonNamed(manage,"Add-ons").PerformClick();
                    if(action=="download-textures"){
                        downloadTextures.PerformClick();Until(()=>!(bool)Field(form,"busy"));
                    }else{
                        var installed=(Task)typeof(BurnerLauncher).GetMethod("Operation",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(form,new object[]{action," --pack "+BurnerLauncher.Quote("fixture.zip")});
                        Until(()=>installed.IsCompleted);installed.GetAwaiter().GetResult();
                    }
                    Check(File.ReadAllText(Path.Combine(root,"texture-action"))==action,"Texture action did not reach its worker");
                    Check(((Label)Field(form,"status")).Text=="HD texture pack installed. Enable HD game textures in Graphics.","Status refresh hid the texture activation hint");
                    Check(((Control)Field(form,"home")).Visible&&downloadTextures.Enabled&&((Button)Field(form,"textures")).Enabled&&Field(form,"cancelPath")==null,"Texture completion did not restore controls and cleanup");
                }
                Show(form,"manage");ButtonNamed(manage,"Game files").PerformClick();
                File.WriteAllText(Path.Combine(root,"fail-verify"),"");
                var failed=(Task)typeof(BurnerLauncher).GetMethod("Operation",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(form,new object[]{"verify",""});
                Until(()=>failed.IsCompleted);failed.GetAwaiter().GetResult();
                Check(((Label)Field(form,"status")).Text.Contains("Fixture verification failed"),"Status refresh hid the worker failure");
                Check(!(bool)Field(form,"busy")&&play.Enabled&&manage.Enabled&&((Control)Field(form,"manageFiles")).Visible&&Field(form,"cancelPath")==null,"Failed setup did not restore its recovery controls");
                File.Delete(Path.Combine(root,"fail-verify"));
                ButtonNamed(manage,"Settings").PerformClick();
                var language=(ComboBox)Field(form,"language");
                string fixture=Path.Combine(root,"language-fixture"),launched=Path.Combine(root,"launched-language");
                Check(language.Items.Count==5&&File.ReadAllText(launched)=="0","Original languages changed with no custom packs");
                var rescan=(Button)Field(form,"rescan");
                File.WriteAllText(fixture,"{\"language\":0,\"spanish_available\":true,\"custom_languages\":{\"pt-br\":1543892381,\"pl-PL\":32039}}");
                rescan.PerformClick();Until(()=>!(bool)Field(form,"busy"));
                Check(language.Items.Count==7&&language.SelectedIndex==0&&language.Items.Contains("Português (Brasil)")&&language.Items.Contains("pl-PL"),"Custom languages unavailable");
                language.SelectedItem="Português (Brasil)";
                File.WriteAllText(fixture,"{\"language\":0,\"spanish_available\":true,\"custom_languages\":{\"PT-BR\":1543892381},\"translation_errors\":[\"pl-PL is incomplete\"]}");
                rescan.PerformClick();Until(()=>!(bool)Field(form,"busy"));
                Check(language.Items.Count==6&&language.Text=="Português (Brasil)"&&((Label)Field(form,"status")).Text=="pl-PL is incomplete","Rescan lost a pending custom language or hid its warning");
                ((Button)Field(form,"translations")).PerformClick();Until(()=>!(bool)Field(form,"busy"));
                Check(language.SelectedIndex==5&&((Label)Field(form,"status")).Text=="Translation folder is unavailable.","Open folder ignored its worker error or changed the pending language");
                File.WriteAllText(fixture,"{\"language\":32039,\"spanish_available\":true,\"custom_languages\":{\"pt-br\":1543892381,\"pl-PL\":32039}}");
                ButtonNamed(manage,"BACK").PerformClick();play.PerformClick();Until(()=>!(bool)Field(form,"busy"));
                Check(File.ReadAllText(launched)=="1543892381"&&language.Text=="pl-PL","Play did not round trip stable custom language IDs");
                Show(form,"manage");ButtonNamed(manage,"Settings").PerformClick();
                File.Delete(fixture);rescan.PerformClick();Until(()=>!(bool)Field(form,"busy"));
                Check(language.Items.Count==5&&language.SelectedIndex==0&&((Label)Field(form,"status")).Text.Contains("unavailable"),"Removing a language left a stale choice");
                language.SelectedIndex=4;
                File.Delete(started);
                ButtonNamed(manage,"DLC / Prototypes").PerformClick();
                var may=(Button)Field(form,"mayAssets");var october=(Button)Field(form,"octoberAssets");
                Check(!may.Enabled&&!october.Enabled,"Missing asset enabled an install");
                foreach(string edition in new[]{"may","october"}){
                    var row=new Dictionary<string,object>{{"ready",true},{"data",root},{"roll_call_"+edition+"_asset",true},{"roll_call_october_installed",true}};
                    typeof(BurnerLauncher).GetMethod("ApplyStatus",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(form,new object[]{row});
                    var button=edition=="may"?may:october;
                    Check(button.Enabled&&may.Enabled!=october.Enabled&&button.AccessibleName==button.Text,"Wrong ISO detection or accessible label");
                    Check(button.Text==(edition=="may"?"INSTALL MAY FROM ASSETS":"REINSTALL OCTOBER FROM ASSETS"),"Wrong prototype installation state");
                    button.PerformClick();Until(()=>!(bool)Field(form,"busy"));
                    Check(((Label)Field(form,"status")).Text=="Converted "+edition+" from assets","Wrong Roll Call asset or worker command");
                    var task=(Task)typeof(BurnerLauncher).GetMethod("ImportRollCall",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(form,new object[]{edition,"Roll Call disc.iso"});
                    Until(()=>task.IsCompleted);task.GetAwaiter().GetResult();
                    Check(((Label)Field(form,"status")).Text=="Converted "+edition,"Roll Call result hidden");
                    Check(((Control)Field(form,"managePrototypes")).Visible&&Field(form,"cancelPath")==null,"Roll Call import lost its section or cancellation cleanup");
                    Check(language.SelectedIndex==4&&!File.Exists(started),"Roll Call changed the pending language");
                }
                ButtonNamed(manage,"Settings").PerformClick();
                foreach(string choice in new[]{"on","off"}){
                    skipStartup.PerformClick();
                    Until(()=>!(bool)Field(form,"busy"));
                    Check(File.ReadAllText(Path.Combine(root,"startup-choice"))==choice,"Startup toggle did not forward saved choice");
                    Check(skipStartup.Text=="SKIP INTRO VIDEOS: "+choice.ToUpperInvariant(),"Startup toggle did not refresh saved state");
                    Check(skipStartup.AccessibleName==skipStartup.Text,"Startup toggle accessibility label is stale");
                    Check(manage.Visible&&((Control)Field(form,"manageSettings")).Visible,"Startup toggle left its Settings section");
                    Check(language.SelectedIndex==4&&!File.Exists(started),"Startup toggle overwrote unsaved Spanish selection");
                }
                ButtonNamed(manage,"BACK").PerformClick();
                Check(!skipStartup.Visible,"Startup setting remained visible after leaving Manage");
            }finally{
                File.Delete(Path.Combine(root,"language-fixture"));File.Delete(Path.Combine(root,"launched-language"));
                File.WriteAllText(release,"");File.Delete(Path.Combine(python,"python.exe"));Directory.Delete(python);Directory.Delete(tools);File.Delete(started);File.Delete(release);File.Delete(Path.Combine(root,"startup-choice"));File.Delete(Path.Combine(root,"fail-verify"));File.Delete(Path.Combine(root,"texture-action"));
            }
            }catch(Exception error){failure=error;Console.Error.WriteLine("Launcher check failed before cleanup: "+error);}
            finally{form.Close();Application.ExitThread();}
            }));
            Application.Run(form);
            if(failure!=null)throw failure;
        }
        string[] samples={"","E:\\Game Folder\\","C:\\", "quoted \"file\"", "trailing\\\\", "Español & %data%"};
        string command="echo";foreach(string value in samples)command+=" "+BurnerLauncher.Quote(value);
        var start=new ProcessStartInfo(Application.ExecutablePath,command){UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true,StandardOutputEncoding=Encoding.UTF8};
        using(var child=Process.Start(start)){
            var actual=new JavaScriptSerializer().Deserialize<string[]>(child.StandardOutput.ReadToEnd());child.WaitForExit();
            Check(child.ExitCode==0&&actual.Length==samples.Length+1,"argv child failed");
            for(int i=0;i<samples.Length;i++)Check(actual[i+1]==samples[i],"Windows argv corrupted path: "+samples[i]);
        }
        Check(!BurnerLauncher.Worker("status").Arguments.Contains("--data"),"Launcher overrides selected installation");
        Console.WriteLine("Launcher grouped navigation, scaled layouts, keyboard reachability, texture actions and activation hints, Roll Call imports, worker recovery, saved startup/language behavior and real Windows argv round trips passed.");return 0;
    }
}
