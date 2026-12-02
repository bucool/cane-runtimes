local affine = require("cane.affine")
local update, wrap = affine.update,require("cane.curve").angle
local sin,cos,atan,sqrt,abs = math.sin,math.cos,math.atan,math.sqrt,math.abs
local deg,rad = math.pi/180,180/math.pi
local function length(x,y) return sqrt(x*x+y*y) end
local function sign(x) return x < 0 and -1 or x > 0 and 1 or 0 end
local function clamp(x) return math.max(-1,math.min(1,x)) end
local function scale(v,p,factor,mode)
    v[p+3] = v[p+3]*factor
    if mode == 1 then v[p+4] = v[p+4]*factor
    elseif mode == 2 and factor ~= 0 then v[p+4] = v[p+4]/factor end
end
local function target(s,bone,tx,ty)
    local v,w,p,k = s.working,s.world,(bone-1)*8+1,(bone-1)*6+1
    local a,b,c,d = w[k],w[k+1],w[k+2],w[k+3]
    local det = a*d-b*c
    if det == 0 then return nil end
    local dx,dy = tx-w[k+4],ty-w[k+5]
    local parent,mode = s.data.parents[bone],v[p+7]
    if parent == 0 or mode == 1 then return dx/s.scaleX,dy/s.scaleY end
    if mode == 0 then
        k = (parent-1)*6+1
        a,b,c,d = w[k],w[k+1],w[k+2],w[k+3]
        det = a*d-b*c
        if det == 0 then return nil end
        return (d*dx-c*dy)/det,(a*dy-b*dx)/det
    end
    local lx,ly = (d*dx-c*dy)/det,(a*dy-b*dx)/det
    local ax,ay = (v[p+2]+v[p+5])*deg,(v[p+2]+v[p+6]+90)*deg
    return cos(ax)*v[p+3]*lx+cos(ay)*v[p+4]*ly,sin(ax)*v[p+3]*lx+sin(ay)*v[p+4]*ly
end
local function one(s,bone,tx,ty,mix,compress,stretch,mode)
    local x,y = target(s,bone,tx,ty)
    if not x then return end
    local v,w,p = s.working,s.world,(bone-1)*8+1
    local angle = atan(y,x)*rad-v[p+5]-(v[p+3]<0 and 180 or 0)
    local parent = s.data.parents[bone]
    if v[p+7] >= 3 and parent > 0 and s.scaleX ~= 0 and s.scaleY ~= 0 then
        local q,k = (parent-1)*6+1,(bone-1)*6+1
        local a,b,c,d = w[q]/s.scaleX,w[q+1]/s.scaleY,w[q+2]/s.scaleX,w[q+3]/s.scaleY
        local det = a*d-b*c
        if det == 0 then return end
        x,y = (tx-w[k+4])/s.scaleX,(ty-w[k+5])/s.scaleY
        local handed = v[p+7] == 3 and det < 0 and -1 or 1
        local dir = atan(y,x)-handed*v[p+5]*deg-(v[p+3]<0 and math.pi or 0)
        local ux,uy = cos(dir),sin(dir)
        angle = atan((a*uy-b*ux)/det,(d*ux-c*uy)/det)*rad
    end
    v[p+2] = v[p+2]+wrap(angle-v[p+2])*mix
    if compress or stretch then
        local len,dist = s.data.lengths[bone]*abs(v[p+3]),length(x,y)
        if len > 0 and (compress and dist < len or stretch and dist > len) then scale(v,p,1+(dist/len-1)*mix,mode) end
    end
    update(s,bone)
