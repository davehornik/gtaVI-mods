-- Writes the real drawing calls to the log; nahledy/snimek.py makes a picture of them.
local T = require("vise_test")
local Look = require("afk_screen_look")
local WIDTHS: { [string]: number } = {} -- snimek.py fills these two in
local OWN = false
local POTATO = false -- and this
T.test("draws a whole frame", function()
    local ui: any, n = {}, 0
    local ids: { any } = {}
    local lines: { string } = {}
    local function put(kind: string)
        return function(...: any)
            n += 1
            local out = { kind }
            for _, v in { ... } do table.insert(out, tostring(v)) end
            table.insert(lines, table.concat(out, "|"))
            return true
        end
    end
    for _, k in { "draw_rect", "draw_rect_gradient", "draw_text_px" } do ui[k] = put(k) end
    ui.viewport_size = function() return 2560, 1440 end
    ui.load_font = function(p: string, px: number)
        if not OWN and string.find(p, "/own/") then return nil end
        table.insert(ids, { p, px })
        return #ids
    end
    ui.measure_text = function(words: string, id: number) return WIDTHS[words .. ids[id][2]] or #words * ids[id][2] * 0.65, ids[id][2] end
    ui.draw_image = function(...: any) 
        if not OWN and string.find((...), "/own/") then return false end
        return put("draw_image")(...)
    end
    ui.draw_text = function(x, y, words, r, g, b, a, id) return put("draw_text")(x, y, words, r, g, b, a, ids[id][1], ids[id][2]) end
    for _ = 1, 7 do Look.prepare(ui) end -- one sign a frame
    lines = {}
    lines = {}
    Look.set_potato(true)
    Look.draw(ui, 2560, 1440, 0.016, { alpha = 1, up = 5, away = "0:45", sign = 1, minimap = false, pages = { { title = "This session", rows = {
        { label = "Time played", value = "48", unit = "min" }, { label = "Distance", value = "12.4", unit = "km" },
        { label = "Money made", value = "$12,400", unit = "" }, { label = "Vehicles stolen", value = "4", unit = "" },
        { label = "Kills", value = "12", unit = "" } } }, { title = "Jason & Lucia", rows = {
        { label = "Time played", value = "97 h 25", unit = "min" }, { label = "Vehicles stolen", value = "295", unit = "" },
        { label = "Robbery take", value = "$170,788", unit = "" },
        { label = "Money made", value = "$1,948,071", unit = "" }, { label = "Longest chase", value = "3:20:07", unit = "" },
        { label = "Relationship", value = "84", unit = "%" } } }, { title = "As Jason · Professional", rows = {
        { label = "Time played", value = "60 h 24", unit = "min" }, { label = "Vehicles stolen", value = "197", unit = "" },
        { label = "Kills", value = "370", unit = "" },
        { label = "Money made", value = "$1,271,112", unit = "" }, { label = "Stealth takedowns", value = "122", unit = "" },
        { label = "Favorite ride", value = "Invetero Coquette", unit = "", small = true } } } } })
    for _, l in lines do assert(not string.find(l, "glow") and not string.find(l, "/bar"), l) end
    assert(#lines > 10 and #lines < 50, "drawing calls in Potato Mode: " .. #lines)
    if not POTATO then
        lines = {}
        Look.set_potato(false)
    Look.draw(ui, 2560, 1440, 0.016, { alpha = 1, up = 5, away = "0:45", sign = 1, minimap = false, pages = { { title = "This session", rows = {
        { label = "Time played", value = "48", unit = "min" }, { label = "Distance", value = "12.4", unit = "km" },
        { label = "Money made", value = "$12,400", unit = "" }, { label = "Vehicles stolen", value = "4", unit = "" },
        { label = "Kills", value = "12", unit = "" } } }, { title = "Jason & Lucia", rows = {
        { label = "Time played", value = "97 h 25", unit = "min" }, { label = "Vehicles stolen", value = "295", unit = "" },
        { label = "Robbery take", value = "$170,788", unit = "" },
        { label = "Money made", value = "$1,948,071", unit = "" }, { label = "Longest chase", value = "3:20:07", unit = "" },
        { label = "Relationship", value = "84", unit = "%" } } }, { title = "As Jason · Professional", rows = {
        { label = "Time played", value = "60 h 24", unit = "min" }, { label = "Vehicles stolen", value = "197", unit = "" },
        { label = "Kills", value = "370", unit = "" },
        { label = "Money made", value = "$1,271,112", unit = "" }, { label = "Stealth takedowns", value = "122", unit = "" },
        { label = "Favorite ride", value = "Invetero Coquette", unit = "", small = true } } } } })
    end
    local images = 0
    for _, l in lines do images += if string.find(l, "^draw_image") then 1 else 0 end
    assert(images < 30, "pictures in a frame, each may be a look at the disk: " .. images)
    assert(POTATO or n > 100 and n < 2000, "drawing calls: " .. n)
    for i, l in lines do -- a tick lets only so many lines through
        vise.log("DRAW|" .. l)
        if i % 8 == 0 then T.wait(1100) end
    end
end)
