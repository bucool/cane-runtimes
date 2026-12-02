local M={}
function M.find(list,t,field)
    for _,v in ipairs(list) do if v.slot == t.slot and v[field] == t[field] then return v end end
end
function M.prepare(entries)
    local byChannel,bindings,deforms = {},{},{}
    for i,e in ipairs(entries) do
        local a = e.animation
        if a then
            for j,t in ipairs(a.timelines) do
                local b = byChannel[t.channel]
                if not b then
                    b = {channel=t.channel,kind=t.kind,first=i,indices={}}
                    byChannel[t.channel],bindings[#bindings+1] = b,b
                end
                b.indices[i] = j
            end
            for j,t in ipairs(a.deforms) do
                local b = M.find(deforms,t,"geometry")
                if not b then b = {slot=t.slot,geometry=t.geometry,first=i,indices={}}; deforms[#deforms+1] = b end
                b.indices[i] = j
            end
        end
    end
    return bindings,deforms
end
return M
