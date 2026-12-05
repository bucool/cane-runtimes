local json = require("cane.json")
local schema = require("cane.schema")
local unpack, byte = string.unpack, string.byte
local function check(ok)
    if not ok then error("Invalid Cane resource", 3) end
end
local function uint(r)
    local b = byte(r.text, r.pos)
    check(r.pos < r.stop and b)
    r.pos = r.pos + 1
    if b < 128 then return b end
    local n = b & 127
    for shift = 7, 28, 7 do
        b = byte(r.text, r.pos)
        check(r.pos < r.stop and (shift < 28 or b < 16))
        r.pos = r.pos + 1
        n = n | ((b & 127) << shift)
        if b < 128 then return n end
    end
end
local function read(r, fmt)
    local value
    value, r.pos = unpack(fmt, r.text, r.pos)
    check(r.pos <= r.stop)
    return value
end
local function number(r)
    local tag = read(r, "B")
    if tag >= 16 then return tag - 16.0 end
    if tag == 8 then return uint(r)+0.0 end
    if tag == 9 then return -uint(r)+0.0 end
    check(tag == 3 or tag == 4)
    local n = read(r, tag == 3 and "<f" or "<d")
    check(n == n and math.abs(n) < math.huge)
    return n
end
local function boolean(r)
    local v = read(r, "B")
    check(v <= 1)
    return v == 1
end
local readers = { u = uint, n = number, b = boolean }
function readers.s(r)
    local value = r.strings[uint(r) + 1]
    check(type(value) == "string")
    return value
end
function readers.i(r)
    local value = number(r)
    check(math.tointeger(value) and math.abs(value) <= 9007199254740991)
    return value
end
local function list(r, item)
    local n, result = uint(r), {}
    check(n <= r.stop - r.pos)
    for i = 1, n do result[i] = item(r) end
    return result
