local affine = require("cane.affine")
local wrap = require("cane.curve").angle
local M = {}
local rad,deg = 180/math.pi,math.pi/180
local abs,min,max,atan = math.abs,math.min,math.max,math.atan
local channels = {[0]=2,0,1,3,4,6}
local function len(a,b) return math.sqrt(a*a+b*b) end
function M.property(s,bone,prop,localSpace)
    if localSpace then
        if s.dirtyLocal[bone] then affine.sync(s,bone) end
        return s.working[(bone-1)*8+1+channels[prop]]
    end
    local w,k = s.world,(bone-1)*6+1
    if prop == 1 then return w[k+4]/s.scaleX end
    if prop == 2 then return w[k+5]/s.scaleY end
    if prop == 3 then return len(w[k]/s.scaleX,w[k+1]/s.scaleY) end
    if prop == 4 then return len(w[k+2]/s.scaleX,w[k+3]/s.scaleY) end
    local angle = atan(w[k+1]/s.scaleY,w[k]/s.scaleX)*rad
    return prop == 0 and angle or atan(w[k+3]/s.scaleY,w[k+2]/s.scaleX)*rad-angle-90
end
local function rotationSign(s,c)
    local w,k = s.world,(c.source-1)*6+1
    return (c.localSource or (w[k]*w[k+3]-w[k+1]*w[k+2])*s.scaleX*s.scaleY>0) and 1 or -1
end
local function source(s,c,out)
    for i = 1,6 do out[i] = M.property(s,c.source,i-1,c.localSource) end
    local o,w,k = c.offsets,s.world,(c.source-1)*6+1
    out[1] = out[1]+o[1]*rotationSign(s,c)
    if c.localSource then out[2],out[3] = out[2]+o[2],out[3]+o[3]
    else
        out[2],out[3] = out[2]+(w[k]*o[2]+w[k+2]*o[3])/s.scaleX,out[3]+(w[k+1]*o[2]+w[k+3]*o[3])/s.scaleY
        if out[1] < 0 then out[1] = out[1]+360 end
    end
    for i = 4,6 do out[i] = out[i]+o[i] end
end
local function apply(s,bone,prop,value,mix,localSpace,additive)
    if mix == 0 then return end
    if localSpace then
        local p,v = (bone-1)*8+1+channels[prop],s.working
        if prop == 3 or prop == 4 then
            if additive then v[p] = v[p]*(1+(value-1)*mix)
            elseif v[p] ~= 0 then v[p] = v[p]+(value-v[p])*mix end
        else v[p] = v[p]+(additive and value or value-v[p])*mix end
        return
    end
    local m,k,gx,gy = s.world,(bone-1)*6+1,s.scaleX,s.scaleY
    if prop == 1 or prop == 2 then
        local p = k+prop+3
        m[p] = m[p]+(value*(prop == 1 and gx or gy)-(additive and 0 or m[p]))*mix
    elseif prop == 3 or prop == 4 then
        local p = k+(prop-3)*2
        local length = len(m[p]/gx,m[p+1]/gy)
        local f = additive and 1+(value-1)*mix or length == 0 and 1 or 1+(value/length-1)*mix
        m[p],m[p+1] = m[p]*f,m[p+1]*f
    else
        local current = M.property(s,bone,prop,false)
        local delta = value-(additive and 0 or current)
        local angle = (prop == 5 and additive and delta or wrap(delta))*mix*deg
        local co,si = math.cos(angle),math.sin(angle)
        for p = k+(prop == 0 and 0 or 2),k+2,2 do
            local x,y = m[p]/gx,m[p+1]/gy
            m[p],m[p+1] = (co*x-si*y)*gx,(si*x+co*y)*gy
        end
    end
end
local function usable(s,c)
    return c.localTarget and c.localSource or s.scaleX ~= 0 and s.scaleY ~= 0
end
function M.solve(s,c)
    if not usable(s,c) then return end
    local active = false
    for j = 0,5 do if s.working[c.offset+j] ~= 0 then active = true; break end end
    if not active then return end
    local src = s.sourceTransform
    source(s,c,src)
    for _,b in ipairs(c.bones) do
        for _,m in ipairs(c.mappings) do
            local value = (src[m.from+1]-m.fromOffset)*m.scale+m.offset
            if m.limit then value = max(min(m.offset,m.limit),min(max(m.offset,m.limit),value)) end
            apply(s,b,m.to,value,s.working[c.offset+m.to],c.localTarget,c.additive)
        end
        if c.localTarget then affine.update(s,b) else s.dirtyLocal[b] = true end
    end
