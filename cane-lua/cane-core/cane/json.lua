-- JSON reader for standalone Lua and for Maker hosts without a native JSON module.
local escapes = { ['"'] = '"', ['\\'] = '\\', ['/'] = '/', b = '\b', f = '\f', n = '\n', r = '\r', t = '\t' }

return function(source)
    local pos = 1
    local function fail() error("Invalid JSON at byte " .. pos, 0) end
    local function skip()
        pos = source:find("[^ \r\n\t]", pos) or (#source + 1)
    end
    local function hex4()
        local digits = source:sub(pos, pos + 3)
        if #digits ~= 4 or digits:find("[^%x]") then fail() end
        pos = pos + 4
        return tonumber(digits, 16)
    end
    local function quoted()
        local parts, start = nil, pos + 1
        while true do
            local at = source:find('[%z\1-\31"\\]', start)
            if not at then fail() end
            local text = source:sub(start, at - 1)
            pos = at + 1
            local c = source:byte(at)
            if c == 34 then
                if not parts then return text end
                parts[#parts + 1] = text
                return table.concat(parts)
            end
            if c ~= 92 then fail() end
            parts = parts or {}
            parts[#parts + 1] = text
            local key = source:sub(pos, pos)
            pos = pos + 1
            if key == "u" then
                local cp = hex4()
                if cp >= 0xd800 and cp <= 0xdbff then
                    if source:sub(pos, pos + 1) ~= "\\u" then fail() end
                    pos = pos + 2
                    local low = hex4()
                    if low < 0xdc00 or low > 0xdfff then fail() end
                    cp = 0x10000 + (cp - 0xd800) * 1024 + low - 0xdc00
                elseif cp >= 0xdc00 and cp <= 0xdfff then fail() end
                parts[#parts + 1] = utf8.char(cp)
            else
                parts[#parts + 1] = escapes[key] or fail()
            end
            start = pos
        end
    end
    local value
    local function container(object)
        local result, count = {}, 0
        local close = object and 125 or 93
        pos = pos + 1
        skip()
        if source:byte(pos) == close then pos = pos + 1; return result end
        while true do
            count = count + 1
            local key = count
            if object then
                if source:byte(pos) ~= 34 then fail() end
                key = quoted()
                skip()
                if source:byte(pos) ~= 58 then fail() end
                pos = pos + 1
                skip()
            end
            result[key] = value()
            skip()
            local c = source:byte(pos)
            pos = pos + 1
            if c == close then return result end
            if c ~= 44 then fail() end
            skip()
        end
    end
    function value()
        local c = source:byte(pos)
        if c == 34 then return quoted() end
        if c == 123 or c == 91 then return container(c == 123) end
        if c == 110 and source:sub(pos, pos + 3) == "null" then pos = pos + 4; return nil end
        if c == 116 and source:sub(pos, pos + 3) == "true" then pos = pos + 4; return true end
        if c == 102 and source:sub(pos, pos + 4) == "false" then pos = pos + 5; return false end
        local start = pos
        if c == 45 then pos = pos + 1 end
        if source:byte(pos) == 48 then
            pos = pos + 1
        else
            local a, b = source:find("^%d+", pos)
            if not a then fail() end
            pos = b + 1
        end
        if source:byte(pos) == 46 then
            local a, b = source:find("^%.%d+", pos)
            if not a then fail() end
            pos = b + 1
        end
        local e = source:byte(pos)
        if e == 69 or e == 101 then
            local a, b = source:find("^[Ee][+-]?%d+", pos)
            if not a then fail() end
            pos = b + 1
        end
        local raw = source:sub(start, pos - 1)
        local n = tonumber(raw)
        if not n or math.abs(n) == math.huge then fail() end
        if n == 0 and c == 45 then return -0.0 end
        return n+0.0
    end
    skip()
    local result = value()
    skip()
    if pos <= #source then fail() end
    return result
end
