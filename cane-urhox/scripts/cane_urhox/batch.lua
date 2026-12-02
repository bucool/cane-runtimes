local groups = require("cane_urhox.triangles")
local Batch = {}
Batch.__index = Batch
local shader = "Shaders/Cane/Atlas.shader"
local function same(a,b) return a[1]==b[1] and a[2]==b[2] and a[3]==b[3] and a[4]==b[4] end
local function linear(x) return x <= .04045 and x/12.92 or ((x+.055)/1.055)^2.4 end
local function tint(run,name,color,space)
    local prev=run[name]
    if same(prev,color) then return end
    table.move(color,1,4,1,prev)
    local r,g,b=color[1],color[2],color[3]
    if space=="linear" then r,g,b=linear(r),linear(g),linear(b) end
    run.material:SetShaderParameter("cane_"..name,Variant(Vector4(r,g,b,color[4])))
end
-- Material render order has eight bits. Additional scene passes preserve the order of larger packets.
local views=setmetatable({},{__mode="k"})
local pageCount=0
local function passName(p) return p==0 and "alpha" or "cane_alpha_"..p end
local function prepareView(view)
    local done=views[view] or 0
    if done<pageCount then
        local path=view:GetRenderPath():Clone()
        for i=path:GetNumCommands()-1,0,-1 do
            local command=path:GetCommand(i)
            if command.type==CMD_SCENEPASS and command.pass==passName(done) then
                for p=pageCount,done+1,-1 do
                    path:InsertCommand(i+1,path:GetCommand(i))
                    path:GetCommand(i+1).pass=passName(p)
                end
            end
        end
        view:SetRenderPath(path)
        done=pageCount
    end
    views[view]=done
    return view
end
Batch.prepareView=prepareView
local function page(p)
    if p>pageCount then
        pageCount=p
        for v in pairs(views) do prepareView(v) end
    end
    if p>0 then
        for i=0,renderer:GetNumViewports()-1 do
            local v=renderer:GetViewport(i)
            if v and views[v]~=pageCount then prepareView(v) end
        end
    end
end
function Batch.new(node,asset,order)
    local vb,ib=VertexBuffer:new(),IndexBuffer:new()
    vb.shadowed,ib.shadowed=true,true
    local drawable=node:CreateComponent("StaticModel")
    drawable.castShadows=false
    return setmetatable({asset=asset,order=order,drawable=drawable,model=Model:new(),vb=vb,ib=ib,
        vertices=VectorBuffer(),indices=VectorBuffer(),capacity=0,indexCapacity=0,layout={},runs={},count=0,
        partitions={triangles={},cells={},epoch=0}},Batch)
end
local function newRun(s,ordinal,p)
    local geom,material=Geometry:new(),Material:new()
    geom:SetVertexBuffer(0,s.vb); geom:SetIndexBuffer(s.ib)
    assert(material:SetSurfaceShader(shader),"Unable to load "..shader)
    local technique=material:GetTechnique(0):Clone()
    local base=technique:GetPass("alpha")
    local pass=base
    if p~=0 then
        pass=technique:CreatePass(passName(p))
        for _,key in ipairs({"vertexShader","pixelShader","vertexShaderDefines","pixelShaderDefines","depthTestMode","depthWrite","lightingMode","cullMode"}) do
            pass[key]=base[key]
        end
        technique:RemovePass("alpha")
    end
    material:SetTechnique(0,technique)
    material.cullMode,material.shadowCullMode=CULL_NONE,CULL_NONE
    material.renderOrder=ordinal%256
    return {geom=geom,material=material,pass=pass,light={},dark={},page=p}
end
local function submit(s,d,offset,count,mode,output)
    local n=s.count+1
    s.count=n
    local ordinal=s.order+n-1
    local p=ordinal//256
    local run=s.runs[n]
    if not run then
        page(p); run=newRun(s,ordinal,p); s.runs[n]=run
        s.model:SetNumGeometries(n); s.model:SetGeometry(n-1,0,run.geom); s.rebind=true
    end
    if run.first~=offset or run.length~=count then
        assert(run.geom:SetDrawRange(TRIANGLE_LIST,offset,count,0,s.vertexCount))
        run.first,run.length=offset,count
    elseif s.previousVertices~=s.vertexCount then
        assert(run.geom:SetDrawRange(TRIANGLE_LIST,offset,count,0,s.vertexCount))
    end
    local tex=s.asset.textures[d.texture]
    if run.texture~=tex then
        assert(run.material:SetSurfaceTexture("cane_atlas",tex),"Unable to bind Cane atlas")
        run.material:SetShaderParameter("cane_filter",Variant(s.asset.filters[d.texture]))
        run.texture=tex
    end
    if run.mode~=mode then run.pass:SetBlendMode(mode); run.mode=mode end
    if run.output~=output then run.material:SetShaderParameter("cane_output",Variant(output+0.0)); run.output=output end
    tint(run,"light",d.light,s.asset.blendSpace); tint(run,"dark",d.dark,s.asset.blendSpace)
