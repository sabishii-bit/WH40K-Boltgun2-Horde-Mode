-- UE4SS 4.0. The C++ reader prepends the local round and level tables above.
local H = require("UEHelpers")
local function log(s) print("[Horde] "..tostring(s).."\n") end
local function valid(o) return o and o:IsValid() end
local function desc(o) return valid(o) and o:GetFullName() or "none" end
local function load(path)
    local obj=LoadAsset(path)
    assert(valid(obj),"Unavailable object "..path)
    return obj
end
-- A nested widget template also appears in FindAllOf. Only enqueue into
-- the instance owned by the pawn currently running this arena.
local messages,labels,doors={},{},{}
local function label(key)
    return (assert(labels["HordeMode_"..key],"Missing source string "..key))
end
local function quip(key,n)
    return labels[("HORDEMODE_%s_SEQ01_VAR%02d"):format(key,n or 1)] or ""
end
local function notify(title,body)
    log(title.." / "..(body or ""))
    messages[#messages+1]={title,body or ""}
end
local function hud(p)
    for _,a in ipairs(FindAllOf("WB_HUD_DisplayText_C") or {}) do
        if valid(a) and desc(a):find("/Engine/Transient") then
            local owner=a:GetOwningPlayerPawn()
            if valid(owner) and owner:GetAddress()==p:GetAddress() then return a end
        end
    end
end
local function deliver(s,p)
    if not messages[1] or s.clock<(s.checkHUD or 0) then return end
    s.checkHUD=s.clock+.5
    local widget=hud(p)
    if not widget then return end
    local m=messages[1]
    widget:OnDisplayText({Title=FText(m[1]),Description=FText(m[2]),OptionalSound=FName("None")})
    log("Player HUD queued "..m[1])
    table.remove(messages,1)
end
-- Above the highest host-level colliders in the full arena footprint.
local Z=120000
local bridge=[[ue4ss\Mods\BoltgunHorde\HordeReader.dll]]
local importMap,importSection
-- UE4SS reads strings up to the first NUL. Escape only at the native call.
local escapes={["\0"]="\1\1",["\1"]="\1\2"}
local function quote(data) return (data:gsub("[\0\1]",escapes)) end
local function byteArray(data)
    if #data<=512*1024 then return {data:byte(1,-1)} end
    local values={}
    for j=1,#data do values[j]=data:byte(j) end
    return values
end
local function texture(lib,w,buf)
    if importMap and valid(w) then
        local image=importMap(w:GetAddress(),quote(buf))
        if valid(image) then return image end
        importMap=nil
        log("Using Lua texture imports")
    end
    return lib:ImportBufferAsTexture2D(w,byteArray(buf))
end

-- A dedicated overlay keeps the five game-clock ticks independent of the
-- sequel's pickup and campaign notification queue.
local art={}
local function overlay(w,widget)
    local tree=widget:GetOuter()
    local function make(kind)
        return StaticConstructObject(StaticFindObject("/Script/UMG."..kind),tree)
    end
    local canvas=make("CanvasPanel")
    canvas:SetVisibility(3)
    local ui={canvas=canvas,images={}}
    local function place(obj,x,y,width,height,align)
        local slot=canvas:AddChildToCanvas(obj)
        local anchor={X=align or 0,Y=0}
        slot:SetAnchors({Minimum=anchor,Maximum=anchor})
        slot:SetAlignment(anchor)
        slot:SetPosition({X=x,Y=y})
        slot:SetSize({X=width,Y=height})
        return obj
    end
    local lib=StaticFindObject("/Script/Engine.Default__KismetRenderingLibrary")
    local function image(i,x,y,width,height,align)
        local tex=texture(lib,w,art[i])
        assert(valid(tex),"Missing HUD image "..i)
        local a=make("Image")
        a:SetBrushFromTexture(tex,false)
        if i>3 then a:SetVisibility(1) end
        ui.images[i]=place(a,x,y,width,height,align)
    end
    local function text(str,x,y,width,size,justify,anchor,gold)
        local t=make("TextBlock")
        t:SetFont(widget.TextBlock_Title.Font)
        t.Font.Size=size
        t:SetJustification(justify)
        t:SetShadowOffset({X=2,Y=2})
        t:SetShadowColorAndOpacity({R=0,G=0,B=0,A=.9})
        local color=gold and {R=1,G=.74,B=.32,A=1} or {R=1,G=.95,B=.77,A=1}
        t:SetColorAndOpacity({SpecifiedColor=color,ColorUseRule=0})
        t:SetText(FText(str))
        return place(t,x,y,width,2*size,anchor)
    end
    image(1,34,38,324,124)
    image(2,26,33,340,8)
    image(3,26,159,340,8)
    ui.round=text("",38,45,316,25,1,0,true)
    text(label("TimeElapsed"),53,85,175,20,0)
    text(label("EnemiesKilled"),53,118,200,20,0)
    ui.timer=text("",226,85,111,20,2,0,true)
    ui.kills=text("",235,118,102,20,2,0,true)
    image(6,0,36,510,257,.5)
    for i=4,5 do image(i,0,36,510,123,.5) end
    for i,width in ipairs({83,100,101,121,114}) do
        image(6+i,0,138,width*.8,i<4 and 117 or 128,.5)
    end
    ui.title=text("",0,65,540,32,1,.5,true)
    ui.title:SetVisibility(1)
    local slot=tree.RootWidget:AddChildToOverlay(canvas)
    slot:SetHorizontalAlignment(0)
    slot:SetVerticalAlignment(0)
    log("Bound Horde stats, countdown and purge display")
    return ui
end
local function elapsed(s)
    return s.started and math.max(0,s.clock-s.started) or 0
end
local function display(s,w,p)
    if not s.ui then
        local widget=hud(p)
        if not widget then return end
        s.ui=overlay(w,widget)
    end
    local ui=s.ui
    local seconds=math.floor(elapsed(s))
    if ui.seconds~=seconds or ui.index~=s.index or ui.count~=s.kills then
        ui.round:SetText(FText(label("Round").." "..s.index))
        ui.timer:SetText(FText(("%02d:%02d"):format(seconds//60,seconds%60)))
        ui.kills:SetText(FText(tostring(s.kills)))
        ui.seconds,ui.index,ui.count=seconds,s.index,s.kills
    end
    local n=s.countdownTitle and math.min(campaign.countdown,math.max(1,math.ceil(s.next-s.clock))) or 0
    local title=s.countdownTitle or (s.bannerUntil and s.clock<s.bannerUntil and s.banner) or ""
    if ui.n==n and ui.caption==title then return end
    ui.n,ui.caption=n,title
    local show=title~=""
    local plate=campaign.rounds[s.index].boss and n>0 and 5 or 4
    for i=4,11 do
        local visible=show and (i==plate or (n>0 and (i==6 or i==6+n)))
        ui.images[i]:SetVisibility(visible and 3 or 1)
    end
    ui.title:SetText(FText(title))
    ui.title:SetVisibility(show and 3 or 1)
    if show then log("Horde display "..title.." "..n) end
end
local function banner(s,title,duration)
    s.banner=title
    s.bannerUntil=s.clock+duration
    log(title)
end

local function pos(p,offset)
    return {X=p[1],Y=p[2],Z=p[3]+Z+(offset or 0)}
end
local function rot(yaw) return {Pitch=0,Yaw=yaw or 0,Roll=0} end
local function relocate(p,point)
    -- The original spawn was authored for a shorter UE4 collision capsule.
    -- Start above the landing to keep TeleportTo from resolving below it.
    p.CharacterMovement:StopMovementImmediately()
    local dest=pos(point,330)
    local look=rot(point[4])
    local ok=p:K2_TeleportTo(dest,look)
    assert(ok,"Teleport rejected")
    p.CharacterMovement:StopMovementImmediately()
    H.GetPlayerController():SetControlRotation(look)
    local at=p:K2_GetActorLocation()
    assert(at.Z>Z+50,"Unsafe spawn height")
    log(string.format("Horde position %.1f %.1f %.1f",at.X,at.Y,at.Z))
end

-- Direct, windowless launch. The reader exposes only these local pipes.
local function reader(which)
    local start=assert(package.loadlib(bridge,"open_"..which))
    assert(start(true),"Cannot start "..which.." reader")
    local path=[[\\.\pipe\BoltgunHorde-]]..which
    return assert(io.open(path,which=="effects" and "r+b" or "rb"))
end
local function stream(file)
    local function bytes(n)
        assert(n>0 and n<16777216)
        local b=file:read(n)
        assert(b and #b==n,"Short scene stream. Check the Boltgun archive path in source.ini.")
        return b
    end
    return bytes,function() return (string.unpack("<I4",bytes(4))) end
end
-- The UE5 cook retains the Sorcerer tag but has no configured pawn. Use a
-- spawned UE5 combatant for authority over damage, attacks, and death. Read
-- the selected actor's own frames from the installed game's scene stream.
local sorcerer="Boltgun.Faction.ChaosUndivided.Sorcerer"
local sourceActor
local function actorData(bytes,word)
    local size,half,radius,hp,speed,armor=string.unpack("<fffffI4",bytes(24))
    local data={size=size,half=half,radius=radius,hp=hp,speed=speed,armor=armor,clips={},images={},cache={}}
    local count=word()
    assert(count==14)
    for i=1,count do
        local name=bytes(word())
        local clip={length=0}
        local frames=word()
        assert(frames>0 and frames<=128)
        for j=1,frames do
            local duration,n=string.unpack("<fI4",bytes(8))
            assert(duration>0 and duration<=5 and (n==1 or n==8))
            clip.length=clip.length+duration
            local frame={untilTime=clip.length}
            for k=1,n do frame[k]=word() end
            clip[j]=frame
        end
        data.clips[name]=clip
    end
    local images=word()
    assert(images>0 and images<=512)
    for i=1,images do
        local id=word()
        assert(id>0 and id<=images and not data.images[id])
        data.images[id]=bytes(word())
    end
    log(("Mounted %d boss frames in %d sequences"):format(images,count))
    return data
end
local function actorTexture(w,id)
    local data=sourceActor
    if valid(data.cache[id]) then return data.cache[id] end
    local buf=assert(data.images[id])
    local lib=StaticFindObject("/Script/Engine.Default__KismetRenderingLibrary")
    local tex=texture(lib,w,buf)
    assert(valid(tex),"Could not import boss frame")
    data.cache[id]=tex
    return tex
end
local function frameAt(clip,time,relative,hold)
    if not hold then time=time%clip.length end
    local frame=clip[#clip]
    for _,candidate in ipairs(clip) do
        if time<candidate.untilTime then frame=candidate break end
    end
    -- Unreal yaw grows to the right. The original array runs F, FL, L, BL, ...
    return frame[1+math.floor(-relative/45+.5)%#frame]
end
local function drawActor(w,a,player,t,name)
    local d=a.visual
    local clip=assert(sourceActor.clips[name],name)
    if d.name~=name then d.name,d.start=name,t end
    local loc=d.loc
    local yaw=math.deg(math.atan(player.Y-loc.Y,player.X-loc.X))
    local id=frameAt(clip,t-d.start,yaw-d.yaw,name=="Death")
    d.host:K2_SetActorLocationAndRotation(loc,rot(yaw),false,{},true)
    if id~=d.id then
        if id>0 then
            local image=actorTexture(w,id)
            d.material:SetTextureParameterValue(d.param,image)
            local check=d.material:K2_GetTextureParameterValue(d.param)
            assert(valid(check) and check:GetAddress()==image:GetAddress(),"Unbound sprite texture")
        end
        d.mesh:SetVisibility(id>0,false)
        d.id=id
    end
    return t-d.start>=clip.length
end
local function sorcererSound(w,at,key)
    local path="/Game/Audio/ImplementedAssets/Enemies/SorcererTerminatorArmor/"..key.."/"..key.."_Cue"
    local ok,err=pcall(function()
        local cue=load(path.."."..key.."_Cue")
        H.GetGameplayStatics():SpawnSoundAtLocation(w,cue,at,rot(),1,1,0,nil,nil,true)
    end)
    if not ok then log("Boss cue "..key.." unavailable: "..tostring(err)) end
end
local function installActor(w,a,player,t)
    local bot,source=a.bot,sourceActor
    local host=w:SpawnActor(StaticFindObject("/Script/Engine.StaticMeshActor"),bot:K2_GetActorLocation(),rot())
    assert(valid(host),"Missing sprite host")
    a.visual={host=host,param=FName("SpriteTexture")}
    host.StaticMeshComponent:SetMobility(2)
    host.StaticMeshComponent:SetCollisionEnabled(0)
    local identity={Translation={X=0,Y=0,Z=0},Rotation={X=0,Y=0,Z=0,W=1},Scale3D={X=1,Y=1,Z=1}}
    local m=host:AddComponentByClass(StaticFindObject("/Script/ProceduralMeshComponent.ProceduralMeshComponent"),false,identity,false)
    a.visual.mesh=m
    m:SetMobility(2)
    m:SetCollisionEnabled(0)
    m:SetCastShadow(false)
    local r=source.size/2
    local vertices={{X=0,Y=r,Z=r},{X=0,Y=-r,Z=r},{X=0,Y=-r,Z=-r},{X=0,Y=r,Z=-r}}
    local uv={{X=0,Y=0},{X=1,Y=0},{X=1,Y=1},{X=0,Y=1}}
    local normal={X=1,Y=0,Z=0}
    m:CreateMeshSection(0,vertices,{0,1,2,0,2,3,2,1,0,3,2,0},{normal,normal,normal,normal},uv,{},{},false)
    local base=load("/Paper2D/MaskedUnlitSpriteMaterial.MaskedUnlitSpriteMaterial")
    a.visual.material=m:CreateDynamicMaterialInstance(0,base,FName("None"))
    assert(valid(a.visual.material),"Missing sprite material")
    local at=bot:K2_GetActorLocation()
    local baseZ=at.Z-bot.CapsuleComponent:GetScaledCapsuleHalfHeight()
    a.visual.loc={X=at.X,Y=at.Y,Z=baseZ+r}
    a.visual.yaw=bot:K2_GetActorRotation().Yaw
    drawActor(w,a,player,t,"Idle")
    -- Only change the live actor. The shared class defaults also serve
    -- ordinary Scarabs and must never be edited.
    local fraction=bot.CurrentHealth/bot.MaxHealth
    bot.MaxHealth=source.hp
    bot.CurrentHealth=source.hp*math.min(1,fraction)
    bot.Toughness=source.armor
    bot.CharacterMovement.MaxWalkSpeed=source.speed
    bot.NPCNameOverride=FText("Sorcerer")
    bot.IdleSound=FName("SorcererTerminatorArmorAmbient")
    bot.AlertedSound=FName("SorcererTerminatorArmorAlert")
    bot.FlinchSound=FName("SorcererTerminatorArmorPain")
    bot.DeathSound=FName("SorcererTerminatorSpecialDeath")
    -- The capsule is smaller than the carrier's. Preserve foot height.
    local cap=bot.CapsuleComponent
    local scale=cap:GetScaledCapsuleHalfHeight()/cap:GetUnscaledCapsuleHalfHeight()
    cap:SetCapsuleSize(source.radius/scale,source.half/scale,true)
    bot:K2_SetActorLocation({X=at.X,Y=at.Y,Z=baseZ+source.half},true,{},false)
    bot.SpriteRender:SetHiddenInGame(true,false)
    a.damageWindow={}
    a.teleportAt=t+45
    a.reviveAt=t+4
    a.possessAt=t+3
    a.lastHP=bot.CurrentHealth
    log(("Sorcerer mounted health %.0f toughness %d speed %.0f"):format(bot.MaxHealth,bot.Toughness,bot.CharacterMovement.MaxWalkSpeed))
end
local function updateActor(w,a,player,t)
    local bot,d=a.bot,a.visual
    local loc=bot:K2_GetActorLocation()
    d.loc={X=loc.X,Y=loc.Y,Z=loc.Z-bot.CapsuleComponent:GetScaledCapsuleHalfHeight()+sourceActor.size/2}
    d.yaw=bot:K2_GetActorRotation().Yaw
    local seq=bot.ActiveAnimationSequenceName:ToString():lower()
    local state=bot:GetActiveStateName_Aware():ToString()
    local clip=a.walking and "Movement" or "Idle"
    if bot:IsFlinched() then clip="Flinch"
    elseif state=="Taunt" then clip="Taunt"
    elseif state:find("Attack") or seq:find("attack") or bot.AttackComponent:IsAttacking() then
        local attack=seq
        if not d.noName then
            local ok,name=pcall(function() return bot.AttackComponent:GetCurrentAttackName():ToString() end)
            if ok then attack=attack.." "..name:lower() else d.noName=true end
        end
        if attack:find("khopesh") or attack:find("melee") then clip="ForceStaff"
        elseif attack:find("missile") or attack:find("hellfyre") then clip="Spellcast_InfernalGaze"
        elseif attack:find("teleport") or attack:find("reposition") then clip="TeleportArrive"
        else clip="Smite" end
    end
    if a.cast then clip=a.cast.name end
    if clip~=d.name then
        local cue=({Smite="ArmorAttackSmite",ForceStaff="ArmorAttackForceStaff",
            Spellcast_InfernalGaze="CastingSpellCast"})[clip]
        if cue then sorcererSound(w,loc,"SorcererTerminator"..cue) end
        if not d.seen then d.seen={} end
        if not d.seen[clip] then log("Boss sequence "..clip) d.seen[clip]=true end
    end
    drawActor(w,a,player,t,clip)
end
local function actorFailure(a,err)
    log("Boss visual fallback: "..tostring(err))
    if a.visual and valid(a.visual.host) then a.visual.host:K2_DestroyActor() end
    a.visual=nil
    if valid(a.bot) and valid(a.bot.SpriteRender) then a.bot.SpriteRender:SetHiddenInGame(false,false) end
end
local function render(w)
    local file=reader("scene")
    importMap=package.loadlib(bridge,"import_map")
    importSection=package.loadlib(bridge,"import_section")
    local bytes,word=stream(file)
    assert(word()==0x354d4742,"Incompatible scene reader. Update the Horde mod.")
    doors,labels={},{}
    local count=word()
    assert(count>0 and count<=256)
    for i=1,count do
        local key=bytes(word())
        labels[key]=bytes(word())
    end
    log("Loaded "..count.." local HUD strings")
    for i=1,11 do art[i]=bytes(word()) end
    local meshes,imgCount,materialCount=word(),word(),word()
    assert(meshes<=1000 and imgCount<=1000 and materialCount<=2000)
    local mid,images={},{}
    local host=StaticFindObject("/Script/Engine.StaticMeshActor")
    local proc=StaticFindObject("/Script/ProceduralMeshComponent.ProceduralMeshComponent")
    local dir="/Game/SA/Art/Environments/Themes/Generic/Materials/"
    local artist=load(dir.."MI_Industrial_Tiling_A.MI_Industrial_Tiling_A")
    local luminous=load(dir.."MI_Industrial_Tiling_B_EM_Orange.MI_Industrial_Tiling_B_EM_Orange")
    local flat=load("/Game/SA/Art/Utility/Textures/T_Flat_n.T_Flat_N")
    local library=StaticFindObject("/Script/Engine.Default__KismetRenderingLibrary")
    local cube=load("/Engine/BasicShapes/Cube.Cube")
    for i=1,imgCount do
        local id=word()
        local buffer=bytes(word())
        local image=texture(library,w,buffer)
        assert(valid(image),"Texture import failed at "..i)
        images[id]=image
        if not importMap and i%8==0 then collectgarbage("collect") end
    end
    local lit=0
    for i=1,materialCount do
        local id,bc,normal,mask=word(),word(),word(),word()
        local r,g,b,a,er,eg,eb,ea,rough=string.unpack("<fffffffff",bytes(36))
        local glow=mask~=0 and math.max(er,eg,eb)>0
        -- Keep one reference per variant even while creating the first meshes.
        local holder=w:SpawnActor(host,{X=0,Y=0,Z=Z-5000},rot())
        local comp=holder.StaticMeshComponent
        comp:SetMobility(2)
        comp:SetVisibility(false,false)
        comp:SetStaticMesh(cube)
        comp:SetCollisionEnabled(0)
        local dyn=comp:CreateDynamicMaterialInstance(0,glow and luminous or artist,FName("None"))
        assert(valid(dyn),"Failed to create dynamic material")
        local function bind(name,index)
            if index==0 then return end
            local image=images[index]
            local key=FName(name)
            dyn:SetTextureParameterValue(key,image)
            local bound=dyn:K2_GetTextureParameterValue(key)
            assert(valid(bound) and bound:GetAddress()==image:GetAddress(),"Bad "..name.." texture binding")
        end
        bind("BC",bc)
        bind("Normal",normal)
        if normal==0 and glow then dyn:SetTextureParameterValue(FName("Normal"),flat) end
        bind("OEH",mask)
        dyn:SetVectorParameterValue(FName("Tint"),{R=r,G=g,B=b,A=a})
        dyn:SetScalarParameterValue(FName("Roughness"),rough)
        if glow then
            -- Preserve hue but limit the hottest trim in the sequel's bloom pass.
            local scale=math.min(1,50/math.max(er,eg,eb))
            dyn:SetVectorParameterValue(FName("Emissive Colour"),{R=er*scale,G=eg*scale,B=eb*scale,A=ea})
            lit=lit+1
        end
        mid[id]=dyn
    end
    log(("Bound %d maps, %d material variants (%d emissive)"):format(imgCount,materialCount,lit))
    local origin={Translation={X=0,Y=0,Z=0},Rotation={X=0,Y=0,Z=0,W=1},Scale3D={X=1,Y=1,Z=1}}
    local total,solids,sections,built,submitted=0,0,0,0,0
    local profile=FName("BlockAll")
    -- Keep culling and collision local. Only identical source mesh/material
    -- variants can share a component. Doors always get their own movable one.
    local function readGroups(count,limit)
        local cells,groups={},{}
        for j=1,count do
            local x,y,z,pi,ya,ro,sx,sy,sz,id=string.unpack("<fffffffffI4",bytes(40))
            local key=string.pack("<iii",math.floor(x/1920),math.floor(y/1920),math.floor(z/1920))
            local g=cells[key]
            if id~=0 or not g or #g>=limit then
                g={x=x,y=y,z=z,id=id}
                groups[#groups+1]=g
                if id==0 then cells[key]=g end
            end
            if id~=0 then
                g.start={x,y,z,pi,ya,ro}
                g.finish={string.unpack("<ffffff",bytes(24))}
                pi,ya,ro=0,0,0
            end
            g[#g+1]=string.pack("<fffffffff",x-g.x,y-g.y,z-g.z,pi,ya,ro,sx,sy,sz)
        end
        return groups
    end
    -- Portable fallback for builds without the pinned MSVC loader interface.
    local function luaSection(m,layer,part,solid,group)
        local verts,norm,uv,indices,tangents={},{},{},{},{}
        for _,transform in ipairs(group) do
            local x,y,z,pi,ya,ro,sx,sy,sz=string.unpack("<fffffffff",transform)
            local cp,sp=math.cos(math.rad(pi)),math.sin(math.rad(pi))
            local cy,syaw=math.cos(math.rad(ya)),math.sin(math.rad(ya))
            local cr,sr=math.cos(math.rad(ro)),math.sin(math.rad(ro))
            local function orient(u,v,t)
                local f=cp*u+sp*(sr*v-cr*t)
                local h=cr*v+sr*t
                return {X=cy*f-syaw*h,Y=syaw*f+cy*h,Z=sp*u+cp*(cr*t-sr*v)}
            end
            local flip=sx*sy*sz<0
            local base,k=#verts,#indices
            for v=1,part.n do
                local ax,ay,az,nx,ny,nz,u,t,tx,ty,tz,sign=string.unpack("<ffffffffffff",part.raw,1+(v-1)*48)
                local pt=orient(ax*sx,ay*sy,az*sz)
                pt.X,pt.Y,pt.Z=pt.X+x,pt.Y+y,pt.Z+z
                verts[base+v]=pt
                -- Normals use inverse scale. Tangents transform with the
                -- surface and reverse their handedness on mirrored actors.
                nx,ny,nz=nx/sx,ny/sy,nz/sz
                local length=math.max(1e-8,math.sqrt(nx*nx+ny*ny+nz*nz))
                norm[base+v]=orient(nx/length,ny/length,nz/length)
                tx,ty,tz=tx*sx,ty*sy,tz*sz
                length=math.max(1e-8,math.sqrt(tx*tx+ty*ty+tz*tz))
                tangents[base+v]={TangentX=orient(tx/length,ty/length,tz/length),bFlipTangentY=(sign<0)~=flip}
                uv[base+v]={X=u,Y=t}
            end
            for v=1,part.k,3 do
                local r,s,t=string.unpack("<I4I4I4",part.indices,1+(v-1)*4)
                indices[k+v],indices[k+v+1],indices[k+v+2]=base+r,base+(flip and t or s),base+(flip and s or t)
            end
        end
        m:CreateMeshSection(layer-1,verts,indices,norm,uv,{},tangents,solid)
    end
    collectgarbage("collect")
    for i=1,meshes do
        local kind,sectionCount,instances=word(),word(),word()
        local parts,limit={},64
        for j=1,sectionCount do
            local material,n,k=word(),word(),word()
            local part={material=assert(mid[material]),n=n,k=k,raw=bytes(n*48),indices=bytes(k*4)}
            limit=math.min(limit,math.max(1,24000//n))
            if importSection then
                part.vertices,part.triangles=quote(part.raw),quote(part.indices)
            end
            parts[j]=part
        end
        for _,g in ipairs(readGroups(instances,limit)) do
            local x,y,z,id,start,finish=g.x,g.y,g.z,g.id,g.start,g.finish
            local angle=start and {Pitch=start[4],Yaw=start[5],Roll=start[6]} or rot()
            local a=w:SpawnActor(host,{X=x,Y=y,Z=z+Z},angle)
            a.StaticMeshComponent:SetMobility(2)
            a.StaticMeshComponent:SetCollisionEnabled(0)
            local m=a:AddComponentByClass(proc,false,origin,false)
            assert(valid(m),"Failed to create mesh component")
            local solid=(kind&1)~=0 or id~=0
            if start then
                assert(not doors[id],"Duplicate door "..id)
                m:SetMobility(2)
                doors[id]={component=m,start=start,finish=finish}
            end
            if solid then
                m:SetCollisionProfileName(profile,true)
                solids=solids+#g
            else
                m:SetCollisionEnabled(0)
            end
            m:SetCastShadow((kind&2)~=0)
            local transforms=importSection and quote(table.concat(g))
            for layer,part in ipairs(parts) do
                if importSection then
                    local n=importSection(m:GetAddress(),layer-1,solid and 1 or 0,part.vertices,part.triangles,transforms)
                    if not n then
                        importSection=nil
                        log("Using Lua section imports")
                    else
                        assert(n==part.n*#g,"Incomplete native section")
                    end
                end
                if not importSection then luaSection(m,layer,part,solid,g) end
                m:SetMaterial(layer-1,part.material)
                sections=sections+#g
                submitted=submitted+1
            end
            total=total+#g
            built=built+1
        end
        if i%40==0 then log("Mesh group "..i.." of "..meshes) end
    end
    log(("Rendered %d material sections in %d components and %d sections (native maps %s, meshes %s)"):
        format(sections,built,submitted,tostring(importMap~=nil),tostring(importSection~=nil)))
    local ok,result=pcall(actorData,bytes,word)
    sourceActor=ok and result or nil
    if not ok then log("Boss visuals unavailable: "..tostring(result)) end
    file:close()
    log("Rendered "..total.." mesh instances, including "..solids.." collision meshes")
    assert(total==6450 and sections==7709,"Unexpected mesh or section count")
    local leaves=0
    for _ in pairs(doors) do leaves=leaves+1 end
    assert(leaves==28,"Unexpected door count")
end

local function dry(p)
    local settings=FindFirstOf("BGWorldSettings")
    if valid(settings) then
        local rain=settings.EnvironmentScreenParticles
        if valid(rain) and desc(rain):find("BP_SP_Rain") then
            p.ScreenParticlesComponent:RemoveScreenParticlesOfType(rain)
            settings.EnvironmentScreenParticles=nil
        end
    end
    local effects=p.EnvironmentalEffectsComponent
    if valid(effects) then effects:ClearPFX() end
    local screen=p.ScreenParticlesComponent
    if valid(screen) then
        for _,name in ipairs({"BP_SP_Rain_HiveCity","BP_SP_Rain"}) do
            local cls=StaticFindObject("/Game/SA/Art/FX/ScreenParticleData/"..name.."."..name.."_C")
            if valid(cls) then screen:RemoveScreenParticlesOfType(cls) end
        end
    end
    for _,c in ipairs(FindAllOf("NiagaraComponent") or {}) do
        if valid(c) then
            local fx=c:GetAsset()
            if valid(fx) and fx:GetFullName():lower():find("ns_fx_rain") then
                c:SetRenderingEnabled(false)
                c:Deactivate()
            end
        end
    end
end
local function build(w)
    render(w)
end
local function spawn(w,tag,b,portal)
    local cls=StaticFindObject("/Game/SA/Blueprints/LevelMechanics/BPEnemySpawner.BPEnemySpawner_C")
    if not valid(cls) then cls=load("/Game/SA/Blueprints/LevelMechanics/BPEnemySpawner.BPEnemySpawner_C") end
    local s=w:SpawnActor(cls,pos(b),rot(b[4]))
    assert(valid(s),"Spawner unavailable")
    s.EnemySelectionTag.TagName=FName(tag)
    -- Keep detached arena spawns active outside the campaign trigger volumes.
    s.bSpawnAwareOfPlayer=true
    s.bExcludeSpawnedEnemiesFromActivationSystem=true
    s.bExcludeSpawnedEnemiesFromSignificance=true
    s.bIgnoreTickets=true
    s.bDontMove=false
    s.bIsNeutral=false
    s.bNeverHostile=false
    s.b360VisionUntilFirstAware=true
    s.bDeafUntilFirstAware=false
    s.bPrioritiseTargetingPlayer=true
    s.bPortalSpawnEnemy=portal
    if portal then
        local path="/Game/SA/Blueprints/NPC/BP_PortalSpawnerBase.BP_PortalSpawnerBase_C"
        local cls=StaticFindObject(path)
        s.PortalSpawnClass=valid(cls) and cls or load(path)
    end
    s:SpawnEnemy()
    return s
end
-- Read each source fixture from the level and its Blueprint defaults. Passing
-- true to SetLightColor converts linear RGB back to the component's sRGB bytes.
local function fixture(w,d,intensity)
    local types={point="PointLight",spot="SpotLight",rect="RectLight"}
    local class=StaticFindObject("/Script/Engine."..types[d.kind])
    local lamp=w:SpawnActor(class,{X=d.x,Y=d.y,Z=Z+d.z},{Pitch=d.pitch,Yaw=d.yaw,Roll=d.roll})
    assert(valid(lamp),"Failed to spawn "..d.kind.." fixture")
    local c=lamp.LightComponent
    c:SetMobility(2)
    c:SetCastShadows(d.shadow)
    c:SetIntensityUnits(d.units)
    c:SetAttenuationRadius(d.radius)
    if d.draw>0 then
        c.MaxDrawDistance=d.draw
        c.MaxDistanceFadeRange=d.fade
    end
    if d.kind=="rect" then
        c:SetSourceWidth(d.width)
        c:SetSourceHeight(d.height)
        c:SetBarnDoorAngle(d.barnAngle)
        c:SetBarnDoorLength(d.barnLength)
    else
        c:SetSourceRadius(d.source)
        c:SetSourceLength(d.length)
        if not d.inverse then
            c.bUseInverseSquaredFalloff=false
            c.LightFalloffExponent=d.falloff
        end
        if d.kind=="spot" then
            c:SetOuterConeAngle(d.outer)
            c:SetInnerConeAngle(d.inner)
        end
    end
    if d.temperature>0 then
        c:SetUseTemperature(true)
        c:SetTemperature(d.temperature)
    end
    c:SetLightColor({R=d.r,G=d.g,B=d.b,A=1},true)
    c:SetIndirectLightingIntensity(d.indirect)
    c:SetIntensity(intensity)
    return c
end

local function beams(w)
    -- These sequel meshes retain the source UVs, pivots and per-vertex
    -- opacity gradient. The native beam material also provides depth fade.
    local host=StaticFindObject("/Script/Engine.StaticMeshActor")
    local base=load("/Game/SA/Art/FX/GenericMaterials/MaterialInstances/MI_GodRayMeshTubeBlue.MI_GodRayMeshTubeBlue")
    local count=0
    for _,group in ipairs(arena.shafts) do
        local path="/Game/SA/Art/FX/Meshes/"..group.mesh.."."..group.mesh
        local mesh=load(path)
        local material
        for _,b in ipairs(group.points) do
            local a=w:SpawnActor(host,pos(b),{Pitch=b[4],Yaw=b[5],Roll=b[6]})
            local c=a.StaticMeshComponent
            c:SetMobility(2)
            c:SetCollisionEnabled(0)
            c:SetCastShadow(false)
            c:SetStaticMesh(mesh)
            c:SetWorldScale3D({X=b[7],Y=b[8],Z=b[9]})
            if not material then
                material=c:CreateDynamicMaterialInstance(0,base,FName("None"))
                for key,value in pairs(group.params) do
                    if key=="color" then material:SetVectorParameterValue(FName("Colour"),value)
                    else material:SetScalarParameterValue(FName(key),value) end
                end
            end
            c:SetMaterial(0,material)
            count=count+1
        end
    end
    log("Mounted "..count.." non-colliding light shafts")
end

local function ambient(w)
    -- The original unbound volume supplies diffuse fill separately from
    -- the individual light actors. Use a level-local volume so it is
    -- destroyed on travel without touching campaign or menu settings.
    local cube=load("/Game/SA/Art/Utility/Textures/T_White_HDR.T_White_HDR")
    assert(desc(cube):find("TextureCube"),"Missing HDR ambient cubemap")
    local volume=w:SpawnActor(StaticFindObject("/Script/Engine.PostProcessVolume"),pos(arena.start),rot())
    assert(valid(volume),"Missing post process volume")
    volume.bEnabled=false
    volume.bUnbound=true
    volume.Priority=7
    local settings=volume.Settings
    settings.AmbientCubemap=cube
    settings.bOverride_AmbientCubemapTint=true
    settings.AmbientCubemapTint=arena.post.tint
    for key,value in pairs(arena.post.settings) do
        settings["bOverride_"..key]=true
        settings[key]=value
    end
    volume.bEnabled=true
    -- Unreal registers the new volume before its priority can be set.
    -- The host's unbound outside pass can otherwise overwrite the arena.
    for _,other in ipairs(FindAllOf("BGPostProcessVolume") or {}) do
        if valid(other) and other.bUnbound and desc(other):find("HiveCity_C:PersistentLevel.BGPostProcessVolume_Outside",1,true) then
            other.bEnabled=false
        end
    end
    log(("Ambient RGB %.3f %.3f %.3f, bloom %.2f, occlusion %.2f"):format(
        settings.AmbientCubemapTint.R,settings.AmbientCubemapTint.G,settings.AmbientCubemapTint.B,
        settings.BloomIntensity,settings.AmbientOcclusionIntensity))
end

-- Procedural surfaces can't use a UE4 lightmap resource. Approximate the
-- diffuse component with broad, non-specular sources. These are estimates
-- of reflected light and should not cast a second set of shadows.
local function bounce(w)
    for _,d in ipairs(arena.bounce) do
        local peak=math.max(d.r,d.g,d.b)
        if peak>0 then
            local lamp=w:SpawnActor(StaticFindObject("/Script/Engine.PointLight"),
                {X=d.x,Y=d.y,Z=d.z+Z},rot())
            local c=lamp.LightComponent
            c:SetMobility(2)
            c:SetCastShadows(false)
            c.bUseInverseSquaredFalloff=false
            c.LightFalloffExponent=2
            c.SpecularScale=0
            c:SetAttenuationRadius(2400)
            c:SetLightColor({R=d.r/peak,G=d.g/peak,B=d.b/peak,A=1},true)
            c:SetIndirectLightingIntensity(0)
            c:SetIntensity(math.min(.7,math.pi*peak))
        end
    end
    log("Lightmap fill regions: "..#arena.bounce)
end

local function purgeBarrier(w)
    local b=arena.barrier
    local plane=load("/Game/SA/Art/Environments/Themes/Generic/Meshes/SM_Plane_Center.SM_Plane_Center")
    local field=load("/Game/SA/Art/FX/Environment/Props/Materials/MI_FX_PurgeDoor.MI_FX_PurgeDoor")
    local barrier=w:SpawnActor(StaticFindObject("/Script/Engine.StaticMeshActor"),pos(b),
        {Pitch=0,Yaw=b[4],Roll=180})
    local c=barrier.StaticMeshComponent
    c:SetMobility(2)
    c:SetCollisionEnabled(0)
    c:SetCastShadow(false)
    c:SetStaticMesh(plane)
    c:SetWorldScale3D({X=1,Y=b[5],Z=b[6]})
    c:SetMaterial(0,field)
    return c
end
local function illuminate(w,owners,s)
    local shadows,animated=0,{}
    for _,d in ipairs(arena.lights) do
        local c=fixture(w,d,d.intensity)
        if d.barrier then
            s.barrier=purgeBarrier(w)
            s.barrierLight=c
        end
        if c.CastShadows then shadows=shadows+1 end
    end
    for i,d in ipairs(arena.accents) do
        local index=d.pattern and (i*17)%#d.pattern+1
        local power=d.intensity*(index and d.pattern[index] or 1)
        local c=fixture(w,d,power)
        if index or owners[d.owner] then
            animated[#animated+1]={data=d,c=c,offset=index and index-1,last=power,prop=owners[d.owner]}
        end
    end
    log(("Arena lights: %d primary, %d shadow casters, %d accents, %d tracked")
        :format(#arena.lights,shadows,#arena.accents,#animated))
    local ok,err=pcall(beams,w)
    if not ok then log("Shafts unavailable: "..tostring(err)) end
    ok,err=pcall(ambient,w)
    if not ok then log("Ambient settings unavailable: "..tostring(err)) end
    ok,err=pcall(bounce,w)
    if not ok then log("Lightmap fill unavailable: "..tostring(err)) end
    return animated
end

-- Advance from the unpaused game clock, with a stable phase per fixture.
-- Outside the source draw distance there is no need to touch a UE component.
local function flicker(s,player)
    if not s.lamps or s.clock<(s.nextLight or 0) then return end
    s.nextLight=(math.floor(s.clock*10)+1)/10
    local x,y,z=player.X,player.Y,player.Z-Z
    for _,lamp in ipairs(s.lamps) do
        local d=lamp.data
        local dx,dy,dz=d.x-x,d.y-y,d.z-z
        if lamp.prop and (not valid(lamp.prop) or lamp.prop.bHidden) then
            if valid(lamp.c) then lamp.c:SetVisibility(false,false) end
            lamp.prop,lamp.offset=nil,nil
        elseif lamp.offset and (d.draw==0 or dx*dx+dy*dy+dz*dz<d.draw*d.draw) then
            local step=math.floor(s.clock/d.rate)+lamp.offset
            local power=d.intensity*d.pattern[1+step%#d.pattern]
            if power~=lamp.last and valid(lamp.c) then
                lamp.c:SetIntensity(power)
                lamp.last=power
            end
        end
    end
    -- The sequel retains the basket material but has no hanging prop class.
    -- Keep the same upright billboard convention as its native sprite props.
    for _,basket in ipairs(s.baskets or {}) do
        local b=basket.point
        local angle=math.deg(math.atan(y-b[2],x-b[1]))
        if math.abs(angle-basket.angle)>.5 and valid(basket.actor) then
            basket.actor:K2_SetActorRotation(rot(angle),true)
            basket.angle=angle
        end
    end
end
-- Approximate the old postprocess depth ramp with the shipping height fog.
local function atmosphere(w)
    local f=campaign.fog
    local actor=FindFirstOf("ExponentialHeightFog")
    if not valid(actor) then
        actor=w:SpawnActor(StaticFindObject("/Script/Engine.ExponentialHeightFog"),pos(arena.start),rot())
    end
    local fog=actor:GetComponentByClass(StaticFindObject("/Script/Engine.ExponentialHeightFogComponent"))
    fog:SetMobility(2)
    fog:SetVolumetricFog(false)
    fog:SetFogHeightFalloff(.001)
    fog:SetStartDistance(f.distance*.07)
    fog:SetFogCutoffDistance(f.skybox)
    fog:SetFogMaxOpacity(f.tint.A)
    fog:SetFogInscatteringColor(f.tint)
    fog:SetFogDensity(-math.log(1-f.tint.A,2)*1000/f.distance)
    log("Fog distance "..f.distance.." opacity "..f.tint.A)
end

local phase="idle"
local character,difficulty,menu
local function active(widget)
    return valid(widget) and widget:IsActivated()
end
local uiRoot="/Game/SA/Blueprints/UI/"
local uiMain=uiRoot.."MainMenu/WB_Main_Menu.WB_Main_Menu_C"
local uiChar=uiRoot.."CharacterSelect/WB_CharacterSelectV2.WB_CharacterSelectV2_C"
local uiDiff=uiRoot.."DifficultySelect/WB_DifficultySelect.WB_DifficultySelect_C"
local click="BndEvt__WB_Main_Menu_W_BG_Button_TestLevel_K2Node_ComponentBoundEvent_9_CommonButtonBaseClicked__DelegateSignature"
local diffClick="BndEvt__WB_DifficultySelect_CommonListView_Difficulty_K2Node_ComponentBoundEvent_4_SimpleListItemEventDynamic__DelegateSignature"
local uiLoading=uiRoot.."LevelLoading/WB_LevelLoading.WB_LevelLoading_C"
local card,cardHook,cardAddress
local function prepareCard()
    cardAddress=nil
    if not card then
        local file=reader("card")
        local bytes,word=stream(file)
        assert(word()==0x31434742,"Wrong loading card header")
        local function field() return bytes(word()) end
        local mode,name,body,image=field(),field(),field(),field()
        file:close()
        card={mode=mode,name=name,body=body,image=image}
    end
    if cardHook then return end
    load(uiLoading)
    local function update(widget)
        local id=widget:GetAddress()
        if cardAddress==id then return end
        local backdrop=widget.Backdrop_LevelLoadingImage
        if not valid(backdrop) or not valid(widget.T_SHeader_LevelName) then return end
        local lib=StaticFindObject("/Script/Engine.Default__KismetRenderingLibrary")
        local tex=lib:ImportBufferAsTexture2D(widget,byteArray(card.image))
        assert(valid(tex),"Could not bind the Horde card")
        backdrop:SetBrushFromTexture(tex,false)
        widget.T_Header_PlanetName:SetText(FText(card.mode))
        widget.T_SHeader_LevelName:SetText(FText(card.name))
        widget.T_Body_LevelDesc:SetText(FText(card.body))
        widget.T_ChapterProgress:SetVisibility(1)
        cardAddress=id
        log("Loading card "..widget.T_SHeader_LevelName:GetText():ToString().." image "..tex:Blueprint_GetSizeX().."x"..tex:Blueprint_GetSizeY())
    end
    local function apply(ctx)
        if phase~="loading" and phase~="playing" then return end
        local ok,err=pcall(update,ctx:get())
        if not ok then log("Card: "..tostring(err)) end
    end
    RegisterHook(uiLoading..":PreConstruct",apply)
    RegisterHook(uiLoading..":ShowContinue",apply)
    cardHook=true
end
local selected,level,travelWorld,travelAt
-- Resource 202 of Boltgun2.exe enables this feature on a normal Steam launch.
local function canTravel()
    local sys=StaticFindObject("/Script/Engine.Default__KismetSystemLibrary")
    local cmd=sys:GetCommandLine():ToString():lower():gsub('"','')
    return (" "..cmd.." "):find("%s%-boltgunhorde%s")~=nil
end
local suspended
local pauseButtons={"Button_SaveGame","Button_LoadGame","Button_Restart",
    "WB_CommonFooterGlyph_QuickSave","WB_CommonFooterGlyph_QuickLoad_1"}
-- Each pause layout has its own container for each campaign collectible.
local campaignStats={"T_StatSecrets","T_StatSeals","T_StatSecrets_1","T_StatSeals_1"}
local function suspendCampaign(gi)
    assert(not suspended,"A campaign state is already suspended")
    local id=gi.CampaignState.CampaignId
    local state={instance=gi:GetAddress(),id={id.A,id.B,id.C,id.D},inputs={},hidden={},layouts={}}
    assert(#state.id==4,"Campaign identifier unavailable")
    suspended=state
    -- Empty campaign IDs have no autosave slot. Keep only a value copy.
    id.A,id.B,id.C,id.D=0,0,0,0
    local actual=gi.CampaignState.CampaignId
    assert(actual.A==0 and actual.B==0 and actual.C==0 and actual.D==0,"Host still has a campaign slot")
    -- Set the source thresholds before UE creates the new player controller
    -- and duplicates the per-action triggers. Never change key mappings.
    for _,prefix in ipairs({"IA_","UI/IA_UI_"}) do
        for _,key in ipairs({"QuickSave","QuickLoad"}) do
            local name=prefix..key
            local action=load("/Game/SA/Input/InputActions/"..name.."."..name:match("[^/]+$"))
            assert(#action.Triggers==1,"Unexpected action triggers for "..name)
            local trigger=action.Triggers[1]
            table.insert(state.inputs,{actor=trigger,threshold=trigger.ActuationThreshold})
            trigger.ActuationThreshold=2
            assert(trigger.ActuationThreshold==2,"Could not suspend "..name)
        end
    end
    log("Campaign slot and four save/load shortcuts suspended")
end
local function resumeCampaign()
    local state=suspended
    if not state then return end
    local gi=H.GetGameInstance()
    if valid(gi) and gi:GetAddress()==state.instance then
        local id=gi.CampaignState.CampaignId
        id.A,id.B,id.C,id.D=table.unpack(state.id)
    end
    for _,input in ipairs(state.inputs) do
        if valid(input.actor) then input.actor.ActuationThreshold=input.threshold end
    end
    for _,item in pairs(state.hidden) do
        if valid(item.widget) then
            item.widget:SetVisibility(item.visibility)
            if item.enabled~=nil then item.widget:SetIsEnabled(item.enabled) end
        end
    end
    for _,layout in pairs(state.layouts) do
        if valid(layout.slot) then
            layout.slot:SetPadding(layout.padding)
            layout.slot:SetVerticalAlignment(layout.alignment)
        end
    end
    suspended=nil
    log("Campaign state and shortcuts restored")
end
local function hideCampaignWidget(widget,disable)
    if not valid(widget) then return end
    local addr=widget:GetAddress()
    if not suspended.hidden[addr] or not valid(suspended.hidden[addr].widget) then
        local item={widget=widget,visibility=widget:GetVisibility()}
        if disable then item.enabled=widget:GetIsEnabled() end
        suspended.hidden[addr]=item
    end
    if disable and widget:GetIsEnabled() then widget:SetIsEnabled(false) end
    if widget:GetVisibility()~=1 then widget:SetVisibility(1) end
end
local function alignPauseButtons(pause)
    if not valid(pause.Button_ResumeGame) then return end
    local box=pause.Button_ResumeGame:GetParent()
    if not valid(box) or not valid(box.Slot) then return end
    local slot=box.Slot
    local addr=slot:GetAddress()
    if not suspended.layouts[addr] or not valid(suspended.layouts[addr].slot) then
        -- Copy the margin values. UE4SS exposes Padding as a live view of the slot.
        local p=slot.Padding
        suspended.layouts[addr]={slot=slot,alignment=slot.VerticalAlignment,
            padding={Left=p.Left,Top=p.Top,Right=p.Right,Bottom=p.Bottom}}
    end
    -- The native 1080-unit overlay has 684 units of buttons above a 150-unit
    -- footer. Pin the first row below the crest, even before Slate's first layout.
    local top=1080-684-150
    if slot.Padding.Top~=top then
        local p=suspended.layouts[addr].padding
        slot:SetPadding({Left=p.Left,Top=top,Right=p.Right,Bottom=p.Bottom})
    end
    if slot.VerticalAlignment~=1 then slot:SetVerticalAlignment(1) end -- VAlign_Top
end
local function layoutPause(pause)
    for _,name in ipairs(pauseButtons) do hideCampaignWidget(pause[name],true) end
    for _,name in ipairs(campaignStats) do
        local value=pause[name]
        if valid(value) then hideCampaignWidget(value:GetParent()) end
    end
    alignPauseButtons(pause)
end
local pauseHook
local function preparePause()
    if pauseHook then return end
    local path=uiRoot.."Pause/WB_Pause.WB_Pause_C"
    load(path)
    -- Apply before the first paint. Cached menus also get checked on activation.
    RegisterHook(path..":Construct",function(ctx)
        if not suspended then return end
        local ok,err=pcall(layoutPause,ctx:get())
        if not ok then log("Pause layout: "..tostring(err)) end
    end)
    pauseHook=true
end
local function guardPause()
    if not suspended then return end
    for _,pause in ipairs(FindAllOf("WB_Pause_C") or {}) do
        if active(pause) then layoutPause(pause) end
    end
end
local session
local results={}
local deathUI=uiRoot.."Death/WB_Death.WB_Death_C"
local restartEvent="BndEvt__WB_Death_Button_RestartLevel_K2Node_ComponentBoundEvent_5_CommonButtonBaseClicked__DelegateSignature"
local deathHook=false
local function layoutDeath(widget,real)
    if not session or not suspended then return end
    hideCampaignWidget(widget.Button_LoadLastSave,true)
    if not real or not active(widget) then return end
    if session.deathMenu~=widget:GetAddress() then
        results.clear(session)
        session.deathMenu=widget:GetAddress()
        session.resultFocus=nil
        local ok,panel=pcall(results.create,widget,session,real)
        if ok then session.panel=panel else log("Game Over stats: "..tostring(panel)) end
    end
    local button=widget.Button_RestartLevel
    if not session.panel and not session.resultFocus and valid(button) then
        session.resultFocus=true
        button:SetUserFocus(H.GetPlayerController())
        log("Game Over awaiting selection")
    end
end
local function prepareDeath()
    if deathHook then return end
    load(deathUI)
    RegisterHook(deathUI..":Construct",function(ctx)
        if not suspended or not session then return end
        local ok,err=pcall(layoutDeath,ctx:get())
        if not ok then log("Game Over layout: "..tostring(err)) end
    end)
    RegisterHook(deathUI..":"..restartEvent,function(ctx)
        if phase~="defeated" or not session or not suspended then return end
        if session.deathMenu and ctx:get():GetAddress()~=session.deathMenu then return end
        -- The button already calls RestartCurrentLevel. Keep campaign saves
        -- suspended across travel and let the new pawn start a fresh round.
        log("Restarting Horde as "..selected.." difficulty "..level)
        results.clear(session)
        travelWorld=session.world
        travelAt=H.GetGameplayStatics():GetRealTimeSeconds(H.GetWorld())
        session,sourceActor,cardAddress=nil,nil,nil
        phase="loading"
    end)
    deathHook=true
end
local hooked=false
local enabled
local function installMenu()
    if enabled==nil then enabled=canTravel() end
    if not enabled then return end
    local main=FindFirstOf("WB_Main_Menu_C")
    if not valid(main) then return end
    if not hooked then
        load(uiChar)
        load(uiDiff)
        RegisterHook(uiMain..":"..click,function(self)
            if phase=="idle" and canTravel() then phase="openCharacter" end
        end)
        for _,choice in ipairs({{"KBAM_MalumSelect",3,"Malum"},{"KBAM_NyraSelect",2,"Nyra"},
                                {"Malum",12,"Malum"},{"Nyra",11,"Nyra"}}) do
            local event="BndEvt__WB_CharacterSelectV2_Button_"..choice[1]..
                "_K2Node_ComponentBoundEvent_"..choice[2].."_CommonButtonBaseClicked__DelegateSignature"
            RegisterHook(uiChar..":"..event,function(self)
                if phase=="character" and valid(character) and self:get():GetAddress()==character:GetAddress() then
                    selected="Boltgun.Player.Character."..choice[3]
                    phase="openDifficulty"
                end
            end)
        end
        RegisterHook(uiDiff..":"..diffClick,function(self,item)
            if phase=="difficulty" and valid(difficulty) and self:get():GetAddress()==difficulty:GetAddress() then
                level=item:get()["Difficulty Level"]
                phase="travel"
            end
        end)
        hooked=true
    end
    if menu~=main:GetAddress() or main.W_BG_Button_TestLevel:GetVisibility()==1 then
        menu=main:GetAddress()
        local button=main.W_BG_Button_TestLevel
        button:SetButtonText(FText("HORDE MODE"))
        button:SetVisibility(4)
        button:SetIsEnabled(true)
        log("Main menu: "..button.ButtonText:ToString().." active "..tostring(main:IsActivated()))
    end
end
local function frontend(w)
    if phase=="idle" then installMenu()
    elseif phase=="openCharacter" then
        character=H.GetPlayerController():GetHUD():OpenMenu(load(uiChar),true)
        assert(valid(character),"Character menu unavailable")
        phase="character"
    elseif phase=="openDifficulty" then
        H.GetGameInstance():SetSelectedCharacter({TagName=FName(selected)})
        difficulty=H.GetPlayerController():GetHUD():OpenMenu(load(uiDiff),true)
        assert(valid(difficulty),"Difficulty menu unavailable")
        phase="difficulty"
    elseif phase=="difficulty" and not active(difficulty) then
        phase=active(character) and "character" or "idle"
    elseif phase=="character" and not active(character) then
        phase="idle"
    elseif phase=="travel" then
        if not canTravel() then phase="idle" menu=nil return end
        assert(type(level)=="number" and level>=0 and level<=3,"Invalid difficulty")
        local gi=H.GetGameInstance()
        gi:SetSelectedCharacter({TagName=FName(selected)})
        FindFirstOf("BGDifficultySubsystem"):SetCurrentDifficultyLevel(level)
        local ok,err=pcall(prepareCard)
        if not ok then log("Loading card unavailable: "..tostring(err)) end
        ok,err=pcall(preparePause)
        if not ok then log("Using pause activation fallback: "..tostring(err)) end
        prepareDeath()
        phase="loading"
        travelWorld=w:GetAddress()
        travelAt=H.GetGameplayStatics():GetRealTimeSeconds(w)
        H.GetPlayerController():GetHUD():CloseAllMenus()
        log("Starting arena as "..selected.." difficulty "..level)
        suspendCampaign(gi)
        -- Absolute travel clears any previous LevelType=1 (Level Select).
        -- The campaign transition path always allocated a host autosave.
        H.GetGameplayStatics():OpenLevel(w,FName("/Game/SA/Maps/Campaign/HiveCity/HiveCity_C/HiveCity_C"),true,"")
    end
end

-- The original map starts one purge at the beginning of the session.
-- Use the sequel's own sound bank and music manager for its native cues.
local function commonLibrary()
    return StaticFindObject("/Script/Boltgun.Default__BGCommonUtilityLibrary")
end
local function nativeCue(w,name)
    local cue=commonLibrary():GetSoundCue(w,FName(name))
    assert(valid(cue),"Missing sound "..name)
    local a=H.GetGameplayStatics():SpawnSound2D(w,cue,1,1,0,nil,false,true)
    assert(valid(a) and a:IsPlaying(),"Unable to play "..name)
    log("Playing "..name)
end
local function music(w,key)
    local lib=commonLibrary()
    local name=FName(key)
    assert(valid(lib:GetSoundCue(w,name)),"Unavailable music "..key)
    lib:TriggerSpecificMusic(w,name,true)
    log("Horde music "..key)
end
local function protect(fn,...)
    local ok,why=pcall(fn,...)
    if not ok then log("Audio: "..tostring(why)) end
    return ok
end

-- W_UI_17_Level_Complete_Horde uses the same counters as the live HUD.
-- Keep values independent of the pawn, which can disappear before WB_Death.
function results.snapshot(s)
    local difficulties={"Difficulty1","Difficulty2","Difficulty3","DIFFICULTY_NAME_EXTREME"}
    local kills=s.kills or 0
    -- A simultaneous kill can land between the last combat tick and death.
    for _,a in ipairs(s.active or {}) do
        if not a.possessed and valid(a.bot) and a.bot:IsDead() then kills=kills+1 end
    end
    return {s.index,elapsed(s),kills,labels[difficulties[(s.level or level)+1]]}
end
function results.value(i,total,alpha)
    if i==4 then return alpha>=1 and total:upper() or "" end
    if i==2 then
        local cs=math.floor(total*alpha*100+1e-6)
        return ("%02d:%02d.%02d"):format(cs//6000,cs//100%60,cs%100)
    end
    local n=tostring(math.floor(total*alpha))
    return (n:reverse():gsub("(%d%d%d)","%1,"):reverse():gsub("^,",""))
end
function results.clear(s)
    local ui=s and s.panel
    if not ui then return end
    s.panel=nil
    if valid(ui.buttons) then ui.buttons:SetVisibility(ui.visibility) end
    if valid(ui.root) then ui.root:RemoveFromParent() end
end
function results.create(widget,s,real)
    local canvas=widget.Backdrop_PlaceholderDeathRedOverlay:GetParent()
    local tree=widget.Button_RestartLevel:GetOuter()
    local function make(kind)
        return StaticConstructObject(StaticFindObject("/Script/UMG."..kind),tree)
    end
    local buttons=widget.Button_RestartLevel:GetParent()
    local ui={widget=widget,buttons=buttons,visibility=buttons:GetVisibility(),rows={},
              stage=1,start=real+2.5,values=s.final,root=make("ScaleBox")}
    local function fit(box)
        box:SetStretch(2) -- ScaleToFit
        box:SetStretchDirection(1) -- DownOnly
    end
    fit(ui.root)
    ui.root:SetVisibility(3)
    local size=make("SizeBox")
    size:SetWidthOverride(996)
    size:SetHeightOverride(640)
    local center=ui.root:AddChild(size)
    center:SetHorizontalAlignment(2)
    center:SetVerticalAlignment(2)
    local body=make("CanvasPanel")
    size:AddChild(body)
    local function place(o,x,y,w,h)
        local slot=body:AddChildToCanvas(o)
        slot:SetPosition({X=x,Y=y})
        slot:SetSize({X=w,Y=h})
    end
    local function gradient(i)
        local name="MM_UMG_FontGradient"..i
        return load("/Game/SA/UI/Fonts/"..name.."."..name)
    end
    local ivory,gold=gradient(1),gradient(2)
    local function text(str,x,y,width,height,pt,align,material)
        local t=make("TextBlock")
        t:SetFont(widget.T_Header_YouDied.Font)
        t.Font.Size=pt
        t.Font.FontMaterial=material
        t:SetColorAndOpacity({SpecifiedColor={R=1,G=1,B=1,A=1},ColorUseRule=0})
        t:SetShadowColorAndOpacity({R=0,G=0,B=0,A=.9})
        t:SetShadowOffset({X=2,Y=3})
        t:SetText(FText(str))
        local fitText=make("ScaleBox")
        fit(fitText)
        local slot=fitText:AddChild(t)
        slot:SetHorizontalAlignment(align)
        slot:SetVerticalAlignment(2)
        place(fitText,x,y,width,height)
        return t
    end
    text(label("EndFail"):upper(),0,0,996,136,80,2,ivory)
    -- Reuse the backing and metal edges already mounted for the Horde HUD.
    if s.ui then
        for i,b in ipairs({{157,462},{150,16},{611,16}}) do
            local image=make("Image")
            image:SetBrush(s.ui.images[i].Brush)
            place(image,0,b[1],996,b[2])
        end
    end
    local captions={label("RoundReached"),label("TimeElapsed"),label("EnemiesKilled"),labels.Difficulty}
    assert(captions[4] and s.final[4],"Missing Horde difficulty labels")
    for i,name in ipairs(captions) do
        local y=180+(i-1)*106
        text(name:upper(),42,y,444,100,55,1,ivory)
        ui.rows[i]=text("",510,y,444,100,55,3,gold)
    end
    -- Keep the sequel's native button column, input routing and footer.
    local slot=canvas:AddChildToCanvas(ui.root)
    slot:SetAnchors({Minimum={X=0,Y=0},Maximum={X=1,Y=1}})
    slot:SetOffsets({Left=648,Top=40,Right=40,Bottom=40})
    slot:SetZOrder(1)
    log(("Horde results: round %d, time %s, kills %d, %s"):format(
        s.final[1],results.value(2,s.final[2],1),s.final[3],s.final[4]))
    return ui
end

-- W_UI_17_Level_Complete_Horde calls Complete Current Stage on each
-- OnKeyDown or OnMouseButtonDown, even during a delay. WB_Death pauses
-- world time, so use real time for the reveal.
results.duration={.5,1.5,1,1,.5}
function results.menu(ui)
    ui.done=true
    ui.buttons:SetVisibility(ui.visibility)
    ui.widget.Button_QuitMenu:SetUserFocus(H.GetPlayerController())
    log("Game Over awaiting selection")
end
function results.advance(ui,real,skip,play,down)
    if ui.done then return end
    if ui.waitRelease then
        if not down then results.menu(ui) end
        return
    end
    if not ui.open then
        ui.open=true
        play("UI_LevelCompleteScreenOpen")
        ui.buttons:SetVisibility(2) -- Hidden, preserving the native footprint
    end
    while skip or real>=ui.start do
        local i=ui.stage
        local duration=results.duration[i]
        local alpha=skip and 1 or math.min(1,(real-ui.start)/duration)
        if i==5 then
            if alpha<1 then return end
            play("UI_MissionStatsGenericHit_Cue")
            -- CommonUI can activate the focused button on release. Don't
            -- hand it the same click or confirm that finished the reveal.
            if skip or (down and ui.skipped) then ui.waitRelease=true
            else results.menu(ui) end
            return
        end
        local value=results.value(i,ui.values[i],alpha)
        if ui.last~=value then
            ui.rows[i]:SetText(FText(value))
            ui.last=value
        end
        if alpha<1 then
            if i==2 or i==3 then
                local tick=math.floor(alpha*(i==2 and 20 or 15))
                if tick~=ui.tick then play("UI_MissionCounter_Cue") ui.tick=tick end
            end
            return
        end
        play("UI_MissionStatsGenericHit_Cue")
        ui.stage,ui.tick,ui.last=i+1,nil,nil
        ui.start=(skip and real or ui.start+duration)+.5
        if skip then ui.skipped=true return end
    end
end
function results.input(ui)
    if ui.poll==nil then ui.poll=package.loadlib(bridge,"results_input") or false end
    if ui.poll then
        local state=ui.poll("pressed","held","released")
        -- Ignore keys held through death or while returning to the window.
        local skip=ui.primed and state=="pressed"
        ui.primed=state~=nil
        return skip,state=="held" or state=="pressed"
    end
    -- A previous helper can still be loaded until the game restarts.
    local controller=H.GetPlayerController()
    local pressed=valid(controller) and controller:WasInputKeyJustPressed({KeyName=FName("AnyKey")})
    local skip=pressed and not ui.pressed
    ui.pressed=pressed
    return skip,pressed
end
function results.update(s,w,real)
    local ui=s.panel
    if not ui or ui.done or not active(ui.widget) then return end
    local skip,down=results.input(ui)
    if not down then ui.skipped=nil end
    results.advance(ui,real,skip,function(key)
        if s.audio then protect(nativeCue,w,key) end
    end,down)
end
local function closeEffects(s)
    if s and s.effects then
        s.effects:close()
        s.effects=nil
    end
end
local function setEffect(s,code)
    if not s.effects then return false end
    local a=s.audioSettings
    local gain=valid(a) and math.floor(255*math.min(1,math.max(0,a.MasterVolume*a.UIVolume))+.5) or 0
    if code==0 and gain==s.gain then return true end
    s.gain=gain
    if not s.effects:write(string.char(code,gain)) or not s.effects:flush() then
        closeEffects(s)
        log("Lost the UI sound helper")
        return false
    end
    if code>=1 and code<=3 then log("Playing Horde UI cue "..code.." gain "..gain) end
    return true
end
local function startEffects(s)
    s.audioSettings=FindFirstOf("BGGameUserSettings")
    assert(valid(s.audioSettings) and type(s.audioSettings.UIVolume)=="number","No UI volume")
    local file=reader("effects")
    file:setvbuf("no")
    if file:read(4)~="BGS1" then file:close() error("No UI sound playback") end
    s.effects=file
    assert(setEffect(s,0),"Cannot connect to UI sound helper")
end
local function syncAudio(s,paused)
    if not s.effects then return end
    if s.audioPaused~=paused then
        s.audioPaused=paused
        setEffect(s,paused and 4 or 5)
    elseif s.clock>=(s.checkGain or 0) then
        s.checkGain=s.clock+.5
        setEffect(s,0)
    end
end
local function stopAudio(s,w)
    closeEffects(s)
    if s and s.music and valid(w) and s.world==w:GetAddress() then
        s.music=nil
        protect(function() commonLibrary():ClearMusicTriggers(w,true) end)
    end
end
local function eventAudio(s,w,event)
    if not s.audio then return end
    if event=="begin" then
        -- The external UI voice does not inherit the engine's audio flag.
        local sys=StaticFindObject("/Script/Engine.Default__KismetSystemLibrary")
        if valid(sys) and (" "..sys:GetCommandLine():ToString():lower().." "):find(" -nosound ",1,true) then
            s.audio=false
            return
        end
        protect(startEffects,s)
        protect(nativeCue,w,"PurgeModeStingerStart_Cue")
        s.music=protect(music,w,"MUS_HordeMode_CombatFormidable")
    elseif event=="countdown" then
        local boss=campaign.rounds[s.index].boss
        if not setEffect(s,boss and 2 or 1) then protect(nativeCue,w,"UI_MissionCounter_Cue") end
    elseif event=="cleared" then
        if not setEffect(s,3) then protect(nativeCue,w,"UI_MissionStatsGenericHit_Cue") end
    elseif event=="complete" then
        protect(nativeCue,w,"PurgeModeStingerComplete_Cue")
        if s.music then
            protect(function() commonLibrary():ClearMusicTriggers(w,true) end)
            s.music=nil
        end
    end
end
local function choose(wave)
    local queue={}
    local budget=wave.budget
    for _,e in ipairs(wave.enemies) do
        for i=1,e.units do queue[#queue+1]=e.tag end
    end
    while budget>0 do
        local sum=0
        for _,e in ipairs(wave.enemies) do
            if e.units==0 and e.cost<=budget then sum=sum+e.weight end
        end
        if sum==0 then break end
        local target=math.random()*sum
        for _,e in ipairs(wave.enemies) do
            if e.units==0 and e.cost<=budget then
                target=target-e.weight
                if target<=0 then
                    queue[#queue+1]=e.tag
                    budget=budget-e.cost
                    break
                end
            end
        end
    end
    return queue
end

-- The shipping navigation mesh belongs to the host map. Build a shared path
-- back to the player on our own set of connected walkable surfaces.
local grid={}
local cellSize=640
local function cell(x,y) return math.floor(x/cellSize)*1000+math.floor(y/cellSize) end
for i,n in ipairs(arena.nodes) do
    local k=cell(n[1],n[2])
    grid[k]=grid[k] or {}
    table.insert(grid[k],i)
end
local cellOrder={0,-1,1}
local function nearest(p,hops,offset)
    -- A bot's position is a reflected UE vector. Read each coordinate once.
    local x,y,z=p.X,p.Y,p.Z-Z-(offset or 135)
    local key=cell(x,y)
    local fx,fy=x%cellSize,y%cellSize
    local nodes=arena.nodes
    local best,score,bestKey=nil,math.huge,math.huge
    -- Search the current cell first. Distance to the nearest edge or corner
    -- bounds every candidate in a neighboring cell, regardless of elevation.
    for _,dx in ipairs(cellOrder) do
        local u=dx<0 and fx or dx>0 and cellSize-fx or 0
        if u*u<=score then
            for _,dy in ipairs(cellOrder) do
                local k=key+dx*1000+dy
                local bucket=grid[k]
                local v=dy<0 and fy or dy>0 and cellSize-fy or 0
                if bucket and u*u+v*v<=score then
                    for j=1,#bucket do
                        local i=bucket[j]
                        local a=nodes[i]
                        local vx,vy,vz=x-a[1],y-a[2],z-a[3]
                        local d=vx*vx+vy*vy+2*vz*vz
                        -- Ties keep the old column-major order, then insertion order.
                        if (d<score or (d==score and k<bestKey)) and (not hops or hops[i]) then
                            best,score,bestKey=i,d,k
                        end
                    end
                end
            end
        end
    end
    return best
end
local function flow(s,target)
    if not target or target==s.target then return end
    s.target=target
    local blocked={}
    for id,nodes in pairs(arena.gates or {}) do
        if doors[id] and not doors[id].passable then
            for _,i in ipairs(nodes) do blocked[i]=true end
        end
    end
    local hops={[target]=0}
    local q={target}
    local previous={[target]=target}
    local head=1
    while q[head] do
        local ix=q[head]
        local n=arena.nodes[ix]
        for j=4,#n do
            local k=n[j]
            if not previous[k] and not blocked[k] then
                hops[k]=hops[ix]+1
                previous[k]=ix
                q[#q+1]=k
            end
        end
        head=head+1
    end
    s.route,s.hops=previous,hops
end


-- Give the native controller a short straight segment rather than a path
-- query against the host level. Follow a few grid edges where they agree.
local function waypoint(s,n)
    if not n or not s.route or not s.route[n] or n==s.target then return end
    local nextId=s.route[n]
    local origin=arena.nodes[n]
    local b=arena.nodes[nextId]
    local dx,dy=b[1]-origin[1],b[2]-origin[2]
    for i=1,2 do
        if nextId==s.target then break end
        local after=arena.nodes[s.route[nextId]]
        if after[1]-b[1]~=dx or after[2]-b[2]~=dy or math.abs(after[3]-b[3])>100 then break end
        nextId=s.route[nextId]
        b=after
    end
    return b,nextId
end

local function steer(s)
    for _,a in ipairs(s.active) do
        if a.direction and valid(a.bot) then
            -- Attacks can start between two navigation updates.
            if valid(a.attack) and a.attack:IsAttacking() then
                a.direction=nil
                a.walking=false
            else
                a.bot:AddMovementInput(a.direction,1,true)
            end
        end
    end
end

-- The native awareness state machine requests a return to the campaign
-- navmesh before it can enter AttackStages. Supply the equivalent answer
-- from this scene's walkable graph only for NPCs registered in this run.
-- Directional sprite frames are selected from the actor's yaw. Face the
-- direction of travel for a walk, yielding immediately to attack targeting.
local function faceTravel(a)
    if not a.walking or a.fly then return false end
    local bot=a.bot
    if bot:GetActiveStateName_Aware():ToString()~="Base" or
            bot.ActiveAnimationSequenceName:ToString()~="Movement" then return false end
    local v=bot:GetVelocity()
    if v.X*v.X+v.Y*v.Y<=45^2 then return false end
    bot:K2_SetActorRotation(rot(math.deg(math.atan(v.Y,v.X))),false)
    return true
end
local navHooks=false
local function bindNavigation()
    if navHooks then return end
    local function onGraph(context)
        if not session or (phase~="playing" and phase~="complete") then return end
        local entry=session.agents[context:get():GetAddress()]
        if entry and entry.onGraph then return true end
    end
    local base="/Script/Boltgun.BGNonPlayableCharacterBase:"
    RegisterHook(base.."IsOnNavMesh",function() end,onGraph)
    RegisterHook(base.."IsMoveToNavMeshComplete",function() end,onGraph)
    -- Path following is idle during manual steering. Let the state machine
    -- see actual locomotion even between the controller's path requests.
    RegisterHook(base.."IsMoving",function() end,function(context)
        if not session or (phase~="playing" and phase~="complete") then return end
        local a=session.agents[context:get():GetAddress()]
        if a and a.walking then return true end
    end)
    -- Base requests Idle on every update even during external movement.
    -- Its native "already playing" check compares only the sequence name.
    -- Match that check for this one call, then restore the name. Keeping
    -- the live sequence intact lets the renderer advance its own frames.
    RegisterHook(base.."TryPlayIdleAnimation",function(context)
        if not session or (phase~="playing" and phase~="complete") then return end
        local bot=context:get()
        local a=session.agents[bot:GetAddress()]
        if a and a.walking and bot.ActiveAnimationSequenceName:ToString()=="Movement"
                and bot:GetActiveStateName_Aware():ToString()=="Base" then
            bot.ActiveAnimationSequenceName="Idle"
            a.restoreWalk=true
        end
    end,function(context)
        if not session then return end
        local bot=context:get()
        local a=session.agents[bot:GetAddress()]
        if a and a.restoreWalk then
            a.restoreWalk=nil
            if bot.ActiveAnimationSequenceName:ToString()=="Idle" then
                bot.ActiveAnimationSequenceName="Movement"
            end
        end
    end)
    RegisterHook(base.."FaceTargetOrPlayer",function() end,function(context)
        if not session or (phase~="playing" and phase~="complete") then return end
        local entry=session.agents[context:get():GetAddress()]
        if entry then faceTravel(entry) end
    end)
    navHooks=true
end
local function animateEnemy(a,t)
    local bot=a.bot
    local state=bot:GetActiveStateName_Aware():ToString()
    local seq=bot.ActiveAnimationSequenceName:ToString()
    local attack=state:find("Attack") or seq:lower():find("attack")
    local v=bot:GetVelocity()
    local moving=v.X*v.X+v.Y*v.Y+(a.fly and v.Z*v.Z or 0)>45^2
    -- Some native attacks continue after the state changes back to Base.
    -- Never drive a retreat towards its target or interrupt a Screamer dive.
    local busy=bot:IsBehaviourLocked() or bot:GetDontMove() or bot:IsFlinched() or attack or state=="Taunt"
        or state=="Flee From Target" or seq:find("^Taunt") or seq:find("^LampreyBite")
        or (valid(a.attack) and a.attack:IsAttacking())
    a.walking=moving and not busy
    if t>=(a.inspectAt or 0) then
        a.inspectAt=t+2
        if (not a.sawAttack and attack) or not a.seenMovement then
            log(("AI %s state %s sequence %s target %s visible %s moving %s yaw %.0f"):format(
                bot:GetFName():ToString(),state,seq,tostring(bot:HasValidAttackTarget()),
                tostring(a.visible),tostring(moving),bot:K2_GetActorRotation().Yaw))
            if attack then a.sawAttack=true end
            if moving and seq:lower():find("mov") then a.seenMovement=true end
        end
    end
    if busy then return true end
    if t>=(a.faceAt or 0) then
        a.faceAt=t+.12
        if moving and (seq:find("^Idle") or seq=="") then
            bot:TryPlayAnimationSequence("Movement",false,0,false)
        elseif not moving and seq=="Movement" then
            bot:TryPlayIdleAnimation()
        end
        if not faceTravel(a) then bot:FacePlayer(true) end
    end
    return false
end
-- Both UEHelpers.GetWorld and GetPlayer scan the controller list. Reuse the
-- active run's controller and read its current pawn each tick. Travel and the
-- death screen must discover the new world independently.
local function activeController()
    if not session or (phase~="playing" and phase~="complete") then return end
    if valid(session.controller) then return session.controller end
    local controller=H.GetPlayerController()
    session.controller=valid(controller) and controller or nil
    return session.controller
end

-- Use the current camera, including pitch, zoom and aspect ratio. Keep a
-- margin around the screen edge for the enemy's body and short camera turns.
local function currentView(w)
    local camera=(activeController() or H.GetPlayerController()).PlayerCameraManager
    local mathLib=StaticFindObject("/Script/Engine.Default__KismetMathLibrary")
    local layout=StaticFindObject("/Script/UMG.Default__WidgetLayoutLibrary")
    local viewport=layout:GetViewportSize(w)
    assert(viewport.X>0 and viewport.Y>0,"Camera viewport unavailable")
    local angle=camera:GetCameraRotation()
    local half=math.tan(math.rad(math.min(165,camera:GetFOVAngle()+8)*.5))
    return {eye=camera:GetCameraLocation(),forward=mathLib:GetForwardVector(angle),
            right=mathLib:GetRightVector(angle),up=mathLib:GetUpVector(angle),
            horizontal=half,vertical=half*viewport.Y/viewport.X}
end
local function inView(view,b,radius)
    if not view then return true end
    local x,y,z=b[1]-view.eye.X,b[2]-view.eye.Y,b[3]+Z-view.eye.Z
    local function dot(v) return x*v.X+y*v.Y+z*v.Z end
    local depth=dot(view.forward)+radius
    return depth>0 and math.abs(dot(view.right))<=depth*view.horizontal+radius
                   and math.abs(dot(view.up))<=depth*view.vertical+radius
end
local function spawnPoint(s,points,player,fly,view,preferred,radius)
    -- The UE4 point is the center of a search box high above the floor.
    -- UE5's BPEnemySpawner adds the scaled capsule half-height itself.
    -- Supply a floor position from the reachable graph, with 2 cm clearance.
    local choice,score,slot,visible=nil,math.huge
    radius=radius or 200
    local start=s.cursor
    local count=#points
    local function consider(marker,ix)
        local point,cost=marker,0
        if not fly then
            local n=nearest(pos(marker),s.hops,200)
            if not n then return end
            local node=arena.nodes[n]
            local shift=(marker[1]-node[1])^2+(marker[2]-node[2])^2+(marker[3]-200-node[3])^2
            point={node[1],node[2],node[3]+2,marker[4]}
            cost=shift+math.max(0,(s.hops and s.hops[n] or 0)-36)*5000
        end
        if ix==0 then cost=-1 end
        local d=(point[1]-player.X)^2+(point[2]-player.Y)^2
        local seen=inView(view,point,radius)
        if d<1050^2 then cost=cost+1e10 end
        if seen then cost=cost+1e9 end
        if s.used and s.used[marker] and s.clock-s.used[marker]<2 then cost=cost+1e8 end
        if cost<score then choice,score,slot,visible=point,cost,ix,seen end
    end
    if preferred then consider(preferred,0) end
    for attempt=1,count do
        local ix=(start+attempt-1)%count+1
        consider(points[ix],ix)
        if score<130^2 then break end
    end
    if not choice then return nil end
    if slot>0 then s.cursor=slot end
    s.used=s.used or {}
    s.used[points[slot] or preferred]=s.clock
    return choice,visible
end
local canRaise={AspiringChampion=true,TacticalMarine=true,Terminator=true,CultistSergeant=true,
    HeavyStubberCultist=true,PlasmaGunCultist=true,Flamer=true,ExaltedFlamer=true,
    PlagueToad=true,LesserPlagueToad=true}
local hosts={AutogunCultist=true,CultistSergeant=true,HeavyStubberCultist=true,PlasmaGunCultist=true}
local demons={"Tzeentch.PinkHorror","Tzeentch.Flamer","Tzeentch.BlueHorror",
              "Nurgle.LesserPlagueToad","Nurgle.Nurgling"}
local function possessible(a,here)
    if not a.job or not hosts[a.job.tag:match("[^.]+$")] or not valid(a.bot) or a.bot:IsDead() then return false end
    local p=a.bot:K2_GetActorLocation()
    return (p.X-here.X)^2+(p.Y-here.Y)^2+(p.Z-here.Z)^2<=1500^2
end
local function nearBody(loc,b)
    return (loc.X-b[1])^2+(loc.Y-b[2])^2+(loc.Z-Z-b[3])^2<=10000^2
end
-- Damage-triggered teleport uses a rolling eight-second window. One large
-- hit cannot trigger a second escape once its ten-second cooldown expires.
local function escapeDue(a,t,hp)
    local history=a.damageWindow
    while #history>0 and t-history[1].time>8 do table.remove(history,1) end
    if a.lastHP and a.lastHP>hp then
        history[#history+1]={time=t,damage=a.lastHP-hp}
    end
    a.lastHP=hp
    if t<(a.damagedAt or 0) then return false end
    local damage=0
    for _,change in ipairs(history) do damage=damage+change.damage end
    return damage>=a.bot.MaxHealth*.15
end
local function spawnEffect(w,point,path)
    local lib=StaticFindObject("/Script/Niagara.Default__NiagaraFunctionLibrary")
    local fx=load("/Game/SA/Art/FX/"..path.."."..path:match("[^/]+$"))
    local comp=lib:SpawnSystemAtLocation(w,fx,point,rot(),{X=1,Y=1,Z=1},true,true,0,false)
    assert(valid(comp),"No effect for "..path)
end
-- The host encounter manager has no arena at this elevation. Project only
-- teleport-safe ground zones onto the connected floor, keeping each landing
-- inside its authored radius. Reserve a landing while it is telegraphed.
local moves={}
-- Match only the local pawn's attacks. The two games differ in case and
-- trailing nonbreaking spaces. Leave unrelated attacks and class defaults
-- alone. The two arena actions below have to use our floor graph.
function moves.configure(s,a)
    local timing=arena.attackTiming[a.kind]
    if not timing then return end
    -- A difficulty child can inherit individual timers from its parent.
    local overrides=s.level==0 and timing.easy or s.level==3 and timing.extreme
    local data={}
    for _,settings in ipairs({timing.base,overrides or nil}) do
        for name,value in pairs(settings) do
            data[name:lower():gsub("[^a-z0-9]","")]=value
        end
    end
    local transfer=a.kind=="Terminator" and "teleport" or a.kind=="LordOfChange" and "flytoposition"
    if transfer and data[transfer] then
        a.warpCooldown=data[transfer]
        a.warpAt=s.clock+a.warpCooldown
    end
    a.attack.AttackDataConfig:ForEach(function(_,entry)
        local cfg=entry:get()
        local name=cfg.AttackName:ToString():lower():gsub("[^a-z0-9]","")
        local value=data[name]
        if value~=nil then
            if value==false or name==transfer then
                cfg.bIsEnabled=false
            else
                cfg.CooldownTime=value
            end
        end
    end)
end
function moves.destination(s,here)
    local candidates={}
    for _,zone in ipairs(arena.teleports) do
        local b=arena.nodes[nearest(pos(zone),s.hops,0)]
        if b and math.abs(b[3]-zone[3])<80 and (b[1]-zone[1])^2+(b[2]-zone[2])^2<=zone.radius^2
            and (here.X-b[1])^2+(here.Y-b[2])^2>1200^2 then
            local free=true
            for _,other in ipairs(s.active) do
                if (other.transit and other.transit.goal==b) or (other.cast and other.cast.warp==b) then
                    free=false break
                end
            end
            if free then candidates[#candidates+1]=b end
        end
    end
    if #candidates>0 then return candidates[math.random(#candidates)] end
end
function moves.sound(w,point,folder,key)
    local path="/Game/Audio/ImplementedAssets/Enemies/"..folder.."/"..key.."/"..key.."_Cue"
    local cue=load(path.."."..key.."_Cue")
    H.GetGameplayStatics():SpawnSoundAtLocation(w,cue,point,rot(),1,1,0,nil,nil,true)
end
function moves.restore(a)
    local bot,d=a.bot,a.transit
    if not d then return end
    if valid(bot) then
        bot:SetActorHiddenInGame(false)
        bot:SetActorEnableCollision(true)
        if not bot:IsDead() then
            bot.CharacterMovement:SetMovementMode(d.mode,0)
            bot:UnlockEnemyBehaviour()
        end
    end
    a.transit=nil
    a.sample=nil
    a.stuck=0
end
function moves.warp(s,a,w,player,here,distance)
    local bot,t,d=a.bot,s.clock,a.transit
    local flight=a.kind=="LordOfChange"
    local effect=flight and "Enemies/LordOfChange/NS_FX_FeathersBoom" or "Player/Weapons/HandGrenades/NS_VortexTeleport"
    if not d then
        if distance>(flight and 6000 or 10000) then return false end
        local goal=moves.destination(s,here)
        if not goal then a.warpAt=t+2 return false end
        a.warpAt=t+a.warpCooldown
        d={start=t,goal=goal,mode=bot.CharacterMovement.MovementMode,
           origin={X=here.X,Y=here.Y,Z=here.Z}}
        a.transit=d
        bot:LockEnemyBehaviour()
        bot.CharacterMovement:StopMovementImmediately()
        bot.CharacterMovement:DisableMovement()
        bot:TryPlayAnimationSequence(flight and "FlightLaunch" or "TeleportOut",true,0,false)
        pcall(moves.sound,w,here,a.kind,flight and "LordOfChangeLaunchPosition" or "TerminatorTeleportationCharge")
        log(a.kind.." began arena reposition")
    end
    a.walking=false
    local elapsed=t-d.start
    local point=pos(d.goal,a.half+2)
    if flight and elapsed<.25 then
        local p=d.origin
        bot:K2_SetActorLocation({X=p.X,Y=p.Y,Z=p.Z+500*elapsed/.25},true,{},false)
        return true
    end
    if not d.departed then
        d.departed=true
        pcall(spawnEffect,w,here,effect)
        bot:SetActorHiddenInGame(true)
        bot:SetActorEnableCollision(false)
    end
    if flight and elapsed<3.25 then return true end
    if not d.warned then
        d.warned=t
        pcall(spawnEffect,w,pos(d.goal),flight and "Enemies/LordOfChange/NS_FX_LoC_PowerupFlight"
                                              or "NPCs/ServoSkull/NS_ServoSkull_Teleport")
    end
    local warned=t-d.warned
    if warned<(flight and 1 or 1.5) then return true end
    if flight and warned<2 then
        point.Z=point.Z+500*(2-warned)
        bot:K2_SetActorLocation(point,false,{},false)
        if not d.descending then
            d.descending=true
            bot:SetActorHiddenInGame(false)
            bot:TryPlayAnimationSequence("Flight",true,0,false)
        end
        return true
    end
    bot:SetActorEnableCollision(true)
    local landed=bot:K2_TeleportTo(point,rot(math.deg(math.atan(player.Y-point.Y,player.X-point.X))))
    if not landed then bot:K2_SetActorLocation(d.origin,false,{},true) end
    moves.restore(a)
    local at=bot:K2_GetActorLocation()
    pcall(spawnEffect,w,at,effect)
    if not landed then log(a.kind.." landing blocked") return true end
    bot:FacePlayer(true)
    if flight then bot:TryPlayAnimationSequence("FlightLand",true,0,false) end
    pcall(moves.sound,w,at,a.kind,flight and "LordOfChangeLandPosition" or "TerminatorTeleportationSting")
    log(("%s landed %.0f %.0f %.0f"):format(a.kind,at.X,at.Y,at.Z-Z-a.half))
    local radius=flight and 500 or 200
    if math.abs(player.Z-at.Z+a.half)<500 and (player.X-at.X)^2+(player.Y-at.Y)^2<radius^2 then
        H.GetGameplayStatics():ApplyDamage(H.GetPlayer(),flight and 50 or 20,bot:GetController(),bot,nil)
    end
    return true
end
-- CanHopToDestination rejects the detached floor. Choose a clear, reachable
-- landing short of the player and use the toad's native arc and jump action.
function moves.hop(s,a,player,loc,distance)
    local bot=a.bot
    local small=a.kind=="LesserPlagueToad"
    if not a.visible or distance<(small and 300 or 750) or distance>2500 or
        bot.CharacterMovement:IsFalling() or bot:IsHopping() or bot.TimeUntilNextHop>0 then return false end
    local gap=math.min(260,distance*.4)
    local goal={X=player.X+(loc.X-player.X)*gap/distance,Y=player.Y+(loc.Y-player.Y)*gap/distance,Z=player.Z}
    local b=arena.nodes[nearest(goal,s.hops)]
    if not b or math.abs(b[3]+Z+a.half-loc.Z)>100 or (b[1]-goal.X)^2+(b[2]-goal.Y)^2>180^2 then return false end
    local hop=bot:CalculateHopVelocity(pos(b,a.half+2))
    if not (hop.HopTime>0 and hop.HopTime<3 and hop.HopVelocity.Z>0) then return false end
    a.hopAt=s.clock+(small and 5 or 4)
    a.hop={launch=s.clock+.2,timeout=s.clock+hop.HopTime+1}
    a.walking=false
    bot:FacePlayer(true)
    bot.CurrentHopData=hop
    bot:SetIsHopping(true)
    bot:TryPlayHopAnimation()
    return true
end
function moves.finishHop(a,t)
    local bot,hop=a.bot,a.hop
    local airborne=bot.CharacterMovement:IsFalling()
    if airborne then hop.airborne=true end
    if not hop.launched and t>=hop.launch then
        hop.launched=true
        if not airborne and not hop.airborne and not bot:IsFlinched() and not bot.AttackComponent:IsAttacking() then
            bot:LaunchHop()
        end
    end
    if (hop.airborne and not airborne) or t>=hop.timeout then
        a.hop=nil
        bot:SetIsHopping(false)
        return false
    end
    return true
end
local function bossCast(s,a,player,w)
    local t,bot=s.clock,a.bot
    local damaged=escapeDue(a,t,bot.CurrentHealth)
    local cast=a.cast
    if cast then
        a.direction=nil
        if t<cast.finish then return true end
        a.cast=nil
        if cast.warp then
            local dest=pos(cast.warp,bot.CapsuleComponent:GetScaledCapsuleHalfHeight())
            local old=bot:K2_GetActorLocation()
            if (dest.X-player.X)^2+(dest.Y-player.Y)^2>600^2 and bot:K2_TeleportTo(dest,rot()) then
                local path="Player/Weapons/HandGrenades/NS_VortexTeleport"
                pcall(spawnEffect,w,old,path)
                pcall(spawnEffect,w,dest,path)
                sorcererSound(w,dest,"SorcererTerminatorTeleportationSting")
                bot:FacePlayer(true)
                a.cast={name="TeleportArrive",finish=t+sourceActor.clips.TeleportArrive.length}
                a.sample=nil
                a.stuck=0
                log("Sorcerer teleported")
            end
        elseif cast.victim then
            -- Only replace a living, still tracked target. A player can
            -- interrupt the cast by killing the cultist during the windup.
            local victim=cast.victim
            if s.agents[victim.address]==victim and possessible(victim,bot:K2_GetActorLocation()) then
                local n=nearest(victim.bot:K2_GetActorLocation(),s.hops,100)
                if n then
                    local b=arena.nodes[n]
                    H.GetGameplayStatics():ApplyDamage(victim.bot,100000,bot:GetController(),bot,nil)
                    if not valid(victim.bot) or victim.bot:IsDead() then
                        victim.possessed=true
                        local tag="Boltgun.Faction."..demons[math.random(#demons)]
                        table.insert(s.queue,{tag=tag,optional=true,fixed={b[1],b[2],b[3],0}})
                        sorcererSound(w,pos(b),"SorcererTerminatorPossession")
                        log("Sorcerer possessed "..victim.job.tag.." with "..tag)
                    end
                end
            end
        elseif cast.revive then
            local job=cast.revive
            table.insert(s.queue,{tag=job.tag,optional=true,fixed=job.point,revived=true})
            sorcererSound(w,pos(job.point),"SorcererTerminatorResurrection")
            log("Sorcerer raised "..job.tag)
        end
        return true
    end
    if bot:IsBehaviourLocked() or bot:IsFlinched() or bot.AttackComponent:IsAttacking() or
        bot:GetActiveStateName_Aware():ToString()~="Base" then return false end
    if s.level>0 and (damaged or t>=a.teleportAt) and t>=(a.tryWarp or 0) then
        a.tryWarp=t+2
        local here=bot:K2_GetActorLocation()
        local point=moves.destination(s,here)
        if point and (point[1]-player.X)^2+(point[2]-player.Y)^2>600^2 then
            spawnEffect(w,pos(point),"NPCs/ServoSkull/NS_ServoSkull_Teleport")
            sorcererSound(w,here,"SorcererTerminatorTeleportationCharge")
            a.cast={name="ForceStaff",finish=t+1.5,warp=point}
            if damaged then a.damagedAt=t+10 else a.teleportAt=t+45 end
            log("Sorcerer teleport warning")
            return true
        end
    end
    if a.possessAt and t>=a.possessAt then
        local here=bot:K2_GetActorLocation()
        a.possessAt=t+.3
        for _,victim in ipairs(s.active) do
            if possessible(victim,here) then
                a.cast={name="Spellcast_Possession",victim=victim,
                        finish=t+sourceActor.clips.Spellcast_Possession.length}
                a.possessAt=a.cast.finish+(s.level==0 and 6 or 3)
                sorcererSound(w,here,"SorcererTerminatorCastingSpellCast")
                return true
            end
        end
    end
    if s.fallen and t>=(a.reviveAt or 0) then
        local here=bot:K2_GetActorLocation()
        for i=#s.fallen,1,-1 do
            local body=s.fallen[i]
            if nearBody(here,body.point) then
                a.cast={name="SpellCast_Resurrect",revive=table.remove(s.fallen,i),
                        finish=t+sourceActor.clips.SpellCast_Resurrect.length}
                a.reviveAt=a.cast.finish+(s.level==0 and 4 or 2)
                sorcererSound(w,here,"SorcererTerminatorCastingSpellCast")
                return true
            end
        end
    end
    return false
end
local function guide(s,a,player,w)
    local bot,t=a.bot,s.clock
    local loc=bot:K2_GetActorLocation()
    local dx,dy,dz=player.X-loc.X,player.Y-loc.Y,player.Z-loc.Z
    local distance=math.sqrt(dx*dx+dy*dy+dz*dz)
    a.direction=nil
    if a.transit then return moves.warp(s,a,w,player,loc,distance) end
    if loc.Z<Z-450 then
        if t<(a.fallAt or 0) then return end
        a.fallAt=t+.25
        local ok,view=pcall(currentView,w)
        local point,visible=spawnPoint(s,a.fly and arena.flying or arena.spawns,player,a.fly,ok and view)
        if point and not visible then
            local height=a.fly and 0 or bot.CapsuleComponent:GetScaledCapsuleHalfHeight()
            bot:K2_TeleportTo(pos(point,height),rot())
        end
        a.sample=nil
        return
    end
    if t>=(a.senseAt or 0) then
        a.senseAt=t+.5
        if not bot:IsAware() then bot:ForceAwareness() end
        if not a.noSight then
            local ok,result=pcall(function() return bot:HasLineOfSightToAttackTarget() end)
            a.visible=ok and result
            a.noSight=not ok
        end
    end
    local n=nearest(loc,s.hops,a.fly and 420 or a.half)
    a.onGraph=n~=nil or a.fly~=nil
    a.ground=n or a.ground
    if s.index==12 and n and not a.job.revived and canRaise[a.job.tag:match("[^.]+$")] then
        a.floorNode=n
    end
    if a.visual and not a.noSpells then
        local ok,casting=pcall(bossCast,s,a,player,w)
        if not ok then
            log("Boss spell fallback: "..tostring(casting))
            a.cast=nil
            a.noSpells=true
        elseif casting then
            a.walking=false
            return
        end
    end
    if a.hop and moves.finishHop(a,t) then return end
    if animateEnemy(a,t) then return end
    if (a.warpAt or a.hopAt) and bot:GetActiveStateName_Aware():ToString()=="Base" then
        if a.warpAt and t>=a.warpAt and moves.warp(s,a,w,player,loc,distance) then return end
        if a.hopAt and t>=a.hopAt and moves.hop(s,a,player,loc,distance) then return end
    end
    -- Keep melee and close-range shooting under native control. A unit
    -- directly below the player still needs to seek the next stairwell.
    local close=a.fly and 680 or a.hopAt and 500 or 240
    if distance<close and math.abs(dz)<(a.fly and 450 or 170) and (a.visible or distance<175) then
        a.sample=nil
        return
    end
    if t>=(a.sampleAt or 0) then
        local last=a.sample
        if last then
            local travel=math.sqrt((last.x-loc.X)^2+(last.y-loc.Y)^2+(last.z-loc.Z)^2)
            if travel<85 and distance>650 then
                a.stuck=(a.stuck or 0)+1
            else
                a.stuck=0
            end
            if last.distance-distance>120 then s.closing=s.closing+1 end
            if travel>100 then s.movingCount=s.movingCount+1 end
            s.samples=s.samples+1
        end
        a.sample={x=loc.X,y=loc.Y,z=loc.Z,distance=distance}
        a.sampleAt=t+2
    end
    local b,id=waypoint(s,n)
    if a.fly then
        dz=dz+180
        if b and not a.visible and (a.stuck or 0)>0 then
            dx,dy,dz=b[1]-loc.X,b[2]-loc.Y,b[3]+Z+420-loc.Z
        end
    else
        dz=0
        if b and not (a.visible and math.abs(player.Z-loc.Z)<130 and distance<1000) then
            dx,dy=b[1]-loc.X,b[2]-loc.Y
        end
    end
    if (a.stuck or 0)>0 then
        -- Try both sides of obstructions such as railings and other enemies.
        local side=a.stuck%2==0 and -1 or 1
        dx,dy=dx-side*dy*.85,dy+side*dx*.85
    end
    local length=math.max(1,math.sqrt(dx*dx+dy*dy+dz*dz))
    a.direction={X=dx/length,Y=dy/length,Z=dz/length}
    if not a.fly and not a.noPath and not a.visible and b and (a.stuck or 0)==0
        and (t>=(a.requestAt or 0) or id~=a.requested) then
        a.requested=id
        a.requestAt=t+1
        local ok,code=pcall(function()
            local ai=bot:GetController()
            if valid(ai) then
                return ai:MoveToLocation(pos(b,100),60,false,false,false,true,nil,false)
            end
        end)
        if not ok then
            a.noPath=true
            if not s.reportedPath then s.reportedPath=true log("Controller fallback "..tostring(code)) end
        end
    end
    -- Recovery only for genuinely stranded enemies. Never reposition a unit
    -- engaged in ranged combat or the human player.
    if (a.stuck or 0)>=7 and distance>2200 and not a.visible and s.route and n then
        local recovery=n
        for i=1,6 do
            if recovery==s.target or not s.route[recovery] then break end
            recovery=s.route[recovery]
        end
        local target=arena.nodes[recovery]
        local ok,view=pcall(currentView,w)
        local height=a.fly and 420 or bot.CapsuleComponent:GetScaledCapsuleHalfHeight()+2
        if ok and not inView(view,{target[1],target[2],target[3]+height},250)
           and (target[1]-player.X)^2+(target[2]-player.Y)^2>1100^2
           and bot:K2_TeleportTo(pos(target,height),rot()) then
            bot:ForceAwareness()
            log("Recovered stranded "..a.job.tag)
        end
        a.stuck=0
    end
end

local function lockTarget(bot)
    local tc=bot:GetComponentByClass(StaticFindObject("/Script/Boltgun.BGTargetingComponent"))
    if valid(tc) then
        tc:SetPrioritiseTargetingPlayer(true)
        tc:SetInfightingEnabled(false)
    end
end
-- The sequel pools collectibles. Spawning the pickup class directly creates
-- a dormant object, so use a native spawner and retain its collection state.
local slots={Bolter=1,Shotgun=2,Plasmagun=3,VengeanceLauncher=4,Meltagun=5,HeavyBolter=6,
             VolkiteCaliver=7,Gravitongun=9}
local weapons={
    Boltgun={"Boltgun","BoltPistol"},Shotgun={"Shotgun","Condemnor"},
    PlasmaGun={"Plasmagun","Flamer"},HeavyBolter={"HeavyBolter","HeavyBolterNyra"},
    VengeanceLauncher={"FragCannon","StormBolter"},MeltaGun={"Meltagun","MeltaNyra"},
    VolkiteCaliver={"VolkiteCaliver","PlasmaPistol"},GravitonGun={"GravCannon","HeavyFlamer"}}
local relics={HammerOfWrath=1,AuraOfDoom=2,InfinteAmmo=3,MachineSpirit=4,MunitionsBoon=5}
local grenades={Frag=1,Krak=2,Vortex=3}
local keys={Yellow=1,Purple=2,Red=3}
local special={Dragonfire=1,Kraken=2,Vengeance=3}
local function configure(d,name)
    local nyra=selected=="Boltgun.Player.Character.Nyra"
    local kind,item=name:match("^BP_(%w+)Pickup_(.+)$")
    local mini=item:match("_Mini$")~=nil
    if mini then item=item:sub(1,-6) end
    local size=name:match("Small$") and 1 or name:match("Medium$") and 2 or 3
    d.PickupSize=0
    if kind=="Health" or kind=="Faith" then
        d.PickupType=kind=="Health" and 1 or 2
        d.PickupSize=size
    elseif kind=="Relic" then
        d.PickupType=3
        d.PickupSize=mini and 1 or 3
        d.RelicType=assert(relics[item],name)
    elseif kind=="Weapon" then
        d.PickupType=4
        d.WeaponType.TagName=FName("Boltgun.Weapons.Types.ActionWeapon."..weapons[item][nyra and 2 or 1])
    elseif kind=="Ammo" then
        d.PickupType=5
        d.PickupSize=size
        local base=item:gsub("Small$",""):gsub("Large$","")
        d.WeaponSlot=assert(slots[base],name)
    elseif kind=="BoltgunSpecialAmmo" then
        local id=assert(special[item],name)
        d.PickupSize=mini and 1 or 3
        if nyra then d.PickupType=5 d.WeaponSlot=10-id
        else d.PickupType=6 d.SpecialAmmoType=id end
    elseif kind=="GrenadeAmmo" then
        d.PickupType=7
        d.GrenadeType=assert(grenades[item],name)
    elseif kind=="Key" then
        d.PickupType=8
        d.KeyType=assert(keys[item],name)
    else error("Unknown pickup "..name) end
end
local function blueprint(dir,name)
    local path="/Game/SA/"..dir.."/"..name.."."..name.."_C"
    local cls=StaticFindObject(path)
    if valid(cls) then return cls end
    return load(path)
end
local function pickup(w,b,name)
    name=name or b[5]
    local cls=blueprint("Blueprints/LevelMechanics","BP_Pickup")
    local sp=w:SpawnActor(cls,pos(b),rot(b[4]))
    assert(valid(sp),"No spawner for "..name)
    sp.bPickupSpawnerEnabled=true
    sp.bCurrentlyRespawning=false
    -- This controls the pickup material's animation, independent of gravity.
    sp.bEnablePickupMovement=true
    sp.bPickupRespawns=false
    configure(sp.PickupSystemData.DefaultData,name)
    sp:SetupSpawner(sp.PickupSystemData)
    local a=sp:GetSpawnedPickup()
    if not valid(a) or not a:GetActorEnableCollision() then
        log("Inactive pickup "..name)
        return nil
    end
    a:SetPickupMovementEnabled(true)
    return sp
end
-- HiveCity runs as a campaign map. Its regular drops don't run the
-- separate HordeDeathPickups roll from the original enemy's core data.
local function enemyDrop(s,w,a)
    if s.nativeHorde or a.possessed or not a.ground then return end
    local pool=arena.deathLoot[a.job.tag:match("[^.]+$")]
    if not pool or math.random()>=pool.chance then return end
    local b=arena.nodes[a.ground]
    local name=pool[math.random(#pool)]
    local ok,sp=pcall(pickup,w,{b[1],b[2],b[3]+64,0},name)
    if not ok then log("Horde drop unavailable: "..tostring(sp)) return end
    if valid(sp) then
        s.drops=s.drops or {}
        table.insert(s.drops,sp)
        log("Horde drop "..name)
    end
end
local function retireDrops(s)
    if not s.drops then return end
    for i=#s.drops,1,-1 do
        local sp=s.drops[i]
        if not valid(sp) or not valid(sp:GetSpawnedPickup()) then
            if valid(sp) then sp:K2_DestroyActor() end
            table.remove(s.drops,i)
        end
    end
end
local function near(player,b,radius)
    return (player.X-b[1])^2+(player.Y-b[2])^2+(player.Z-Z-b[3])^2<radius^2
end
local function collected(sp,player,allowFullAmmo)
    if valid(sp) and not sp.bPickupSpawnerEnabled and not valid(sp:GetSpawnedPickup()) then
        log("Collected podium item")
        return true
    end
    -- Only late ammo refills can be redundant at full capacity. A weapon
    -- or key must be collected through the native spawner.
    return allowFullAmmo and near(player,arena.podium,170)
end
local rooms={
    [3]={color="Red",point={11220,-9800,1100,0},loot="HammerOfWrath"},
    [6]={color="Purple",point={19000,-2240,140,90},loot="AuraOfDoom"},
    [9]={color="Yellow",point={11200,5520,1100,180},loot="InfinteAmmo"}}

local groups={
    first={1,3,4,13}, Red={105,106,113,114,5,9,10}, Purple={109,110,115,116,2,6,7},
    Yellow={107,108,117,118,8}, exit={111,112}, ambull={200}, [1]={12}, [2]={11}}
local function openDoors(s,key)
    -- The original exit turns off the field and its light together. The
    -- two sliding doors provide collision throughout the encounter.
    if key=="exit" and s.barrier then
        if valid(s.barrier) then s.barrier:SetVisibility(false,false) end
        if valid(s.barrierLight) then
            s.barrierLight:SetIntensity(0)
            s.barrierLight:SetVisibility(false,false)
        end
        s.barrier,s.barrierLight=nil,nil
    end
    for _,id in ipairs(groups[key] or {}) do
        local d=doors[id]
        if d and not d.opened then
            d.opened=s.clock
            s.target=nil
            d.duration=id==200 and 2 or (id<100 and .5 or 4)
            -- Retracting paired leaves retain collision until a pawn fits.
            -- Hinged panels must not push an overlapping pawn into a wall.
            if id<105 or id>118 then d.component:SetCollisionEnabled(0) end
            s.moving[id]=d
        end
    end
end
local function animateDoors(s,clock)
    for id,d in pairs(s.moving) do
        local f=math.min(1,math.max(0,((clock or s.clock)-d.opened)/d.duration))
        local function v(i) return d.start[i]+(d.finish[i]-d.start[i])*f end
        local mathLib=StaticFindObject("/Script/Engine.Default__KismetMathLibrary")
        -- Move the rendered procedural component itself. Its static-mesh host
        -- is empty. The component stays attached to its original pivot.
        d.component:K2_SetWorldLocationAndRotation({X=v(1),Y=v(2),Z=Z+v(3)},
            mathLib:MakeRotator(v(6),v(4),v(5)),false,{},true)
        if not d.passable and (f>=1 or
                (v(1)-d.start[1])^2+(v(2)-d.start[2])^2+(v(3)-d.start[3])^2>=100^2) then
            d.passable=true
            d.component:SetCollisionEnabled(0)
            s.target=nil
        end
        if f>=1 then
            local at=d.component:K2_GetComponentLocation()
            local err=math.sqrt((at.X-v(1))^2+(at.Y-v(2))^2+(at.Z-Z-v(3))^2)
            log(("Opened door %d position error %.2f"):format(id,err))
            s.moving[id]=nil
        end
    end
end
local function podium(s,w,r)
    local name=r and r.reward:match("/(BP_[%w_]+)%.") or arena.podium[5]
    local room=r and rooms[s.index]
    if room then
        s.reward={room=room,name=name}
        name="BP_KeyPickup_"..room.color
    end
    s.waiting=assert(pickup(w,arena.podium,name),"Missing podium item "..name)
    -- The key and its room contents go live together. The locked door
    -- controls access, and taking the key starts the next countdown.
    if room then
        local point=room.point
        pickup(w,point,s.reward.name)
        pickup(w,s.loot["BP_RelicPickup_"..room.loot])
        for key,b in pairs(s.loot) do
            if key:find("Vortex") and (b[1]-point[1])^2+(b[2]-point[2])^2<800^2 then pickup(w,b) end
        end
    end
    s.allowFullAmmo=name=="BP_RelicPickup_MunitionsBoon"
    log("Podium "..s.waiting:GetSpawnedPickup():GetFName():ToString())
    s.reminder=s.clock+14
    if r then
        banner(s,(label("RoundComplete"):gsub("{value}",tostring(s.index))),2.5)
    else
        log("Ready at "..label("Level1"))
    end
end
local function refill(s,w)
    local count=0
    for i,b in ipairs(arena.pickups) do
        local name=b[5]
        if name:find("Vortex") or name:find("Relic") or name:find("SpecialAmmo") then
            s.loot[name..(name:find("Vortex") and math.floor(b[1]) or "")]=b
        else
            local sp=s.items[i]
            if not valid(sp) or not sp.bPickupSpawnerEnabled then
                if valid(sp) then sp:K2_DestroyActor() end
                sp=pickup(w,b)
                s.items[i]=sp
            end
            if valid(sp) then count=count+1 end
        end
    end
    log("Active supply spawners "..count)
end
local function object(w,b,dir,name)
    local a=w:SpawnActor(blueprint(dir,name or b[5]),pos(b),rot(b[4]))
    assert(valid(a),"Could not spawn "..b[5])
    a:SetActorScale3D({X=b[8],Y=b[9],Z=b[10]})
    local mathLib=StaticFindObject("/Script/Engine.Default__KismetMathLibrary")
    a:K2_SetActorRotation(mathLib:MakeRotator(b[7],b[6],b[4]),true)
    return a
end
local function trigger(w,b,dir,name)
    local a=object(w,b,"Blueprints/LevelMechanics/"..dir,name)
    local t=a.TriggerComponent
    t.bCanTriggerRegardlessOfReactions=true
    t.bAllowRetrigger=false
    t:ResetTrigger()
    a:UpdateVisualsFromState()
    return a
end
local function hangBraziers(s,w)
    local host=StaticFindObject("/Script/Engine.StaticMeshActor")
    local function mount(mesh,at,rotation,scale)
        local a=w:SpawnActor(host,at,rotation)
        local c=a.StaticMeshComponent
        c:SetMobility(2)
        c:SetCollisionEnabled(0)
        c:SetCastShadow(false)
        c:SetStaticMesh(mesh)
        c:SetWorldScale3D(scale)
        return a
    end
    local quad=load("/Game/SA/Art/Utility/Meshes/SM_ForwardFacingQuad.SM_ForwardFacingQuad")
    local material=load("/Game/SA/Art/Environments/SpriteProps/Materials/MI_Sprop_BrazierHanging_A.MI_Sprop_BrazierHanging_A")
    local fire=load("/Game/SA/Art/FX/Environment/Props/NS_TorchFire.NS_TorchFire")
    local niagara=StaticFindObject("/Script/Niagara.Default__NiagaraFunctionLibrary")
    local flames=0
    for _,b in ipairs(arena.fixtures) do
        if b[5]=="Hanging" then
            local center=pos(b,b.center*b[10])
            local a=mount(quad,center,rot(b[4]),{X=b[8],Y=b.size*b[9],Z=b.size*b[10]})
            a.StaticMeshComponent:SetMaterial(0,material)
            s.baskets[#s.baskets+1]={point=b,actor=a,angle=b[4]}
            -- The three flames on each chandelier share its rectangular
            -- lights. Only the standalone baskets have a point light.
            local fx=niagara:SpawnSystemAtLocation(w,fire,pos(b,b.fire*b[10]),rot(b[4]),
                {X=b[8],Y=b[9],Z=b[10]},true,true,0,false)
            if valid(fx) then flames=flames+1 end
        end
    end
    local chain=load("/Game/SA/Art/Environments/Themes/Generic/Meshes/Misc/SM_Chain_A.SM_Chain_A")
    for _,b in ipairs(arena.chains) do
        -- The crossed chain mesh extends down local -Y. Its 138.24 cm
        -- texture has a centered 1/8-width opacity mask.
        local width=b[7]/17.28
        mount(chain,pos(b),{Pitch=0,Yaw=0,Roll=-90},{X=width,Y=(b[3]-b[6])/138.24,Z=width})
    end
    log(("Hanging braziers %d, fires %d, chains %d"):format(#s.baskets,flames,#arena.chains))
end
local function fixtureProps(s,w,owners)
    local light=StaticFindObject("/Script/Engine.PointLightComponent")
    local candles,piles,muted=0,0,0
    for _,b in ipairs(arena.fixtures) do
        if b[5]~="Hanging" then
            local a=object(w,b,"Art/Environments/SpriteProps/BPs")
            -- Keep the emissive animation, but use only the source light.
            -- In particular, grouped candles can share a single light.
            local extra=a:GetComponentByClass(light)
            if valid(extra) then
                extra:SetVisibility(false,false)
                muted=muted+1
            end
            if b[5]=="BP_Candle" then
                a:SetActorEnableCollision(false)
                candles=candles+1
            else
                owners[b.owner]=a
                piles=piles+1
            end
        end
    end
    log(("Mounted %d candles and %d skull piles, suppressed %d extra lights"):format(candles,piles,muted))
    s.baskets={}
    hangBraziers(s,w)
end
local function props(s,w)
    local barrels,count=0,0
    local owners={}
    for _,b in ipairs(arena.props) do
        local a=object(w,b,"Art/Environments/SpriteProps/BPs")
        owners[b.owner]=a
        if a:GetActorEnableCollision() and not a.bHidden then
            count=count+1
            if b[5]:find("ExplosiveBarrel") then barrels=barrels+1 end
        end
    end
    log("Active props "..count.." including "..barrels.." explosive barrels")
    fixtureProps(s,w,owners)
    s.lamps=illuminate(w,owners,s)
    for _,b in ipairs(arena.buttons) do
        -- The original SM_SkullE is already rendered. Attach only the target
        -- volume. The sequel's surround would be 2x or 4x normal size here.
        local n=tonumber(b[5]:match("Secret(%d)"))
        local a=trigger(w,b,"ShootableButtons","BP_Activatable_ShootableButton")
        a:SetActorHiddenInGame(true)
        a.InteractionMesh:SetCollisionEnabled(0)
        local box=a.TargetBox
        box:SetBoxExtent(n==3 and {X=18,Y=30,Z=20} or {X=16,Y=22,Z=22},false)
        box:K2_SetRelativeLocation({X=0,Y=({4.501,7.5,0})[n],Z=10},false,{},true)
        box:SetCollisionResponseToChannel(2,0) -- ignore passing pawns
        assert(box:GetCollisionEnabled()~=0 and a.TriggerComponent:CanTrigger(),"Inactive skull target")
        s.buttons[a:GetAddress()]={actor=a,secret=n}
    end
    for _,b in ipairs(arena.switches) do
        local color=b[5]:match("Activatable_(%a+)_")
        -- The source point marks the bottom of the sloped keypad. In the
        -- sequel the same slope is built into the component on a floor stand.
        local floor={b[1],b[2],b[3]-100,b[4]-90,b[5],0,0,1,1,1}
        local a=trigger(w,floor,"Switches","BP_Switch_"..color.."_B")
        -- Static components keep their spawn yaw. Verify the actual face
        -- rather than trusting the root actor's reported rotation.
        local face=a.InteractionMesh
        local function yawError()
            return math.abs((face:K2_GetComponentRotation().Yaw-b[4]+90)%360-180)
        end
        if yawError()>1 then
            a.RootComponent:SetMobility(2)
            a:K2_SetActorRotation(rot(floor[4]),true)
        end
        local center=face:K2_GetComponentLocation()
        log(("Keypad %s yaw %.1f error %.2f position error %.2f"):format(color,
            face:K2_GetComponentRotation().Yaw,yawError(),
            math.sqrt((center.X-b[1])^2+(center.Y-b[2])^2+(center.Z-Z-b[3])^2)))
        s.switches[color]={actor=a,point=b}
    end
    log("Installed "..#arena.buttons.." secret targets and "..#arena.switches.." switches")
end

local function retry(s,job)
    job.retries=(job.retries or 0)+1
    log("Failed spawn "..job.tag.." attempt "..job.retries)
    if job.optional and job.retries>=3 then return end
    assert(job.retries<3,"Could not spawn "..job.tag.." after three attempts")
    table.insert(s.queue,1,job)
end
local function ambulls(s)
    for _,a in ipairs(s.active) do if a.job.ambull then return end end
    for _,job in ipairs(s.queue) do if job.ambull then return end end
    for i=1,2 do
        table.insert(s.queue,{tag="Boltgun.Faction.Xenos.Ambull.AmbullNoBurrow",ambull=true,optional=true})
    end
end
local function enqueueWave(s,wave,boss)
    local tags=choose(wave)
    assert(#tags>0,"Empty wave "..wave.name)
    local group={total=#tags,left=#tags,boss=boss}
    for _,tag in ipairs(tags) do
        table.insert(s.queue,{tag=tag,boss=boss,group=group})
    end
end
local function blocking(job)
    if not job then return true end
    if job.optional or job.ambull then return false end
    local group=job.group
    if not group then return true end
    return group.boss or math.floor(100*group.left/group.total+.5)>10
end
-- RoundStartAnimateIn runs for 30001 ticks at 60000 Hz before wave one.
local countdownLead=30001/60000
local function advance(s,w,player)
    local r=campaign.rounds[s.index]
    local count=#r.waves-(r.boss and 1 or 0)
    if s.waiting~=nil then
        if not collected(s.waiting,player,s.allowFullAmmo) then
            if s.reminder and s.clock>=s.reminder then
                notify("",s.wave==0 and quip("LEVELSTART_NORMAL",1) or quip("ROUNDCOMPLETE"))
                s.reminder=s.clock+25
            end
            return
        end
        if s.allowFullAmmo and valid(s.waiting) and s.waiting.bPickupSpawnerEnabled and
                valid(s.waiting:GetSpawnedPickup()) then
            -- Retire a redundant refill before the next intermission.
            -- Otherwise multiple active pickups can occupy the same podium.
            s.waiting:DisableSpawnedPickup()
        end
        s.waiting=nil
        if s.reward then
            local room=s.reward.room
            local switch=s.switches[room.color]
            if switch then switch.unlocked=s.reward end
            s.reward=nil
            if switch then switch.actor.TriggerComponent:ResetTrigger() end
        end
        if s.wave>0 then
            s.index=s.index+1
            refill(s,w)
        elseif s.index==1 then
            openDoors(s,"first")
            s.started=s.clock
        end
        s.wave=0
        eventAudio(s,w,"countdown")
        s.next=s.clock+campaign.countdown+countdownLead
        s.countdownTitle=label(campaign.rounds[s.index].boss and "BossRound" or "RoundBegins")
        log(s.countdownTitle.." "..campaign.countdown)
        return
    end
    if s.wave==count then
        for _,job in ipairs(s.queue) do if not job.optional then return end end
        for _,a in ipairs(s.active) do if blocking(a.job) then return end end
        eventAudio(s,w,"cleared")
        if s.index==#campaign.rounds then
            eventAudio(s,w,"complete")
            openDoors(s,"exit")
            banner(s,label("PurgeComplete"),5)
            s.exitReminder=s.clock+10
            phase="complete"
        else
            podium(s,w,r)
        end
        return
    end
    if s.clock<s.next then return end
    s.wave=s.wave+1
    s.next=s.clock+r.delay
    local wave=r.waves[s.wave]
    local boss=r.boss and s.wave==3
    if boss then
        enqueueWave(s,r.waves[#r.waves],true)
    end
    enqueueWave(s,wave,false)
    if s.wave==1 and s.discovered then ambulls(s) end
    assert(#s.queue>0,"Empty wave "..wave.name)
    log("Round "..s.index.." wave "..s.wave.." of "..count..(boss and " + boss" or ""))
    if s.wave==1 then
        s.countdownTitle=nil
        banner(s,label("Purge"),2)
        -- Keep the opening guards in wave one. Nothing spawns during the timer.
        if s.index==1 then
            for _,b in ipairs({{11120,-6430,1160,-90},{11180,2060,1160,-90}}) do
                table.insert(s.queue,1,{tag="Boltgun.Faction.Cultists.AutogunCultist",point=b,optional=true})
            end
        end
    end
    log(wave.name.." : "..#s.queue.." enemies")
end

local function secrets(s,w,player)
    for id,button in pairs(s.buttons) do
        if valid(button.actor) and button.actor.TriggerComponent.bHasTriggered then
            s.buttons[id]=nil
            local n=button.secret
            s.hits[n]=(s.hits[n] or 0)+1
            if n==3 and s.hits[n]<4 then
                log("Secret targets "..s.hits[n].." / 4")
            else
                local name=({"BP_BoltgunSpecialAmmoPickup_Vengeance","BP_BoltgunSpecialAmmoPickup_Dragonfire",
                    "BP_RelicPickup_MachineSpirit"})[n]
                pickup(w,s.loot[name])
                openDoors(s,n)
                notify(labels.SECRET_DISCOVERED,n==3 and quip("MACHINESPIRIT") or "")
            end
        end
    end
    if phase=="playing" and s.wave>0 and s.waiting==nil and not s.discovered and near(player,{6120,0,125},370) then
        s.discovered=true
        pickup(w,s.loot.BP_BoltgunSpecialAmmoPickup_Kraken)
        ambulls(s)
        openDoors(s,"ambull")
        notify(labels.SECRET_DISCOVERED,quip("AMBULLS"))
    end
    for color,sw in pairs(s.switches) do
        if sw.unlocked and (sw.actor.TriggerComponent.bHasTriggered or near(player,sw.point,210)) then
            sw.unlocked=nil
            openDoors(s,color)
            notify(label("HordeMode"),quip("RELICSANDAMMO",math.random(8)))
        end
    end
end
-- The campaign host grants guns as part of level loading. Reset only the
-- current Horde pawn, once, before the opening pickup becomes available.
local function meleeOnly(p)
    local wh=p.WeaponHandlerComponent
    assert(valid(wh) and valid(wh:GetEquippedMeleeWeapon()),"No Horde melee weapon")
    local unarmed=wh.UnarmedWeaponTag.TagName
    local before=wh:GetActiveWeaponType().TagName:ToString()
    assert(unarmed:ToString()~="None","No unarmed tag")
    if before~=unarmed:ToString() then
        wh:RemoveAllWeapons()
        wh:EquipWeaponFromTag({TagName=unarmed},false)
    end
    log("Horde starting weapon "..wh:GetActiveWeaponType().TagName:ToString().." with "..wh:GetEquippedMeleeWeapon():GetFName():ToString())
end
local function begin(w,p)
    log("Preparing arena for "..desc(p))
    build(w)
    local fogOK,fogError=pcall(atmosphere,w)
    if not fogOK then log(fogError) end
    local ok,err=pcall(dry,p)
    if not ok then log(err) end
    relocate(p,arena.start)
    meleeOnly(p)
    messages={}
    bindNavigation()
    session={agents={},index=1,wave=0,kills=0,closing=0,samples=0,movingCount=0,active={},queue={},clock=0,last=0,items={},loot={},buttons={},switches={},hits={},moving={},
             player=p:GetAddress(),world=w:GetAddress(),cursor=math.random(#arena.spawns)}
    refill(session,w)
    props(session,w)
    session.triggers={}
    session.level=level
    session.nativeHorde=commonLibrary():IsHordeMode(w)
    for i,e in ipairs(arena.encounters) do
        local entry={}
        if e.corpse then
            local b=e.corpse
            local cls=blueprint("Art/Environments/SpriteProps/BPs",b[5])
            entry.actor=w:SpawnActor(cls,pos(b),rot(b[4]))
            assert(valid(entry.actor),"Missing guard corpse")
        end
        session.triggers[i]=entry
    end
    podium(session,w)
    phase="playing"
end
-- Use the swept player bounds. A single frame of sprinting can cross
-- the entire 64 cm exit trigger without either endpoint being inside.
local function crosses(box,from,to,radius,half)
    local enter,leave=0,1
    for i=1,3 do
        local lo=box[i]-box[i+3]-(i==3 and half or radius)
        local hi=2*box[i]-lo
        local delta=to[i]-from[i]
        if math.abs(delta)<1e-5 then
            if from[i]<lo or from[i]>hi then return false end
        else
            local a,b=(lo-from[i])/delta,(hi-from[i])/delta
            enter=math.max(enter,math.min(a,b))
            leave=math.min(leave,math.max(a,b))
            if enter>leave then return false end
        end
    end
    return true
end
local function presence(s,p,player)
    local at={player.X,player.Y,player.Z-Z}
    local from=s.previous or at
    s.previous=at
    if not s.started or (s.index==1 and s.wave==0) then return end
    local cap=p.CapsuleComponent
    local radius,half=cap:GetScaledCapsuleRadius(),cap:GetScaledCapsuleHalfHeight()
    for id,state in pairs(s.triggers) do
        local e=arena.encounters[id]
        if not state.used and (not e.exit or phase=="complete") and crosses(e.box,from,at,radius,half) then
            state.used=true
            local corpse=state.actor
            local intact=not e.corpse or (valid(corpse) and not corpse.bHidden and not corpse["Gore Spawned"])
            if intact and (e.chance>=1 or math.random()<e.chance) then
                if e.corpse then
                    local ok,err=pcall(function()
                        H.GetGameplayStatics():ApplyDamage(corpse,50,H.GetPlayerController(),p,nil)
                    end)
                    if not ok then log("Corpse damage unavailable: "..tostring(err)) end
                end
                local count=0
                for _,entry in ipairs(e.enemies) do
                    if s.level>=entry.minimum then
                        table.insert(s.queue,{tag=entry.tag,fixed=entry.point,optional=true})
                        count=count+1
                    end
                end
                log("Triggered encounter "..id.." with "..count.." enemies")
            end
        end
    end
end
-- The dying state fires its own projectiles. Only watch those it actually
-- emits, since a kill can interrupt the split. The orbs are pooled, so their
-- identities are valid for this parent and this flight only.
local function watchSplit(s,a)
    if a.job.tag~="Boltgun.Faction.Tzeentch.PinkHorror" then return end
    s.splits=s.splits or {}
    s.splits[a.address]={orbs={},count=0,scanUntil=s.clock+3}
end
local function findSplitOrbs(s)
    for _,orb in ipairs(FindAllOf("BP_SpawnBlueHorror_Projectile_C") or {}) do
        if valid(orb) and orb.bIsPooledInstActive and not orb.bHidden then
            local owner=orb:GetOwner()
            local split=valid(owner) and s.splits[owner:GetAddress()]
            local id=orb:GetAddress()
            if split and split.count<2 and s.clock<split.scanUntil and not split.orbs[id] then
                split.orbs[id]={actor=orb}
                split.count=split.count+1
            end
        end
    end
end
local function splitLanding(s,flight,owner,player)
    local orb=flight.actor
    if not valid(orb) or orb.SuccessfullySpawnedNPC or orb.bHidden or
        not orb.bIsPooledInstActive or orb.bProjectileMarkedForDeath then return true end
    local parent=orb:GetOwner()
    if not valid(parent) or parent:GetAddress()~=owner then return true end
    -- The native navmesh test has already run when vertical speed reverses.
    -- Reject wall/prop bounces and let the orb try its next landing.
    local vz=orb:GetVelocity().Z
    local bounced=flight.falling and vz>=0
    flight.falling=vz<0
    if not bounced then return false end
    local at=orb:K2_GetActorLocation()
    local b=arena.nodes[nearest(at,s.hops,10)]
    if not b or math.abs(at.Z-Z-b[3])>110 or (at.X-b[1])^2+(at.Y-b[2])^2>200^2 then return false end
    orb:DeactivateProjectile()
    local yaw=math.deg(math.atan(player.Y-b[2],player.X-b[1]))
    table.insert(s.queue,1,{tag="Boltgun.Faction.Tzeentch.BlueHorror",split=true,optional=true,
        fixed={b[1],b[2],b[3],yaw}})
    return true
end
local function updateSplits(s,player)
    if not s.splits then return end
    for owner,split in pairs(s.splits) do
        if split.count<2 and s.clock<split.scanUntil and s.clock>=(s.splitScanAt or 0) then
            findSplitOrbs(s)
            s.splitScanAt=s.clock+.12
        end
        local pending=split.count<2 and s.clock<split.scanUntil
        for _,flight in pairs(split.orbs) do
            if flight.actor then
                if splitLanding(s,flight,owner,player) then flight.actor=nil else pending=true end
            end
        end
        -- The native projectile lifetime is five seconds.
        if not pending or s.clock>split.scanUntil+5 then s.splits[owner]=nil end
    end
    if not next(s.splits) then s.splits=nil end
end
local function splitEffect(w,point)
    local at=pos(point)
    local ok,err=pcall(spawnEffect,w,at,"Enemies/PinkHorror/NS_FX_BlueHorrorExplosion")
    if not ok then log(err) end
    protect(function()
        local cue=commonLibrary():GetSoundCue(w,FName("ExaltedFlamerAttackProjectileImpact"))
        assert(valid(cue),"Missing Blue Horror impact sound")
        H.GetGameplayStatics():SpawnSoundAtLocation(w,cue,at,rot(),1,1,0,nil,nil,true)
    end)
end

local function registerEnemy(s,a,bot)
    a.bot=bot
    a.address=bot:GetAddress()
    a.attack=bot.AttackComponent
    a.half=bot.CapsuleComponent:GetScaledCapsuleHalfHeight()
    a.kind=a.job.tag:match("[^.]+$")
    local configured,why=pcall(moves.configure,s,a)
    if not configured then log(a.kind.." attack settings unavailable: "..tostring(why)) end
    if a.kind=="PlagueToad" or a.kind=="LesserPlagueToad" then
        a.hopAt=s.clock+1
    end
    a.onGraph=true
    s.agents[a.address]=a
    local ok,err=pcall(lockTarget,bot)
    if not ok and not s.reportedTarget then s.reportedTarget=true log(err) end
    bot:ForceAwareness()
end

-- Some native abilities create pawns without using our BPEnemySpawner.
-- Watch only the relevant classes during those encounters. A portal can
-- expose a pawn one update before GetMostRecentlySpawnedEnemy claims it.
local summons={
    AspiringChampion={class="BP_Enemy_ChosenChampion_C",tag="Boltgun.Faction.ChaosUndivided.ChosenChampion",delay=4},
    GreatUncleanOne={class="BP_Enemy_Nurgling01_C",tag="Boltgun.Faction.Nurgle.Nurgling",delay=18}
}
local function watchSummons(s,a)
    local kind=summons[a.job.tag:match("[^.]+$")]
    if not kind then return end
    s.summons=s.summons or {}
    local watch=s.summons[kind] or {seen={}}
    watch.expires=s.clock+kind.delay
    s.summons[kind]=watch
end
local function updateSummons(s)
    if not s.summons or s.clock<(s.summonCheck or 0) then return end
    s.summonCheck=s.clock+.2
    for kind,watch in pairs(s.summons) do
        local seen={}
        for _,bot in ipairs(FindAllOf(kind.class) or {}) do
            if valid(bot) and not bot.bHidden and not s.agents[bot:GetAddress()] and not bot:IsDead() then
                local loc=bot:K2_GetActorLocation()
                if loc.Z>Z-450 and loc.Z<Z+6000 and nearest(loc) then
                    local id=bot:GetAddress()
                    if watch.seen[id] then
                        local a={time=s.clock,job={tag=kind.tag,optional=true,summoned=true}}
                        registerEnemy(s,a,bot)
                        table.insert(s.active,a)
                        log("Tracking summoned "..bot:GetFName():ToString())
                    else
                        seen[id]=true
                    end
                end
            end
        end
        watch.seen=seen
        if s.clock>=watch.expires then s.summons[kind]=nil end
    end
    if not next(s.summons) then s.summons=nil end
end
local function combat(w,p,dt)
    local s=session
    s.clock=s.clock+dt
    local t=s.clock
    if s.audio==nil then
        s.audio=true
        eventAudio(s,w,"begin")
    end
    local player=p:K2_GetActorLocation()
    if player.Z<Z-450 then
        if s.lastRecovery and t-s.lastRecovery<10 then
            error("Two failed landings within ten seconds. Returning to the main menu.")
        end
        s.lastRecovery=t
        s.previous=nil
        relocate(p,arena.start)
        return
    end
    if s.index==1 and s.wave==0 and not s.loggedOpening then
        s.loggedOpening=true
        log("Initial loadout "..p.WeaponHandlerComponent:GetActiveWeaponType().TagName:ToString())
    end
    if s.started and not s.loggedPickup and t-s.started>1 then
        s.loggedPickup=true
        log("After first pickup "..p.WeaponHandlerComponent:GetActiveWeaponType().TagName:ToString())
    end
    deliver(s,p)
    flicker(s,player)
    presence(s,p,player)
    local update=t-s.last>0.25
    animateDoors(s)
    if s.dying then
        local ok,done=pcall(drawActor,w,s.dying,player,t,"Death")
        if not ok or done then
            if valid(s.dying.visual.host) then s.dying.visual.host:K2_DestroyActor() end
            s.dying=nil
        end
    end
    if update then
        secrets(s,w,player)
        retireDrops(s)
        s.last=t
        flow(s,nearest(player))
    end
    if not s.dry and t>2 then s.dry=true pcall(dry,p) end
    for i=#s.active,1,-1 do
        local a=s.active[i]
        if not a.bot and valid(a.spawner) then
            local bot=a.spawner:GetMostRecentlySpawnedEnemy()
            if valid(bot) then
                a.bot=bot
                if a.job.split then bot:SetSpawnedFromPinkHorror(true) end
                bot:SetSpawnPickupsOnDeath(true)
                if a.job.tag==sorcerer and sourceActor then
                    local installed,why=pcall(installActor,w,a,player,t)
                    if not installed then actorFailure(a,why) end
                end
                registerEnemy(s,a,bot)
                log(("Spawned %s after %.2fs"):format(bot:GetFName():ToString(),t-a.time))
            end
        end
        if a.bot and valid(a.bot) and not a.bot:IsDead() then
            if a.kind=="GreatUncleanOne" and update then watchSummons(s,a) end
            if a.warpAt or a.hopAt then
                local ok,why=pcall(guide,s,a,player,w)
                if not ok then
                    log(a.kind.." mobility fallback: "..tostring(why))
                    pcall(moves.restore,a)
                    if a.hop then pcall(function() a.bot:SetIsHopping(false) end) end
                    a.warpAt,a.hopAt,a.hop=nil,nil,nil
                end
            else guide(s,a,player,w) end
            if a.visual then
                local ok,err=pcall(updateActor,w,a,player,t)
                if not ok then actorFailure(a,err) end
            end
        elseif a.bot or t-a.time>10 then
            if not a.bot then retry(s,a.job) else
                if a.transit then moves.restore(a) end
                if not a.possessed then s.kills=s.kills+1 end
                watchSplit(s,a)
                watchSummons(s,a)
                enemyDrop(s,w,a)
                local group=a.job.group
                if group then group.left=group.left-1 end
                if not a.possessed and a.floorNode and s.index==12 and phase=="playing" then
                    local b=arena.nodes[a.floorNode]
                    s.fallen=s.fallen or {}
                    table.insert(s.fallen,{tag=a.job.tag,point={b[1],b[2],b[3],0}})
                end
                if a.visual then
                    s.dying=a
                end
            end
            if a.address then s.agents[a.address]=nil end
            if valid(a.spawner) then a.spawner:K2_DestroyActor() end
            table.remove(s.active,i)
        end
    end
    updateSplits(s,player)
    updateSummons(s)
    -- Wave timers run independently of pending portals and the safety cap.
    if phase=="playing" then advance(s,w,player) end
    -- The source portal queue ticks every .02 seconds. Catch up at most
    -- four requests per Lua update and leave actual arrival jitter to UE5.
    local permits=4
    local view
    s.spawnAt=math.max(s.spawnAt or t,t-.06)
    while #s.queue>0 and #s.active<64 and t>=s.spawnAt and permits>0 do
        local job=table.remove(s.queue,1)
        local tag=job.tag==sorcerer and campaign.carrier or job.tag
        local fly=tag:find("Screamer") or tag:find("BloatDrone")
        local points=job.boss and arena.boss or (fly and arena.flying or arena.spawns)
        -- Jobs in this batch share one camera frame, including the fallback
        -- that treats every point as visible if the view is unavailable.
        if view==nil then
            local ok,result=pcall(currentView,w)
            view=ok and result or false
            if not ok and not s.reportedView then
                s.reportedView=true
                log("Camera unavailable, using portals: "..tostring(result))
            end
        end
        local preferred=not job.retries and (job.point or (job.ambull and arena.ambull))
        local point,visible
        if job.fixed then
            local b=job.fixed
            point={b[1],b[2],b[3]+2,b[4]}
            visible=inView(view,point,200)
        else
            point,visible=spawnPoint(s,preferred and {preferred} or points,player,fly,view,preferred,job.boss and 400 or 200)
        end
        if not point then
            retry(s,job)
            s.spawnAt=t+.5
            return
        end
        -- Split orbs are the warning for their own landing. Wave spawns
        -- always keep the portal, even if the player was looking away.
        local success,sp=pcall(spawn,w,tag,point,not job.split)
        if success then
            if job.split then splitEffect(w,point) end
            log(("Spawn request %s %s at %.0f %.0f %.0f"):format(job.tag,
                job.split and "split" or (visible and "in-view portal" or "off-screen portal"),point[1],point[2],point[3]))
            table.insert(s.active,{spawner=sp,time=t,fly=fly,job=job})
        else
            log(sp)
            retry(s,job)
        end
        s.spawnAt=s.spawnAt+.02
        permits=permits-1
    end
    display(s,w,p)
end

local function back(w)
    results.clear(session)
    stopAudio(session,w)
    phase="returning"
    session=nil
    menu=nil
    -- EBGMenuTransitionType::FromLevelQuit skips the first-launch intro.
    commonLibrary():OpenMenuLevel(w,1)
end
local traceAt=0
local lastTime=0
local function tick()
    local controller=activeController()
    local w=controller and controller:GetWorld()
    if not valid(w) then
        if controller then session.controller=nil controller=nil end
        w=H.GetWorld()
        if not valid(w) then return end
    end
    local name=w:GetFullName()
    if name:find("SA_MainMenu_Scene") then
        local failed=phase=="loading" and (travelWorld~=w:GetAddress() or
            H.GetGameplayStatics():GetRealTimeSeconds(w)-travelAt>90)
        if failed or phase=="playing" or phase=="returning" or phase=="complete" or phase=="defeated" then
            results.clear(session)
            closeEffects(session)
            resumeCampaign()
            session=nil menu=nil phase="idle"
            travelWorld,travelAt,sourceActor=nil,nil,nil
            if failed then log("Host travel cancelled. Re-enabling menu.") end
        end
        frontend(w)
        return
    end
    if phase=="idle" or phase=="returning" then return end
    if not name:find("/HiveCity_C/") then closeEffects(session) return end
    local p=controller and controller.Pawn or H.GetPlayer()
    local gs=H.GetGameplayStatics()
    if phase=="defeated" and session and session.world~=w:GetAddress() then
        -- A native reload can arrive before the widget callback. Only a
        -- replacement host world can enter this path, never the old corpse.
        results.clear(session)
        travelWorld,session,sourceActor,cardAddress=session.world,nil,nil,nil
        phase="loading"
    end
    if phase=="loading" then
        -- A native restart spends several ticks in the old, paused arena.
        if travelWorld==w:GetAddress() then return end
        if not valid(p) or p:IsDead() then
            if gs:GetRealTimeSeconds(w)>90 then back(w) end
            return
        end
        traceAt=0
        begin(w,p)
        lastTime=gs:GetTimeSeconds(w)
        return
    end
    if not session then return end
    if session.world~=w:GetAddress() then
        back(w)
        return
    end
    -- WB_Death pauses game time. Leave the choice to its native buttons,
    -- regardless of how long the screen is open or when the pawn disappears.
    local current=valid(p) and p:GetAddress()==session.player
    if phase=="defeated" or not current or p:IsDead() then
        session.controller=nil
        -- Losing possession briefly is not itself a death.
        local real=gs:GetRealTimeSeconds(w)
        local screen
        if real>=(session.deathCheck or 0) then
            session.deathCheck=real+.15
            for _,widget in ipairs(FindAllOf("WB_Death_C") or {}) do
                if active(widget) then screen=widget break end
            end
        end
        if phase~="defeated" then
            if not current and not screen then return end
            phase="defeated"
            session.final=results.snapshot(session)
            stopAudio(session,w)
            messages={}
        end
        if screen then layoutDeath(screen,real) end
        if session.panel and not session.panel.done then
            local ok,err=pcall(results.update,session,w,real)
            if not ok then
                log("Game Over animation: "..tostring(err))
                results.clear(session)
            end
        end
        return
    end
    local paused=gs:IsGamePaused(w)
    syncAudio(session,paused)
    if paused then
        local real=gs:GetRealTimeSeconds(w)
        if real>=(session.pauseCheck or 0) then
            session.pauseCheck=real+.15
            guardPause()
        end
    end
    local now=gs:GetTimeSeconds(w)
    if now>traceAt then
        traceAt=now+5
        if valid(p) then
            local loc=p:K2_GetActorLocation()
            log(string.format("Round %d wave %d. Active %d. Player height %.1f",session.index,session.wave,#session.active,loc.Z))
        end
    end
    if now-lastTime<.06 and now>=lastTime then
        if now>lastTime and not paused then
            if next(session.moving) then animateDoors(session,session.clock+now-lastTime) end
            steer(session)
        end
        return
    end
    local dt=math.max(0,math.min(.2,now-lastTime))
    lastTime=now
    if phase=="complete" and not paused then
        local loc=p:K2_GetActorLocation()
        if not session.exitAt and near(loc,{22100,-2240,1920},550) then
            notify(label("EndSuccess"),label("RoundReached").." "..session.index)
            session.exitAt=session.clock+5
        elseif not session.exitAt and session.clock>session.exitReminder then
            notify(label("PurgeComplete"),quip("EXITPROMPT"))
            session.exitReminder=session.clock+30
        end
        deliver(session,p)
        if session.exitAt and session.clock>=session.exitAt then back(w) return end
    end
    if not paused and dt>0 then
        combat(w,p,dt)
        steer(session)
        if session.samples>=12 then
            log(("Pursuit over 2s: %d samples, %d moving, %d closer"):format(session.samples,session.movingCount,session.closing))
            session.samples,session.movingCount,session.closing=0,0,0
        end
    end
end
LoopInGameThreadWithDelay(6,function()
    if phase=="error" then return true end
    local ok,why=pcall(tick)
    if not ok then
        collectgarbage("restart")
        log(why)
        if phase=="loading" or phase=="playing" or phase=="complete" then
            local w=H.GetWorld()
            if valid(w) then back(w) end
        else phase="error" end
    end
    return false
end)
log("Horde ready")
