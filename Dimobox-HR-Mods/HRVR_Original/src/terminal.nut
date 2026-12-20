// The native 3D Animatix surface does its own cursor projection and hit tests.
// Pass only distinct presses to the hovered widget. Never send a weapon click
// or modify points, upgrades, achievements or the confirmation dialog here.
// Use only the contacts already admitted by the native radar upgrades.
xr.radarPacket <- function(world)
{
    local pc=world.GetPC(), u=world.GetUser();
    if (!pc || !u || !("qm_radarItems" in u)) return "";
    local foes=u.IsUpgradeActive("misc_0_1",pc);
    local xp=u.IsUpgradeActive("misc_0_2",pc);
    if (!foes && !xp) return "";
    local pos=pc.GetPosition(), f=pc.GetOrientation().MulByVector(::VectorConstants.EY);
    local dots="", count=0;
    for(local kind=0;kind<2;kind++) {
        if ((kind==0 && !foes) || (kind==1 && !xp)) continue;
        foreach(id,item in u.qm_radarItems) {
            if (count>=16 || (kind==0 && count>=10)) break;
            if (item.Type!=kind) continue;
            local obj=world.GetById(id);
            if (!obj) continue;
            local p=obj.GetPosition();
            local dx=p.X-pos.X,dy=p.Y-pos.Y;
            local scale=::sqrt(dx*dx+dy*dy);
            if (scale<45.0) scale=45.0;
            local x=(100*(dx*f.Y-dy*f.X)/scale).tointeger();
            local y=(100*(dx*f.X+dy*f.Y)/scale).tointeger();
            dots+=" "+(kind*40401+(x+100)*201+y+100);
            count++;
        }
    }
    return " R "+count+dots;
};
xr.terminalWarned <- false;
xr.terminalState <- 0; // 1 screen, 2 confirmation, 3 cursor outside panel
xr.panelId <- -1;
xr.panelScan <- -1.0;
xr.panelArmed <- false;
xr.hudUpgrade <- 0;
xr.hudUpgradeStatus <- 0; // 0 unavailable, 1 locked, 2 available, 3 purchased
xr.hudUpgradePending <- false;
xr.resetTerminal <- function()
{
    terminalState = 0;
    panelId = -1;
    panelScan = -1.0;
    panelArmed = false;
    hudUpgrade=0;
    hudUpgradeStatus=0;
    hudUpgradePending=false;
};

xr.validPanel <- function(a)
{
    return a && ("qm_AnimatixId" in a) && a.qm_Activated &&
        a.GetTemplateName() == "animatix_upgrade3d_main" &&
        a.GetPrivateVal("inside") && a.GetPrivateVal("state") == "activated";
};

xr.terminalPanel <- function(world,now)
{
    if (panelId != -1) {
        local a = world.GetById(panelId);
        if (validPanel(a)) return a;
        panelId = -1;
        panelArmed = false;
    }
    if (now >= panelScan && now - panelScan < 0.25) return null;
    panelScan = now;
    foreach (a in world.qm_Objects)
        if (validPanel(a)) {
            panelId = a.GetId();
            return a;
        }
    return null;
};

xr.terminalClick <- function(a,button)
{
    if (!a || !button || a.GetCursorPosition().Z == 0.0) return false;
    local choice = a.GetPrivateVal("choice");
    local root = a;
    local ids = [];
    if (choice != null) {
        if (button == 2 || button == 3) {
            // The native handler maps 182/183 to confirm/cancel on this prompt.
            a.FireEvent("OnAnimatixEvent",{Type="key_down",Param=button==2?182:183,
                Sender=choice.Data.Sender, SenderObject=choice.Data.SenderObject});
            return true;
        }
        ids = ["choice_no","choice_yes"];
    } else {
        if (button == 3) return false;
        local current = a.GetPrivateVal("current");
        if (current != null && a.GetPrivateVal("playing")==null) {
            local item = a.FindItemVisible(current);
            if (item && !::CAnimatixObject.IsNull(item)) {
                root = item;
                ids = ["hover_0","hover_1","hover_2"];
            }
        }
    }
    for (local pass=0; pass<2; ++pass) {
        foreach (name in ids) {
            local target = root.FindItemVisible(name);
            if (!target || ::CAnimatixObject.IsNull(target) || !target.IsHovered()) continue;
            if (pass==0 && choice==null && target.GetParentName(2)!=a.GetPrivateVal("current")) continue;
            local event = {Type="mouse_down",Sender=name,SenderObject=target,Param=0};
            a.FireEvent("OnAnimatixEvent",event);
            return true;
        }
        if (choice != null) break;
        root = a;
        ids = a.GetPrivateVal("menu_items");
    }
    return false;
};

xr.updateUpgradeHud <- function(world,data)
{
    local index=data.upgrade-1;
    local group=["kin","el","misc"][index/15];
    local id=group+"_"+((index%15)/3)+"_"+(index%3);
    if (hudUpgrade!=data.upgrade) {
        hudUpgrade=data.upgrade;
        hudUpgradePending=false;
        panelArmed=false;
    }
    local actor=world.GetPC(), user=world.GetUser(), upgrades=actor.qm_Template.Upgrades;
    hudUpgradeStatus=!(id in upgrades) ? 0 : upgrades[id].Active ? 3 : user.CanBuyUpgrade(id) ? 2 : 1;
    if (hudUpgradeStatus!=2) hudUpgradePending=false;
    terminalState=hudUpgradePending ? 2 : 1;
    if (!data.hands[1].valid) {panelArmed=false;return;}
    if (!data.terminalButton) {panelArmed=true;return;}
    if (!panelArmed) return;
    panelArmed=false;
    if (data.terminalButton==3) {
        hudUpgradePending=false;
    } else if (hudUpgradeStatus==2) {
        if (hudUpgradePending) {
            if (user.BuyUpgrade(id)) {hudUpgradeStatus=3;contactR++;}
            hudUpgradePending=false;
        } else {
            hudUpgradePending=true;
        }
    }
    terminalState=hudUpgradePending ? 2 : 1;
};

xr.updateTerminal <- function(world,active,data,now)
{
    if (!active) {
        if (terminalState) resetTerminal();
        return;
    }
    terminalState = 3;
    local a = terminalPanel(world,now);
    if (a && data && "upgrade" in data && a.GetPrivateVal("choice")==null) {
        updateUpgradeHud(world,data);
        return;
    }
    if (hudUpgrade) {
        hudUpgrade=hudUpgradeStatus=0;
        hudUpgradePending=false;
        panelArmed=false;
    }
    if (!a || a.GetCursorPosition().Z == 0.0) { panelArmed = false; return; }
    terminalState = a.GetPrivateVal("choice") != null ? 2 : 1;
    if (!data || !("terminalButton" in data) || !data.hands[1].valid) {
        panelArmed = false;
        return;
    }
    if (!data.terminalButton) { panelArmed = true; return; }
    if (!panelArmed) return;
    panelArmed = false;
    if (terminalClick(a,data.terminalButton)) contactR++;
};