end
local function two(s,bone,child,tx,ty,mix,bend,soft,stretch,mode)
    local x,y = target(s,bone,tx,ty)
    if not x then return end
    local v,p,q = s.working,(bone-1)*8+1,(child-1)*8+1
    local sx,sy,childLen = v[p+3],v[p+4],s.data.lengths[child]*v[q+3]
    local uniform = abs(abs(sx)-abs(sy)) < 1e-8
    if not uniform or stretch then v[q+1] = 0 end
    local ox,oy = sx*v[q],sy*v[q+1]
    local l1,l2 = length(ox,oy),abs(sx*childLen)
    if l1 == 0 then update(s,child); one(s,child,tx,ty,mix,false,stretch,mode); return end
    local dist = length(x,y)
    if childLen == 0 then
        local angle = (atan(y,x)-atan(oy,ox))*rad
        v[p+2],v[p+5],v[p+6] = v[p+2]+wrap(angle-v[p+2])*mix,0,0
        if stretch and uniform and dist > l1 then scale(v,p,1+(dist/l1-1)*mix,mode) end
        update(s,bone); update(s,child)
        return
    end
    soft = soft*abs(sx)*(1+abs(v[q+3]))/2
    if soft > 0 and dist > l1+l2-soft then
        local u = (dist-l1-l2+soft)/(2*soft)
        local reduced = u >= 1 and l1+l2 or dist-soft*u*u
        x,y,dist = x*(reduced/dist),y*(reduced/dist),reduced
    end
    local vx,vy,angle
    if uniform then
        local co = clamp((dist*dist-l1*l1-l2*l2)/(2*l1*l2))
        if abs(bend) == 1 and co > -1 and co < 1 then
            local si = sqrt(1-co*co)*bend
            vx,vy = (ox*co-oy*si)*l2/l1,(oy*co+ox*si)*l2/l1
        else
            local dir = atan(oy,ox)+math.acos(co)*bend
            vx,vy = cos(dir)*l2,sin(dir)*l2
        end
        angle = atan(vy/(sy*childLen),vx/(sx*childLen))
        if stretch and soft == 0 and dist > l1+l2 then scale(v,p,1+(dist/(l1+l2)-1)*mix,mode) end
    else
        local a,b = sx*childLen,sy*childLen
        local qa,qb,qc = a*a-b*b,2*ox*a,ox*ox+b*b-dist*dist
        local disc,co = qb*qb-4*qa*qc,nil
        if disc >= 0 then
            local root = sqrt(disc)
            local z = -.5*(qb+(qb<0 and -root or root))
            local c1,c2 = z/qa,z == 0 and -qb/(2*qa) or qc/z
            if abs(c1) <= 1 then co = c1 end
            if abs(c2) <= 1 and (not co or abs(ox+a*c2) < abs(ox+a*co)) then co = c2 end
        end
        if not co then
            local best = math.huge
            for i = 1,3 do
                local v = i == 1 and -1 or i == 2 and 1 or clamp(-qb/(2*qa))
                local error = abs(length(ox+a*v,b*sqrt(1-v*v))-dist)
                if error < best then best,co = error,v end
            end
        end
        local si = sqrt(math.max(0,1-co*co))*bend*sign(ox*b)
        vx,vy,angle = a*co,b*si,atan(si,co)
    end
    local parentAngle = (atan(y,x)-atan(oy+vy,ox+vx))*rad
    v[p+2],v[p+5],v[p+6] = v[p+2]+wrap(parentAngle-v[p+2])*mix,0,0
    v[q+2] = v[q+2]+wrap(angle*rad-v[q+5]-v[q+2])*mix
    update(s,bone); update(s,child)
end
local function tip(s,bone)
    local w,k,len = s.world,(bone-1)*6+1,s.data.lengths[bone]
    return w[k+4]+w[k]*len,w[k+5]+w[k+1]*len
end
local function tail(s,bones,i)
    for j = i,#bones do update(s,bones[j]) end
end
local function squared(s,bone,tx,ty)
    local x,y = tip(s,bone)
    return (x-tx)^2+(y-ty)^2
