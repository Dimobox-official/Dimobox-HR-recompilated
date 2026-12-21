# Generate an opt-in test script. No copying to the game, profile edits or
# automatic launches. Use a disposable Redux directory outside the mod profile.
[CmdletBinding()]
param([Parameter(Mandatory)][ValidateSet(1,2,15,16)][int]$Map)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$dir = Join-Path $root 'build'
[void][IO.Directory]::CreateDirectory($dir)
& "$root/combine.ps1"
$base = [IO.File]::ReadAllText("$dir/dimobox_xr.nut")
$test = @"
xr.qaState <- {map=@MAP@, step=0, next=0.0, idx=0, names=[],log="",frames=0,active=false};
xr.qaLog <- function(line){
    qaState.log+=line+"\n";
    local out=::QFileWriter("qa-arena-@MAP@.txt");
    out.Save(qaState.log);
};
xr.qaRun <- function(world,pc,now,inMenu){
    local s=qaState;
    if(s.step==9)return;
    if(s.step==0){
        qaLog("START "+s.map);
        s.step=1;
    }
    if(s.step==1 && inMenu && !::QSaveGameSystem.IsOperating()){
        qaLog("LOAD");
        reduxTick(world,null,{reduxId=7,reduxAction=s.map,flat=true},now,true);
        if(redux.pending)s.step=2;
        return;
    }
    if(s.step==2 && pc && catalogMap==s.map){
        world.GetPC().SetImmortal(true);
        local cache={};
        foreach(i,key in reduxCatalog){
            if(reduxGroups[i]=="Enemies" || reduxGroups[i]=="Cut" || reduxGroups[i]=="Unavailable") {
                try{
                    local t=reduxTemplate(key);
                    if(t && t.Type==EObjectType.TYPE_AGENT){
                       local err=reduxAssetError(t,cache);
                       s.log+="CHECK "+key+" "+(err?err:"ok")+"\n";
                    }
                }catch(e){s.log+="ERROR "+key+" "+e+"\n";}
            }
            if(reduxGroups[i]=="Enemies" || reduxGroups[i]=="Cut")s.names.push(key);
            else if(reduxGroups[i]=="Unavailable"){
                try {
                    local t=reduxTemplate(key);
                    if(t && t.Type==EObjectType.TYPE_AGENT)
                        s.log+="BLOCK "+key+" "+t.Model+" "+reduxSpawnError(t,key)+"\n";
                }catch(e){s.log+="ERROR "+key+" "+e+"\n";}
            }
        }
        foreach(k in ["chick_test_01_a","kazaam_test_01_a"]){
            local j=null;foreach(z,x in s.names)if(x==k)j=z;
            if(j!=null){s.names.remove(j);s.names.push(k);}
        }
        qaLog("CASES "+s.names.len());
        s.step=3;s.next=now;
    }
    if(s.step!=3 || !pc)return;
    s.frames++;
    if(s.frames==2 || s.frames==15)qaLog("tick "+s.frames+" "+now+" "+s.next);
    if(now<s.next)return;
    if(s.active){
        local k=s.names[s.idx];
        local obj=redux.objects.len()?reduxOwned(world,redux.objects.top()):null;
        qaLog((obj?"ALIVE ":"GONE ")+s.idx+" "+k+" "+s.frames);
        reduxRemove(world,null,true);
        qaLog("REMOVED "+s.idx+" "+k);
        s.active=false;s.idx++;s.next=now+0.25;
        return;
    }
    if(s.idx>=s.names.len()){qaLog("DONE "+s.idx);s.step=9;return;}
    local key=s.names[s.idx];
    qaLog("BEGIN "+s.idx+" "+key);
    local view=reduxView(world,{flat=true});
    local ok=reduxSpawn(world,view,key);
    if(!ok && redux.reason==1){
        qaLog("RETRY "+key+" "+view.eye.X+" "+view.eye.Y+" "+view.eye.Z);
        foreach (xy in [[-1,0],[1,0],[0,-1],[0,1]]){
            view.dir=::Vector(xy[0],xy[1],0);
            ok=reduxSpawn(world,view,key);
            if(ok || redux.reason!=1)break;
        }
    }
    if(!ok){qaLog("FAIL "+s.idx+" "+key+" "+redux.error);s.idx++;s.next=now+0.05;return;}
    qaLog("CREATED "+s.idx+" "+key);
    s.active=true;s.next=now+1.05;s.frames=0;
};
xr.flatMode=true;

"@
$test = $test.Replace('@MAP@',[string]$Map)
$entry = 'xr.tick <- function()'
$anchor = '        local live = pc != null'
if (!$base.Contains($entry) -or !$base.Contains($anchor)) {throw 'Review tick hooks'}
$hook = '        try {qaRun(world,pc,now,inMenu);}catch(e){qaState.step=9;qaLog("ABORT "+e); }'
$script = $base.Replace($entry,$test+[Environment]::NewLine+$entry).Replace($anchor,$hook+[Environment]::NewLine+$anchor)
[IO.File]::WriteAllText("$dir/arena_audit.nut",$script,[Text.UTF8Encoding]::new($false))
[IO.File]::WriteAllLines("$dir/arena_audit.cfg",@('d_auto_start_level 1','d_auto_start_menu 1','sqrun arena_audit'),[Text.Encoding]::ASCII)
Write-Output "Arena $Map test script and autoexec created in $dir"
