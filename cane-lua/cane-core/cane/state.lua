local curve,Frame = require("cane.curve"),require("cane.frame")
local min,max = math.min,math.max
local empty = {}
local Entry = {}; Entry.__index = Entry
local State = {}; State.__index = State
local function entry(a,loop,mix)
    return setmetatable({animation=a,loop=loop or false,mixDuration=mix,time=0,speed=1,alpha=1,
        rangeStart=0,rangeEnd=a and a.duration or 0,mixTime=0,delay=0,trackEnd=a and math.huge or mix,
        eventThreshold=0,attachmentThreshold=0,alphaAttachmentThreshold=0,drawOrderThreshold=0,
        eventTime=-2^-52,cursors={},deformCursors={}},Entry)
end
function Entry:sampleTime()
    local d = max(0,self.rangeEnd-self.rangeStart)
    local t = self.loop and d > 0 and (math.fmod(self.time,d)+d)%d or max(0,min(d,self.time))
    return self.reverse and self.rangeStart+d-t or self.rangeStart+t
end
function Entry:seek(time,emit)
    self.time,self.rotations = time,nil
    if not emit then self.eventTime = time end
end
function Entry:resetRotationDirections() self.rotations = nil end
function Entry:mix()
    if self.delay > 0 then return 0 end
    local ratio = self.mixDuration == 0 and 1 or max(0,min(1,self.mixTime/self.mixDuration))
    local t = self.mixCurve
    if t then
        local k = curve.locate(t,ratio)
        if k > 0 then return curve.value(t,ratio,k) end
    end
    return ratio
