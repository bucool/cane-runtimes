local cane = require("cane")
local Adapter = {}
Adapter.__index = Adapter
local Asset = {}
Asset.__index = Asset
local Batch = require("cane_urhox.batch")
local mounts = require("cane_urhox.mounts")
local pack,concat = string.pack,table.concat
local function readFile(path)
    local f = assert(cache:GetFile(path),"Missing Cane resource: "..path)
    local n = math.tointeger(f:GetSize())
    local binary = n > 0 and f:ReadUByte() == 67
    f:Seek(0)
    if not binary then
        local text = f:ReadString(); f:Close(); return text
    end
    -- ResourceCache also opens packaged files. Read complete words across the Lua boundary.
    local chunks = {}
    for _ = 1,n//16 do chunks[#chunks+1] = pack("<I4I4I4I4",f:ReadUInt(),f:ReadUInt(),f:ReadUInt(),f:ReadUInt()) end
    for _ = 1,n%16 do chunks[#chunks+1] = string.char(f:ReadUByte()) end
    f:Close()
    return concat(chunks)
end
local function linear(x) return x <= .04045 and x/12.92 or ((x+.055)/1.055)^2.4 end
local function gamma(x) return x <= .0031308 and 12.92*x or 1.055*x^(1/2.4)-.055 end
local function prepare(image,info,space)
    local convert,straight = info.colorSpace ~= space,info.alphaMode == "straight"
    if not convert and (not straight or not image:HasAlphaChannel()) then return image end
    local output,w,h = Image:new(),image:GetWidth(),image:GetHeight()
    output:SetSize(w,h,4)
    local transfer = space == "linear" and linear or gamma
    local function channel(x,a)
        if convert then x = transfer(straight and x/255 or x/a)*a
        else x = x*a/255 end
        return math.max(0,math.min(255,math.floor(x+.5)))
    end
    for y = 0,h-1 do for x = 0,w-1 do
        local p = math.tointeger(image:GetPixelInt(x,y))
        local a = (p>>24)&255
        if a == 0 then p = 0
        elseif a~=255 or convert then p = (a<<24) | (channel((p>>16)&255,a)<<16) | (channel((p>>8)&255,a)<<8) | channel(p&255,a) end
        output:SetPixelInt(x,y,p)
    end end
    return output
end
local wrap = {clamp=ADDRESS_CLAMP, ["repeat"]=ADDRESS_WRAP, mirror=ADDRESS_MIRROR}
function Asset:setTexture(index,image)
    local info = self.data.textures[index]
    if type(image) == "string" then image = assert(cache:GetResource("Image",image),"Missing Cane atlas: "..image) end
    local texture = Texture2D:new()
    texture:SetNumLevels(info.mipmapFilter and 0 or 1)
    texture:SetSRGB(false)
    assert(texture:SetData(prepare(image,info,self.blendSpace)),"Cane atlas upload failed")
    local mixed = info.minFilter ~= info.magFilter or info.minFilter == "nearest" and info.mipmapFilter == "linear"
    local mode = info.mipmapFilter == "linear" and FILTER_TRILINEAR or info.minFilter == "nearest" and not mixed and FILTER_NEAREST or FILTER_BILINEAR
    texture:SetFilterMode(mode)
    self.filters[index] = Vector4(mixed and (info.minFilter == "nearest" and 1 or 0) or -1,
        info.magFilter == "nearest" and 1 or 0,info.mipmapFilter == "linear" and 1 or 0,texture:GetLevels()-1)
    texture:SetAddressMode(COORD_U,wrap[info.wrapU])
    texture:SetAddressMode(COORD_V,wrap[info.wrapV])
    self.textures[index] = texture
end
function Adapter.asset(data,resolve,space)
    local asset = setmetatable({data=data,textures={},filters={},blendSpace=space or "srgb"},Asset)
    for i,info in ipairs(data.textures) do asset:setTexture(i,resolve(info,i)) end
    return asset
end
function Asset:dispose()
    self.textures,self.filters,self.data = {},{},nil
end
local function resolver(path,options)
    if options.resolveTexture then return options.resolveTexture end
    if path:sub(1,7)=="uuid://" or path:sub(1,8)=="alias://" then path=cache:GetResVirtualPath(path) or path end
    local base=path:match("^(.*[/])") or ""
    return function(info)
        local name=info.path
        if name:match("^%w+://") then return name end
        return name:sub(1,1)=="/" and name:sub(2) or base..name
    end
end
function Adapter.load(path,options)
    options=options or {}
    return Adapter.asset(cane.load(readFile(path)),resolver(path,options),options.blendSpace)
end
-- Maker can stream custom binary files and atlas pages independently.
function Adapter.loadAsync(path,done,options)
    options=options or {}
    local function loadModel()
        local data,pages,missing=nil,{},{}
        local ok,err=pcall(function()
            data=cane.load(readFile(path))
            local resolve=resolver(path,options)
            for i,info in ipairs(data.textures) do
                local name=resolve(info,i)
                pages[i]=name
                if type(name)=="string" and not cache:Exists(name) then missing[#missing+1]=name end
            end
        end)
        if not ok then done(nil,err); return end
        local function finish()
            local loaded,asset=pcall(Adapter.asset,data,function(_,i) return pages[i] end,options.blendSpace)
            if loaded then done(asset) else done(nil,asset) end
        end
        if #missing==0 then finish()
        else cache:DownloadResources(missing,function(success,failed)
            if success then finish() else done(nil,"Cane atlas download failed: "..tostring(failed)) end
        end) end
    end
    if cache:Exists(path) then loadModel()
    else cache:DownloadResource(path,function(success,err)
        if success then loadModel() else done(nil,err) end
    end) end
end
-- A transparent 2D viewport with authored colors and no scene exposure or tone mapping.
function Adapter.viewport(scene,camera)
    local viewport = Viewport:new(scene,camera)
    viewport:SetRenderPath(assert(cache:GetResource("XMLFile","RenderPaths/Cane2D.xml")))
    return Batch.prepareView(viewport)
end
Adapter.prepareViewport = Batch.prepareView

function Adapter.new(parent,asset,options)
    options = options or {}
    local node = parent:CreateChild(options.name or "Cane")
    local self = setmetatable({asset=asset,node=node,skeleton=cane.Skeleton.new(asset.data),
        state=cane.AnimationState.new(),mesh=Batch.new(node,asset,options.renderOrder or 0),anchors={},
        beforeWorldUpdate=options.beforeWorldUpdate,afterGeometryUpdate=options.afterGeometryUpdate,onEvent=options.onEvent},Adapter)
    self.hasPhysics = next(self.skeleton.physics) ~= nil
    self:sync()
    return self
end
function Adapter:play(name,loop,mix,track)
    local d=self.asset.data
    return self.state:set(track or 1,assert(d.animations[d.animationNames[name] or d.animationIds[name] or name],"Unknown Cane animation"),loop,mix)
end
function Adapter:sync()
    for _,anchor in ipairs(self.anchors) do mounts.pose(self.skeleton,anchor) end
    self.batchCount=self.mesh:update(self.skeleton.frame.draws)
end
function Adapter:boneAnchor(bone) return mounts.get(self,"bone",bone) end
function Adapter:slotAnchor(slot,followAttachment) return mounts.get(self,"slot",slot,followAttachment) end
function Adapter:pointAnchor(slot) return mounts.get(self,"point",slot) end
function Adapter:resetHostMotion() self.previousTransform=nil end
function Adapter:update(delta,edit)
    local s,state=self.skeleton,self.state
    state:update(delta); state:apply(s)
    if self.beforeWorldUpdate then self.beforeWorldUpdate(s) end
    if edit then edit(s) end
    if self.hasPhysics then mounts.motion(self) end
    s:updateWorld(delta); s:updateGeometry()
    if self.afterGeometryUpdate then self.afterGeometryUpdate(s) end
    self:sync()
    if #state.events>0 then
        local events=state:drain()
        if self.onEvent then for _,event in ipairs(events) do self.onEvent(event) end end
        return events
    end
end
function Adapter:dispose()
    if self.node then
        self.node:Remove()
        self.node,self.anchors,self.mesh,self.asset,self.previousTransform=nil,{},nil,nil,nil
        self.skeleton,self.state,self.beforeWorldUpdate,self.afterGeometryUpdate,self.onEvent=nil,nil,nil,nil,nil
    end
end
return Adapter
