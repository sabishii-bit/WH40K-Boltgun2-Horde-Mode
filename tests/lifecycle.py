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
function FText(s) return s end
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
H.GetPlayerController=function()
    return {IsValid=function() return false end,GetHUD=function() return {CloseAllMenus=function() end} end}
end
FindFirstOf=function(name)
    if name=='BGDifficultySubsystem' then return {SetCurrentDifficultyLevel=function(_,n) assert(n==2) end} end
end
prepareCard=function() end
local hooks={}
RegisterHook=function(name,fn)
    assert(not hooks[name],"duplicate hook "..name)
    hooks[name]=fn
end
phase,selected,level='travel','Boltgun.Player.Character.Malum',2
tick()
assert(requested and suspended and phase=='loading')
tick()
assert(phase=='loading','travel cancelled in original menu')
world.id=32
tick()
assert(phase=='idle' and not session,'failed travel stuck in loading state')
assert(not suspended and gi.CampaignState.CampaignId.A==1)
function gs:OpenLevel()
    error('unexpected direct level travel')
end
local library=commonLibrary()
function library:OpenMenuLevel(w,transition)
    assert(w==world and transition==1,'used first-launch menu transition')
    returns=returns+1
end

local function button(i)
    return {IsValid=gi.IsValid,GetAddress=function() return i end,v=4,e=true,
        GetVisibility=function(b) return b.v end,SetVisibility=function(b,v) b.v=v end,
        GetIsEnabled=function(b) return b.e end,SetIsEnabled=function(b,v) b.e=v end}
end
local gameOver=button(65)
gameOver.Button_LoadLastSave=button(66)
gameOver.Button_RestartLevel=button(67)
gameOver.Button_QuitMenu=button(68)
gameOver.IsActivated=function() return true end
local focus=0
gameOver.Button_RestartLevel.SetUserFocus=function() focus=focus+1 end
gameOver.Button_QuitMenu.SetUserFocus=function() focus=focus+1 end
local builtPanels=0
local buttons=button(69)
results.create=function(widget,s,real)
    builtPanels=builtPanels+1
    local rows={}
    for i=1,4 do rows[i]={SetText=function(self,str) self.value=str end} end
    local root=button(70)
    function root:RemoveFromParent() self.removed=true end
    return {widget=widget,buttons=buttons,visibility=buttons.v,root=root,rows=rows,
            stage=1,start=real+2.5,values=s.final}
end
local context={get=function() return gameOver end}
local construct=assert(hooks[deathUI..':Construct'])
local restart=assert(hooks[deathUI..':'..restartEvent])
construct(context)
restart(context)
assert(focus==0 and phase=='idle' and gameOver.Button_LoadLastSave.e,'intercepted campaign death')
local dead={IsValid=function() return true end,GetAddress=function() return 42 end,
            IsDead=function() return true end,K2_GetActorLocation=function() return {Z=Z} end}
setmetatable(labels,{__index=function(_,key) return key end})
do
    local s={clock=14,level=0,index=1,kills=0}
    assert(results.snapshot(s)[2]==0,'time before collecting the Boltgun counted')
    s.started=2.25
    s.active={{bot=dead},{bot=dead,possessed=true},{spawner={}},{bot={IsValid=gi.IsValid,IsDead=function() return false end}}}
    for i,key in ipairs({'Difficulty1','Difficulty2','Difficulty3','DIFFICULTY_NAME_EXTREME'}) do
        s.level=i-1
        local values=results.snapshot(s)
        assert(values[1]==1 and values[2]==11.75 and values[3]==1 and values[4]==key)
    end
    assert(results.value(1,11,.5)=='5')
    assert(results.value(2,59.999,1)=='00:59.99' and results.value(2,60,1)=='01:00.00')
    assert(results.value(2,3600.98,1)=='60:00.98' and results.value(2,6000,1)=='100:00.00')
    assert(results.value(3,1000000,1)=='1,000,000' and results.value(3,999,1)=='999')
    assert(results.value(4,'Hard',.999)=='' and results.value(4,'Hard',1)=='HARD')
end
suspendCampaign(gi)
local original=suspended
world.name,world.id='/HiveCity_C/',33
phase,lastTime='playing',5
local stopped=0
session={index=4,wave=1,player=42,world=world.id,clock=5,started=.75,kills=1234,level=2,active={},moving={},
         effects={close=function() stopped=stopped+1 end}}
H.GetPlayer=function() return nil end
tick()
assert(phase=='playing' and stopped==0,'lost possession triggered Game Over')
realtime=101
H.GetPlayer=function() return dead end
FindAllOf=function(name) return name=="WB_Death_C" and {gameOver} or {} end
construct(context)
tick()
H.GetPlayer=function() return nil end
local panel=assert(session.panel)
local rows=panel.rows
assert(buttons.v==2 and not panel.done and not rows[1].value)
local function reveal(t)
    realtime=101+t
    tick()
end
reveal(2.75)
assert(rows[1].value=='2' and not rows[2].value)
reveal(3)
assert(rows[1].value=='4')
reveal(4.25)
assert(rows[2].value=='00:02.12')
reveal(6)
assert(rows[2].value=='00:04.25' and rows[3].value=='617')
reveal(7.5)
assert(rows[3].value=='1,234' and rows[4].value=='')
reveal(8)
assert(rows[4].value=='DIFFICULTY3' and buttons.v==2 and focus==0)
reveal(9)
assert(panel.done and buttons.v==4 and focus==1)
for _,time in ipairs({120,400,3701}) do
    -- Cached widgets can run their own visibility bindings after activation.
    gameOver.Button_LoadLastSave.v,gameOver.Button_LoadLastSave.e=4,true
    realtime=time
    tick()
    assert(returns==0 and phase=='defeated' and session.index==4,'Game Over exited without input')
    assert(session.clock==5 and stopped==1 and focus==1,'advanced combat, repeated cleanup or stole focus')
    assert(gameOver.Button_LoadLastSave.v==1 and not gameOver.Button_LoadLastSave.e)
    assert(builtPanels==1 and panel.rows[2].value=='00:04.25')
