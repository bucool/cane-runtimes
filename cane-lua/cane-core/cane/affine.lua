local sin, cos, atan, sqrt, abs = math.sin, math.cos, math.atan, math.sqrt, math.abs
local deg, rad = math.pi/180, 180/math.pi
local wrap = require("cane.curve").angle
local M = {}
function M.point(w, bone, x, y)
    local k = (bone-1)*6+1
    return w[k]*x+w[k+2]*y+w[k+4], w[k+1]*x+w[k+3]*y+w[k+5]
end
function M.inverse(w, bone, x, y)
    local k = (bone-1)*6+1
    local a,b,c,d = w[k],w[k+1],w[k+2],w[k+3]
    local det = a*d-b*c
    if det == 0 then return nil end
    x, y = x-w[k+4], y-w[k+5]
    return (d*x-c*y)/det, (a*y-b*x)/det
end
local function stretch(a,b,c,d)
    local len = sqrt(a*a+b*b)
    if len == 0 then return 0,0,sqrt(c*c+d*d) end
    local x,y,h = a/len,b/len,abs(a*d-b*c)/len
    return len*x*x+h*y*y, (len-h)*x*y, len*y*y+h*x*x
end
function M.update(s, bone)
    local parent = s.data.parents[bone]
    local p, k = (bone-1)*8+1, (bone-1)*6+1
    local v, w, cache = s.working,s.world,s.bases
    local rotation,sx,sy = v[p+2]*deg,v[p+3],v[p+4]
    local hx,hy,inherit = v[p+5]*deg,v[p+6]*deg,v[p+7]
    local a,b,c,d
    if parent == 0 or inherit < 3 then
        local m = (bone-1)*9+1
        if cache[m] ~= rotation or cache[m+1] ~= sx or cache[m+2] ~= sy or cache[m+3] ~= hx or cache[m+4] ~= hy then
            local co,si = cos(rotation+hx),sin(rotation+hx)
            a,b = co*sx,si*sx
            c = (hx == hy and -si or cos(rotation+math.pi/2+hy))*sy
            d = (hx == hy and co or sin(rotation+math.pi/2+hy))*sy
            cache[m],cache[m+1],cache[m+2],cache[m+3],cache[m+4] = rotation,sx,sy,hx,hy
            cache[m+5],cache[m+6],cache[m+7],cache[m+8] = a,b,c,d
        else a,b,c,d = cache[m+5],cache[m+6],cache[m+7],cache[m+8] end
    end
    local gx,gy = s.scaleX,s.scaleY
    if parent == 0 then
        w[k+4],w[k+5] = v[p]*gx+s.x,v[p+1]*gy+s.y
    else
        local q = (parent-1)*6+1
        local pa,pb,pc,pd = w[q],w[q+1],w[q+2],w[q+3]
        w[k+4],w[k+5] = pa*v[p]+pc*v[p+1]+w[q+4],pb*v[p]+pd*v[p+1]+w[q+5]
        if inherit == 0 then
            w[k],w[k+1],w[k+2],w[k+3] = pa*a+pc*b,pb*a+pd*b,pa*c+pc*d,pb*c+pd*d
            return
        elseif inherit ~= 1 then
            pa,pc = gx == 0 and 0 or pa/gx,gx == 0 and 0 or pc/gx
            pb,pd = gy == 0 and 0 or pb/gy,gy == 0 and 0 or pd/gy
            if inherit == 2 then
                local xx,xy,yy = stretch(pa,pb,pc,pd)
                a,b,c,d = xx*a+xy*b,xy*a+yy*b,xx*c+xy*d,xy*c+yy*d
            else
                local cr,sr = cos(rotation),sin(rotation)
                local ux,uy = pa*cr+pc*sr,pb*cr+pd*sr
                local len = sqrt(ux*ux+uy*uy)
                if len ~= 0 then ux,uy = ux/len,uy/len end
                local sign = inherit == 3 and pa*pd-pb*pc < 0 and -1 or 1
                local vx,vy = -uy*sign,ux*sign
                local cx,si,cy,sj = cos(hx),sin(hx),cos(hy),sin(hy)
                a,b = (ux*cx+vx*si)*sx,(uy*cx+vy*si)*sx
                c,d = (-ux*sj+vx*cy)*sy,(-uy*sj+vy*cy)*sy
            end
        end
    end
    w[k],w[k+1],w[k+2],w[k+3] = a*gx,b*gy,c*gx,d*gy
