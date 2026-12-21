// The menu uses the actual retail file index, including level-specific DLC
// variants. Validate the template graph once inside the sandbox. Never spawn
// an instance or load a model just to populate the menu.
xr.reduxCatalog <- [];
xr.reduxGroups <- [];
xr.catalogMap <- 0;
xr.catalogRetry <- 0;
xr.catalogGroup <- function(key,path)
{
    if (key.len()==0 || key.len()>96 || key.find("spawner")!=null ||
        key.find("controller")!=null || key.find("script_")==0 ||
        key.find("trigger")!=null || key.find("animpath")!=null ||
        key.find("_shake")!=null || key.find("fx_")==0) return null;
    local p=path.tolower();
    local has=function(k) : (p) {return p.find("\\"+k+"\\")!=null || p.find("/"+k+"/")!=null;};
    if (has("models") || key.find("m_")==0) return "Models";
    if (has("placeables") || has("placeable")) return has("dlc1") ? "DLC props" : "Props";
    if (has("creature") || has("boss") || key.find("mid1_cyborg")==0 ||
        key.find("mid1_bird")==0 || key.find("mid1_trooper")==0 || key.find("mid1_gorilla")==0 ||
        key=="a8_grenadier_2" || key=="mid1_bomb" || key=="zombiex" || key=="boss_fatboy") {
        if (key.find("dead_")==0 || key.find("remains")!=null || key.find("guts")==0 ||
            key.find("boss_armor")==0 || key.find("boss_debris")==0 ||
            key.find("boss_grenade")==0 || key.find("boss_crystal")==0 ||
            key.find("boss_mortar")==0 || key.find("boss_shockwave")==0) return "Other";
        if (key=="player_npc" || key=="boss_cutscene_marker") return null;
        return "Enemies";
    }
    if (key=="barrel" || key=="pressurebarrel" || key.find("subway_car_mid")==0 ||
        key.find("pillar_01")==0 || key=="factory_signal_lamp" || key=="lift_industrial_01_auto" ||
        key=="door_levus" || key=="valve_01_a_fire" || key=="valve_01_a_fire_noend") return "Props";
    if (has("light")) return "Lights";
    if (has("item") || has("items") || has("collectable") || has("collectables") ||
        key=="survival_item_hp" || key=="survival_item_energy") return "Pickups";
    if (has("weapons")) return "Items";
    return null;
};

xr.catalogRefresh <- function(world,now)
{
    if (!redux.map) {catalogMap=0;catalogRetry=0;return;}
    if (catalogMap==redux.map || (now<catalogRetry && catalogRetry-now<2)) return;
    catalogRetry=now+1;
    // Make campaign/DLC variants visible only for this sandbox. Retail
    // UnLoadLevelScripts clears this dictionary and its cached dependencies.
    local tm=::q_Templates;
    if (tm.qm_LazyScriptsLoading) {
        foreach(map in ["level2","level11","low3","low3b","low4","mid1","mid3",
                        "dlc0_pad_surv","dlc0_hall_surv","dlc1_boss_arena","dlc1_boss_arena_surv",
                        "dlc1_crusher","dlc1_factory","dlc1_factory_inside","dlc1_factory_inside_surv",
                        "dlc1_junkyard"]) {
            local files=::QFileList();
            files.FindFiles(::LEVELS_PATH+map+"/"+::LEVEL_TEMPLATES_PATH,"*.nut");
            for (local i=0;i<files.GetSize();++i) {
                local path=files.Get(i),key=tm.GetFileName(path).tolower();
                if (key in tm.qm_mapFiles || key in tm.qm_mapLevelFiles) continue;
                if (key.len()>0 && key.len()<=96) tm.qm_mapLevelFiles[key] <- path;
            }
        }
    }
    local index={}, keys=[],assets={},savedError=redux.error;
    foreach (files in [::q_Templates.qm_mapFiles,::q_Templates.qm_mapLevelFiles])
        foreach (key,path in files) {
            if (key in index || typeof path!="string" || keys.len()>=8100) continue;
            local group=catalogGroup(key,path);
            if (!group) continue;
            local t;
            try {
                t=reduxTemplate(key);
                if (!t) continue;
                if (t.Type==EObjectType.TYPE_AGENT) group="Enemies";
                else if (group=="Enemies") group="Other";
            } catch (ignored) { continue; }
            // Keep the slot even when a resource is absent. Removing a
            // row would silently retarget all following action numbers.
            try {
                if (reduxSpawnError(t,key,assets))
                    group=reduxHasPreviewMesh(t,assets) ? "Models" : "Unavailable";
                else if (key in reduxCut) group="Cut";
            } catch (ignored) { group="Unavailable"; }
            index[key] <- group;
            keys.push(key);
        }
    redux.error=savedError;
    keys.sort();
    local rows=[],groups=[];
    foreach(key in keys) {
        groups.push(index[key]);
        rows.push(index[key]+"\t"+key+"\n");
    }
    local file=::QFileWriter("dimobox_catalog.txt");
    if (file.IsInvalid()) return;
    // Keep the index and the script array in precisely the same order.
    local text=redux.map+" "+keys.len()+"\n";
    foreach(line in rows) text+=line;
    file.Save(text+"end\n");
    reduxCatalog=keys;
    reduxGroups=groups;
    catalogMap=redux.map;
};

// Use the native area loader and Havok cook. Keep only the player start,
// light volume and survival controller from the isolated Pad session.
xr.reduxGeometry <- function(t)
{
    local m=redux.pending;
    if ((m!=15 && m!=16) || ::q_World.qm_AreaName.tolower()!="dlc0_pad_surv") return;
    local map=m==15 ? "gm_construct" : "gm_flatgrass";
    local keep=[];
    foreach (o in t.Objects) {
        if (!("ObjectName" in o)) continue;
        if (o.ObjectName=="_sp" || o.ObjectName=="survival_controller") keep.push(o);
        if (o.ObjectName=="area_start") {
            local light=clone o;
            light.AmbientColor <- ::Vector(0.47,0.50,0.55);
            light.ImgContrast <- 0.94;
            light.ImgSaturation <- 1.0;
            light.GlowGaussStrength <- 0.4;
            light.AmbientCubeDiffuseColor <- ::Vector(0.15,0.15,0.15);
            light.SunColor <- ::Vector(1,0.95,0.85);
            light.SunIntensity <- 1.1;
            light.SunPitch <- 124.0;
            light.SunShaftEnabled <- false;
            light.NoiseEnabled <- false;
            light.VignetteEnabled <- false;
            light.MoodColorEnabled <- false;
            light.FogColor <- ::Vector(0.6,0.74,0.86);
            light.FogDensity <- 0.0015;
            light.FogMaxVal <- 0.85;
            light.FogStart <- 35.0;
            keep.push(light);
        }
    }
    if (keep.len()!=3) {redux.pending=1;redux.result=2;return;}
    t.Objects <- keep;
    t.Mesh <- "data/levels/"+map+"/"+map;
    t.TexInRange <- 512.0;
    if (::QFileSystem.Exist(t.Mesh+".navmesh")) t.Navmesh <- t.Mesh;
};
if ("LoadMapInternalCont2" in ::getroottable() && !("dimoboxGeometry" in ::getroottable())) {
    local original=::LoadMapInternalCont2;
    ::LoadMapInternalCont2=function() : (original) {
        try {
            if ("dimoboxXR" in ::getroottable() && ::q_flattenLevel)
                ::dimoboxXR.reduxGeometry(::q_flattenLevel);
        } catch(e) { ::print("Dimobox geometry: "+e+"\n"); }
        return original();
    };
    ::dimoboxGeometry <- true;
}