end
local function chain(s,bones,o,tx,ty)
    local w,v,saved = s.world,s.working,s.ikPose
    local last,root = bones[#bones],bones[1]
    local k = (root-1)*6+1
    local rx,ry,reach = w[k+4],w[k+5],0
    for i,b in ipairs(bones) do
        local p,j = (b-1)*8+1,(i-1)*3+1
        saved[j],saved[j+1],saved[j+2] = v[p+2],v[p+3],v[p+4]
        local x,y
        if i == #bones then x,y = tip(s,last) else
            local next = (bones[i+1]-1)*6+1
            x,y = w[next+4],w[next+5]
        end
        k = (b-1)*6+1
        reach = reach+length(x-w[k+4],y-w[k+5])
    end
    local dist,soft = length(tx-rx,ty-ry),v[o+2]
    if soft > 0 and dist > reach-soft and dist > 0 then
        local u = (dist-reach+soft)/(2*soft)
        local fall = math.max(0,1-u)
        local reduced = dist-soft*(u-(1-fall*fall)*.5)
        tx,ty = rx+(tx-rx)*reduced/dist,ry+(ty-ry)*reduced/dist
    end
    if reach > 0 and (v[o+3] ~= 0 and dist < reach or v[o+4] ~= 0 and dist > reach) then
        scale(v,(root-1)*8+1,dist/reach,v[o+5]); tail(s,bones,1)
    end
    local tol = math.max(reach*1e-5,1e-6)^2
    local ex,ey = tip(s,last)
    local straight = true
    for i = 2,#bones do
        k = (bones[i]-1)*6+1
        if abs((w[k+4]-rx)*(ey-ry)-(w[k+5]-ry)*(ex-rx)) > reach*reach*1e-10 then straight = false; break end
    end
    if straight and dist < reach and squared(s,last,tx,ty) > tol then
        local p = (bones[2]-1)*8+3
        v[p] = v[p]+5*sign(v[o+1]); tail(s,bones,2)
    end
    for _ = 1,128 do
        local before = squared(s,last,tx,ty)
        if before <= tol then break end
        for i = #bones,1,-1 do
            local p = (bones[i]-1)*8+3
            local original = v[p]
            ex,ey = tip(s,last)
            local old = (ex-tx)^2+(ey-ty)^2
            v[p] = original+.001; tail(s,bones,i)
            local mx,my = tip(s,last)
            local dx,dy = (mx-ex)/.001,(my-ey)/.001
            local len = dx*dx+dy*dy
            local delta = len == 0 and 0 or math.max(-45,math.min(45,((tx-ex)*dx+(ty-ey)*dy)/len))
            local accepted = false
            for _ = 1,6 do
                v[p] = original+delta; tail(s,bones,i)
                if squared(s,last,tx,ty) < old then accepted = true; break end
                delta = delta*.5
            end
            if not accepted then v[p] = original; tail(s,bones,i) end
        end
        if before-squared(s,last,tx,ty) <= tol*1e-4 then break end
    end
    local mix = v[o]
    if mix ~= 1 then
        for i,b in ipairs(bones) do
            local p,j = (b-1)*8+1,(i-1)*3+1
            v[p+2] = saved[j]+wrap(v[p+2]-saved[j])*mix
            for a = 1,2 do v[p+2+a] = saved[j+a]+(v[p+2+a]-saved[j+a])*mix end
            update(s,b)
        end
    end
end
return function(s,c)
    local v,bones,o = s.working,c.bones,c.offset
    local mix = v[o]
    if mix == 0 then return end
    local k = (c.target-1)*6+1
    local tx,ty = s.world[k+4],s.world[k+5]
    if #bones > 2 then chain(s,bones,o,tx,ty)
    elseif #bones == 1 then one(s,bones[1],tx,ty,mix,v[o+3] ~= 0,v[o+4] ~= 0,v[o+5])
    else two(s,bones[1],bones[2],tx,ty,mix,v[o+1],v[o+2],v[o+4] ~= 0,v[o+5]) end
end