end
local function stream(s,draws)
    local nv,ni,dirty=0,0,false
    local xmin,ymin,xmax,ymax=math.huge,math.huge,-math.huge,-math.huge
    local vertex,index=s.vertices,s.indices
    -- Resolve the native method once for the whole interleaved XYZ/UV stream.
    local writeFloat=vertex.WriteFloat
    vertex:Seek(0)
    for i,d in ipairs(draws) do
        local a=s.layout[i]
        if not a then a={}; s.layout[i]=a end
        if d.clipped or a.indices~=d.indices or a.base~=nv or a.start~=ni or a.count~=d.indexCount then dirty=true end
        a.indices,a.base,a.start,a.count=d.indices,nv,ni,d.indexCount
        local xy,uv=d.vertices,d.uvs
        for k=1,d.vertexCount*2,2 do
            local x,y=xy[k],xy[k+1]
            if x<xmin then xmin=x end
            if x>xmax then xmax=x end
            if y<ymin then ymin=y end
            if y>ymax then ymax=y end
            writeFloat(vertex,x); writeFloat(vertex,y); writeFloat(vertex,0)
            writeFloat(vertex,uv[k]); writeFloat(vertex,uv[k+1])
        end
        nv,ni=nv+d.vertexCount,ni+d.indexCount
    end
    if nv>s.capacity then s.capacity=math.max(nv,2*s.capacity); assert(s.vb:SetSize(s.capacity,MASK_POSITION | MASK_TEXCOORD1,true)) end
    if ni>s.indexCapacity then s.indexCapacity=math.max(ni,2*s.indexCapacity); assert(s.ib:SetSize(s.indexCapacity,true,true)); dirty=true end
    assert(s.vb:SetDataRange(vertex,0,nv,true))
    if dirty then
        index:Seek(0)
        for i,d in ipairs(draws) do
            local base=s.layout[i].base
            for j=1,d.indexCount do index:WriteUInt(base+d.indices[j]) end
        end
        assert(s.ib:SetDataRange(index,0,ni,true))
    end
    s.previousVertices,s.vertexCount=s.vertexCount,nv
    if not s.xmin or xmin<s.xmin or ymin<s.ymin or xmax>s.xmax or ymax>s.ymax then
        local dx,dy=math.max(1,(xmax-xmin)*.2),math.max(1,(ymax-ymin)*.2)
        s.xmin,s.ymin,s.xmax,s.ymax=xmin-dx,ymin-dy,xmax+dx,ymax+dy
        s.model:SetBoundingBox(BoundingBox(Vector3(s.xmin,s.ymin,-.001),Vector3(s.xmax,s.ymax,.001)))
        s.rebind=true
    end
end
function Batch:update(draws)
    self.drawable.enabled=#draws>0
    if #draws==0 then return 0 end
    local previous=self.count
    self.count=0
    stream(self,draws)
    local i=1
    while i<=#draws do
        local d=draws[i]
        local offset=self.layout[i].start
        if d.blend<2 then
            local count=d.indexCount
            while i<#draws do
                local other=draws[i+1]
                if other.blend~=d.blend or other.texture~=d.texture or not same(other.light,d.light) or not same(other.dark,d.dark) then break end
                count=count+other.indexCount; i=i+1
            end
            submit(self,d,offset,count,d.blend==0 and BLEND_PREMULALPHA or BLEND_ADD,0)
        else
            groups(self.partitions,d,function(first,count)
                local at=offset+first-1
                submit(self,d,at,count,BLEND_MULTIPLY,d.blend==2 and 1 or 2)
                submit(self,d,at,count,BLEND_ADD,d.blend==2 and 3 or 0)
            end)
        end
        i=i+1
    end
    for n=self.count+1,previous do local run=self.runs[n]; run.geom:SetDrawRange(TRIANGLE_LIST,0,0,0,0); run.first,run.length=0,0 end
    if self.rebind then
        if self.attached then self.drawable:SetModel(nil) end
        self.drawable:SetModel(self.model)
        for n,run in ipairs(self.runs) do self.drawable:SetMaterial(n-1,run.material) end
        self.rebind,self.attached=false,true
    end
    return self.count
end
return Batch
