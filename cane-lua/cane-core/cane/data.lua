local decode = require("cane.codec")
local plans,geom = require("cane.bindings"),require("cane.geometry")
local M = {}
local function index(n, count)
    assert(math.tointeger(n) and n >= 0 and n < count, "Cane index out of range")
    return n+1
end
local function refs(values, count)
    local out = {}
    for i,n in ipairs(values) do out[i] = index(n,count) end
    return out
end
local function lookup(list)
    local names, ids = {}, {}
    for i,v in ipairs(list) do names[v.name],ids[v.id] = i,i end
    return names,ids
end
local function scratchCopy(v)
    if type(v) ~= "table" then return v end
    local copy = {}
    for k,x in pairs(v) do copy[k] = scratchCopy(x) end
    return copy
end
local function add(out, t) table.move(t,1,#t,#out+1,out) end

-- Positive steps update a bone. Negative steps execute a constraint or recover a local pose.
function M.schedule(d, attachments)
    local kids, ready, plan, scheduled, dirty = {}, {}, {}, {}, {}
    for i,parent in ipairs(d.parents) do
        kids[i] = {}
        if parent > 0 then table.insert(kids[parent], i) end
    end
    local function ensure(i)
        if ready[i] then return end
        if d.parents[i] > 0 then ensure(d.parents[i]) end
        plan[#plan+1],ready[i] = i,true
    end
    local function invalidate(i)
        for _,child in ipairs(kids[i]) do ready[child] = false; invalidate(child) end
    end
    for i,c in ipairs(d.constraints) do
        if c.type == "slider" then
            if c.source and not c.source["local"] then ensure(c.source.bone) end
        else
            if c.type == "path" then
                ensure(d.slots[c.slot].bone)
                for _,a in ipairs(attachments) do
                    if a.type == "path" and a.geometry.bones then
                        for _,bone in ipairs(a.geometry.bones) do ensure(bone) end
                    end
                end
            elseif c.type ~= "physics" then ensure(c.target or c.source) end
            for _,bone in ipairs(c.affected) do ensure(bone) end
        end
        plan[#plan+1] = -i
        for _,bone in ipairs(c.affected) do invalidate(bone) end
        for _,bone in ipairs(c.affected) do ready[bone] = c.type ~= "slider" end
    end
    for i = 1, #d.bones do ensure(i) end
    local function resolve(i)
        if dirty[i] then scheduled[#scheduled+1] = -(#d.constraints+i); dirty[i] = false end
    end
    local function before(i)
        for _,child in ipairs(kids[i]) do resolve(child) end
    end
    for _,step in ipairs(plan) do
        if step > 0 then
            before(step); resolve(step)
            scheduled[#scheduled+1] = step
        else
            local c = d.constraints[-step]
            if c.type ~= "slider" then for _,b in ipairs(c.affected) do before(b) end end
            if c.type == "ik" or c.type == "slider" or c.localTarget then for _,b in ipairs(c.affected) do resolve(b) end end
            if c.localSource then resolve(c.source) end
            if c.type == "slider" and c.source and c.source["local"] then resolve(c.source.bone) end
            scheduled[#scheduled+1] = step
            if c.type == "path" or c.type == "physics" or c.type == "transform" and not c.localTarget then
                for _,b in ipairs(c.affected) do dirty[b] = true end
            end
        end
    end
    return scheduled
end

function M.load(input)
    local d, buffers = decode(input)
    -- Compiling a caller-supplied document must not rewrite its disk indices.
    if type(input) == "table" then d = scratchCopy(d) end
    local function buffer(i, kind)
        local b = buffers[index(i,#buffers)]
        assert(b.type == kind, "Unexpected Cane buffer type")
        return b.data
    end
    local nb, ns, nc = #d.bones, #d.slots, #d.constraints
    local filters,wrap={nearest=true,linear=true},{clamp=true,["repeat"]=true,mirror=true}
    for _,page in ipairs(d.textures) do
        assert((page.colorSpace=="srgb" or page.colorSpace=="linear") and (page.alphaMode=="straight" or page.alphaMode=="premultiplied")
            and filters[page.minFilter] and filters[page.magFilter] and (not page.mipmapFilter or filters[page.mipmapFilter])
            and wrap[page.wrapU] and wrap[page.wrapV],"Unknown Cane atlas sampler")
    end
    d.setup,d.parents,d.lengths = {},{},{}
    for i,b in ipairs(d.bones) do
        d.parents[i] = b.parent and index(b.parent,i-1) or 0
        b.parent,d.lengths[i] = d.parents[i],b.length
        assert(#b.setup == 8 and index(b.setup[8],5))
        add(d.setup,b.setup)
    end
    for _,g in ipairs(d.geometries) do
        g.positions = buffer(g.positions,"f64")
        local w = g.weights
        if w then geom.prepare(g,buffer(w.starts,"u32"),refs(buffer(w.bones,"u32"),nb),buffer(w.values,"f64"))
        else geom.prepare(g) end
    end
    local function geometry(i) return d.geometries[index(i,#d.geometries)] end
    for _,seq in ipairs(d.sequences) do
        index(seq.setupIndex,#seq.frames)
        for _,f in ipairs(seq.frames) do
            f.texture,f.uvs,f.geometry = index(f.texture,#d.textures),buffer(f.uvs,"f32"),f.geometry and geometry(f.geometry)
        end
    end
    for _,a in ipairs(d.attachments) do
        local g = geometry(a.geometry)
        a.geometry = g
        if a.type == "mesh" then
            a.texture,a.uvs,a.indices = index(a.texture,#d.textures),buffer(a.uvs,"f32"),buffer(a.indices,"u32")
            assert(#a.uvs == 2*g.count and #a.indices%3 == 0,"Invalid Cane mesh")
            for _,v in ipairs(a.indices) do index(v,g.count) end
            if a.sequence then
                a.sequence = d.sequences[index(a.sequence,#d.sequences)]
                for _,f in ipairs(a.sequence.frames) do assert(#f.uvs == #a.uvs and (not f.geometry or f.geometry.count == g.count),"Sequence topology changed") end
            end
            if a.placement[1] == 0 and a.placement[2] == 0 then a.placement = nil end
        elseif a.type == "clipping" then a.endSlot = a.endSlot and index(a.endSlot,ns)
        elseif a.type == "point" then assert(g.count == 1,"Invalid Cane point")
        elseif a.type == "path" then
            local n = g.count-(a.closed and 0 or 1)
            assert(g.count == 0 or n >= 3 and n%3 == 0,"Invalid Cane path")
            assert(a.constantSpeed or #a.lengths >= g.count//3,"Missing path lengths")
        else assert(a.type == "bounding","Unknown Cane attachment") end
    end
    d.slotKeys = {}
    for i=1,ns do d.slotKeys[i] = {} end
    for i,k in ipairs(d.keys) do
        k.slot = index(k.slot,ns)
        d.slotKeys[k.slot][k.name] = i
    end
    local function bindings(list)
        local map = {}
        for _,v in ipairs(list) do map[index(v[1],#d.keys)] = v[2] == -1 and 0 or index(v[2],#d.attachments) end
        return map
    end
    d.defaultBindings = bindings(d.defaultBindings)
    for _,s in ipairs(d.skins) do
        s.bindings,s.bones,s.constraints = bindings(s.bindings),refs(s.bones,nb),refs(s.constraints,nc)
    end
    for _,c in ipairs(d.constraints) do
        c.offset = #d.setup+1
        local values, kind = nil,c.type
        if c.bones then c.bones = refs(c.bones,nb) end
        if kind == "ik" then
            c.target = index(c.target,nb)
            assert(#c.bones > 0,"Empty IK chain")
            for i = 2,#c.bones do assert(d.parents[c.bones[i]] == c.bones[i-1],"Disconnected IK chain") end
            values = {c.mix,c.bend,c.softness,c.compress and 1 or 0,c.stretch and 1 or 0,c.scaleY}
        elseif kind == "transform" then
            c.source = index(c.source,nb)
            table.sort(c.bones)
            for _,m in ipairs(c.mappings) do index(m.from,6); index(m.to,6) end
            values = c.mix
        elseif kind == "path" then
            c.slot = index(c.slot,ns)
            index(c.positionMode,2); index(c.spacingMode,4); index(c.rotateMode,3)
            values = {c.position,c.spacing,c.mixRotate,c.mixX,c.mixY}
        elseif kind == "physics" then
            c.bone = index(c.bone,nb)
            assert(c.step > 0 and c.step < math.huge,"Invalid physics step")
            values = {c.inertia,c.strength,c.damping,c.massInverse,c.wind,c.gravity,c.mix}
        elseif kind == "slider" then
            c.animation = d.animations[index(c.animation,#d.animations)]
            if c.source then c.source.bone = index(c.source.bone,nb); index(c.source.property,6) end
            values = {c.time,c.mix}
        else error("Unknown Cane constraint") end
        c.affected = c.bones or (kind == "physics" and {c.bone} or {})
        add(d.setup,values)
    end
    d.slotOffset = #d.setup+1
    for _,s in ipairs(d.slots) do
        s.bone = index(s.bone,nb)
        if s.attachment then index(s.attachment,#d.keys) end
        index(s.blend,4)
        d.setup[#d.setup+1] = s.attachment or -1
        add(d.setup,s.color); add(d.setup,s.dark or {0,0,0})
    end
    local pool = buffer(d.curves,"f64")
    local function timeline(t,n)
        local channel = index(t[1],n or #d.setup)
        local kind,off,count,stride = t[2],t[3],t[4],t[5]
        index(kind,5)
        assert(math.tointeger(count) and count >= 0 and math.tointeger(off) and off >= 0 and (stride == 2 or stride == 8) and off+count*(1+stride) <= #pool,"Invalid Cane timeline")
        for j = off+2,off+count do assert(pool[j] > pool[j-1],"Unsorted Cane timeline") end
        return {pool=pool,channel=channel,kind=kind,offset=off,count=count,stride=stride}
    end
    for _,a in ipairs(d.animations) do
        for i,t in ipairs(a.timelines) do a.timelines[i] = timeline(t) end
        for _,t in ipairs(a.deforms) do
            t.slot,t.geometry,t.timing,t.frames = index(t.slot,ns),geometry(t.geometry),timeline(t.timing,math.max(1,#d.setup)),buffer(t.frames,"u32")
            assert(#t.frames == t.timing.count,"Invalid deform timing")
            for j,b in ipairs(t.vertices) do
                t.vertices[j] = buffer(b,"f64")
                assert(#t.vertices[j] == #t.geometry.positions,"Invalid deform vertices")
            end
            for _,v in ipairs(t.frames) do index(v,#t.vertices) end
            if t.offset then
                t.offset.timing,t.offset.direction = timeline(t.offset.timing,math.max(1,#d.setup)),buffer(t.offset.direction,"f64")
                assert(#t.offset.direction == #t.geometry.positions,"Invalid deform direction")
            end
        end
        for _,t in ipairs(a.sequences) do
            t.slot,t.sequence = index(t.slot,ns),d.sequences[index(t.sequence,#d.sequences)]
            for _,k in ipairs(t.keys) do index(k.mode,7) end
        end
        for _,t in ipairs(a.drawOrders) do
            t.slots,t.members = refs(t.slots,ns),{}
            table.sort(t.slots)
            for _,v in ipairs(t.slots) do assert(not t.members[v],"Duplicate draw group slot"); t.members[v] = true end
            for _,k in ipairs(t.keys) do
                k.order = refs(k.order,ns)
                local seen = {}
                assert(#k.order == #t.slots,"Incomplete draw order")
                for _,v in ipairs(k.order) do assert(t.members[v] and not seen[v],"Invalid draw order"); seen[v] = true end
            end
        end
        for _,k in ipairs(a.physicsResets) do
            k.constraint = k.constraint and index(k.constraint,nc) or 0
            assert(k.constraint == 0 or d.constraints[k.constraint].type == "physics","Invalid physics reset")
        end
        a.bindings,a.deformBindings = plans.prepare({{animation=a}})
        a.skins = a.skins or {}
        for _,k in ipairs(a.skins) do k.skin = k.skin and index(k.skin,#d.skins) or 0 end
        for _,e in ipairs(a.events) do assert(math.tointeger(e.integer) and e.integer >= -2147483648 and e.integer <= 2147483647,"Invalid event integer") end
    end
    d.sliderSlots,d.sliderOrder = {},false
    for _,c in ipairs(d.constraints) do
        if c.type == "slider" then
            local a = c.animation
            local bones = {}
            for _,t in ipairs(a.timelines) do
                if t.channel <= nb*8 then
                    local b = (t.channel-1)//8+1
                    if not bones[b] then c.affected[#c.affected+1],bones[b] = b,true end
                elseif t.kind == 4 then d.sliderSlots[(t.channel-d.slotOffset)//8+1] = true end
            end
            for _,t in ipairs(a.deforms) do d.sliderSlots[t.slot] = true end
            for _,t in ipairs(a.sequences) do d.sliderSlots[t.slot] = true end
            d.sliderOrder = d.sliderOrder or #a.drawOrders > 0
        end
    end
    d.schedule = M.schedule(d,d.attachments)
    d.boneNames,d.boneIds = lookup(d.bones)
    d.slotNames,d.slotIds = lookup(d.slots)
    d.animationNames,d.animationIds = lookup(d.animations)
    d.skinNames,d.skinIds = lookup(d.skins)
    d.constraintNames,d.constraintIds = lookup(d.constraints)
    d.attachmentNames,d.attachmentIds = lookup(d.attachments)
    return d
end
return M
