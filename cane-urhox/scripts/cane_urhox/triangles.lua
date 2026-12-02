-- Adjacent triangles can share a factor/source blend pair unless their interiors overlap.
local min,max = math.min,math.max
local function separates(a,b)
    local j = 5
    for i = 1,5,2 do
        local x,y = a[j],a[j+1]
        local dx,dy = (a[i]-x)*a.sign,(a[i+1]-y)*a.sign
        if dx*(b[2]-y)-dy*(b[1]-x) <= 0 and dx*(b[4]-y)-dy*(b[3]-x) <= 0
            and dx*(b[6]-y)-dy*(b[5]-x) <= 0 then return true end
        j = i
    end
    return false
end
return function(scratch,draw,emit)
    local v,idx,n = draw.vertices,draw.indices,draw.indexCount
    local triangles,cells = scratch.triangles,scratch.cells
    local first = 1
    -- A uniform grid bounds neighbor searches for densely tessellated meshes.
    local count = min(64,math.ceil(math.sqrt(n/3)))
    local xmin,ymin,xmax,ymax = v[1],v[2],v[1],v[2]
    for i=3,draw.vertexCount*2,2 do
        xmin,ymin,xmax,ymax = min(xmin,v[i]),min(ymin,v[i+1]),max(xmax,v[i]),max(ymax,v[i+1])
    end
    local sx,sy = (count-1)/max(1e-20,xmax-xmin),(count-1)/max(1e-20,ymax-ymin)
    local stamp = scratch.epoch+1
    for i=1,n,3 do
        local t = triangles[i] or {}; triangles[i] = t
        for j=0,2 do local k=idx[i+j]*2+1; t[j*2+1],t[j*2+2]=v[k],v[k+1] end
        local l,r,b,h = min(t[1],t[3],t[5]),max(t[1],t[3],t[5]),min(t[2],t[4],t[6]),max(t[2],t[4],t[6])
        t.l,t.r,t.b,t.h = l,r,b,h
        local area=(t[3]-t[1])*(t[6]-t[2])-(t[4]-t[2])*(t[5]-t[1])
        t.sign = area < 0 and -1 or 1
        if area ~= 0 then
            local x0,x1 = math.floor((l-xmin)*sx),math.floor((r-xmin)*sx)
            local y0,y1 = math.floor((b-ymin)*sy),math.floor((h-ymin)*sy)
            local hit = false
            for y=y0,y1 do
                for x=x0,x1 do
                    local cell=cells[y*count+x]
                    if cell and cell.epoch == stamp then
                        for q=1,cell.n do
                            local other=cell[q]
                            if other.checked ~= i then
                                other.checked=i
                                if l<other.r and r>other.l and b<other.h and h>other.b and not separates(t,other) and not separates(other,t) then hit=true; break end
                            end
                        end
                    end
                    if hit then break end
                end
                if hit then break end
            end
            if hit then emit(first,i-first); first=i; stamp=stamp+1 end
            t.checked=nil
            for y=y0,y1 do for x=x0,x1 do
                local key=y*count+x
                local cell=cells[key] or {}; cells[key]=cell
                if cell.epoch~=stamp then cell.epoch,cell.n=stamp,0 end
                cell.n=cell.n+1; cell[cell.n]=t
            end end
        end
    end
    emit(first,n-first+1)
    scratch.epoch=stamp
end