end
local make
local function fields(spec)
    local keys, parse = {}, {}
    for key, kind in spec:gmatch("(%w+)=([^ ]+)") do
        keys[#keys + 1], parse[#parse + 1] = key, make(kind)
    end
    return function(r, result)
        for i = 1, #keys do result[keys[i]] = parse[i](r) end
        return result
    end
end
function make(kind)
    if readers[kind] then return readers[kind] end
    local result, prefix = nil, kind:sub(1, 1)
    if prefix == "*" then
        local item = make(kind:sub(2))
        result = function(r) return list(r, item) end
    elseif prefix == "?" then
        local item = make(kind:sub(2))
        result = function(r) if boolean(r) then return item(r) end end
    elseif kind:match("^%d") then
        local n, t = kind:match("^(%d+):(.+)$")
        local item, count = make(t), tonumber(n)
        result = function(r)
            local values = {}
            for i = 1, count do values[i] = item(r) end
            return values
        end
    else
        local def = schema[kind]
        if type(def) == "string" and not def:find("=", 1, true) then
            result = make(def)
        elseif type(def) == "table" and def.values then
            local values = {}
            for v in def.values:gmatch("%S+") do values[#values + 1] = v end
            result = function(r)
                local v = values[uint(r) + 1]
                check(v)
                return v
            end
        else
            local common = fields(type(def) == "string" and def or def.fields)
            if type(def) == "table" then
                local variants = {}
                for i, v in ipairs(def.variants) do variants[i] = {v[1], fields(v[2])} end
                result = function(r)
                    local obj = common(r, {})
                    local v = variants[uint(r) + 1]
                    check(v)
                    obj.type = v[1]
                    return v[2](r, obj)
                end
            else
                result = function(r) return common(r, {}) end
            end
        end
    end
    readers[kind] = result
    return result
end
local model, views = make("Model"), make("*View")
local numeric = {f64 = "<d", f32 = "<f", u32 = "<I4", u16 = "<I2", u8 = "B"}
local function dense(r, count, fmt)
    local values, pos = {}, r.pos
    check(pos + count * string.packsize(fmt) <= r.stop)
    for i = 1, count do values[i], pos = unpack(fmt, r.text, pos) end
    r.pos = pos
    return values
end
local function control(r, base)
    local n = uint(r)
    local bits = (base + ((n >> 1) ~ -(n & 1))) & 0xffffffff
    return (unpack("<f", string.pack("<I4", bits)))
end
local function curves(r, length)
    local segments, info = read(r, "<I4"), read(r, "<I4")
    local times = dense(r, info >> 1, info & 1 == 1 and "<d" or "<f")
    local width = #times <= 256 and "B" or #times <= 65536 and "<I2" or "<I4"
    local offsets, plan, total, flags = {1}, {}, 0, 0
    check(segments <= r.stop - r.pos)
    for i = 1, segments do
        local code = uint(r)
        local count, kind = code >> 2, code & 3
        check(kind ~= 3)
        if kind == 2 then
            check(count + 1 < i)
            total = total + offsets[count + 2] - offsets[count + 1]
        else
            total = total + count * (kind == 0 and 3 or 9)
            flags = flags + count
        end
        check(total <= length)
        plan[i], offsets[i + 1] = code, total + 1
    end
    local flag, out = r.pos, {}
    r.pos = flag + flags
    check(total == length and r.pos <= r.stop)
    for i, code in ipairs(plan) do
        local count, kind, first = code >> 2, code & 3, offsets[i]
        if kind == 2 then
            table.move(out, offsets[count + 1], offsets[count + 2] - 1, first)
        else
            local stride, base = kind == 0 and 2 or 8, first + count
            for j = 0, count - 1 do
                local t = times[read(r, width) + 1]
                local f = byte(r.text, flag + j)
                check(t and f < 128)
                local encoding, at = (f >> 3) & 3, base + j * stride
                out[first + j] = t
                out[at] = encoding == 0 and read(r, "<f") or encoding == 3 and read(r, "<d") or encoding == 2 and 1.0 or 0.0
                for k = 1, stride - 1 do out[at + k] = 0.0 end
            end
            for j = 0, count - 1 do
                local f, at = byte(r.text, flag), base + j * stride
                local mode, slope = f & 7, at + (stride == 2 and 1 or 5)
                flag = flag + 1
                if mode == 2 then
                    out[slope] = read(r, "<d")
                elseif mode == 5 then
                    check(stride == 8)
                    for k = 1, 7 do out[at + k] = read(r, "<d") end
                elseif mode ~= 0 then
                    check(j + 1 < count)
                    local dt, dv = out[first + j + 1] - out[first + j], out[at + stride] - out[at]
                    if mode == 1 then
                        out[slope] = dv / dt
                    else
                        check(stride == 8 and (mode == 3 or mode == 4))
                        local x1, x2 = control(r, 0x3e800000), control(r, 0x3f400000)
                        local u = f & 32 == 0 and read(r, "<f") or 0
                        local v = f & 64 == 0 and read(r, "<f") or 0
                        local y1, y2 = mode == 3 and u * dv or u, mode == 3 and v * dv or dv + v
                        out[at + 1] = (x1 >= 0 and x1 <= 1 and x2 >= 0 and x2 <= 1 and 1 or -1) / dt
                        out[at + 2], out[at + 3], out[at + 4] = 3*x1, 3*x2 - 6*x1, 1 + 3*x1 - 3*x2
                        out[at + 5], out[at + 6], out[at + 7] = 3*y1, 3*y2 - 6*y1, dv + 3*y1 - 3*y2
                    end
                end
            end
        end
    end
    return out
end
local function packed(r, count)
    local result, first = {}, r.pos
    r.pos = first + (count + 3) // 4
    check(r.pos <= r.stop)
    for i = 0, count - 1 do
        local tag = (byte(r.text, first + i // 4) >> (2 * (i % 4))) & 3
        result[i + 1] = tag == 2 and read(r, "<f") or tag == 3 and read(r, "<d") or tag + 0.0
    end
    return result
end
local function block(text, base, b)
    local encoding, count, at = b.encoding, b.length, base + b.offset
    check(math.tointeger(count) and count >= 0)
    local r = {text = text, pos = at}
    if encoding == "curves" or encoding == "packed" then
        check(b.type == "f64" and (encoding ~= "curves" or b.offset % 8 == 0))
        r.stop = at + b.bytes
        check(r.stop <= #text + 1)
        local data = (encoding == "curves" and curves or packed)(r, count)
        check(r.pos == r.stop)
        return data
    end
    local fmt = numeric[encoding]
    check(fmt and (b.type == encoding and (b.type == "f64" or b.type == "f32" or b.type == "u32")
        or b.type == "f64" and encoding == "f32" or b.type == "u32" and (encoding == "u8" or encoding == "u16")))
    local size = string.packsize(fmt)
    r.stop = at + count * size
    check(b.offset % size == 0 and r.stop <= #text + 1 and (b.bytes == 0 or b.bytes == count * size))
    return dense(r, count, fmt)
end
local digits = {}
local alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
for i = 1, #alphabet do digits[byte(alphabet, i)] = i - 1 end
local function unbase64(s)
    check(#s % 4 == 0)
    local output = {}
    for i = 1, #s, 4 do
        local a, b, c, d = byte(s, i, i + 3)
        local x, y = digits[a], digits[b]
        check(x and y)
        local z, w = digits[c], digits[d]
        if z and w then
            output[#output + 1] = string.char(x << 2 | y >> 4, (y & 15) << 4 | z >> 2, (z & 3) << 6 | w)
        else
            check(i + 3 == #s and d == 61 and (z or c == 61))
            local first = x << 2 | y >> 4
            output[#output + 1] = z and string.char(first, (y & 15) << 4 | z >> 2) or string.char(first)
        end
    end
    return table.concat(output)
end
local modelSections = {}
for name in schema.Model:gmatch("(%w+)=") do modelSections[name]=true end
local documentFields = {version=true,model=true,buffers=true}
local function sections(record,allowed)
    for name,value in pairs(record) do
        if name=="requiredFeatures" or name=="sections" then check(type(value)=="table" and next(value)==nil)
        else check(allowed[name]) end
    end
end
return function(input)
    if type(input) == "string" and input:sub(1, 8) == "CANE2IDX" then
        if unpack("<I4", input, 9) == 0xffffffff then
            input = require("cane.inflate")(input, unpack("<I4", input, 13))
        end
        local strings, metadata, body = unpack("<I4I4I4", input, 9)
        local stop = 21 + strings + metadata
        local base = ((stop - 1 + 7) // 8) * 8 + 1
        check(base + body == #input + 1)
        local dict = json(input:sub(21, 20 + strings))
        for _, s in ipairs(dict) do check(type(s) == "string" and utf8.len(s)) end
        local r = {text = input, pos = 21 + strings, stop = stop, strings = dict}
        local m, buffers = model(r), views(r)
        check(r.pos == stop)
        for _, b in ipairs(buffers) do b.data = block(input, base, b) end
        return m, buffers
    end
    local doc = type(input) == "string" and json(input) or input
    check(type(doc)=="table" and doc.version==2 and type(doc.model)=="table" and type(doc.buffers)=="table")
    sections(doc,documentFields); sections(doc.model,modelSections)
    local buffers = {}
    for i, b in ipairs(doc.buffers) do
        if b.encoding then
            local bytes = unbase64(b.data)
            buffers[i] = {type = b.type, data = block(bytes, 1, {
                encoding = b.encoding, type = b.type, offset = 0, length = b.length, bytes = #bytes})}
        else
            check(type(b.data) == "table" and (b.type == "u32" or b.type == "f32" or b.type == "f64"))
            local values = {}
            for j,v in ipairs(b.data) do
                check(type(v)=="number" and math.abs(v)<math.huge)
                if b.type=="u32" then check(math.tointeger(v) and v>=0 and v<=0xffffffff)
                elseif b.type=="f32" then v=unpack("<f",string.pack("<f",v))
                else v=v*1.0 end
                values[j]=v
            end
            buffers[i]={type=b.type,data=values}
        end
    end
    return doc.model, buffers
end
