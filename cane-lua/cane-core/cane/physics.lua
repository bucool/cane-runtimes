local wrap = require("cane.curve").angle
local min,max,abs,sin,cos,atan = math.min,math.max,math.abs,math.sin,math.cos,math.atan
local deg,rad = math.pi/180,180/math.pi
local M = {}
function M.new() return {q={0,0,0,0},v={0,0,0,0},lag={0,0,0,0},previous={0,0,0,0,0,0},remaining=0} end
function M.reset(st)
    for i = 1,4 do st.q[i],st.v[i],st.lag[i] = 0,0,0 end
    st.remaining,st.initialized = 0,false
end
function M.translate(st,x,y)
    for i = 1,6,2 do st.previous[i],st.previous[i+1] = st.previous[i]-x,st.previous[i+1]-y end
end
function M.rotate(st,x,y,degrees)
    local co,si,p = cos(-degrees*deg),sin(-degrees*deg),st.previous
    for i = 1,6,2 do
        local dx,dy = p[i]-x,p[i+1]-y
        p[i],p[i+1] = x+dx*co-dy*si,y+dx*si+dy*co
    end
end
local function spring(st,i,force,strength,mass,h,damping)
    local v = st.v[i]+(force-strength*st.q[i])*mass*h
    st.lag[i],st.q[i],st.v[i] = v*h,st.q[i]+v*h,v*damping
end
local function clamp(x,lim) return max(-lim,min(lim,x)) end
function M.solve(s,c,st,delta,mode)
    if mode == "none" then return end
    local w,k,o,pose = s.world,(c.bone-1)*6+1,c.offset,s.working
    local x,y,len = w[k+4],w[k+5],s.data.lengths[c.bone]
    local p,q,lag = st.previous,st.q,st.lag
    if mode == "reset" or delta < 0 then M.reset(st) end
    if not st.initialized then
        p[1],p[2],p[3],p[4],p[5],p[6] = x,y,x,y,x+w[k]*len,y+w[k+1]*len
        st.initialized = true
    end
    if mode == "reset" or delta < 0 then return end
    local h,angle,worldLen = c.step,atan(w[k+1],w[k]),len*math.sqrt(w[k]^2+w[k+1]^2)
    local inertia,strength,mass,mix = pose[o],pose[o+1],pose[o+3],pose[o+6]
    local oldLag = 1-st.remaining/h
    local steps,damping,fx,fy,lx,ly = 0,1,0,0,0,0
    local advance = mode == "update" and delta > 0
    if advance then
        lx,ly = c.limit*delta*abs(s.scaleX),c.limit*delta*abs(s.scaleY)
        if c.x ~= 0 then q[1] = q[1]-clamp(x-p[1],lx)*inertia end
        if c.y ~= 0 then q[2] = q[2]-clamp(y-p[2],ly)*inertia end
        p[1],p[2] = x,y
        local time = st.remaining+delta
        steps = math.floor(time/h+1e-10); st.remaining = max(0,time-steps*h)
        damping = pose[o+2]^(60*h)
        local wind,gravity = pose[o+4],pose[o+5]
        fx,fy = wind*s.wind[1]+gravity*s.gravity[1],wind*s.wind[2]+gravity*s.gravity[2]
        for _ = 1,steps do
            if c.x ~= 0 then spring(st,1,fx*abs(s.scaleX)*s.data.referenceScale,strength,mass,h,damping) end
            if c.y ~= 0 then spring(st,2,fy*abs(s.scaleY)*s.data.referenceScale,strength,mass,h,damping) end
        end
    end
    local f = 1-st.remaining/h
    w[k+4],w[k+5] = x+(q[1]-lag[1]*f)*c.x*mix,y+(q[2]-lag[2]*f)*c.y*mix
    local angular,drive = c.rotate+c.shearX,c.rotate ~= 0 or c.shearX ~= 0
    if advance and worldLen ~= 0 and (drive or c.scaleX ~= 0) then
        local dx,dy = clamp(p[3]-w[k+4],lx),clamp(p[4]-w[k+5],ly)
        if drive then
            local target = atan(p[6]-p[4]+dy,p[5]-p[3]+dx)
            q[3] = q[3]+wrap((target-angle-(q[3]-lag[3]*oldLag)*angular*mix)*rad)*deg*inertia
        end
        if c.scaleX ~= 0 then
            local a = angle+(q[3]-lag[3]*oldLag)*angular*mix
            q[4] = q[4]+(dx*cos(a)+dy*sin(a))*inertia/worldLen
        end
        for _ = 1,steps do
            local a = angle+q[3]*angular*mix
            local co,si = cos(a),sin(a)
            if drive then spring(st,3,(fy*co-fx*si)*len/s.data.referenceScale,strength,mass,h,damping) end
            if c.scaleX ~= 0 then spring(st,4,fx*co+fy*si,strength,mass,h,damping) end
        end
    end
    local turn = (q[3]-lag[3]*f)*mix
    for col = 0,2,2 do
        local a = turn*(col == 0 and angular or c.rotate)
        local co,si = cos(a),sin(a)
        local px,py = w[k+col],w[k+col+1]
        w[k+col],w[k+col+1] = px*co-py*si,px*si+py*co
    end
    local sx = 1+(q[4]-lag[4]*f)*c.scaleX*mix
    local sy = c.scaleY == 1 and sx or c.scaleY == 2 and sx ~= 0 and 1/sx or 1
    w[k],w[k+1],w[k+2],w[k+3] = w[k]*sx,w[k+1]*sx,w[k+2]*sy,w[k+3]*sy
    if advance then p[3],p[4],p[5],p[6] = w[k+4],w[k+5],w[k+4]+w[k]*len,w[k+5]+w[k+1]*len end
    s.dirtyLocal[c.bone] = true
end
return M
