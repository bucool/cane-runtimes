local M = {}
local unit=Vector2(1,1)
function M.pose(s,a)
    local index,kind=a.index,a.kind
    local slot=kind~="bone" and s.frame.slots[index]
    local bone=slot and s.data.slots[index].bone or index
    local visible=s.activeBones[bone] and (not slot or not a.follow or slot.attachment~=0)
    local px,py,angle
    if kind=="point" and visible then px,py,angle=s:point(index); visible=px~=nil end
    a.parent.enabled=visible
    if not visible then return end
    if px then a.parent:SetTransform2D(Vector2(px,py),angle,unit); return end
    local w,k=s.world,(bone-1)*6+1
    local x,y,u,v=w[k],w[k+1],w[k+2],w[k+3]
    local dot,theta=x*u+y*v,0
    if dot~=0 then theta=.5*math.atan(2*dot,x*x+y*y-u*u-v*v) end
    local co,si=math.cos(theta),math.sin(theta)
    local ax,ay=x*co+u*si,y*co+v*si
    local sx=math.sqrt(ax*ax+ay*ay)
    local sy=sx~=0 and (x*v-y*u)/sx or math.sqrt(u*u+v*v)
    local rot=sx~=0 and math.atan(ay,ax) or math.atan(-u,v)
    -- Two TRS nodes retain the full affine basis when a bone has shear or reflection.
    a.parent:SetTransform2D(Vector2(w[k+4],w[k+5]),math.deg(rot),Vector2(sx,sy))
    a.node.rotation2D=-math.deg(theta)
end
function M.get(actor,kind,i,follow)
    local d=actor.skeleton.data
    local names,ids,values=d.boneNames,d.boneIds,d.bones
    if kind~="bone" then names,ids,values=d.slotNames,d.slotIds,d.slots end
    i=names[i] or ids[i] or i
    assert(values[i],"Unknown Cane anchor")
    follow=follow~=false
    for _,a in ipairs(actor.anchors) do if a.kind==kind and a.index==i and a.follow==follow then return a.node end end
    local parent=actor.node:CreateChild(values[i].name)
    local a={kind=kind,follow=follow,index=i,parent=parent,node=parent:CreateChild("Attachment")}
    actor.anchors[#actor.anchors+1]=a
    M.pose(actor.skeleton,a)
    return a.node
end
function M.motion(actor)
    local cur=actor.node.worldTransform
    local prev=actor.previousTransform
    if prev and cur==prev then return end
    local det=cur.m00*(cur.m11*cur.m22-cur.m12*cur.m21)-cur.m01*(cur.m10*cur.m22-cur.m12*cur.m20)+cur.m02*(cur.m10*cur.m21-cur.m11*cur.m20)
    if det==0 then actor.previousTransform=nil; return end
    if prev then
        local change=cur:Inverse()*prev
        local angle=-math.deg(math.atan(change.m10,change.m00))
        if angle~=0 then actor.skeleton:physicsRotate(0,0,angle) end
        actor.skeleton:physicsTranslate(-change.m03,-change.m13)
    end
    actor.previousTransform=Matrix3x4(cur)
end
return M
