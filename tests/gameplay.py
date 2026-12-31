"""Exercise the generated mod in Lua 5.4 without launching either game.

Generate build/generated/BoltgunHorde first. For the optional test dependency,
run python -m pip install --target build/lua lupa.
"""

from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "build" / "lua"))
from lupa.lua54 import LuaRuntime


MOCKS = r"""
package.preload.UEHelpers = function() return {} end
function StaticFindObject() return nil end
function LoopInGameThreadWithDelay(_, callback)
    assert(type(callback) == 'function')
end
function print() end
math.randomseed(427, 574)
"""

# Appending the test to the same chunk gives it access to the runtime's local
# functions without adding test hooks to the mod distributed to players.
TEST = r"""
assert(type(advance) == 'function' and type(retry) == 'function',
       'missing runtime functions, regenerate main.lua from the current build')
-- Labels are streamed privately from the local game, never generated into the mod.
setmetatable(labels,{__index=function(_,key) return key end})
local counts = {3,3,4,3,4,5,4,5,5,3,4,5}
assert(#campaign.rounds == #counts, 'expected 12 rounds')
assert(campaign.countdown == 5, 'unexpected countdown')
assert(campaign.rounds[12].waves[6].enemies[1].tag==sorcerer)
assert(campaign.carrier~=sorcerer)
do
    local updateCount=0
    local c={IsValid=function() return true end}
    function c:SetIntensity(v) self.value=v updateCount=updateCount+1 end
    assert(#arena.lights==40 and #arena.accents==619)
    assert(#arena.shafts[1].points==5 and #arena.shafts[2].points==6)
    assert(#arena.fixtures==674 and #arena.chains==6)
    local gate=arena.barrier
    assert(gate[1]==16755 and math.abs(gate[2]+2216.12)<.01 and gate[3]==2368)
    assert(math.abs(gate[5]*2560-688)<.01 and math.abs(gate[6]*2560-896)<.01)
    local gateLight=0
    for _,d in ipairs(arena.lights) do
        if d.barrier then
            gateLight=gateLight+1
            assert(math.abs(d.intensity-66193.828125)<.01)
        end
    end
    assert(gateLight==1)
    local sources,lit,holders={},{},{}
    for _,group in ipairs({arena.fixtures,arena.props}) do
        for _,b in ipairs(group) do
            assert(b.owner>0 and not sources[b.owner])
            sources[b.owner]=b
        end
    end
    for _,light in ipairs(arena.accents) do
        local b=assert(sources[light.owner],"orphaned accent")
        assert(not lit[light.owner],"duplicate accent")
        lit[light.owner]=true
        holders[b[5]]=(holders[b[5]] or 0)+1
    end
    assert(holders.BP_Candle==568 and holders.BP_SkullPileCandles_A==12 and holders.BP_SkullPileCandles_B==8)
    assert(holders.Hanging==9 and holders.BP_Brazier_A==15 and holders.BP_BrazierBarrel_A==2)
    local sockets={}
    for _,b in ipairs(arena.fixtures) do
        if b[5]=="Hanging" then
            assert(math.abs(b.size-64/45)<.001)
            if lit[b.owner] then
                assert(math.abs(b.center-71.652)<.01 and math.abs(b.fire-25.05)<.02)
            else
                assert(math.abs(b.center-58.889)<.01 and math.abs(b.fire-13.398)<.01)
                local site=('%d,%d,%d'):format(math.floor(b[1]),math.floor(b[2]),math.floor(b[3]))
                assert(not sockets[site],"overlapping chandelier braziers")
                sockets[site]=true
            end
        end
    end
    local d=arena.accents[1]
    local player={X=d.x,Y=d.y,Z=Z+d.z}
    local s={clock=0,lamps={{data=d,c=c,offset=0}}}
    flicker(s,player)
    assert(c.value==d.intensity*d.pattern[1])
    flicker(s,player)
    assert(updateCount==1,'flicker advanced during pause')
    s.clock=d.rate*1.01
    flicker(s,{X=d.x+d.draw+1,Y=d.y,Z=Z+d.z})
    assert(updateCount==1,'updated a distant light')
    s.clock=s.clock+.10
    flicker(s,player)
    assert(c.value==d.intensity*d.pattern[2],'nearby flame out of phase')
    function c:SetVisibility(v) self.visible=v end
    s.lamps[1].prop={IsValid=function() return false end}
    s.clock=s.clock+1
    flicker(s,player)
    assert(c.visible==false and not s.lamps[1].offset,'light survived destruction of its prop')
end
do
    local clip={length=.5,{1,2,3,4,5,6,7,8,untilTime=.25},{9,untilTime=.5}}
    for i=0,7 do assert(frameAt(clip,.1,-45*i)==i+1) end
    assert(frameAt(clip,.25,0)==9 and frameAt(clip,.5,0)==1)
    assert(frameAt(clip,2,0,true)==9)
    local function remains(n,count,boss)
        return blocking({group={left=n,total=count,boss=boss}})
    end
    assert(remains(1,9) and not remains(1,10))
    assert(remains(2,19) and not remains(2,20))
    assert(remains(1,10,true) and not blocking({optional=true}))
    local a={bot={MaxHealth=10000,CurrentHealth=5500},damageWindow={},lastHP=10000}
    assert(not escapeDue(a,1,9500))
    assert(escapeDue(a,9,8500))
    assert(not escapeDue(a,9.001,8500))
    a.damagedAt=19
    assert(not escapeDue(a,10,5500))
    assert(not escapeDue(a,19,5500))
    local empty={index=12,level=0,fallen={},clock=20}
    a.teleportAt=15
    a.bot.IsBehaviourLocked=function() return false end
    a.bot.IsFlinched=a.bot.IsBehaviourLocked
    a.bot.AttackComponent={IsAttacking=a.bot.IsBehaviourLocked}
    a.bot.GetActiveStateName_Aware=function() return {ToString=function() return 'Base' end} end
    a.bot.K2_GetActorLocation=function() return {X=0,Y=0,Z=Z} end
    assert(not bossCast(empty,a,{},{}),'easy should disable teleports')
    local state={clock=5,index=3,wave=1,next=5,queue={{tag='pending'}},active={}}
    advance(state,{}, {})
    assert(state.wave==2 and #state.queue>1 and state.queue[1].tag=='pending')
end
do
    local p={CapsuleComponent={GetScaledCapsuleRadius=function() return 40 end,
         GetScaledCapsuleHalfHeight=function() return 100 end}}
    local exit=arena.encounters[10]
    assert(exit.exit and #exit.enemies==18)
    phase='complete'
    for difficulty,count in ipairs({0,11,18,18}) do
        local s={started=1,index=12,level=difficulty-1,triggers={[10]={}},queue={}}
        presence(s,p,pos({16850,-2230,2020}))
        assert(not s.triggers[10].used)
        presence(s,p,pos({17550,-2230,2020}))
        assert(s.triggers[10].used and #s.queue==count)
        presence(s,p,pos({16850,-2230,2020}))
        assert(#s.queue==count)
        for _,job in ipairs(s.queue) do
            assert(job.fixed[3]==1920 and not blocking(job))
        end
    end
    phase='idle'
end

-- Verify that the frame guard applies only to a moving Horde bot in Base.
do
    local hooks={}
    RegisterHook=function(name,pre,post) hooks[name:match(':(.+)$')]={pre,post} end
    bindNavigation()
    local bot={name='Movement',state='Base'}
    local mt={__index=function(x,k)
        if k=='ActiveAnimationSequenceName' then return {ToString=function() return x.name end} end
    end,__newindex=function(x,k,v)
        if k=='ActiveAnimationSequenceName' then x.name=v else rawset(x,k,v) end
    end}
    setmetatable(bot,mt)
    function bot:GetAddress() return 74 end
    function bot:GetActiveStateName_Aware() return {ToString=function() return self.state end} end
    local ctx={get=function() return bot end}
    local guard=hooks.TryPlayIdleAnimation
    phase='playing'
    session={agents={}}
    guard[1](ctx)
    assert(bot.name=='Movement' and hooks.IsMoving[2](ctx)==nil)
    local a={walking=true,onGraph=true}
    session.agents[74]=a
    assert(hooks.IsMoving[2](ctx) and hooks.IsOnNavMesh[2](ctx))
    guard[1](ctx)
    assert(bot.name=='Idle')
    guard[2](ctx)
    assert(bot.name=='Movement' and not a.restoreWalk)
    local yaw
    local v={X=0,Y=400,Z=0}
    function bot:GetVelocity() return v end
    function bot:K2_SetActorRotation(r) yaw=r.Yaw end
    a.bot=bot
    hooks.FaceTargetOrPlayer[2](ctx)
    assert(yaw==90,'sideways motion kept facing the target')
    v.Y=-400
    hooks.FaceTargetOrPlayer[2](ctx)
    assert(yaw==-90,'reverse motion kept facing the target')
    yaw=nil
    for _,state in ipairs({'AttackStages','Taunt'}) do
        bot.state=state
        guard[1](ctx)
        assert(bot.name=='Movement' and not a.restoreWalk)
        hooks.FaceTargetOrPlayer[2](ctx)
        assert(yaw==nil,'override during a combat action')
    end
    a.inspectAt=100
    function bot:IsValid() return true end
    function bot:IsBehaviourLocked() return false end
    function bot:IsFlinched() return false end
    function bot:GetDontMove() return false end
    function bot:AddMovementInput() error('overrode native motion') end
    bot.state='Flee From Target'
    assert(animateEnemy(a,1) and not a.walking)
    bot.state,bot.name='Base','LampreyBiteDiveOut'
    assert(animateEnemy(a,1) and not a.walking)
    bot.name='Movement'
    a.attack={IsValid=bot.IsValid,IsAttacking=function() return true end}
    assert(animateEnemy(a,1),'native ability interrupted')
    a.direction=v
    steer({active={a}})
    assert(not a.direction)
    phase='idle'
    bot.state='Base'
    guard[1](ctx)
    assert(bot.name=='Movement' and hooks.IsMoving[2](ctx)==nil)
    session=nil
end

-- Check horizontal and vertical limits, then turn the camera 180 degrees.
-- A preferred point in view should lose to a safe off-screen alternative.
do
    local view={eye={X=0,Y=0,Z=Z},forward={X=1,Y=0,Z=0},right={X=0,Y=1,Z=0},
                up={X=0,Y=0,Z=1},horizontal=1,vertical=.6}
    local front,back={3000,0,0,0},{-3000,0,0,0}
    assert(inView(view,front,200) and not inView(view,back,200))
    assert(not inView(view,{3000,4000,0},200) and not inView(view,{3000,0,2600},200))
    assert(inView(view,{3000,3175,0},200))
    local function pick(points,preferred)
        return spawnPoint({cursor=0,clock=1},points,view.eye,true,view,preferred)
    end
    local point,visible=pick({front,back},front)
    assert(point==back and not visible)
    point,visible=pick({front})
    assert(point==front and visible)
    view.forward.X=-1
    point,visible=pick({front,back},back)
    assert(point==front and not visible)
    assert(inView(nil,front,200),'missing camera must require warning')
end

-- Check the real spawner state transition. Merely reaching the podium
-- cannot grant a key or start a round with no weapon.
do
    local sp = {bPickupSpawnerEnabled=true, IsValid=function() return true end}
    sp.GetSpawnedPickup=function() return nil end
    assert(not collected(sp,pos(arena.podium),false))
    assert(collected(sp,pos(arena.podium),true))
    sp.bPickupSpawnerEnabled=false
    assert(collected(sp,pos(arena.podium),false))
end

-- The center-first search must keep the original tie order across cell
-- boundaries, including negative coordinates and duplicate nodes.
do
    local originalNodes,originalGrid=arena.nodes,grid
    arena.nodes={{-704,0,0},{-576,0,0},{-576,0,0},{-640,-10,100}}
    grid={[cell(-704,0)]={1},[cell(-576,0)]={2,3},[cell(-640,-10)]={4}}
    local coords={X=-640,Y=0,Z=Z+135}
    local reads=0
    local p=setmetatable({},{__index=function(_,axis)
        reads=reads+1
        return coords[axis]
    end})
    assert(nearest(p)==1 and reads==3,'cross-cell tie changed or vector read repeatedly')
    assert(nearest(coords,{[2]=0,[3]=1})==2,'same-cell tie changed')
    assert(nearest(coords,{[1]=1,[4]=2})==1,'ignored reachable neighboring cell')
    assert(nearest(coords,{})==nil,'selected an unreachable node')
    coords.Z=Z+300
    assert(nearest(coords,nil,200)==4,'wrong floor for spawn search')
    arena.nodes,grid=originalNodes,originalGrid
end

-- A regular portal gets first claim on its pawn. Track a new native summon
-- once, without spending another slot from the parent's wave quota.
do
    local oldFind=FindAllOf
    local function npc(id,z)
        local o={IsValid=function() return true end,
                 CapsuleComponent={GetScaledCapsuleHalfHeight=function() return 80 end}}
        function o:GetAddress() return id end
        function o:GetFName() return {ToString=function() return 'test' end} end
        function o:IsDead() return false end
        function o:K2_GetActorLocation() return pos(arena.nodes[1],z) end
        function o:ForceAwareness() self.aware=true end
        function o:GetComponentByClass() return nil end
        return o
    end
    for _,parent in ipairs({'AspiringChampion','GreatUncleanOne'}) do
        local s={active={},agents={},clock=1}
        local summoned,normal,host=npc(1,80),npc(2,80),npc(3,-Z)
        FindAllOf=function(cls)
            assert(cls==summons[parent].class)
            return {summoned,normal,host}
        end
        watchSummons(s,{job={tag='faction.'..parent}})
        updateSummons(s)
        assert(#s.active==0)
        s.agents[2]={bot=normal}
        for i=2,4 do s.clock=i updateSummons(s) end
        local a=s.active[1]
        assert(#s.active==1 and s.agents[1]==a and a.half==80)
        assert(a.job.tag==summons[parent].tag and a.job.summoned and not blocking(a.job))
        assert(summoned.aware and not normal.aware and not host.aware)
        s.clock=30
        updateSummons(s)
        assert(not s.summons)
    end
    FindAllOf=oldFind
end

-- Miniature loot uses a separate Horde roll. Possession is a replacement,
-- and a native Horde host would already have rolled its own drops.
do
    local originalPickup,character=pickup,selected
    local items={}
    for _,pool in pairs(arena.deathLoot) do
        for _,name in ipairs(pool) do
            local malum,nyra={},{}
            selected='Boltgun.Player.Character.Malum'
            configure(malum,name)
            selected='Boltgun.Player.Character.Nyra'
            configure(nyra,name)
            assert(malum.PickupSize==1 and nyra.PickupSize==1)
            if malum.PickupType==6 then
                assert(nyra.PickupType==5 and nyra.WeaponSlot==10-malum.SpecialAmmoType)
            else
                assert(malum.PickupType==3 and malum.RelicType==nyra.RelicType)
            end
            items[name]=true
        end
    end
    local sp={IsValid=function() return true end}
    function sp:GetSpawnedPickup() return self.item end
    function sp:K2_DestroyActor() self.removed=true end
    local count=0
    pickup=function(_,point,name)
        assert(items[name] and point[3]==arena.nodes[1][3]+64)
        count=count+1
        return sp
    end
    local pool=arena.deathLoot.PlagueToad
    local rate=pool.chance
    local s,a={},{job={tag='Nurgle.PlagueToad'}}
    pool.chance=1
    enemyDrop(s,nil,a)
    a.ground=1 a.possessed=true
    enemyDrop(s,nil,a)
    a.possessed=false s.nativeHorde=true
    enemyDrop(s,nil,a)
    s.nativeHorde=false pool.chance=0
    enemyDrop(s,nil,a)
    assert(count==0)
    pool.chance=1
    enemyDrop(s,nil,a)
    assert(count==1 and s.drops[1]==sp)
    sp.item=sp
    retireDrops(s)
    assert(#s.drops==1)
    sp.item=nil
    retireDrops(s)
    assert(#s.drops==0 and sp.removed)
    pool.chance,pickup,selected=rate,originalPickup,character
end

-- The host has no arena manager for the two relocation abilities. Use the
-- source cooldown for our movement and never run both versions of the move.
do
    local function configured(kind,level,attack)
        local cfg={bIsEnabled=true,CooldownTime=100,AttackName={ToString=function() return attack end}}
        local a={kind=kind,attack={AttackDataConfig={ForEach=function(_,fn)
            fn(1,{get=function() return cfg end})
        end}}}
        moves.configure({level=level,clock=5},a)
        return cfg,a.warpAt
    end
    local cfg,at=configured('Terminator',0,'Teleport')
    assert(not cfg.bIsEnabled and not at)
    cfg,at=configured('Terminator',1,'Teleport')
    assert(not cfg.bIsEnabled and at==35)
    assert(configured('Terminator',0,'Reaper Autocannon\u{a0}').CooldownTime==6)
    assert(configured('Terminator',3,'Reaper Autocannon').CooldownTime==4)
    for level=0,3 do
        cfg,at=configured('LordOfChange',level,'Fly To Position')
        assert(not cfg.bIsEnabled and at==((level==0 or level==3) and 35 or 50))
    end
    assert(configured('LordOfChange',3,'Pink Fire of Tzeentch').CooldownTime==10)
    assert(configured('GreatUncleanOne',2,'Puke Bile').CooldownTime==5)
    assert(configured('GreatUncleanOne',3,'Puke Bile').CooldownTime==6)
    assert(not configured('GreatUncleanOne',3,'Doomsday Bell Toll').bIsEnabled)
    assert(configured('GreatUncleanOne',2,'Doomsday Bell Toll').bIsEnabled)
    assert(not configured('ExaltedFlamer',0,'Blue Fire').bIsEnabled)
    assert(configured('ExaltedFlamer',2,'Blue Fire').bIsEnabled)
    assert(configured('ExaltedFlamer',2,'Unrelated').CooldownTime==100)
    assert(configured('Nurgling',3,'Claw Attack Close').CooldownTime==1)
    assert(configured('Nurgling',2,'Slop Attack').CooldownTime==15)
    assert(configured('TacticalMarine',0,'Knife').CooldownTime==2)
    assert(configured('TacticalMarine',3,'Knife').CooldownTime==.5)
    assert(configured('TacticalMarine',0,'Grenade').CooldownTime==35)
    assert(configured('TacticalMarine',3,'Grenade').CooldownTime==10)
    assert(configured('TacticalMarine',2,'Grenade').CooldownTime==100)
    assert(configured('AspiringChampion',3,'Melee').CooldownTime==1.5)
    assert(configured('ChosenChampion',3,'Melee').CooldownTime==2)
end

-- A blocked landing must return control to the visible, collidable pawn.
do
    local movement={MovementMode=1}
    function movement:SetMovementMode(v) self.MovementMode=v end
    function movement:DisableMovement() self.MovementMode=0 end
    function movement:StopMovementImmediately() end
    local start=pos(arena.start,200)
    local bot={IsValid=function() return true end,CharacterMovement=movement,here=start}
    function bot:IsDead() return false end
    function bot:LockEnemyBehaviour() self.locked=true end
    function bot:UnlockEnemyBehaviour() self.locked=false end
    function bot:TryPlayAnimationSequence() end
    function bot:SetActorHiddenInGame(hidden) self.hidden=hidden end
    function bot:SetActorEnableCollision(collide) self.collision=collide end
    function bot:K2_SetActorLocation(p) self.here=p end
    function bot:K2_GetActorLocation() return self.here end
    function bot:K2_TeleportTo() self.blocked=true return false end
    for _,kind in ipairs({'LordOfChange','Terminator'}) do
        local a={kind=kind,bot=bot,half=200,warpCooldown=30}
        local s={active={a},clock=1}
        bot.blocked=false
        local function step(t)
            s.clock=t
            assert(moves.warp(s,a,nil,start,bot.here,2500))
        end
        step(1)
        step(1.3)
        assert(a.transit and a.warpAt==31 and bot.hidden and bot.locked and not bot.collision)
        if kind=='LordOfChange' then
            step(4.3)
            step(5.5)
            assert(not bot.hidden and bot.here.Z~=nil)
            step(6.4)
        else
            step(2.6)
        end
        assert(not a.transit and bot.blocked and not bot.hidden and not bot.locked and bot.collision)
        assert(movement.MovementMode==1 and bot.here.X==start.X and bot.here.Y==start.Y and bot.here.Z==start.Z)
    end
end

-- An animation event may have launched the jump between updates.
do
    local movement={IsFalling=function(m) return m.air end}
    local bot={CharacterMovement=movement,AttackComponent={IsAttacking=function() return false end}}
    function bot:IsFlinched() return false end
    function bot:LaunchHop() assert(not self.launched) self.launched=true end
    function bot:SetIsHopping(hopping) self.hopping=hopping end
    local a={bot=bot}
    for _,native in ipairs({true,false}) do
        bot.launched=false
        a.hop={launch=.2,timeout=2}
        movement.air=native
        assert(moves.finishHop(a,.1) and not bot.launched)
        assert(moves.finishHop(a,.3) and bot.launched~=native)
        movement.air=true
        assert(moves.finishHop(a,1))
        movement.air=false
        assert(not moves.finishHop(a,1.5) and not a.hop and not bot.hopping)
    end
end

-- Only the real death projectiles can produce split children. Pooled
-- projectile addresses can be reused on the next Pink Horror death.
do
    local pink='Boltgun.Faction.Tzeentch.PinkHorror'
    local blue='Boltgun.Faction.Tzeentch.BlueHorror'
    local state={clock=0,queue={},hops={[1]=0}}
    local floor=arena.nodes[1]
    local player=pos(floor,130)
    local function orb(id,owner)
        local o={bIsPooledInstActive=true,vz=-600,at=pos(floor,35),owner=owner}
        function o:IsValid() return true end
        function o:GetAddress() return id end
        function o:GetOwner() return self.owner end
        function o:GetVelocity() return {Z=self.vz} end
        function o:K2_GetActorLocation() return self.at end
        function o:DeactivateProjectile()
            assert(not self.bHidden,'retired the same projectile twice')
            self.bHidden=true
        end
        return o
    end
    local first,second=orb(10),orb(20)
    local a,b,other=orb(1,first),orb(2,first),orb(3,second)
    local oldFind=FindAllOf
    FindAllOf=function(class)
        assert(class=='BP_SpawnBlueHorror_Projectile_C')
        return {a,b,other}
    end
    local function step(t)
        state.clock=t
        updateSplits(state,player)
    end
    watchSplit(state,{address=20,job={tag=blue}})
    assert(not state.splits)
    watchSplit(state,{address=10,job={tag=pink}})
    step(.2)
    assert(#state.queue==0,'spawned before impact')
    a.vz,b.vz,other.vz=600,600,600
    b.at=pos(floor,340)
    step(.4)
    assert(#state.queue==1 and a.bHidden and not other.bHidden,'wrong projectile consumed')
    b.at,b.vz=pos(floor,40),-500
    step(.6)
    b.vz=500
    step(.8)
    step(1)
    assert(#state.queue==2 and b.bHidden and not state.splits)
    for _,job in ipairs(state.queue) do
        assert(job.tag==blue and job.split and not job.group and not blocking(job))
        for axis=1,3 do assert(job.fixed[axis]==floor[axis]) end
    end
    a.owner,a.bHidden,a.vz=second,false,-600
    other.vz=-600
    watchSplit(state,{address=20,job={tag=pink}})
    step(1.2)
    other.SuccessfullySpawnedNPC=true
    a.vz,other.vz=200,200
    step(1.4)
    assert(#state.queue==3 and a.bHidden and not other.bHidden and not state.splits,
           'missed a pooled orb or duplicated a native spawn')
    b.bHidden,b.vz=false,-400
    watchSplit(state,{address=10,job={tag=pink}})
    step(2)
    b.owner,b.vz=second,400
    step(2.2)
    assert(not b.bHidden and #state.queue==3,'consumed a reassigned projectile')
    watchSplit(state,{address=30,job={tag=pink}})
    step(3)
    step(10)
    assert(#state.queue==3 and not state.splits,'invented children without projectiles')
    FindAllOf=oldFind
end

-- Check that routes never enter a shut door. Simulate opening each room
-- and follow every chosen start to the player without jumping floors.
do
    local nav={clock=1,moving={},cursor=1}
    local function visibleComponent()
        return {visible=true,IsValid=function() return true end,
            SetVisibility=function(self,v) self.visible=v end,
            SetIntensity=function(self,v) self.power=v end}
    end
    local curtain,glow=visibleComponent(),visibleComponent()
    nav.barrier,nav.barrierLight=curtain,glow
    for _,ids in pairs(groups) do
        for _,id in ipairs(ids) do
            doors[id]={component={SetCollisionEnabled=function() end}}
        end
    end
    local player=pos(arena.podium,115)
    flow(nav,nearest(player))
    assert(#arena.teleports==22 and #arena.flyingTeleports==10)
    nav.active={}
    local here=pos(arena.start)
    for i=1,22 do
        local goal=moves.destination(nav,here)
        if not goal then break end
        assert(nav.hops[nearest(pos(goal),nil,0)] and (here.X-goal[1])^2+(here.Y-goal[2])^2>1200^2)
        for _,a in ipairs(nav.active) do assert(a.transit.goal~=goal) end
        nav.active[i]={transit={goal=goal}}
    end
    assert(#nav.active>0 and not moves.destination(nav,here))
    nav.active={}
    assert(#arena.spawns == 22 and #arena.boss == 4 and #arena.flying == 9)
    for _,point in ipairs(arena.spawns) do
        local i=assert(nearest(pos(point),nav.hops,200), 'unreachable ground spawn')
        local b=arena.nodes[i]
        assert((b[1]-point[1])^2+(b[2]-point[2])^2<150^2, 'spawn too far from route')
    end
    for _,key in ipairs({'first','Red','Purple','Yellow','exit'}) do
        openDoors(nav,key)
        assert(curtain.visible==(key~='exit') and glow.visible==curtain.visible)
        if key=='exit' then assert(glow.power==0) end
        flow(nav,nearest(player))
        assert(nav.hops[nearest(pos(arena.start,100))], 'spawn disconnected')
        for id,nodes in pairs(arena.gates) do
            if not doors[id].opened then
                for _,ix in ipairs(nodes) do assert(not nav.route[ix], 'crossed closed gate '..id) end
            end
        end
        for i=1,#arena.spawns do
            local b=spawnPoint(nav,arena.spawns,player,false)
            local node=assert(nearest(pos(b),nav.hops,2),'spawn has no route')
            assert(arena.nodes[node][3]+2==b[3],'spawner is above the floor')
            while node~=nav.target do
                local _,nextId=waypoint(nav,node)
                assert(nav.hops[nextId]<nav.hops[node])
                node=nextId
            end
        end
        for _,p in ipairs({arena.ambull,arena.spawns[15],arena.boss[1],{11120,-6430,1160,-90}}) do
            local b=spawnPoint(nav,{p},player,false,nil,p)
            local n=assert(nearest(pos(b),nav.hops,2))
            assert(b[3]==arena.nodes[n][3]+2 and b[3]<p[3]-120)
        end
        local air=arena.flying[1]
        assert(spawnPoint(nav,{air},player,true)[3]==air[3])
    end
    doors={}
end

-- A mock native spawner captures the real podium and side-room item IDs.
do
    local oldPickup,oldRefill=pickup,refill
    local grants={}
    pickup=function(w,b,name)
        grants[#grants+1]=name or b[5]
        return {IsValid=function() return true end,bPickupSpawnerEnabled=false,
                GetSpawnedPickup=function()
                    return {IsValid=function() return false end,GetFName=function()
                        return {ToString=function() return grants[#grants] end}
                    end}
                end}
    end
    refill=function() end
    for i,color in pairs({[3]='Red',[6]='Purple',[9]='Yellow'}) do
        local state={index=i,clock=0,wave=3,queue={},active={},buttons={},loot={},switches={},items={}}
        local switch={actor={TriggerComponent={ResetTrigger=function() end}},point=arena.podium}
        state.switches[color]=switch
        oldRefill(state,{})
        grants={}
        podium(state,{},campaign.rounds[i])
        assert(#grants==4,'room contents missing behind closed door')
        assert(grants[1]=='BP_KeyPickup_'..color and not switch.unlocked)
        advance(state,{},pos(arena.podium))
        assert(switch.unlocked and not state.waiting)
        switch.actor.TriggerComponent.bHasTriggered=true
        secrets(state,{},pos(arena.podium))
        assert(not switch.unlocked and #grants==4)
        assert(grants[2]==campaign.rounds[i].reward:match('/(BP_[%w_]+)%.'))
        assert(grants[3]=='BP_RelicPickup_'..rooms[i].loot and grants[4]=='BP_GrenadeAmmoPickup_Vortex')
        secrets(state,{},pos(arena.podium))
        assert(#grants==4, 'room granted twice')
    end
    pickup,refill=oldPickup,oldRefill
end

local function validate(wave, queue)
    assert(#queue > 0, wave.name..' produced no enemies')
    local remaining = wave.budget
    local costs, required = {}, {}
    local cheapest = math.huge
    for _,e in ipairs(wave.enemies) do
        if e.units > 0 then
            required[e.tag] = (required[e.tag] or 0) + e.units
        else
            assert(e.cost > 0 and e.weight > 0, 'bad weighted enemy')
            costs[e.tag] = e.cost
            cheapest = math.min(cheapest,e.cost)
        end
    end
    for _,entry in ipairs(queue) do
        local tag = type(entry) == 'table' and entry.tag or entry
        if (required[tag] or 0) > 0 then
            required[tag] = required[tag] - 1
        else
            remaining = remaining - assert(costs[tag], 'unexpected enemy '..tag)
        end
    end
    for tag,n in pairs(required) do assert(n == 0, 'missing '..tag) end
    assert(remaining >= 0 and remaining < cheapest, 'incorrect budget for '..wave.name)
end

for i,r in ipairs(campaign.rounds) do
    assert(r.boss == (i % 3 == 0), 'wrong boss flag in round '..i)
    assert(#r.waves == counts[i] + (r.boss and 1 or 0), 'wave count in round '..i)
    for j,wave in ipairs(r.waves) do
        if j > counts[i] then
            assert(#wave.enemies == 1 and wave.enemies[1].units == 1, 'expected a single boss')
        end
        for trial = 1,16 do validate(wave, choose(wave)) end
    end
end

local w, player = {}, {}
local s = {clock=0, index=1, wave=0, next=campaign.countdown, queue={}, active={}}
session, phase = s, 'playing'
-- Count sound requests on the same scheduler that handles real pickup,
-- countdown and reward events. No assets or audio device are needed here.
local audioLog={}
local function record(k) audioLog[#audioLog+1]=k end
local oldSoundLib,oldCue,oldMusic,oldStart=commonLibrary,nativeCue,music,startEffects
commonLibrary=function() return {ClearMusicTriggers=function() record('clear') end} end
nativeCue=function(_,key) record(key) end
music=function(_,key) record(key) end
startEffects=function(state)
    state.audioSettings={IsValid=function() return true end,MasterVolume=.5,UIVolume=.25}
    state.effects={write=function(_,buf)
        assert(buf:byte(2)==32,'wrong master/UI mix')
        record(buf:byte(1))
        return true
    end,flush=function() return true end}
end
s.audio=true
eventAudio(s,w,'begin')
assert(audioLog[1]=='PurgeModeStingerStart_Cue' and audioLog[2]=='MUS_HordeMode_CombatFormidable')
local normal, bosses, rewards, refills = 0,0,0,0
local claimed = false
local messages = {}
notify = function(title, body)
    messages[#messages+1] = {title, body}
end
podium = function(state, world, round)
    assert(state == s and world == w and round == campaign.rounds[s.index])
    assert(not s.waiting and #s.active == 0 and #s.queue == 0)
    assert(round.reward ~= '', 'missing reward')
    rewards = rewards + 1
    s.waiting = true
end
collected = function(spawner, p)
    assert(spawner == s.waiting and p == player)
    return claimed
end
refill = function(state, world)
    assert(state == s and world == w)
    refills = refills + 1
end
local function step(t)
    assert(t >= s.clock and #s.queue == 0)
    s.clock = t
    advance(s,w,player)
end

-- No guards or other wave actors before the pickup and full countdown.
s.waiting = false
step(10)
assert(s.waiting == false and s.wave == 0 and #s.queue == 0)
claimed = true
step(11)
claimed = false
assert(s.waiting == nil and #s.queue == 0 and refills == 0)
assert(s.countdownTitle == 'HordeMode_RoundBegins')

for i,r in ipairs(campaign.rounds) do
    assert(s.index == i and s.wave == 0 and phase == 'playing')
    assert(#audioLog==2*i+1 and audioLog[#audioLog]==(r.boss and 2 or 1),'wrong countdown cue')
    assert(s.next == s.clock + campaign.countdown + 30001/60000, 'bad countdown in round '..i)
    for j = 1,counts[i] do
        local due = s.next
        step(due - 0.01)
        assert(#s.queue == 0 and s.wave == j-1, 'premature release')
        step(due)
        assert(s.index == i and s.wave == j, 'missing wave '..j..' in round '..i)
        local ordinary = {}
        local bossCount, guards = 0, 0
        for _,job in ipairs(s.queue) do
            assert(type(job.tag) == 'string')
            if job.point then
                assert(job.tag == 'Boltgun.Faction.Cultists.AutogunCultist')
                guards = guards + 1
            elseif job.boss then
                assert(r.boss and j == 3, 'boss outside wave 3')
                assert(job.tag == r.waves[#r.waves].enemies[1].tag, 'incorrect boss')
                bossCount = bossCount + 1
            else
                ordinary[#ordinary+1] = job.tag
            end
        end
        assert(bossCount == ((r.boss and j == 3) and 1 or 0), 'boss count mismatch')
        assert(guards == ((i == 1 and j == 1) and 2 or 0))
        if j == 1 then assert(s.banner == 'HordeMode_Purge' and not s.countdownTitle) end
        validate(r.waves[j],ordinary)
        normal, bosses = normal+1, bosses+bossCount
        if j < counts[i] then assert(s.next == due + r.delay, 'incorrect wave delay') end
        -- Simulate both quick clears and a wave with one survivor. Neither
        -- should affect the clock, but the final kill must gate rewards.
        s.queue = {}
        s.active = (j == counts[i] or j % 2 == 0) and {{job={}}} or {}
    end
    step(s.clock + 120)
    assert(#audioLog==2*i+1,'early round-complete sound or duplicated countdown')
    assert(s.index == i and not s.waiting and phase == 'playing' and #s.queue == 0,
           'round did not wait for final kill')
    s.active = {}
    step(s.clock)
    assert(audioLog[2*i+2]==3,'missing completion sound')
    if i < #counts then
        assert(s.waiting and rewards == i, 'missing intermission')
        step(s.clock + 120)
        assert(s.waiting and s.index == i and rewards == i, 'missed or duplicated reward')
        claimed = true
        step(s.clock)
        claimed = false
        assert(not s.waiting and s.index == i+1 and s.wave == 0)
    end
end
assert(phase == 'complete' and not s.waiting and #s.queue == 0)
assert(normal == 48 and bosses == 4 and rewards == 11 and refills == 11)
assert(#audioLog==28 and audioLog[27]=='PurgeModeStingerComplete_Cue' and audioLog[28]=='clear')
s.audio=nil
commonLibrary,nativeCue,music,startEffects=oldSoundLib,oldCue,oldMusic,oldStart
assert(s.banner == 'HordeMode_PurgeComplete', 'missing victory notification')

-- The optional secret adds two enemies at the start of each round unless
-- one is already alive. They do not block victory.
phase = 'playing'
s.index, s.wave, s.next, s.discovered = #counts,0,s.clock,true
step(s.clock)
local optional = {}
for _,job in ipairs(s.queue) do
    if job.ambull then optional[#optional+1] = {job=job} end
end
assert(#optional == 2)
s.queue, s.active, s.wave = {},{optional[1]},0
step(s.next)
for _,job in ipairs(s.queue) do assert(not job.ambull, 'duplicate optional enemies') end
s.queue, s.wave = {},counts[#counts]
step(s.clock)
assert(phase == 'complete', 'optional enemies blocked victory')

-- An unspawned enemy is never a kill. Exhausting the retry budget must fail
-- the session instead of silently moving to the next wave.
for _,boss in ipairs({false,true}) do
    local state = {queue={}, clock=10, index=1, wave=1}
    local job = {tag='test', boss=boss}
    for failure = 1,2 do
        retry(state,job)
        assert(#state.queue == 1 and job.retries == failure)
        job = table.remove(state.queue)
        assert(job.tag == 'test' and job.boss == boss, 'retry lost job identity')
    end
    assert(not pcall(retry,state,job), 'third spawn failure must abort')
    assert(job.retries == 3 and #state.queue == 0, 'unexpected extra retry')
end
"""


def main():
    path = ROOT / "build" / "generated" / "BoltgunHorde" / "Scripts" / "main.lua"
    script = path.read_text(encoding="utf-8")
    lua = LuaRuntime()
    lua.execute(MOCKS)
    # A separate function gives the test its own Lua register budget.
    lua.execute(script + "\nlocal function check()\n" + TEST + "\nend\ncheck()", name="@generated/main.lua")
    print("Passed 12 rounds, 48 normal waves, four simultaneous boss events, 11 intermissions, three key rooms, gated routes, attack settings, jumps, loot, summons, Pink Horror splits and spawn retries.")


if __name__ == "__main__":
    main()
