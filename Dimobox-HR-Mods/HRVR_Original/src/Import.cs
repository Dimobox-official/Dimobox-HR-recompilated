// Optional content only. Read installed Steam libraries. Publish each new
// local archive only after a converter has finished, without replacing files.
using System;
using System.IO;
using System.IO.Compression;
using System.Collections.Generic;
using System.Diagnostics;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using Microsoft.Win32;

internal static partial class Setup
{
    static IEnumerable<string> CommonFolders()
    {
        yield return Path.GetDirectoryName(Root);
        var steam = Registry.GetValue(@"HKEY_CURRENT_USER\Software\Valve\Steam", "SteamPath", null) as string;
        if (String.IsNullOrEmpty(steam))
            steam = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), "Steam");
        string apps=Path.Combine(steam,"steamapps");
        yield return Path.Combine(apps,"common");
        var vdf=Path.Combine(apps,"libraryfolders.vdf");
        if (!File.Exists(vdf)) yield break;
        foreach (var line in File.ReadLines(vdf)) {
            var m=Regex.Match(line, "^\\s*\"path\"\\s*\"([^\"]+)\"",RegexOptions.IgnoreCase);
            if(!m.Success)continue;
            string lib=m.Groups[1].Value.Replace(@"\\",@"\");
            if(Regex.IsMatch(lib,@"^[A-Za-z]:[\\/]")) yield return Path.Combine(lib,"steamapps","common");
        }
    }

    sealed class LocalImporter : IDisposable
    {
        readonly string job;
        readonly StringBuilder messages=new StringBuilder();
        readonly Form status;
        readonly Label label;
        public LocalImporter(bool interactive)
        {
            job=Path.Combine(Game,"Import-"+Guid.NewGuid().ToString("N"));
            if(interactive) {
                status=new Form { Text=Title, Width=490, Height=130, ControlBox=false,
                    StartPosition=FormStartPosition.CenterScreen, FormBorderStyle=FormBorderStyle.FixedDialog };
                label=new Label { Left=20, Top=20, Width=440, Height=60 };
                status.Controls.Add(label);
            }
        }
        void Progress(string message)
        {
            messages.AppendLine(message);
            if(status==null)return;
            label.Text=message+Environment.NewLine+"Ресурсы готовятся один раз при первом запуске.";
            if(!status.Visible)status.Show();
            Application.DoEvents();
        }
        void Unpack()
        {
            if(Directory.Exists(job))return;
            Progress("Подготовка локальных инструментов");
            Directory.CreateDirectory(job);
            CheckFolders(job);
            using(var src=Self.GetManifestResourceStream("LocalImport.zip"))
            using(var zip=new ZipArchive(src,ZipArchiveMode.Read)) {
                foreach(var item in zip.Entries) {
                    var path=Path.GetFullPath(Path.Combine(job,item.FullName));
                    if(!path.StartsWith(job+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase))
                        throw new InvalidDataException("Путь компонента выходит за границы папки импорта.");
                    if(item.Name.Length==0)continue;
                    EnsureFolder(Path.GetDirectoryName(path));
                    using(var input=item.Open())
                    using(var output=File.Open(path,FileMode.CreateNew,FileAccess.Write,FileShare.None))
                        input.CopyTo(output);
                }
            }
        }
        void Run(string relative,params string[] args)
        {
            string program=Path.Combine(job,relative);
            var cmd=new StringBuilder();
            foreach(var arg in args) {
                if(arg.IndexOf('"')>=0)throw new ArgumentException("Неверное имя каталога.");
                cmd.Append('"').Append(arg.TrimEnd('\\')).Append("\" ");
            }
            var start=new ProcessStartInfo(program,cmd.ToString()){
                WorkingDirectory=job,UseShellExecute=false,CreateNoWindow=true,
                RedirectStandardOutput=true,RedirectStandardError=true
            };
            foreach(string k in new[]{"NODE_OPTIONS","NODE_PATH","PYTHONPATH","PYTHONHOME"})
                start.EnvironmentVariables.Remove(k);
            start.EnvironmentVariables["OPENBLAS_NUM_THREADS"]="1";
            using(var p=new Process()){
                p.StartInfo=start;
                var error=new StringBuilder();
                p.OutputDataReceived+=delegate(object sender,DataReceivedEventArgs e){};
                p.ErrorDataReceived+=delegate(object sender,DataReceivedEventArgs e){
                    if(e.Data!=null && error.Length<2400) error.AppendLine(e.Data);
                };
                p.Start();
                p.BeginOutputReadLine();
                p.BeginErrorReadLine();
                while(!p.WaitForExit(125)) if(status!=null)Application.DoEvents();
                p.WaitForExit();
                if(p.ExitCode!=0) throw new IOException(relative+" ("+p.ExitCode+") "+error);
            }
        }
        void Make(string name,string destination,Action<string> convert)
        {
            if(File.Exists(destination))return;
            try {
                Progress(name);
                var temp=Path.Combine(job,Path.GetFileName(destination));
                convert(temp);
                if(!File.Exists(temp) || new FileInfo(temp).Length<64)
                    throw new InvalidDataException("Пустой результат");
                EnsureFolder(Path.GetDirectoryName(destination));
                File.Move(temp,destination);
                messages.AppendLine("OK "+Path.GetFileName(destination));
            } catch(Exception ex) {
                messages.AppendLine("Ошибка импорта "+name+" "+ex.Message);
            }
        }
        // Cook maps in a fresh staging directory first. Never edit the game's
        // read-only archives or the old Dimobox maps, even during an upgrade.
        void PrepareReduxMaps()
        {
            string level=Path.Combine(Root,"pc_arch_level2.bin");
            string[] maps={"gm_construct","gm_flatgrass"};
            var signature=new StringBuilder("redux-map-0616-1\n");
            foreach(string map in maps) {
                string path=Path.Combine(Root,"pc_arch_dimobox_"+map+".bin");
                if(!Exists(path,false)) return;
                signature.AppendLine(HashFile(path));
            }
            var source=new FileInfo(level);
            signature.AppendLine(source.Length+" "+source.LastWriteTimeUtc.Ticks);
            string marker=Path.Combine(Game,"redux-maps.version");
            if(Exists(marker,false) && File.ReadAllText(marker)==signature.ToString()) {
                bool ready=File.Exists(Path.Combine(Game,@"data\files_list_header.cache")) &&
                           File.Exists(Path.Combine(Game,@"data\files_list_data.cache"));
                foreach(string map in maps) foreach(string ext in new[]{".rhm",".metabin",".navmesh"})
                    ready &= File.Exists(Path.Combine(Game,"data","levels",map,map+ext));
                if(ready) return;
            }
            Unpack();
            string stage=Path.Combine(job,"redux");
            foreach(string map in maps) {
                Progress("Hard Reset Redux • "+map);
                Run("node.exe",@"HRVR_Original\tools\redux_maps.mjs",
                    Path.Combine(Root,"pc_arch_dimobox_"+map+".bin"),stage,level,"--navmesh");
            }
            CheckTree(stage);
            foreach(string file in Directory.GetFiles(stage,"*",SearchOption.AllDirectories)) {
                string relative=file.Substring(stage.Length+1);
                if(!Regex.IsMatch(relative,@"^data\\(files_list_(header|data)\.cache|textures\\nostream\\dimobox\\[a-z0-9_]+\.dds|levels\\gm_(construct|flatgrass)\\(materials\\[a-z0-9_]+\.mat|gm_(construct|flatgrass)\.(rhm|metabin|navmesh)))$"))
                    throw new InvalidDataException("Unexpected Redux asset "+relative);
                Install(relative,File.ReadAllBytes(file));
                if(relative.EndsWith(".rhm",StringComparison.Ordinal))
                    File.SetLastWriteTimeUtc(Path.Combine(Game,relative),File.GetLastWriteTimeUtc(file));
            }
            // Havok does not invalidate its derived collision data on its own.
            foreach(string map in maps) {
                string mopp=Path.Combine(Game,"data","levels",map,map+".mopp");
                if(WritableTarget(mopp)) File.Move(mopp,Path.Combine(job,map+".mopp"));
            }
            Install("redux-maps.version",Encoding.ASCII.GetBytes(signature.ToString()));
            messages.AppendLine("OK Redux gm_construct + gm_flatgrass");
        }
        public void Import()
        {
            string hl=null,gm=null,vr=null,mw=null;
            foreach(string path in CommonFolders()) {
                var iw=Path.Combine(path,"Call of Duty Modern Warfare 3");
                if(mw==null && Directory.Exists(Path.Combine(iw,"zone")) && File.Exists(Path.Combine(iw,@"main\iw_06.iwd")))mw=iw;
                var h=Path.Combine(path,@"Half-Life 2\hl2");
                var g=Path.Combine(path,"GarrysMod");
                var v=Path.Combine(path,@"Half-Life 2 VR\hlvr");
                if(vr==null && File.Exists(Path.Combine(v,@"models\weapons\vr_pistol.mdl")))vr=v;
                if(hl==null && File.Exists(Path.Combine(h,"hl2_misc_dir.vpk")))hl=h;
                if(gm==null && Directory.Exists(Path.Combine(g,@"garrysmod\maps")))gm=g;
            }
            if(hl==null && gm!=null && File.Exists(Path.Combine(gm,@"sourceengine\hl2_misc_dir.vpk")))
                hl=Path.Combine(gm,"sourceengine");

            string views=Path.Combine(Root,"pc_arch_hl2view.bin");
            string props=Path.Combine(Game,@"Sandbox\props.bin");
            string models=Path.Combine(Root,"pc_arch_dimobox_models.bin");
            bool needHL=hl!=null && (!File.Exists(views)||!File.Exists(props));
            var missing=new List<string>();
            if(gm!=null)foreach(var map in new[]{"gm_construct","gm_flatgrass"})
                if(!File.Exists(Path.Combine(Root,"pc_arch_dimobox_"+map+".bin")) &&
                   File.Exists(Path.Combine(gm,@"garrysmod\maps",map+".bsp"))) missing.Add(map);
            string tools=Path.Combine(Root,"pc_arch_dimobox_gmtools.bin");
            bool needTools=gm!=null && !File.Exists(tools);
            bool needModels=gm!=null && !File.Exists(models);
            var rigs=Path.Combine(Game,"dimobox_hlvr2.dat");
            bool needVR=vr!=null && !File.Exists(rigs);
            var sounds=Path.Combine(Game,"dimobox_hlvr_audio1.dat");
            bool needSounds=vr!=null && !File.Exists(sounds);
            var iwCache=Path.Combine(Game,"dimobox_iw51.dat");
            bool needIW=mw!=null && !File.Exists(iwCache);
            if(needIW || needHL || needModels || needTools || needVR || needSounds || missing.Count!=0)Unpack();
            if(needIW) Make("MW3 • арсенал для VR и ПК",iwCache,delegate(string output){
                Run("iw5-converter.exe",mw,output);
            });
            if(needSounds) Make("Half-Life 2 VR • звуки взаимодействий",sounds,delegate(string output){
                Run(@"hl2\converter.exe","--vr-audio",vr,output);
            });
            if(needVR) Make("Half-Life 2 VR • оружие и магазины",rigs,delegate(string output){
                Run(@"hl2\converter.exe","--vr",vr,output);
            });
            if(needTools) Make("Garry’s Mod • физган и тулган",tools,delegate(string output){
                Run("node.exe",@"HRMOD_port\pc\tools\source_models.mjs",Path.Combine(gm,"sourceengine"),
                    Path.Combine(gm,"garrysmod"),output,"--tools");
            });
            if(needHL) {
                Make("Half-Life 2 • оружие, анимация и звук",views,delegate(string output){
                    string work=Path.Combine(job,"models");
                    Directory.CreateDirectory(work);
                    Run(@"hl2\converter.exe",hl,work);
                    Run("node.exe",@"HRMOD_port\pc\pack-viewmodels.mjs",work,job);
                });
                Make("Half-Life 2 • каталог предметов",props,delegate(string output){
                    Run("node.exe",@"HRVR_Original\import-props.mjs",hl,output);
                });
            }
            if(needModels) Make("Garry’s Mod • предметы и транспорт",models,delegate(string output){
                Run("node.exe",@"HRMOD_port\pc\tools\source_models.mjs",hl??Path.Combine(gm,"sourceengine"),
                    Path.Combine(gm,"garrysmod"),output);
            });
            foreach(var map in missing) {
                Make("Garry’s Mod • "+map,Path.Combine(Root,"pc_arch_dimobox_"+map+".bin"),delegate(string output){
                    Run("node.exe",@"HRMOD_port\pc\tools\import_construct.mjs",gm,job,map);
                });
            }
            try { PrepareReduxMaps(); }
            catch(Exception e) { messages.AppendLine("Ошибка импорта Redux "+e.Message); }
        }
        public void Dispose()
        {
            if(status!=null)status.Dispose();
            try {
                if(Directory.Exists(job) && Path.GetDirectoryName(Path.GetFullPath(job))==Game &&
                   Path.GetFileName(job).StartsWith("Import-",StringComparison.Ordinal) && Exists(job,true)) {
                    CheckTree(job);
                    Directory.Delete(job,true);
                }
            } catch(Exception ex){messages.AppendLine(ex.Message);}
            if(messages.Length!=0)Install("local-import.log",Encoding.UTF8.GetBytes(messages.ToString()));
        }
    }
    static void ImportLocalGames(bool interactive)
    {
        if(Self.GetManifestResourceInfo("LocalImport.zip")==null)return;
        try { using(var importer=new LocalImporter(interactive))importer.Import(); }
        catch(Exception ex){Install("local-import.log",Encoding.UTF8.GetBytes(ex.Message));}
    }
}
