local result = assert(io.open(assert(os.getenv("NES_TEST_RESULT")), "w"))
local chr_file = assert(io.open(assert(os.getenv("NES_CHR")), "rb"))
local chr = chr_file:read("*a")
chr_file:close()

local function tile_at(row, column)
    return ppu.readbyte(0x2000 + row * 32 + column)
end

local function check_pixels(row, screenshot)
    for column = 0, 31 do
        local tile = tile_at(row, column)
        for y = 0, 7 do
            local plane1 = chr:byte(tile * 16 + y + 1)
            local plane2 = chr:byte(tile * 16 + y + 9)
            for x = 0, 7 do
                local mask = bit.lshift(1, 7 - x)
                local color = bit.band(plane1, mask) ~= 0 and 1 or 0
                color = color + (bit.band(plane2, mask) ~= 0 and 2 or 0)
                assert(color == 0 or color == 3, "unexpected tile palette")
                local pixel = 12 + ((row * 8 + y) * 256 + column * 8 + x) * 4
                local expected = color == 0 and 0 or 255
                assert(screenshot:byte(pixel + 1) == expected
                    and screenshot:byte(pixel + 2) == expected
                    and screenshot:byte(pixel + 3) == expected,
                    string.format("incorrect pixel at (%d,%d)", column * 8 + x, row * 8 + y))
            end
        end
    end
end

local previous
local snapshots = {
    [15] = true, [16] = true, [17] = true,
    [65] = true, [66] = true, [67] = true, [68] = true, [69] = true,
    [120] = true, [121] = true, [180] = true, [181] = true,
    [300] = true, [301] = true, [600] = true, [601] = true,
    [1000] = true, [1001] = true,
    [365] = true, [366] = true, [367] = true, [368] = true, [369] = true,
    [425] = true, [426] = true, [427] = true, [428] = true, [429] = true,
    [1005] = true, [1006] = true, [1007] = true, [1008] = true, [1009] = true,
}

local function check_frame(frame)
    if frame >= 15 then
        local counter = 0
        for column = 0, 4 do
            local digit = tile_at(1, column) - string.byte("0")
            assert(digit >= 0 and digit <= 9, "invalid counter digit")
            counter = counter * 10 + digit
        end
        if previous then
            assert(counter == (previous + 1) % 100000,
                string.format("counter skipped at emulator frame %d", frame))
        end
        previous = counter

        if snapshots[frame] then
            local head_column = 2 + math.floor((counter - 1) / 60)
            assert(tile_at(5, head_column) == string.byte("H"),
                string.format("snake head missing at frame %d, counter %d", frame, counter))
            if counter <= 300 then
                assert(tile_at(5, 7) == string.byte("F"), "food missing")
            else
                local food_count = 0
                for row = 0, 29 do
                    for column = 0, 31 do
                        if tile_at(row, column) == string.byte("F") then
                            food_count = food_count + 1
                        end
                    end
                end
                assert(food_count == 1, "new food missing or duplicated")
                if counter >= 361 then
                    assert(tile_at(5, head_column - 1) == string.byte("T"), "tail missing")
                end
            end
            local screenshot = gui.gdscreenshot()
            assert(#screenshot == 11 + 256 * 240 * 4, "unexpected screenshot format")
            check_pixels(1, screenshot)
            check_pixels(5, screenshot)
        end
    end
end

emu.speedmode("maximum")
for frame = 1, 1100 do
    emu.frameadvance()
    local ok, message = xpcall(function() check_frame(frame) end, debug.traceback)
    if not ok then
        result:write("FAIL: ", message, "\n")
        result:close()
        emu.exit()
    end
end
result:write("PASS\n")
result:close()
emu.exit()
