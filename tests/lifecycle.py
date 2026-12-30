"""Exercise launcher activation, campaign state, travel, door and death handling."""

from gameplay import LuaRuntime, MOCKS, ROOT


STUBS = r"""
command=''
local function str(s) return {ToString=function() return s end} end
local sys = {
    GetCommandLine=function() return str(command) end,
    MakeRotator=function(_,r,p,y) return {Pitch=p,Yaw=y,Roll=r} end
}
function StaticFindObject() return sys end
function FindAllOf() return {} end
function FindFirstOf() return nil end
function FName(s) return s end
"""

TEST = r"""
do
    assert(not canTravel())
    phase='travel'
    frontend({})
    assert(phase=='idle','unpatched game started Horde')
    command='Boltgun2 -BoltgunHordeBackup'
    assert(not canTravel())
    command='Boltgun2 -BoltgunHorde -windowed'
    assert(canTravel(),'normal Steam menu was disabled')
    local gi={CampaignState={CampaignId={A=1,B=2,C=3,D=4}},IsValid=function() return true end,
              GetAddress=function() return 63 end}
    H.GetGameInstance=function() return gi end
    local actions={}
    LoadAsset=function(path)
        actions[path]={Triggers={{ActuationThreshold=.5,IsValid=function() return true end}},IsValid=function() return true end}
        return actions[path]
    end
    suspendCampaign(gi)
    local id=gi.CampaignState.CampaignId
    assert(id.A==0 and id.B==0 and id.C==0 and id.D==0)
    assert(#suspended.inputs==4)
    for _,act in pairs(actions) do assert(act.Triggers[1].ActuationThreshold==2) end
    local pause={IsValid=gi.IsValid,IsActivated=gi.IsValid}
    local function widget(i,parent)
        return {IsValid=gi.IsValid,GetAddress=function() return i end,v=4,e=true,
            GetParent=function() return parent end,
            GetVisibility=function(x) return x.v end,SetVisibility=function(x,v) x.v=v end,
            GetIsEnabled=function(x) return x.e end,SetIsEnabled=function(x,v) x.e=v end}
    end
    local slot=widget(10)
    slot.VerticalAlignment=3
    slot.Padding={Left=30,Right=0,Top=0,Bottom=150}
    function slot:SetPadding(p) for k,v in pairs(p) do self.Padding[k]=v end end
    function slot:SetVerticalAlignment(a) self.VerticalAlignment=a end
    local box=widget(11)
    box.Slot=slot
    for i,k in ipairs(pauseButtons) do pause[k]=widget(i,box) end
    pause.Button_LoadGame.e=false
    local kept={'Button_ResumeGame','Button_OptionsMenu','Button_Help','Button_QuitGame'}
    for i,k in ipairs(kept) do pause[k]=widget(20+i,box) end
    local stats={'T_StatSecrets','T_StatSeals','T_StatSecrets_1','T_StatSeals_1'}
    for i,k in ipairs(stats) do pause[k]=widget(30+i,widget(40+i)) end
    pause.T_StatSeals_1:GetParent().v=2
    pause.T_StatKills=widget(50,widget(51))
    pause.T_StatTime=widget(52,widget(53))
    local construct
    RegisterHook=function(name,fn)
        assert(name:match('WB_Pause_C:Construct$') and not construct)
        construct=fn
    end
    preparePause()
    preparePause()
    local ctx={get=function() return pause end}
    construct(ctx)
    assert(slot.Padding.Top==246 and pause.T_StatSecrets:GetParent().v==1)
    FindAllOf=function(name) return name=="WB_Pause_C" and {pause} or {} end
    for i=1,3 do
        guardPause()
        assert(slot.VerticalAlignment==1 and slot.Padding.Top==246 and slot.Padding.Left==30)
        for _,k in ipairs(pauseButtons) do assert(pause[k].v==1 and not pause[k].e) end
        for _,k in ipairs(kept) do assert(pause[k].v==4 and pause[k].e) end
        for _,k in ipairs(stats) do assert(pause[k]:GetParent().v==1 and pause[k].v==4) end
        assert(pause.T_StatKills:GetParent().v==4 and pause.T_StatTime:GetParent().v==4)
        -- A cached menu can reset some properties on reactivation.
        if i==2 then
            slot.VerticalAlignment=3
            slot.Padding.Top=0
            pause.T_StatSecrets:GetParent().v=4
        end
    end
    resumeCampaign()
    construct(ctx)
    guardPause()
    assert(id.A==1 and id.B==2 and id.C==3 and id.D==4)
    for _,act in pairs(actions) do assert(act.Triggers[1].ActuationThreshold==.5) end
    assert(slot.VerticalAlignment==3 and slot.Padding.Top==0 and slot.Padding.Bottom==150)
    for _,k in ipairs(pauseButtons) do assert(pause[k].v==4 and pause[k].e==(k~='Button_LoadGame')) end
    for _,k in ipairs(stats) do assert(pause[k]:GetParent().v==(k=='T_StatSeals_1' and 2 or 4)) end
end

do
    local panel={collision=3}
    function panel:SetCollisionEnabled(mode) self.collision=mode end
    function panel:K2_SetWorldLocationAndRotation(pt) self.pt=pt end
    function panel:K2_GetComponentLocation() return self.pt end
    local s={clock=10,moving={}}
    local door={component=panel,start={11200,-7840,885,0,0,0},finish={11439,-7840,885,0,0,0}}
    doors[105]=door
    openDoors(s,'Red')
    for _,distance in ipairs({0,99,100,239}) do
        s.clock=10+4*distance/239
        animateDoors(s)
        assert(math.abs(panel.pt.X-11200-distance)<.01,'wrong panel displacement')
        assert((panel.collision==0)==(distance>=100),'wrong gate collision state')
        assert((not not door.passable)==(distance>=100),'gate navigation disagrees with clearance')
    end
    assert(not s.moving[105],'completed door still animating')
end

local realtime,returns=100,0
local gs={}
function gs:IsGamePaused() return true end
function gs:GetRealTimeSeconds() return realtime end
function gs:GetTimeSeconds() return 5 end
H.GetGameplayStatics=function() return gs end
local world={id=31,name='SA_MainMenu_Scene'}
function world:IsValid() return true end
function world:GetFullName() return self.name end
function world:GetAddress() return self.id end
H.GetWorld=function() return world end
local gi=H.GetGameInstance()
local requested=false
function gi:SetSelectedCharacter(tag) assert(tag.TagName=='Boltgun.Player.Character.Malum') end
function gi:TransitionToLevel() error('used campaign autosave path') end
function gs:OpenLevel(w,name,absolute,options)
    assert(w==world and name:find('/HiveCity_C/') and absolute and options=='')
    assert(gi.CampaignState.CampaignId.A==0)
    requested=true
end
H.GetPlayerController=function() return {GetHUD=function() return {CloseAllMenus=function() end} end} end
FindFirstOf=function(name)
    if name=='BGDifficultySubsystem' then return {SetCurrentDifficultyLevel=function(_,n) assert(n==2) end} end
end
prepareCard=function() end
phase,selected,level='travel','Boltgun.Player.Character.Malum',2
tick()
assert(requested and suspended and phase=='loading')
tick()
assert(phase=='loading','travel cancelled in original menu')
world.id=32
tick()
assert(phase=='idle' and not session,'failed travel stuck in loading state')
assert(not suspended and gi.CampaignState.CampaignId.A==1)
function gs:OpenLevel(_,name)
    assert(name:find('SA_MainMenu_Scene'))
    returns=returns+1
end

local dead={IsValid=function() return true end,GetAddress=function() return 42 end,
            IsDead=function() return true end,K2_GetActorLocation=function() return {Z=Z} end}
H.GetPlayer=function() return dead end
setmetatable(labels,{__index=function(_,key) return key end})
world.name,world.id='/HiveCity_C/',33
phase,lastTime='playing',5
session={index=1,wave=1,player=42,world=world.id,clock=5,active={},moving={}}
tick()
realtime=103.9
tick()
assert(returns==0 and phase=='playing','death grace period ended early')
realtime=104.1
tick()
assert(returns==1 and phase=='returning' and not session,'paused death did not return to menu')
"""


if __name__ == "__main__":
    path = ROOT / "build/generated/BoltgunHorde/Scripts/main.lua"
    lua = LuaRuntime()
    lua.execute(MOCKS + STUBS)
    lua.execute(path.read_text(encoding="utf-8") + "\n" + TEST, name="@generated/main.lua")
    print("Passed Steam menu activation, campaign suspension, pause layout and restoration, gate clearance, failed travel and paused death.")
