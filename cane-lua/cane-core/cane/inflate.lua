-- RFC 1951 with a 32 KiB history window for Lua hosts.
local function check(value)
    if not value then error("Invalid compressed Cane animation", 2) end
end

local function huffman(lengths, complete)
    local counts, codes, width = {}, {}, 0
    for _, n in ipairs(lengths) do
        if n > 0 then counts[n] = (counts[n] or 0) + 1; width = math.max(n, width) end
    end
    local code = 0
    for n = 1, width do
        code = (code + (counts[n-1] or 0)) << 1
        codes[n] = code
    end
    local used, size = code + (counts[width] or 0), 1 << width
    check(used == size or (not complete and width <= 1 and used <= 1))
    local tree = {mask = size - 1}
    for i, n in ipairs(lengths) do
        if n > 0 then
            local c, reversed = codes[n], 0
            codes[n] = c + 1
            for _ = 1, n do reversed = (reversed << 1) | (c & 1); c = c >> 1 end
            for k = reversed, size - 1, 1 << n do tree[k] = ((i-1) << 4) | n end
        end
    end
    return tree
end

local lengths, distances = {}, {}
for i = 0, 287 do lengths[i+1] = i < 144 and 8 or i < 256 and 9 or i < 280 and 7 or 8 end
for i = 1, 32 do distances[i] = 5 end
local fixed, fixedDistances = huffman(lengths), huffman(distances)
local order = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15}

return function(input, size)
    check(size >= 12 and size <= 256 * 1024 * 1024 and size <= (#input - 16) * 1032)
    local bit, written, window, parts = 128, 0, {}, {"CANE2IDX"}
    local function peek()
        local i = bit // 8 + 1
        local a,b,c = input:byte(i,i+2)
        return ((a or 0) | ((b or 0) << 8) | ((c or 0) << 16)) >> (bit & 7)
    end
    local function bits(n)
        local value = peek() & ((1 << n) - 1)
        bit = bit + n; check(bit <= #input * 8)
        return value
    end
    local function symbol(tree)
        local entry = tree[peek() & tree.mask]
        check(entry)
        bit = bit + (entry & 15); check(bit <= #input * 8)
        return entry >> 4
    end
    local function emit(byte)
        local k = (written & 32767) + 1
        window[k] = byte; written = written + 1
        if k % 4096 == 0 then parts[#parts+1] = string.char(table.unpack(window, k-4095, k)) end
    end
    local last
    repeat
        last = bits(1)
        local kind = bits(2)
        if kind == 0 then
            bit = (bit + 7) & ~7
            local n = bits(16)
            check((n ~ bits(16)) == 65535 and written+n <= size and bit//8+n <= #input)
            for i = bit//8+1, bit//8+n do emit(input:byte(i)) end
            bit = bit + n*8
        else
            check(kind ~= 3)
            local literals, offsets = fixed, fixedDistances
            if kind == 2 then
                local nl, nd, nc = bits(5)+257, bits(5)+1, bits(4)+4
                check(nl <= 286 and nd <= 30)
                local alphabet, lens = {}, {}
                for i = 1, 19 do alphabet[order[i]+1] = i <= nc and bits(3) or 0 end
                local codes = huffman(alphabet, true)
                while #lens < nl+nd do
                    local s = symbol(codes)
                    if s < 16 then lens[#lens+1] = s
                    else
                        check(s ~= 16 or #lens > 0)
                        local n = s == 16 and bits(2)+3 or s == 17 and bits(3)+3 or bits(7)+11
                        check(#lens+n <= nl+nd)
                        local value = s == 16 and lens[#lens] or 0
                        for _ = 1, n do lens[#lens+1] = value end
                    end
                end
                check(lens[257] > 0)
                literals = huffman({table.unpack(lens, 1, nl)})
                offsets = huffman({table.unpack(lens, nl+1)})
            end
            while true do
                local s = symbol(literals)
                if s == 256 then break end
                if s < 256 then check(written < size); emit(s)
                else
                    local i = s - 257; check(i <= 28)
                    local e = (i >> 2) - 1
                    local n = i < 8 and i+3 or i == 28 and 258 or 3 + ((4+(i&3)) << e) + bits(e)
                    local d = symbol(offsets); check(d < 30)
                    e = (d >> 1) - 1
                    local distance = d < 4 and d+1 or 1 + ((2+(d&1)) << e) + bits(e)
                    check(distance <= written and written+n <= size)
                    for _ = 1, n do emit(window[((written-distance) & 32767)+1]) end
                end
            end
        end
    until last == 1
    check(written == size and (bit+7)//8 == #input)
    local tail = written % 4096
    if tail > 0 then
        local k = (written-1) % 32768 + 1
        parts[#parts+1] = string.char(table.unpack(window, k-tail+1, k))
    end
    return table.concat(parts)
end