end
local plans = require("cane.bindings")
local find = plans.find
local function appendUnique(list,t,field)
    if not find(list,t,field) then list[#list+1] = t end
end
local function resetMissing(old,new,resets,field)
    for _,t in ipairs(old) do if not find(new,t,field) then resets[#resets+1] = t end end
end
-- Channel ownership and geometry matching change only when a track changes.
local function bind(track)
    local a = #track.entries == 1 and track.entries[1].animation
    if a and a.bindings then track.bindings,track.deforms = a.bindings,a.deformBindings
    else track.bindings,track.deforms = plans.prepare(track.entries) end
end
function State.new()
    return setmetatable({speed=1,events={},tracks={},owned={},resetOnce={},deforms={},resetDeforms={},
        sequences={},resetSequences={},orders={},resetOrders={},physicsResets={}},State)
end
function State:rebind()
    local channels,deforms,sequences,orders,seen = {},{},{},{},{}
    self.skinTracks = false
    for _,track in ipairs(self.tracks) do
        local lower = {}
        track.lower = lower
        for _,b in ipairs(track.bindings) do lower[b],channels[b.channel] = channels[b.channel],true end
        for _,b in ipairs(track.deforms) do
            lower[b] = find(deforms,b,"geometry") ~= nil
            if not lower[b] then deforms[#deforms+1] = b end
        end
        for _,e in ipairs(track.entries) do
            local a = e.animation
            if a then
                if #a.skins > 0 then self.skinTracks = true end
                for _,t in ipairs(a.sequences) do appendUnique(sequences,t,"sequence") end
                for _,t in ipairs(a.drawOrders) do if not seen[t] then seen[t],orders[#orders+1] = true,t end end
            end
        end
    end
    for k in pairs(self.owned) do if not channels[k] then self.resetOnce[k] = true end end
    for _,t in ipairs(self.orders) do if not seen[t] then self.resetOrders[#self.resetOrders+1] = t end end
    resetMissing(self.deforms,deforms,self.resetDeforms,"geometry")
    resetMissing(self.sequences,sequences,self.resetSequences,"sequence")
    self.owned,self.deforms,self.sequences,self.orders = channels,deforms,sequences,orders
end
local function emit(s,kind,i,e,key)
    s.events[#s.events+1] = {type=kind,track=i,entry=e,key=key}
end
local function finish(s,i,e) emit(s,"end",i,e); emit(s,"dispose",i,e) end
function State:current(i)
    local t = self.tracks[i]
    return t and t.entries[#t.entries]
end
function State:queued(i) return self.tracks[i] and self.tracks[i].queue or empty end
function State:removeQueued(i,index)
    local t = self.tracks[i]
    if not t or not t.queue[index] then return false end
    emit(self,"dispose",i,table.remove(t.queue,index).entry)
    return true
end
function State:set(i,a,loop,mix)
    assert(math.tointeger(i) and i >= 1,"Lua tracks start at 1")
    while #self.tracks < i do self.tracks[#self.tracks+1] = {entries={},queue={},bindings={},deforms={},times={},mixes={}} end
    local t,e = self.tracks[i],entry(a,loop,mix or 0)
    local old = self:current(i)
    if old then emit(self,"interrupt",i,old) end
    for _,q in ipairs(t.queue) do emit(self,"dispose",i,q.entry) end
    t.queue = {}
    if e.mixDuration == 0 then
        for _,v in ipairs(t.entries) do finish(self,i,v) end
        t.entries = {}
    end
    t.entries[#t.entries+1] = e
    bind(t); self:rebind(); emit(self,"start",i,e)
    return e
end
function State:add(i,a,loop,delay,mix)
    local current = self:current(i)
    if not current then return self:set(i,a,loop,mix) end
    local q = self.tracks[i].queue
    local previous = q[#q] and q[#q].entry or current
    local e = entry(a,loop,mix or 0)
    delay = delay or -1
    if delay < 0 then
        local d = previous.rangeEnd-previous.rangeStart
        local complete = previous.loop and d > 0 and (math.floor(previous.time/d)+1)*d or d
        delay = max(0,complete-e.mixDuration*previous.speed)
    end
    q[#q+1] = {entry=e,delay=delay}
    return e
end
function State:clear(i)
    local t = self.tracks[i]
    if not t then return end
    for _,e in ipairs(t.entries) do finish(self,i,e) end
    for _,q in ipairs(t.queue) do emit(self,"dispose",i,q.entry) end
    t.entries,t.queue = {},{}
    bind(t); self:rebind()
end
local function collect(s,e,i,enabled)
    local previous,time = e.eventTime,e.time
    if time < previous then return end
    local d = max(0,e.rangeEnd-e.rangeStart)
    local loop = e.loop and d > 0
    local first = loop and math.floor(max(0,previous)/d) or 0
    local last = loop and math.floor(max(0,time)/d) or 0
    local keys = e.animation and e.animation.events or empty
    for cycle = first,last do
        if enabled then
            for j = 1,#keys do
                local k = keys[e.reverse and #keys-j+1 or j]
                if k.time >= e.rangeStart and k.time <= e.rangeEnd then
                    local at = cycle*d+(e.reverse and e.rangeEnd-k.time or k.time-e.rangeStart)
                    if at > previous and at <= time then emit(s,"event",i,e,k) end
                end
            end
        end
        local complete = (cycle+1)*d
        if complete > previous and complete <= time then emit(s,"complete",i,e) end
    end
    for _,k in ipairs(e.animation and e.animation.physicsResets or empty) do
        if k.time >= e.rangeStart and k.time <= e.rangeEnd then
            local phase = e.reverse and e.rangeEnd-k.time or k.time-e.rangeStart
            local at = loop and phase+max(0,math.floor((previous-phase)/d)+1)*d or phase
            if at > previous and at <= time then s.physicsResets[k.constraint] = true end
        end
    end
end
function State:update(delta)
    delta = delta*self.speed
    local changed = false
    for i,t in ipairs(self.tracks) do
        local entries = t.entries
        for j,e in ipairs(entries) do
            local next = entries[j+1]
            local elapsed = e.delay > 0 and max(0,delta-e.delay) or delta
            e.delay = max(0,e.delay-delta)
            if not next or next.delay > 0 or next.mixTime < next.mixDuration then e.time = e.time+elapsed*e.speed end
            e.mixTime = e.mixTime+elapsed
        end
        local rebound = false
        while #t.queue > 0 do
            local old,q = entries[#entries],t.queue[1]
            if old.time < q.delay or old.speed <= 0 then break end
            local e,elapsed = q.entry,(old.time-q.delay)/old.speed
            local active = max(0,elapsed-e.delay)
            e.delay,e.time,e.mixTime = max(0,e.delay-elapsed),active*e.speed,active
            table.remove(t.queue,1); entries[#entries+1] = e
            emit(self,"interrupt",i,old); emit(self,"start",i,e); rebound = true
        end
        local done = #entries > 1
        for j,e in ipairs(entries) do
            if j > 1 and (e.delay ~= 0 or e.mixTime < e.mixDuration) then done = false end
            if e.delay <= 0 then
                local next = entries[j+1]
                collect(self,e,i,not next or next.delay > 0 or next:mix() < e.eventThreshold)
                e.eventTime = e.time
            end
        end
        if done then
            for j = 1,#entries-1 do finish(self,i,entries[j]) end
            entries = {entries[#entries]}; t.entries = entries; rebound = true
        end
        local e = entries[#entries]
        if e and e.delay == 0 and e.time >= e.trackEnd and #t.queue == 0 then
            for _,v in ipairs(entries) do finish(self,i,v) end
            t.entries = {}; rebound = true
        end
        if rebound then bind(t); changed = true end
    end
    if changed then self:rebind() end
end
local function contribution(t,indices,i,discrete)
    local e,next = t.entries[i],t.entries[i+1]
    local alpha = e.alpha*t.mixes[i]
    if next then
        local m = t.mixes[i+1]
        if not e.additive and not discrete and not next.additive and indices[i+1] then
            local keep = 1-m*next.alpha
            if keep > 0 then alpha = alpha*((1-m)/keep) end
            for j = i+2,#t.entries do
                if t.entries[j].additive or not indices[j] then alpha = alpha*(1-t.mixes[j]); break end
            end
        else alpha = alpha*(1-m) end
    end
    return alpha
end
local function blend(e,b,i,from,to,alpha,incoming,lower)
    if b.kind == 1 and e.shortestRotation and not lower and i == b.first then return from+(to-from)*alpha end
    if b.kind ~= 1 or e.shortestRotation or alpha == 0 or alpha == 1 then return curve.mix(from,to,alpha,b.kind,incoming) end
    e.rotations = e.rotations or {}
    local history = e.rotations[b.channel]
    local raw = curve.delta(to-from)
    local turn = history and history[2]+curve.angle(raw-history[1]) or raw
    if history then history[1],history[2] = raw,turn else e.rotations[b.channel] = {raw,turn} end
    return from+turn*alpha
end
function State:applyPose(pose,setup)
    for k in pairs(self.resetOnce) do pose[k],self.resetOnce[k] = setup[k],nil end
    for _,t in ipairs(self.tracks) do
        for i,e in ipairs(t.entries) do t.times[i],t.mixes[i] = e:sampleTime(),i == 1 and 1 or e:mix() end
        local e = t.entries[1]
        if #t.entries == 1 and e.delay == 0 and e.alpha == 1 and not e.additive and e.alphaAttachmentThreshold == 0 then
            local time = t.times[1]
            for _,b in ipairs(t.bindings) do
                local j = b.indices[1]
                local line = e.animation.timelines[j]
                local key = curve.locate(line,time,e.cursors[j])
                e.cursors[j] = key
                if key > 0 then pose[b.channel] = curve.value(line,time,key)
                elseif not t.lower[b] then pose[b.channel] = setup[b.channel] end
            end
        else
            for _,b in ipairs(t.bindings) do
                local k = b.channel
                local v = (t.lower[b] and pose or setup)[k]
                for i,entry in ipairs(t.entries) do
                    local j = b.indices[i]
                    if entry.delay <= 0 and j then
                        local next,time = t.entries[i+1],t.times[i]
                        local outgoing = next and next.delay == 0
                        local discrete = b.kind >= 3
                        local alpha = contribution(t,b.indices,i,discrete)
                        local line = entry.animation.timelines[j]
                        local key = curve.locate(line,time,entry.cursors[j])
                        entry.cursors[j] = key
                        if key == 0 then
                            if not t.lower[b] and not discrete and not entry.additive then
                                v = i == b.first and setup[k] or blend(entry,b,i,v,setup[k],alpha,false,t.lower[b])
                            end
                        else
                            local sample = curve.value(line,time,key)
                            if discrete then
                                if (not outgoing or t.mixes[i+1] < entry.attachmentThreshold) and (b.kind ~= 4 or alpha >= entry.alphaAttachmentThreshold) then v = sample end
                            elseif entry.additive then v = v+(sample-setup[k])*alpha
                            else v = blend(entry,b,i,v,sample,alpha,not outgoing,t.lower[b]) end
                        end
                    end
                end
                pose[k] = v
            end
        end
    end
end
local function resetTargets(s,targets,field)
    local f = s.frame
    for _,t in ipairs(targets) do
        f:resolve(t.slot,s.pose[s.data.slotOffset+(t.slot-1)*8],true)
        local slot = f.poseSlots[t.slot]
        if slot[field] == t[field] then
            if field == "sequence" then slot.sequenceIndex = -1
            else local out = f:deform(t.slot); for j = 1,#out do out[j] = 0 end end
        end
    end
end
function State:apply(s)
    self:applyPose(s.pose,s.data.setup)
    if self.skinTracks or s.animationSkin ~= -1 then
        local skin = -1
        for _,t in ipairs(self.tracks) do
            for i,e in ipairs(t.entries) do
                local next,a = t.entries[i+1],e.animation
                local outgoing = next and next.delay == 0
                local mix = outgoing and t.mixes[i+1] or 0
                if e.delay <= 0 and a and #a.skins > 0 and (not outgoing or mix < e.attachmentThreshold) and e.alpha*t.mixes[i]*(1-mix) >= e.alphaAttachmentThreshold then
                    local key = curve.last(a.skins,t.times[i])
                    if key > 0 then skin = a.skins[key].skin end
                end
            end
        end
        s:setAnimationSkin(skin)
    end
    for i in pairs(self.physicsResets) do s:physicsReset(i); self.physicsResets[i] = nil end
    local f = s.frame
    for _,g in ipairs(self.resetOrders) do Frame.reorder(f.order,g,g.slots) end
    for _,g in ipairs(self.orders) do Frame.reorder(f.order,g,g.slots) end
    for _,t in ipairs(self.tracks) do
        for i,e in ipairs(t.entries) do
            if e.delay <= 0 and e.animation then
                local next = t.entries[i+1]
                for _,g in ipairs(e.animation.drawOrders) do
                    if not next or next.delay ~= 0 or #g.slots == #f.order and t.mixes[i+1] < e.drawOrderThreshold then
                        local k = curve.last(g.keys,t.times[i])
                        if k > 0 then Frame.reorder(f.order,g,g.keys[k].order) end
                    end
                end
            end
        end
    end
    resetTargets(s,self.resetSequences,"sequence"); resetTargets(s,self.sequences,"sequence")
    for _,t in ipairs(self.tracks) do
        local i = #t.entries
        while i > 0 and t.entries[i].delay > 0 do i = i-1 end
        local e = t.entries[i]
        if e and e.animation then
            for _,line in ipairs(e.animation.sequences) do
                local slot = f.poseSlots[line.slot]
                if slot.sequence == line.sequence and slot.attachment > 0 then
                    local key = curve.last(line.keys,t.times[i])
                    if key > 0 then slot.sequenceIndex = Frame.sequenceValue(line,t.times[i],key) end
                end
            end
        end
    end
    resetTargets(s,self.resetDeforms,"geometry"); resetTargets(s,self.deforms,"geometry")
    for _,t in ipairs(self.tracks) do
        for _,b in ipairs(t.deforms) do
            if f.poseSlots[b.slot].geometry == b.geometry then
                local out = f:deform(b.slot)
                for i,e in ipairs(t.entries) do
                    local j = b.indices[i]
                    if e.delay <= 0 and j then
                        local line,time = e.animation.deforms[j],t.times[i]
                        local key = curve.locate(line.timing,time,e.deformCursors[j])
                        e.deformCursors[j] = key
                        local alpha = contribution(t,b.indices,i)
                        if key > 0 then Frame.deformKey(line,out,time,key,alpha,e.additive)
                        elseif not t.lower[b] and not e.additive then
                            local keep = i == b.first and 0 or 1-alpha
                            for n = 1,#out do out[n] = out[n]*keep end
                        end
                    end
                end
            end
        end
    end
    if #self.resetSequences > 0 then self.resetSequences = {} end
    if #self.resetDeforms > 0 then self.resetDeforms = {} end
    if #self.resetOrders > 0 then self.resetOrders = {} end
end
function State:drain()
    local events = self.events
    self.events = {}
    return events
end
return State