end
local function restrict(r,base,scale,low,high)
    if scale == 0 then return base >= low-1e-9 and base <= high+1e-9 end
    local a,b = (low-base)/scale,(high-base)/scale
    r[1],r[2] = max(r[1],min(a,b)),min(r[2],max(a,b))
    if r[1] > r[2] then
        if r[1]-r[2] > 1e-9 then return false end
        r[1] = (r[1]+r[2])/2; r[2] = r[1]
    end
    return true
end
function M.match(s,c)
    if not c or c.type ~= "transform" or #c.bones == 0 or not usable(s,c) then return nil end
    local current,ranges,desired,raw,offsets = {},{},{},{},{}
    source(s,c,current)
    for i = 1,6 do ranges[i] = {-math.huge,math.huge} end
    for _,m in ipairs(c.mappings) do
        local target = M.property(s,c.bones[1],m.to,c.localTarget)
        local scale = m.to == 3 or m.to == 4
        if not (scale and target == 0) then
            local goal = c.additive and (scale and 1 or 0) or target
            if not c.additive and not c.localTarget and (m.to == 0 or m.to == 5) then
                local value = (current[m.from+1]-m.fromOffset)*m.scale+m.offset
                local turns = math.floor((value-goal)/360+.5)
                if m.limit then
                    local lo,hi = math.ceil((min(m.offset,m.limit)-goal)/360),math.floor((max(m.offset,m.limit)-goal)/360)
                    if lo > hi then return nil end
                    turns = max(lo,min(hi,turns))
                end
                goal = goal+turns*360
            end
            local lo,hi = goal,goal
            if m.limit then
                local a,b = min(m.offset,m.limit),max(m.offset,m.limit)
                if goal < a-1e-9 or goal > b+1e-9 then return nil end
                if goal <= a+1e-9 then lo = -math.huge end
                if goal >= b-1e-9 then hi = math.huge end
            end
            if not restrict(ranges[m.from+1],m.offset-m.fromOffset*m.scale,m.scale,lo,hi) then return nil end
        end
    end
    for i = 1,6 do
        desired[i] = max(ranges[i][1],min(ranges[i][2],current[i]))
        raw[i],offsets[i] = M.property(s,c.source,i-1,c.localSource),c.offsets[i]
    end
    if desired[1] ~= current[1] then
        local angle,sign = desired[1],rotationSign(s,c)
        local prev = raw[1]+offsets[1]*sign
        if not c.localSource and (angle < 0 or angle < 360 and abs(angle-360-prev) < abs(angle-prev)) then angle = angle-360 end
        offsets[1] = (angle-raw[1])/sign
    end
    local x,y = desired[2]-raw[2],desired[3]-raw[3]
    if c.localSource then offsets[2],offsets[3] = x,y
    else
        local k,w = (c.source-1)*6+1,s.world
        local a,b,f,d = w[k]/s.scaleX,w[k+1]/s.scaleY,w[k+2]/s.scaleX,w[k+3]/s.scaleY
        local det = a*d-b*f
        if det ~= 0 then offsets[2],offsets[3] = (d*x-f*y)/det,(a*y-b*x)/det
        else
            local axis,other = 2,3
            if a*a+b*b < f*f+d*d then axis,other,a,b,f,d = 3,2,f,d,a,b end
            local range,first = {-math.huge,math.huge}, abs(a)>=abs(b) and 2 or 3
            for j = 1,2 do
                local i = j == 1 and first or 5-first
                local base = raw[i]+(i == 2 and f or d)*offsets[other]
                local factor = i == 2 and a or b
                local v = base+max(range[1],min(range[2],offsets[axis]))*factor
                if (v < ranges[i][1]-1e-9 or v > ranges[i][2]+1e-9) and not restrict(range,base,factor,ranges[i][1],ranges[i][2]) then return nil end
            end
            offsets[axis] = max(range[1],min(range[2],offsets[axis]))
        end
    end
    for i = 4,6 do offsets[i] = desired[i]-raw[i] end
    return offsets
end
return M
