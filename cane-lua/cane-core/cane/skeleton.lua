local Data,Frame = require("cane.data"),require("cane.frame")
local affine,geom,curve = require("cane.affine"),require("cane.geometry"),require("cane.curve")
local ik,transform,path,physics = require("cane.ik"),require("cane.transform"),require("cane.path"),require("cane.physics")
local floats = geom.floats
local Skeleton = {}
Skeleton.__index = Skeleton
local function copy(t) return table.move(t,1,#t,1,{}) end
function Skeleton.new(data)
    local pose = copy(data.setup)
    local s = setmetatable({data=data,pose=pose,world={},working=#data.constraints > 0 and {} or pose,
        x=0,y=0,scaleX=1,scaleY=1,tint={1,1,1,1},wind={1,0},gravity={0,-1},bases={},dirtyLocal={},ikPose={},sourceTransform={},
        frame=Frame.new(data),activeBones={},activeConstraints={},physics={},paths={},sliders={}},Skeleton)
    for i = 1,#data.bones*6 do s.world[i] = 0 end
    for i,c in ipairs(data.constraints) do
        if c.type == "physics" then s.physics[i] = physics.new()
        elseif c.type == "path" then s.paths[i] = path.new()
        elseif c.type == "slider" then s.sliders[i] = {cursors={}} end
    end
    s:setSkins({})
    s:updateWorld(0,"reset")
    s:updateGeometry()
    return s
end
function Skeleton:setupPose()
    table.move(self.data.setup,1,#self.pose,1,self.pose)
    self.frame:setup()
end
function Skeleton:rebuildSchedule()
    local data = self.data
    local plan = self.frame.attachments == data.attachments and data.schedule or Data.schedule(data,self.frame.attachments)
    local list,n = {},#data.constraints
    for _,step in ipairs(plan) do
        local yes
        if step > 0 then yes = self.activeBones[step]
        elseif -step <= n then yes = self.activeConstraints[-step]
        else yes = self.activeBones[-step-n] end
        if yes then list[#list+1] = step end
    end
    self.schedule = #list == #plan and plan or list
end
function Skeleton:applySkins(skins)
    local d = self.data
    local prev = self.activeConstraints
    self.activeConstraints = {}
    self.frame:skins(skins)
    for i,b in ipairs(d.bones) do self.activeBones[i] = not b.skinRequired end
    for i,c in ipairs(d.constraints) do self.activeConstraints[i] = not c.skinRequired end
    for _,skin in ipairs(skins) do
        for _,b in ipairs(skin.bones) do
            while b > 0 do self.activeBones[b] = true; b = d.parents[b] end
        end
        for _,c in ipairs(skin.constraints) do self.activeConstraints[c] = true end
    end
    for i,c in ipairs(d.constraints) do
        local b
        if c.type == "path" then b = d.slots[c.slot].bone
        elseif c.type == "slider" then b = c.source and c.source.bone
        else b = c.target or c.bone or c.source end
        if b and not self.activeBones[b] then self.activeConstraints[i] = false end
        if self.activeConstraints[i] and not prev[i] and self.physics[i] then physics.reset(self.physics[i]) end
    end
    for i,slot in ipairs(d.slots) do self.frame.active[i] = self.activeBones[slot.bone] end
    self:rebuildSchedule()
end
function Skeleton:setSkins(skins)
    self.hostSkins = {}
    for i,v in ipairs(skins) do
        self.hostSkins[i] = type(v) == "table" and v or assert(self.data.skins[self.data.skinNames[v] or self.data.skinIds[v] or v],"Unknown Cane skin")
    end
    self.animationSkin = -1
    self:applySkins(self.hostSkins)
end
-- -1 restores host skins, 0 selects default bindings, positive values select exported skins.
function Skeleton:setAnimationSkin(i)
    if self.animationSkin == i then return end
    self.animationSkin = i
    self:applySkins(i == -1 and self.hostSkins or i == 0 and {} or {self.data.skins[i]})
end
function Skeleton:addAttachment(a)
    if self.frame.attachments == self.data.attachments then self.frame.attachments = copy(self.frame.attachments) end
    local i = #self.frame.attachments+1
    self.frame.attachments[i] = a
    if a.type == "path" then self:rebuildSchedule() end
    return i
end
-- nil follows the skin, zero hides the slot, a positive index selects an attachment.
function Skeleton:setAttachment(slot,attachment)
    self.frame.overrides[slot] = attachment
end
function Skeleton:deform(slot)
    self.frame:resolve(slot,self.pose[self.data.slotOffset+(slot-1)*8],true)
    return self.frame:deform(slot,false)
end
local function slider(s,c,st)
    st.sampled = false
    local v,o = s.working,c.offset
    local mix,time = v[o+1],v[o]
    if mix == 0 then return end
    local from,source = c.source,nil
    if from then
        if not from["local"] and (s.scaleX == 0 or s.scaleY == 0) then return end
        source = transform.property(s,from.bone,from.property,from["local"])
        if not from["local"] and from.property == 0 and source < 0 then source = source+360 end
        time = (source-from.fromOffset)*from.scale+from.offset
        if not c.looped then time = math.max(0,time) end
    end
    v[o] = time
    local a,f = c.animation,s.frame
    if c.looped and a.duration > 0 then time = (time%a.duration+a.duration)%a.duration end
    st.sampled,st.time,st.source = true,time,source
    curve.apply(a,v,s.data.setup,time,mix,c.additive,st.cursors)
    for _,t in ipairs(a.drawOrders) do
        local key = curve.last(t.keys,time)
        if key > 0 then Frame.reorder(f.appliedOrder,t,t.keys[key].order) end
    end
    for _,t in ipairs(a.sequences) do
        f:resolve(t.slot,v[s.data.slotOffset+(t.slot-1)*8])
        local slot,key = f.slots[t.slot],curve.last(t.keys,time)
        if key > 0 and slot.sequence == t.sequence then slot.sequenceIndex = Frame.sequenceValue(t,time,key) end
    end
    for _,t in ipairs(a.deforms) do
        f:resolve(t.slot,v[s.data.slotOffset+(t.slot-1)*8])
        local key = curve.locate(t.timing,time)
        if key > 0 and f.slots[t.slot].geometry == t.geometry then Frame.deformKey(t,f:deform(t.slot,true),time,key,mix,c.additive) end
    end
end
function Skeleton:updateWorld(delta,mode)
    delta = delta or 0
    mode = mode or (delta == 0 and "pose" or "update")
    local d,n = self.data,#self.data.constraints
    if n > 0 then
        table.move(self.pose,1,#self.pose,1,self.working)
        for k in pairs(self.dirtyLocal) do self.dirtyLocal[k] = nil end
        if d.sliderOrder or next(d.sliderSlots) then self.frame:begin(self.pose) end
    end
    for _,step in ipairs(self.schedule) do
        if step > 0 then affine.update(self,step)
        elseif -step > n then
            local b = -step-n
            if self.dirtyLocal[b] then affine.sync(self,b) end
        else
            local i = -step
            local c = d.constraints[i]
            if c.type == "ik" then ik(self,c)
            elseif c.type == "transform" then transform.solve(self,c)
            elseif c.type == "path" then path.solve(self,c,self.paths[i])
            elseif c.type == "slider" then slider(self,c,self.sliders[i])
            else physics.solve(self,c,self.physics[i],delta,mode) end
        end
    end
end
function Skeleton:applied()
    for i = 1,#self.data.bones do if self.dirtyLocal[i] then affine.sync(self,i) end end
    return self.working
end
function Skeleton:updateGeometry() return self.frame:update(self) end
function Skeleton:localToWorld(b,x,y) return affine.point(self.world,b,x,y) end
function Skeleton:worldToLocal(b,x,y) return affine.inverse(self.world,b,x,y) end
function Skeleton:matchedTransformOffsets(i) return transform.match(self,self.data.constraints[i]) end
function Skeleton:sliderSample(i)
    local st = self.sliders[i]
    if self.activeConstraints[i] and st and st.sampled then return st.source,st.time end
end
function Skeleton:pathExtent(i)
    local st = self.paths[i]
    if self.activeConstraints[i] and st and st.points > 0 then return st.total,st.closed end
end
function Skeleton:pathSampleAt(i,value)
    local st,c = self.paths[i],self.data.constraints[i]
    if self.activeConstraints[i] and st and st.points > 0 then
        local x,y,dx,dy = path.sample(st,value*(c.positionMode == 1 and st.total or 1))
        return x,y,math.atan(dy,dx)
    end
end
function Skeleton:pathPoints(i,out)
    local st = self.paths[i]
    if not self.activeConstraints[i] or not st or st.points == 0 then return nil end
    out = out or {}
    for j = 0,st.points-1 do
        local p,q = j*4+1,j*3+1
        out[q],out[q+1],out[q+2] = st.targets[p],st.targets[p+1],math.atan(st.targets[p+3],st.targets[p+2])
    end
    return geom.trim(out,st.points*3)
end
function Skeleton:attachmentVertices(slot,i,deform,out)
    local a = self.frame.attachments[i]
    out = geom.world(a.geometry,self.world,self.data.slots[slot].bone,deform,out or {})
    floats(out)
    if a.type == "mesh" and a.placement then geom.place(a,out,self.scaleX,self.scaleY); floats(out) end
    return out
end
local function pointAngle(s,slot,rotation)
    local w,k = s.world,(s.data.slots[slot].bone-1)*6+1
    local angle = math.rad(rotation or 0)
    local co,si = math.cos(angle),math.sin(angle)
    return math.deg(math.atan(w[k+1]*co+w[k+3]*si,w[k]*co+w[k+2]*si))
end
function Skeleton:point(slot,attachment)
    local st = self.frame.slots[slot]
    local i = attachment or st.attachment
    local a = self.frame.attachments[i]
    if not a or a.type ~= "point" then return nil end
    local v = attachment and geom.world(a.geometry,self.world,self.data.slots[slot].bone,nil,{}) or st.vertices
    return v[1],v[2],pointAngle(self,slot,a.rotation)
end
function Skeleton:physicsReset(i)
    if i and i ~= 0 then
        if self.activeConstraints[i] and self.physics[i] then physics.reset(self.physics[i]) end
    else
        for j,st in pairs(self.physics) do if self.activeConstraints[j] then physics.reset(st) end end
    end
end
function Skeleton:physicsTranslate(x,y)
    for _,st in pairs(self.physics) do physics.translate(st,x,y) end
end
function Skeleton:physicsRotate(x,y,angle)
    for _,st in pairs(self.physics) do physics.rotate(st,x,y,angle) end
end
return Skeleton
