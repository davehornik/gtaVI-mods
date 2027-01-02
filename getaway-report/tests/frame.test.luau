-- Writes the real drawing calls to the log; nahledy/snimek.py makes a picture of them.
local T = require("vise_test")
local Look = require("getaway_report_look")
local WIDTHS: { [string]: number } = {} -- snimek.py fills these in
local OWN, KIND, UP = false, "escaped", 6
local POTATO = false -- and this
T.test("draws a whole frame", function()
    local ui: any, ids, lines = {}, {} :: { any }, {} :: { string }
    local function put(kind: string)
        return function(...: any)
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
    for _ = 1, 130 do Look.prepare(ui) end
    T.truthy(#ids <= 4, "fonts: " .. #ids)
    lines = {}
    lines = {}
    Look.set_potato(true)
    Look.draw(ui, 1440, { kind = KIND, stars = if KIND == "wasted" then 5 else 3, rows = {
        { label = "Chase", value = if KIND == "wasted" then "1:02:12" else "4:12" }, if KIND == "wasted" then { label = "Shots fired", value = "1,286" } else { label = "Distance", value = "12.4", unit = "km" },
        if KIND == "wasted" then { label = "Cops killed", value = "3" } else { label = "Top speed", value = "214", unit = "km/h" },
        if KIND == "wasted" then { label = "Money lost", value = "$15,771" } else { label = "Got away", value = "In a vehicle", small = true } } }, 1, UP)
    for i, l in lines do assert(i == 1 or not string.find(l, "glow") and not string.find(l, "/bar"), l) end -- the first is the dark behind
    assert(#lines > 10 and #lines < 50, "drawing calls in Potato Mode: " .. #lines)
    if not POTATO then
        lines = {}
        Look.set_potato(false)
    Look.draw(ui, 1440, { kind = KIND, stars = if KIND == "wasted" then 5 else 3, rows = {
        { label = "Chase", value = if KIND == "wasted" then "1:02:12" else "4:12" }, if KIND == "wasted" then { label = "Shots fired", value = "1,286" } else { label = "Distance", value = "12.4", unit = "km" },
        if KIND == "wasted" then { label = "Cops killed", value = "3" } else { label = "Top speed", value = "214", unit = "km/h" },
        if KIND == "wasted" then { label = "Money lost", value = "$15,771" } else { label = "Got away", value = "In a vehicle", small = true } } }, 1, UP)
    end
    local images = 0
    for _, l in lines do images += if string.find(l, "^draw_image") then 1 else 0 end
    assert(images < 30, "pictures in a frame, each may be a look at the disk: " .. images)
    assert(POTATO or #lines > 100 and #lines < 1200, "drawing calls: " .. #lines)
    for i, l in lines do -- a tick lets only so many lines through
        vise.log("DRAW|" .. l)
        if i % 8 == 0 then T.wait(1100) end
    end
end)
