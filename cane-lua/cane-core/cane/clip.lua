local geom = require("cane.geometry")
local cross,trim = geom.cross,geom.trim
local M = {}
local function clear(t) return trim(t,0) end
local function push4(t,a,b,c,d)
    local i = #t+1
    t[i],t[i+1],t[i+2],t[i+3] = a,b,c,d
end
local function side(p,a,b,c) return cross(p[a],p[a+1],p[b],p[b+1],p[c],p[c+1]) end
function M.new()
    return {active=false,triangles={},remaining={},hullOrder={},hullPoints={},input={},output={},outside={}}
end
local function hull(st,p)
    local order,h,out = clear(st.remaining),clear(st.hullOrder),clear(st.hullPoints)
    for i = 1,#p,2 do order[#order+1] = i end
    table.sort(order,function(a,b) return p[a]<p[b] or p[a]==p[b] and p[a+1]<p[b+1] end)
    for pass = 1,2 do
        local first = #h
        for i = 1,#order do
            local k = order[pass == 1 and i or #order-i+1]
            while #h >= first+2 and side(p,h[#h-1],h[#h],k) <= 0 do h[#h] = nil end
            h[#h+1] = k
        end
        if #h > first then h[#h] = nil end
    end
    for _,k in ipairs(h) do local j = #out+1; out[j],out[j+1] = p[k],p[k+1] end
    return out
end
function M.start(st,polygon,endSlot,forceConvex,inverse)
    if st.active then return end
    local p = (forceConvex or inverse) and hull(st,polygon) or polygon
    st.active,st.polygon,st.endSlot,st.inverse,st.convex = true,p,endSlot,inverse,false
    local points,triangles = clear(st.remaining),clear(st.triangles)
    local area = 0
    for i = 3,#p-3,2 do area = area+side(p,1,i,i+2) end
    if area == 0 then return end
    local sign = area > 0 and 1 or -1
    st.sign,st.convex = sign,true
    for i = 1,#p,2 do
        points[#points+1] = i
        if side(p,(i-3)%#p+1,i,(i+1)%#p+1)*sign < 0 then st.convex = false end
    end
    if st.convex then return end
    while #points >= 3 do
        local ear = false
        for i,b in ipairs(points) do
            local a,c = points[(i-2)%#points+1],points[i%#points+1]
            local turn = side(p,a,b,c)*sign
            if turn >= 0 then
                local occupied = false
                if turn > 0 then
                    for _,q in ipairs(points) do
                        if q ~= a and q ~= b and q ~= c and side(p,a,b,q)*sign >= 0 and side(p,b,c,q)*sign >= 0 and side(p,c,a,q)*sign >= 0 then occupied = true; break end
                    end
                end
                if not occupied then
                    if turn > 0 then
                        local j = #triangles+1
                        triangles[j],triangles[j+1],triangles[j+2] = a,b,c
                    end
                    table.remove(points,i); ear = true; break
                end
            end
        end
        if not ear then break end
    end
end
local pack,unpack = string.pack,string.unpack
local function append(out,p)
    local n,base,j = #p//4,out.vertexCount,out.indexCount
    if n < 3 then return end
    local v,uv,idx = out.vertices,out.uvs,out.indices
    for i = 0,n-1 do
        local k,a = (base+i)*2+1,i*4+1
        v[k],v[k+1],uv[k],uv[k+1] = unpack("<ffff",pack("<ffff",p[a],p[a+1],p[a+2],p[a+3]))
    end
    for i = 1,n-2 do
        local a = i*4+1
        if cross(p[1],p[2],p[a],p[a+1],p[a+4],p[a+5]) ~= 0 then
            idx[j+1],idx[j+2],idx[j+3] = base,base+i,base+i+1
            j = j+3
        end
    end
    out.vertexCount,out.indexCount = base+n,j
end
function M.mesh(st,vertices,uv,indices,out)
    out.vertexCount,out.indexCount = 0,0
    local p,tris,inv = st.polygon,st.triangles,st.inverse
    local pieces = (inv or st.convex) and 1 or #tris//3
    for ti = 1,#indices,3 do
        for piece = 0,pieces-1 do
            local input,output,outside = clear(st.input),st.output,st.outside
            for j = ti,ti+2 do
                local i = indices[j]*2+1
                push4(input,vertices[i],vertices[i+1],uv[i],uv[i+1])
            end
            if inv and not st.convex then append(out,input)
            else
                local edges = st.convex and #p//2 or 3
                for e = 0,edges-1 do
                    if #input == 0 then break end
                    local a = st.convex and e*2+1 or tris[piece*3+e+1]
                    local b = st.convex and (e+1)%edges*2+1 or tris[piece*3+(e+1)%3+1]
                    local ax,ay,bx,by = p[a],p[a+1],p[b],p[b+1]
                    clear(output); clear(outside)
                    local last = #input-3
                    local d = cross(ax,ay,bx,by,input[last],input[last+1])*st.sign
                    for i = 1,#input,4 do
                        local v = cross(ax,ay,bx,by,input[i],input[i+1])*st.sign
                        if (d>=0) ~= (v>=0) then
                            local alpha = d/(d-v)
                            for j = 0,3 do
                                local x = input[last+j]+(input[i+j]-input[last+j])*alpha
                                output[#output+1] = x
                                if inv then outside[#outside+1] = x end
                            end
                        end
                        if v >= 0 then push4(output,input[i],input[i+1],input[i+2],input[i+3])
                        elseif inv then push4(outside,input[i],input[i+1],input[i+2],input[i+3]) end
                        last,d = i,v
                    end
                    if inv then append(out,outside) end
                    input,output = output,input
                end
                if not inv then append(out,input) end
            end
        end
    end
end
return M
