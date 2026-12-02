local geom,clip,curve = require("cane.geometry"),require("cane.clip"),require("cane.curve")
local Frame = {}
Frame.__index = Frame
local function slotState(i)
    return {attachment=0,sequenceIndex=-1,vertices={},draw={slot=i,light={},dark={}}}
end
function Frame.new(data)
    local f = setmetatable({data=data,attachments=data.attachments,slots={},poseSlots={},draws={},order={},overrides={},active={},clip=clip.new()},Frame)
    f.appliedOrder = data.sliderOrder and {} or f.order
    for i = 1,#data.slots do
        f.slots[i] = slotState(i)
        f.poseSlots[i] = data.sliderSlots[i] and slotState(i) or f.slots[i]
        f.order[i],f.appliedOrder[i] = i,i
    end
    return f
end
function Frame:setup()
    for i,slot in ipairs(self.poseSlots) do
        self.overrides[i],self.order[i],slot.sequenceIndex = nil,i,-1
        if slot.deform then for j = 1,#slot.deform do slot.deform[j] = 0 end end
    end
end
function Frame:skins(skins)
    local bindings = {}
    for k,v in pairs(self.data.defaultBindings) do bindings[k] = v end
    for _,skin in ipairs(skins) do for k,v in pairs(skin.bindings) do bindings[k] = v end end
    self.bindings = bindings