end
-- Recover a world-edited bone's local channels only for constraints/queries that read them.
function M.sync(s, bone)
    s.dirtyLocal[bone] = false
    local gx,gy = s.scaleX,s.scaleY
    if gx == 0 or gy == 0 then return end
    local v,w,parent = s.working,s.world,s.data.parents[bone]
    local p,k,q = (bone-1)*8+1,(bone-1)*6+1,(parent-1)*6+1
    local mode,sx,sy = v[p+7],v[p+3]<0 and -1 or 1,v[p+4]<0 and -1 or 1
    local a,b,c,d = w[k],w[k+1],w[k+2],w[k+3]
    if parent ~= 0 and mode == 0 then
        local pa,pb,pc,pd = w[q],w[q+1],w[q+2],w[q+3]
        local det = pa*pd-pb*pc
        if det == 0 then return end
        local dx,dy = w[k+4]-w[q+4],w[k+5]-w[q+5]
        v[p],v[p+1] = (pd*dx-pc*dy)/det,(pa*dy-pb*dx)/det
        a,b,c,d = (pd*a-pc*b)/det,(pa*b-pb*a)/det,(pd*c-pc*d)/det,(pa*d-pb*c)/det
    else
        a,b,c,d = a/gx,b/gy,c/gx,d/gy
        if parent == 0 then
            v[p],v[p+1] = (w[k+4]-s.x)/gx,(w[k+5]-s.y)/gy
        else
            local pa,pb,pc,pd = w[q]/gx,w[q+1]/gy,w[q+2]/gx,w[q+3]/gy
            local det = pa*pd-pb*pc
            if det == 0 then return end
            local dx,dy = (w[k+4]-w[q+4])/gx,(w[k+5]-w[q+5])/gy
            v[p],v[p+1] = (pd*dx-pc*dy)/det,(pa*dy-pb*dx)/det
            if mode >= 3 then
                local sign = mode == 3 and det < 0 and -1 or 1
                local dir = atan(b*sx,a*sx)-sign*v[p+5]*deg
                local ux,uy = cos(dir),sin(dir)
                v[p+2] = atan((pa*uy-pb*ux)/det,(pd*ux-pc*uy)/det)*rad
                v[p+3],v[p+4] = sqrt(a*a+b*b)*sx,sqrt(c*c+d*d)*sy
                v[p+6] = wrap(sign*(atan(d*sy,c*sy)-dir)*rad-90)
                return
            elseif mode == 2 then
                local xx,xy,yy = stretch(pa,pb,pc,pd)
                det = xx*yy-xy*xy
                if det == 0 then return end
                a,b,c,d = (yy*a-xy*b)/det,(xx*b-xy*a)/det,(yy*c-xy*d)/det,(xx*d-xy*c)/det
            end
        end
    end
    v[p+2] = atan(b*sx,a*sx)*rad-v[p+5]
    v[p+3],v[p+4] = sqrt(a*a+b*b)*sx,sqrt(c*c+d*d)*sy
    v[p+6] = wrap(atan(d*sy,c*sy)*rad-v[p+2]-90)
end
function M.localForWorld(parent,world,reference)
    if parent and parent[1]*parent[4]-parent[2]*parent[3] == 0 then return nil end
    local w,pose = table.move(world,1,6,1,{}),table.move(reference,1,8,1,{})
    if parent then table.move(parent,1,6,7,w) end
    M.sync({working=pose,world=w,data={parents={parent and 2 or 0}},dirtyLocal={},scaleX=1,scaleY=1,x=0,y=0},1)
    return pose
end
return M
