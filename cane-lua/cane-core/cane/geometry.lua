local M = {}
local min,max = math.min,math.max
function M.trim(t, n)
    for i = #t,n+1,-1 do t[i] = nil end
    return t
end
-- Consecutive vertices commonly use the same one or two bone matrices.
local function bindingRuns(g)
    local runs = {}
    for vertex = 1,g.count do
        local first,last = g.starts[vertex]+1,g.starts[vertex+1]
        local a,b = 0,0
        if last-first < 2 then
            a = (g.bones[first]-1)*6+1
            if last ~= first then b = (g.bones[last]-1)*6+1 end
        end
        local n = #runs
        if n > 0 and runs[n-1] == a and runs[n] == b then runs[n-2] = vertex
        else runs[n+1],runs[n+2],runs[n+3] = vertex,a,b end
    end
    return runs
end

function M.prepare(g,starts,bones,weights,mutable)
    local v=g.positions
    assert(#v%2==0,"Odd Cane vertex coordinates")
    g.starts,g.bones,g.weights=starts,bones,weights
    if not starts then g.count=#v//2; return g end
    assert(#bones==#weights and #v==#bones*2 and starts[1]==0 and starts[#starts]==#bones,"Invalid Cane influences")
    g.count=#starts-1
    local rigid=bones[1]
    for i=1,g.count do
        assert(starts[i+1]>starts[i],"Empty Cane vertex binding")
        if starts[i]~=i-1 or starts[i+1]~=i or bones[i]~=rigid or weights[i]~=1 then rigid=nil end
    end
    g.rigid=rigid
    if not rigid and not mutable then g.runs = bindingRuns(g) end
    return g
end
function M.new(positions,starts,bones,weights)
    return M.prepare({positions=positions},starts,bones,weights,true)
end
local function weighted(g,w,deform,out,first,last)
    local starts,bones,weights,positions = g.starts,g.bones,g.weights,g.positions
    for vertex = first,last do
        local x,y = 0,0
        for i = starts[vertex]+1,starts[vertex+1] do
            local m,p = (bones[i]-1)*6+1,2*i-1
            local px,py,f = positions[p],positions[p+1],weights[i]
            if deform then px,py = px+deform[p],py+deform[p+1] end
            x = x+(w[m]*px+w[m+2]*py+w[m+4])*f
            y = y+(w[m+1]*px+w[m+3]*py+w[m+5])*f
        end
        out[vertex*2-1],out[vertex*2] = x,y
    end
end

function M.world(g,w,bone,deform,out)
    local v = g.positions
    if not g.starts or g.rigid then
        local m = ((g.rigid or bone)-1)*6+1
        local a,b,c,d,tx,ty = w[m],w[m+1],w[m+2],w[m+3],w[m+4],w[m+5]
        for i = 1,#v,2 do
            local x,y = v[i],v[i+1]
            if deform then x,y = x+deform[i],y+deform[i+1] end
            out[i],out[i+1] = a*x+c*y+tx,b*x+d*y+ty
        end
    elseif not g.runs then
        weighted(g,w,deform,out,1,g.count)
    else
        local runs = g.runs
        local first,weights = 1,g.weights
        for r = 1,#runs,3 do
            local last,m,n = runs[r],runs[r+1],runs[r+2]
            if m == 0 then
                weighted(g,w,deform,out,first,last)
            else
                local a,b,c,d,tx,ty = w[m],w[m+1],w[m+2],w[m+3],w[m+4],w[m+5]
                local i = g.starts[first]+1
                if n == 0 then
                    for j = first*2-1,last*2-1,2 do
                        local p = i*2-1
                        local x,y,f = v[p],v[p+1],weights[i]
                        if deform then x,y = x+deform[p],y+deform[p+1] end
                        out[j],out[j+1] = 0+(a*x+c*y+tx)*f,0+(b*x+d*y+ty)*f
                        i = i+1
                    end
                else
                    local e,f,h,k,ux,uy = w[n],w[n+1],w[n+2],w[n+3],w[n+4],w[n+5]
                    for j = first*2-1,last*2-1,2 do
                        local p = i*2-1
                        local x,y,xx,yy = v[p],v[p+1],v[p+2],v[p+3]
                        local wa,wb = weights[i],weights[i+1]
                        if deform then x,y,xx,yy = x+deform[p],y+deform[p+1],xx+deform[p+2],yy+deform[p+3] end
                        out[j] = 0+(a*x+c*y+tx)*wa+(e*xx+h*yy+ux)*wb
                        out[j+1] = 0+(b*x+d*y+ty)*wa+(f*xx+k*yy+uy)*wb
                        i = i+2
                    end
                end
            end
            first = last+1
        end
    end
    return M.trim(out,g.count*2)
end
function M.place(a,v,sx,sy)
    if a.placement then
        local dx,dy = a.placement[1]*sx,a.placement[2]*sy
        for i = 1,#v,2 do v[i],v[i+1] = v[i]+dx,v[i+1]+dy end
    end
end
local pack,unpack = string.pack,string.unpack
local binary64 = string.packsize("n") == 8
function M.floats(v)
    for i = 1,#v do
        local x = v[i]
        local squared = x*x
        if binary64 and squared >= 0x1p-252 and squared < 0x1p254 then
            -- At 2^29 times x, one binary64 ULP is one binary32 ULP of x.
            -- Subtract there to round to nearest-even, then recover the rounded coordinate.
            local high = x*0x1p29
            v[i] = high-(high-x)
        else v[i] = unpack("<f",pack("<f",x)) end
    end
    return v
end
function M.bounds(v,n)
    if n == 0 then return nil end
    local x,y,X,Y = v[1],v[2],v[1],v[2]
    for i = 3,n*2,2 do x,y,X,Y = min(x,v[i]),min(y,v[i+1]),max(X,v[i]),max(Y,v[i+1]) end
    return x,y,X,Y
end
function M.cross(ax,ay,bx,by,cx,cy) return (bx-ax)*(cy-ay)-(by-ay)*(cx-ax) end
function M.inside(v,x,y)
    local inside,j = false,#v-1
    for i = 1,#v,2 do
        local ax,ay,bx,by = v[j],v[j+1],v[i],v[i+1]
        if M.cross(ax,ay,bx,by,x,y) == 0 and x >= min(ax,bx) and x <= max(ax,bx) and y >= min(ay,by) and y <= max(ay,by) then return true end
        if (ay > y) ~= (by > y) and x < (bx-ax)*(y-ay)/(by-ay)+ax then inside = not inside end
        j = i
    end
    return inside
end
function M.intersection(ax,ay,bx,by,cx,cy,dx,dy)
    local rx,ry,sx,sy,qx,qy = bx-ax,by-ay,dx-cx,dy-cy,cx-ax,cy-ay
    local det = rx*sy-ry*sx
    if det ~= 0 then
        local t,u = (qx*sy-qy*sx)/det,(qx*ry-qy*rx)/det
        if t >= 0 and t <= 1 and u >= 0 and u <= 1 then return t end
    elseif qx*ry-qy*rx == 0 then
        local len = rx*rx+ry*ry
        if len == 0 then
            if (ax-cx)*sy-(ay-cy)*sx == 0 and ax >= min(cx,dx) and ax <= max(cx,dx) and ay >= min(cy,dy) and ay <= max(cy,dy) then return 0 end
        else
            local t,u = (qx*rx+qy*ry)/len,((dx-ax)*rx+(dy-ay)*ry)/len
            if max(t,u) >= 0 and min(t,u) <= 1 then return max(0,min(t,u)) end
        end
    end
end
function M.region(name,r,width,height,x,y,angle)
    width,height,x,y,angle = width or r.originalWidth,height or r.originalHeight,x or 0,y or 0,math.rad(angle or 0)
    local l,b = (r.offsetX/r.originalWidth-.5)*width,(r.offsetY/r.originalHeight-.5)*height
    local right,top = l+r.width/r.originalWidth*width,b+r.height/r.originalHeight*height
    local v,uv = {l,b,right,b,right,top,l,top},{0,1,1,1,1,0,0,0}
    local c,s = math.cos(angle),math.sin(angle)
    for i = 1,8,2 do
        v[i],v[i+1] = x+v[i]*c-v[i+1]*s,y+v[i]*s+v[i+1]*c
        local u,w = uv[i],uv[i+1]
        for _ = 90,r.rotation or 0,90 do u,w = 1-w,u end
        uv[i],uv[i+1] = r.u+u*(r.u2-r.u),r.v+w*(r.v2-r.v)
    end
    return {name=name,type="mesh",geometry={positions=v,count=4},texture=r.texture,uvs=M.floats(uv),indices={0,1,2,2,3,0},color={1,1,1,1}}
end
return M