end
local function selected(seq,n)
    if n < 0 then n = seq.setupIndex end
    return seq.frames[math.max(1,math.min(#seq.frames,n+1))]
end
function Frame:resolve(slot,key,input)
    local st = (input and self.poseSlots or self.slots)[slot]
    local override = self.overrides[slot]
    local att = self.active[slot] and (override or self.bindings[key+1]) or 0
    st.attachment = att or 0
    if not att or att == 0 then
        st.geometry,st.sequence,st.sequenceIndex = nil,nil,-1
        return nil
    end
    local a = self.attachments[att]
    local seq = a.sequence
    if st.sequence ~= seq then st.sequence,st.sequenceIndex = seq,-1 end
    local g = seq and selected(seq,st.sequenceIndex).geometry or a.geometry
    if st.geometry ~= g then
        st.geometry,st.deform = g,nil
        if #st.vertices ~= g.count*2 then st.vertices = {} end
    end
    return a
end
function Frame:deform(slot,applied)
    local st = (applied and self.slots or self.poseSlots)[slot]
    if not st.geometry then return nil end
    if not st.deform then
        st.deform = {}
        for i = 1,#st.geometry.positions do st.deform[i] = 0 end
    end
    return st.deform
end
function Frame:begin(pose)
    if self.appliedOrder ~= self.order then table.move(self.order,1,#self.order,1,self.appliedOrder) end
    for slot in pairs(self.data.sliderSlots) do
        self:resolve(slot,pose[self.data.slotOffset+(slot-1)*8],true)
        local a,b = self.poseSlots[slot],self.slots[slot]
        b.attachment,b.geometry,b.sequence,b.sequenceIndex = a.attachment,a.geometry,a.sequence,a.sequenceIndex
        if a.deform then
            b.deform = b.deform or {}
            table.move(a.deform,1,#a.deform,1,b.deform)
            geom.trim(b.deform,#a.deform)
        else b.deform = nil end
    end
end
function Frame.reorder(out,group,order)
    local j = 1
    for i,slot in ipairs(out) do
        if group.members[slot] then out[i] = order[j]; j = j+1 end
        if j > #order then break end
    end
end
function Frame.sequenceValue(t,time,key)
    local k,n = t.keys[key],#t.sequence.frames
    if k.mode == 0 then return k.index end
    local index = k.index+(k.delay > 0 and math.floor((time-k.time)/k.delay+1e-9) or 0)
    if k.mode == 1 then return math.min(n-1,index) end
    if k.mode == 4 then return math.max(0,n-1-index) end
    if k.mode == 2 then return index%n end
    if k.mode == 5 then return n-1-index%n end
    if n == 1 then return 0 end
    local p = 2*n-2
    local phase = (index+(k.mode == 6 and n-1 or 0))%p
    return phase < n and phase or p-phase
end
function Frame.deformKey(t,out,time,key,alpha,add)
    local frame = t.frames[key]+1
    local a,b = t.vertices[frame],t.vertices[frame+1] or t.vertices[frame]
    local mix = curve.value(t.timing,time,key)
    if alpha == 1 and not add and mix == 0 then table.move(a,1,#a,1,out)
    else
        for i = 1,#a do
            local v = a[i]+(b[i]-a[i])*mix
            out[i] = out[i]+(add and v or v-out[i])*alpha
        end
    end
    if t.offset then
        local o = t.offset
        local at = curve.locate(o.timing,time,key)
        local v = at == 0 and 0 or curve.value(o.timing,time,at)*alpha
        if v ~= 0 then for i = 1,#out do out[i] = out[i]+o.direction[i]*v end end
    end
end
local pack,unpack = string.pack,string.unpack
local white = {1,1,1,1}
local function tint(out,r,g,b,a)
    if (r == 0 or r == 1) and (g == 0 or g == 1) and (b == 0 or b == 1) and (a == 0 or a == 1) then
        out[1],out[2],out[3],out[4] = r*1.0,g*1.0,b*1.0,a*1.0
    else
        out[1],out[2],out[3],out[4] = unpack("<ffff",pack("<ffff",r,g,b,a))
    end
end
function Frame:update(s)
    local w,v,clipper,count = s.world,s.working,self.clip,0
    local c,slots,base = s.tint,self.data.slots,self.data.slotOffset
    local red,green,blue,alpha = c[1],c[2],c[3],c[4]
    clipper.active = false
    for _,i in ipairs(self.appliedOrder) do
        local slot,st,p = slots[i],self.slots[i],base+(i-1)*8
        local a = self:resolve(i,v[p])
        if a then
            local draw,g,vertices = st.draw,st.geometry,st.vertices
            geom.world(g,w,slot.bone,st.deform,vertices)
            geom.floats(vertices)
            draw.vertices,draw.vertexCount = vertices,g.count
            if a.type == "clipping" then
                clip.start(clipper,vertices,a.endSlot,a.convex,a.inverse)
            elseif a.type == "mesh" then
                if a.placement then geom.place(a,vertices,s.scaleX,s.scaleY); geom.floats(vertices) end
                draw.attachment,draw.texture,draw.blend = st.attachment,a.texture,slot.blend
                draw.uvs,draw.indices,draw.indexCount = a.uvs,a.indices,#a.indices
                if a.sequence then
                    local f = selected(a.sequence,st.sequenceIndex)
                    draw.uvs,draw.texture = f.uvs,f.texture
                end
                draw.clipped = clipper.active
                if clipper.active then
                    st.clipped = st.clipped or {vertices={},uvs={},indices={}}
                    local b = st.clipped
                    clip.mesh(clipper,vertices,draw.uvs,a.indices,b)
                    draw.vertices,draw.uvs,draw.indices = b.vertices,b.uvs,b.indices
                    draw.vertexCount,draw.indexCount = b.vertexCount,b.indexCount
                end
                local color = a.color or white
                tint(draw.light,v[p+1]*red*(color[1] or 1),v[p+2]*green*(color[2] or 1),v[p+3]*blue*(color[3] or 1),v[p+4]*alpha*(color[4] or 1))
                tint(draw.dark,v[p+5],v[p+6],v[p+7],slot.dark and 1 or 0)
                if draw.indexCount > 0 then count = count+1; self.draws[count] = draw end
            end
        end
        if i == clipper.endSlot then clipper.active = false end
    end
    geom.trim(self.draws,count)
    return self.draws
end
function Frame:bounds(i)
    local st = self.slots[i]
    if st.attachment == 0 then return nil end
    local d = st.draw
    if self.attachments[st.attachment].type == "mesh" and d.indexCount == 0 then return nil end
    return geom.bounds(d.vertices,d.vertexCount)
end
function Frame:contains(i,x,y)
    local st = self.slots[i]
    if st.attachment == 0 then return false end
    if self.attachments[st.attachment].type ~= "mesh" then return geom.inside(st.vertices,x,y) end
    local d = st.draw
    local v,idx = d.vertices,d.indices
    for j = 1,d.indexCount,3 do
        local a,b,c = idx[j]*2+1,idx[j+1]*2+1,idx[j+2]*2+1
        local ab = geom.cross(v[a],v[a+1],v[b],v[b+1],x,y)
        local bc = geom.cross(v[b],v[b+1],v[c],v[c+1],x,y)
        local ca = geom.cross(v[c],v[c+1],v[a],v[a+1],x,y)
        if (ab >= 0 and bc >= 0 and ca >= 0 or ab <= 0 and bc <= 0 and ca <= 0) and (ab ~= 0 or bc ~= 0 or ca ~= 0) then return true end
    end
    return false
end
function Frame:intersect(i,ax,ay,bx,by)
    local st = self.slots[i]
    if st.attachment == 0 then return nil end
    if self:contains(i,ax,ay) then return 0,ax,ay,0,0 end
    local d = st.draw
    local mesh = self.attachments[st.attachment].type == "mesh"
    local v,n = mesh and d.vertices or st.vertices,mesh and d.indexCount or #st.vertices//2
    local best,nx,ny = math.huge,0,0
    for j = 0,n-1 do
        local a = (mesh and d.indices[j+1] or j)*2+1
        local b = (mesh and d.indices[j-j%3+(j+1)%3+1] or (j+1)%n)*2+1
        local hit = geom.intersection(ax,ay,bx,by,v[a],v[a+1],v[b],v[b+1])
        if hit and hit < best then best,nx,ny = hit,v[b+1]-v[a+1],v[a]-v[b] end
    end
    if best < math.huge then
        local len = math.sqrt(nx*nx+ny*ny)
        local f = len == 0 and 0 or (nx*(bx-ax)+ny*(by-ay)>0 and -1 or 1)/len
        return best,ax+(bx-ax)*best,ay+(by-ay)*best,nx*f,ny*f
    end
end
function Frame:clipping(slot,before)
    local active,last
    for _,i in ipairs(self.appliedOrder) do
        local st = self.slots[i]
        if st.attachment == 0 and last == i then active = nil end
        if before and i == slot then break end
        local a = self.attachments[st.attachment]
        if not active and a and a.type == "clipping" then active,last = i,a.endSlot end
        if i == slot then break end
        if last == i then active = nil end
    end
    if not active then return nil end
    self.queryClip = self.queryClip or clip.new()
    local st,q = self.slots[active],self.queryClip
    local a = self.attachments[st.attachment]
    q.active = false
    clip.start(q,st.vertices,last,a.convex,a.inverse)
    return active,st.attachment,q.polygon,q.convex and 1 or #q.triangles//3,q.inverse
end
return Frame
