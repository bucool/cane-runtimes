local geometry = require("cane.geometry")
local wrap = require("cane.curve").angle
local M = {}
local steps = 16
local function len(a,b)
    a,b = math.abs(a),math.abs(b)
    if a < b then a,b = b,a end
    if a == 0 then return 0 end
    local ratio = b/a
    return a*math.sqrt(1+ratio*ratio)
end
function M.new() return {world={},coef={},arcs={},lengths={},targets={},spaces={},points=0} end
local function compile(st,path)
    local p,k,arcs,lengths = st.world,st.coef,st.arcs,st.lengths
    local n = math.max(0,(#p//2-(path.closed and 0 or 1))//3)
    st.count,st.constant,st.closed,st.total = n,path.constantSpeed,path.closed,0
    lengths[1] = 0
    for i = 0,n-1 do
        local first,last,c = i*6+1,(i*6+6)%#p+1,i*8+1
        for axis = 0,1 do
            local a,b,d,e,o = p[first+axis],p[first+2+axis],p[first+4+axis],p[last+axis],c+axis*4
            k[o],k[o+1],k[o+2],k[o+3] = a,3*(b-a),3*(d-2*b+a),e-3*d+3*b-a
        end
        if st.constant then
            local h,a = 1/steps,i*(steps+1)+1
            local dx = k[c+1]*h+k[c+2]*h*h+k[c+3]*h*h*h
            local dy = k[c+5]*h+k[c+6]*h*h+k[c+7]*h*h*h
            local ddx,ddy = 2*k[c+2]*h*h+6*k[c+3]*h*h*h,2*k[c+6]*h*h+6*k[c+7]*h*h*h
            local dddx,dddy = 6*k[c+3]*h*h*h,6*k[c+7]*h*h*h
            arcs[a] = 0
            for j = 1,steps do
                arcs[a+j] = arcs[a+j-1]+len(dx,dy)
                dx,dy,ddx,ddy = dx+ddx,dy+ddy,ddx+dddx,ddy+dddy
            end
            st.total = st.total+arcs[a+steps]
        else st.total = path.lengths[i+1] end
        lengths[i+2] = st.total
    end
end
function M.sample(st,distance)
    if st.count == 0 then return 0,0,1,0 end
    if st.closed and st.total > 0 then distance = math.fmod(math.fmod(distance,st.total)+st.total,st.total) end
    local curve,t,extra = 0,0,0
    if distance < 0 then extra = distance
    elseif distance > st.total then curve,t,extra = st.count-1,1,distance-st.total
    else
        while curve+1 < st.count and distance > st.lengths[curve+2] do curve = curve+1 end
        local at,length = distance-st.lengths[curve+1],st.lengths[curve+2]-st.lengths[curve+1]
        if st.constant then
            local a,j = curve*(steps+1)+1,0
            while j+1 < steps and at > st.arcs[a+j+1] do j = j+1 end
            local span = st.arcs[a+j+1]-st.arcs[a+j]
            t = (j+(span == 0 and 0 or (at-st.arcs[a+j])/span))/steps
        else t = length == 0 and 0 or at/length end
    end
    local k,c = st.coef,curve*8+1
    local x = ((k[c+3]*t+k[c+2])*t+k[c+1])*t+k[c]
    local y = ((k[c+7]*t+k[c+6])*t+k[c+5])*t+k[c+4]
    local dx,dy = (3*k[c+3]*t+2*k[c+2])*t+k[c+1],(3*k[c+7]*t+2*k[c+6])*t+k[c+5]
    if dx == 0 and dy == 0 then
        local dir = t == 1 and -1 or 1
        dx,dy = (2*k[c+2]+6*k[c+3]*t)*dir,(2*k[c+6]+6*k[c+7]*t)*dir
        if dx == 0 and dy == 0 then dx,dy = k[c+3],k[c+7] end
        if dx == 0 and dy == 0 then dx = 1 end
    end
    if extra ~= 0 then local scale = extra/len(dx,dy); x,y = x+dx*scale,y+dy*scale end
    return x,y,dx,dy
end
function M.solve(s,c,st)
    st.points = 0
    local v,w,o = s.working,s.world,c.offset
    local mr,mx,my = v[o+2],v[o+3],v[o+4]
    if mr == 0 and mx == 0 and my == 0 then return end
    local path = s.frame:resolve(c.slot,v[s.data.slotOffset+(c.slot-1)*8])
    if not path or path.type ~= "path" then return end
    local bone = s.data.slots[c.slot].bone
    geometry.world(path.geometry,w,bone,s.frame.slots[c.slot].deform,st.world)
    compile(st,path)
    local spacing,mode,rotate = v[o+1],c.spacingMode,c.rotateMode
    local n,sum = #c.bones-(rotate == 0 and 1 or 0),0
    for i = 1,n do
        local b = c.bones[i]
        local k,length = (b-1)*6+1,s.data.lengths[b]
        local scale = len(w[k],w[k+1])
        local space = mode == 2 and spacing*st.total or mode == 3 and length*scale or length == 0 and spacing
            or mode == 0 and math.max(0,length+spacing)*scale or spacing*scale
        st.spaces[i],sum = space,sum+space
    end
    if mode == 3 then
        for i = 1,n do st.spaces[i] = spacing*st.total*(sum == 0 and 1/n or st.spaces[i]/sum) end
    end
    local distance,t = v[o]*(c.positionMode == 1 and st.total or 1),st.targets
    for i = 0,n do
        local a = i*4+1
        t[a],t[a+1],t[a+2],t[a+3] = M.sample(st,distance)
        if i < n then distance = distance+st.spaces[i+1] end
    end
    st.points = n+1
    local src = (bone-1)*6+1
    local rotation = math.rad(c.offsetRotation)*(w[src]*w[src+3]-w[src+1]*w[src+2] < 0 and -1 or 1)
    for i,b in ipairs(c.bones) do
        local k,p = (b-1)*6+1,(i-1)*4+1
        local x,y = t[p],t[p+1]
        local dx,dy = (t[p+4] or 0)-x,(t[p+5] or 0)-y
        w[k+4],w[k+5] = w[k+4]+(x-w[k+4])*mx,w[k+5]+(y-w[k+5])*my
        if rotate == 2 then
            local length = s.data.lengths[b]*len(w[k],w[k+1])
            if length ~= 0 then
                local scale = 1+(len(dx,dy)/length-1)*mr
                w[k],w[k+1] = w[k]*scale,w[k+1]*scale
            end
        end
        local at = rotate == 0 and p or st.spaces[i] == 0 and p+4
        local tx,ty = at and t[at+2] or dx,at and t[at+3] or dy
        local a,bb = w[k],w[k+1]
        local norm = mr == 1 and rotation == 0 and math.sqrt((a*a+bb*bb)*(tx*tx+ty*ty)) or 0
        local co,si,turn
        if norm > 0 and norm < math.huge then co,si = (a*tx+bb*ty)/norm,(a*ty-bb*tx)/norm
        else
            turn = math.rad(wrap(math.deg(math.atan(ty,tx)+rotation-math.atan(bb,a))))
            co,si = math.cos(turn),math.sin(turn)
        end
        if rotate == 1 and rotation == 0 then
            local length = s.data.lengths[b]
            t[p+4],t[p+5] = t[p+4]+(length*(a*co-bb*si)-dx)*mr,t[p+5]+(length*(a*si+bb*co)-dy)*mr
        end
        if mr ~= 1 then co,si = math.cos(turn*mr),math.sin(turn*mr) end
        for j = k,k+2,2 do w[j],w[j+1] = w[j]*co-w[j+1]*si,w[j]*si+w[j+1]*co end
        s.dirtyLocal[b] = true
    end
end
return M