end
restart({get=function() return button(80) end})
assert(phase=='defeated','unrelated widget restarted Horde')
restart(context)
restart(context)
assert(phase=='loading' and not session and suspended==original)
assert(panel.root.removed and buttons.v==4,'results leaked across restart')
assert(selected=='Boltgun.Player.Character.Malum' and level==2)
local built=0
local fresh={IsValid=gi.IsValid,IsDead=function() return false end,GetAddress=function() return 43 end}
begin=function(w,p)
    assert(w.id==34 and p==fresh and gi.CampaignState.CampaignId.A==0)
    built=built+1
    phase='playing'
    session={player=43,world=w.id,index=1,clock=0,moving={}}
end
H.GetPlayer=function() return fresh end
tick()
assert(built==0 and returns==0,'restart reused the previous world')
world.id,realtime=34,0
tick()
assert(built==1 and phase=='playing' and session.index==1 and suspended==original)
-- Active runs should only scan for a controller on first use or replacement.
do
    local getWorld,getPlayer,getController,isPaused=H.GetWorld,H.GetPlayer,H.GetPlayerController,gs.IsGamePaused
    local scans,checks=0,0
    local function makeController()
        return {Pawn=fresh,live=true,IsValid=function(c) return c.live end,
            GetWorld=function(c) assert(c.live,'used stale controller') return world end}
    end
    local pc=makeController()
    session.active,session.wave={},0
    fresh.K2_GetActorLocation=function() return {Z=Z} end
    H.GetPlayerController=function() scans=scans+1 return pc end
    H.GetPlayer=function() error('scanned for pawn during gameplay') end
    H.GetWorld=function() error('scanned for world during gameplay') end
    gs.IsGamePaused=function() checks=checks+1 return true end
    tick()
    tick()
    assert(scans==1 and checks==2 and session.controller==pc)
    pc.live=false
    pc=makeController()
    phase='complete'
    tick()
    tick()
    assert(scans==2 and checks==4 and session.controller==pc,'controller did not recover')
    H.GetWorld,H.GetPlayer,H.GetPlayerController,gs.IsGamePaused=getWorld,getPlayer,getController,isPaused
end
phase='complete'
local sample='pressed'
local oldLoad=package.loadlib
package.loadlib=function(path,fn)
    assert(path==bridge and fn=='results_input')
    return function(press,hold,release)
        assert(press=='pressed' and hold=='held' and release=='released')
        return sample
    end
end
fresh.IsDead=function() return true end
tick()
assert(not session.controller,'controller retained on Game Over')
assert(session.panel and session.final[1]==1 and session.final[2]==0 and session.final[3]==0)
-- Ignore the fire button held through death. Returning to the window with
-- another key held must also leave the first stat untouched.
local ui=session.panel
assert(ui.stage==1)
sample='held' tick()
sample=nil tick()
sample='pressed' tick()
sample='released' tick()
assert(ui.stage==1 and buttons.v==2 and focus==1)
-- All five presses occur before the initial timer would expire. CommonUI
-- receives no focus until the last button goes up.
for i=1,5 do
    assert(ui.stage==i and not ui.done)
    sample='pressed'
    tick()
    sample='held'
    tick()
    assert(ui.stage==math.min(i+1,5) and not ui.done and buttons.v==2 and focus==1)
    if i<5 then
        assert(ui.rows[i].value==results.value(i,ui.values[i],1))
        if i<4 then assert(not ui.rows[i+1].value) end
    end
    sample='released'
    tick()
end
package.loadlib=oldLoad
assert(session.panel.done and session.panel.rows[2].value=='00:00.00')
assert(phase=='defeated' and returns==0 and focus==2,'exit encounter death failed')
-- Native travel may replace the world before we receive the click callback.
world.id=35
fresh.IsDead=function() return false end
begin=function(w,p)
    assert(p==fresh and w.id==35)
    built=built+1
    phase='playing'
    session={player=43,world=w.id,index=1,clock=0,moving={}}
end
tick()
assert(built==2 and phase=='playing' and returns==0 and suspended==original)
H.GetPlayer=function() return nil end
tick()
assert(phase=='defeated' and session.panel and buttons.v==2,'native death screen without a pawn was ignored')
local pending=session.panel
world.name,world.id='SA_MainMenu_Scene',36
tick()
assert(pending.root.removed and buttons.v==4,'early menu travel left campaign controls hidden')
assert(phase=='idle' and not suspended and not session and returns==0,'duplicate native menu travel')
assert(gi.CampaignState.CampaignId.A==1 and gameOver.Button_LoadLastSave.e and gameOver.Button_LoadLastSave.v==4)
back(world)
assert(returns==1 and phase=='returning')
"""


if __name__ == "__main__":
    path = ROOT / "build/generated/BoltgunHorde/Scripts/main.lua"
    lua = LuaRuntime()
    lua.execute(MOCKS + STUBS)
    script = path.read_text(encoding="utf-8")
    lua.execute(script + "\nlocal function check()\n" + TEST + "\nend\ncheck()", name="@generated/main.lua")
    print("Passed Steam menu activation, campaign suspension, pause layout, gates, failed travel, Game Over stats, reveal timing, skipping, restart and return.")
