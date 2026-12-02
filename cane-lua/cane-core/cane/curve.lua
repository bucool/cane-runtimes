local abs, sqrt = math.abs, math.sqrt
local M = {}
function M.angle(x) return x - 360 * math.floor((x + 180) / 360) end
function M.delta(x)
    local d = M.angle(x)
    return d == -180 and x > 0 and 180 or d
end
function M.mix(a, b, alpha, kind, incoming)
    if alpha == 0 then return a end
    if alpha == 1 or kind >= 3 then return b end
    if kind == 2 then
        if incoming ~= false then a = abs(a) * ((b < 0 or b == 0 and a < 0) and -1 or 1)
        else b = abs(b) * (a < 0 and -1 or 1) end
    end
    return a + (kind == 1 and M.delta(b-a) or b-a) * alpha
end
-- Locate the first branch even when the authored X handles backtrack.
local function parameter(x, a, b, d, monotone)
    if x == 0 then return 0 end
    local lo, hi = 0, 1
    if monotone then
        local u = x
        for _ = 1, 8 do
            local e = ((a*u+b)*u+d)*u-x
            if e == 0 then return u end
            local s = (3*a*u+2*b)*u+d
            local v = u-e*s/(s*s-e*(3*a*u+b))
            if not (v > 0 and v < 1) then break end
            if abs(e) < 1e-12*abs(s) then return v end
            u = v
        end
    else
        local p, q = 1, 1
        if a == 0 then
            if b ~= 0 then p = -d/(2*b) end
        elseif b*b-3*a*d > 0 then
            local root = sqrt(b*b-3*a*d)
            p, q = (-b-root)/(3*a), (-b+root)/(3*a)
            if p > q then p, q = q, p end
        end
        for i = 1, 3 do
            local cut = i == 1 and p or i == 2 and q or 1
            if cut > 0 and cut <= 1 then
                if ((a*cut+b)*cut+d)*cut >= x then hi = cut; break end
                lo = cut
            end
        end
    end
    local u = x > lo and x < hi and x or (lo+hi)/2
    for _ = 1, 64 do
        local e = ((a*u+b)*u+d)*u-x
        if e == 0 then break end
        if e > 0 then hi = u else lo = u end
        local v = u-e/((3*a*u+2*b)*u+d)
        if not (v > lo and v < hi) then v = (lo+hi)/2 end
        if abs(v-u) < 1e-12 then return v end
        u = v
    end
    return u
end
-- All timeline slices borrow one immutable pool. A zero cursor is before the first key.
function M.locate(t, time, cursor)
    local n, p, off = t.count, t.pool, t.offset
    if cursor and cursor >= 1 and cursor <= n and time >= p[off+cursor] then
        if cursor == n or time < p[off+cursor+1] then return cursor end
        if cursor+1 == n or time < p[off+cursor+2] then return cursor+1 end
    end
    if n == 0 or time < p[off+1] then return 0 end
    if n == 1 or time < p[off+2] then return 1 end
    local lo, hi = 1, n+1
    while lo < hi do
        local m = (lo+hi)//2
        if p[off+m] <= time then lo = m+1 else hi = m end
    end
    return lo-1
end
function M.value(t, time, key)
    local p, stride = t.pool, t.stride
    local dt = time-p[t.offset+key]
    local i = t.offset+t.count+(key-1)*stride+1
    if stride == 2 then return p[i]+dt*p[i+1] end
    local inv = p[i+1]
    if inv == 0 then return p[i]+dt*p[i+5] end
    local u = parameter(dt*abs(inv), p[i+4], p[i+3], p[i+2], inv > 0)
    return p[i]+((p[i+7]*u+p[i+6])*u+p[i+5])*u
end
-- Discrete timeline keys carry their time in the record.
function M.last(keys, time)
    local lo, hi = 1, #keys+1
    while lo < hi do
        local m = (lo+hi)//2
        if keys[m].time <= time then lo = m+1 else hi = m end
    end
    return lo-1
end
function M.apply(animation, pose, setup, time, alpha, additive, cursors)
    for i,t in ipairs(animation.timelines) do
        local key = M.locate(t, time, cursors and cursors[i])
        if cursors then cursors[i] = key end
        if key > 0 then
            local value, k = M.value(t,time,key), t.channel
            if t.kind >= 3 or alpha == 1 and not additive then pose[k] = value
            elseif additive then pose[k] = pose[k]+(value-setup[k])*alpha
            else pose[k] = M.mix(pose[k],value,alpha,t.kind) end
        end
    end
end
-- Host-authored mixing curves share the evaluator used by compiled animation assets.
function M.timeline(keys,kind,channel)
    local kinds = {number=0,angle=1,scale=2,discrete=3,attachment=4}
    kind = type(kind) == "string" and assert(kinds[kind]) or kind or 0
    local pool,rows = {},{}
    for i,k in ipairs(keys) do
        local next = keys[i+1]
        if not next or next.time ~= k.time then
            pool[#pool+1] = k.time
            local v,shape = k.value,k.curve
            local row = {v,0,0,0,0,0,0,0}
            if next and kind < 3 and shape ~= "stepped" then
                local dt,dv = next.time-k.time,next.value-v
                assert(dt > 0,"Unsorted Cane keys")
                if type(shape) ~= "table" or not shape.value and dv == 0 then row[6] = dv/dt
                else
                    local h = shape.value or shape
                    local x1,x2 = h[1],h[3]
                    local y1,y2 = shape.value and h[2] or h[2]*dv,shape.value and dv+h[4] or h[4]*dv
                    row[2] = (x1 >= 0 and x1 <= 1 and x2 >= 0 and x2 <= 1 and 1 or -1)/dt
                    row[3],row[4],row[5] = 3*x1,3*x2-6*x1,1+3*x1-3*x2
                    row[6],row[7],row[8] = 3*y1,3*y2-6*y1,dv+3*y1-3*y2
                end
            end
            rows[#rows+1] = row
        end
    end
    for _,row in ipairs(rows) do table.move(row,1,8,#pool+1,pool) end
    return {pool=pool,offset=0,count=#rows,stride=8,channel=channel or 1,kind=kind}
end
return M
