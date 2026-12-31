local T = require("vise_test")
local Look = require("afk_screen_look")

-- A stand-in for vise.ui. files: which fonts and pictures are there; broken: there, but never usable.
local function fake(files: { [string]: boolean }, broken: { [string]: boolean }?, w: number?, h: number?)
    local ui: any = { ids = {}, drawn = {}, sizes = {} }
    ui.viewport_size = function() return w or 2560, h or 1440 end
    ui.load_font = function(path: string, px: number): number?
        if not files[path] or px > 128 or px < 6 then return nil end
        table.insert(ui.ids, path) table.insert(ui.sizes, px)
        return #ui.ids
    end
    ui.measure_text = function(words: string, id: number)
        if broken and broken[ui.ids[id]] then return 0, 0 end
        return #words * ui.sizes[id] * 0.4, ui.sizes[id]
    end
    ui.measure_text_px = function(words: string, px: number) return #words * px * 0.5, px end
    ui.draw_image = function(path: string) return files[path] == true end
    ui.draw_text = function(_, _, words: string, _, _, _, _, id: number) ui.drawn[words] = ui.ids[id] end
    ui.draw_text_px = function(_, _, words: string) ui.drawn[words] = "vise" end
    ui.draw_rect = function() end
    ui.draw_rect_gradient = function() return true end
    return ui
end
local FREE = { ["afk_screen/fonts/title.ttf"] = true, ["afk_screen/fonts/numbers.ttf"] = true, ["afk_screen/fonts/labels.ttf"] = true }
local function with(...: string): { [string]: boolean }
    local all = table.clone(FREE)
    for _, f in { ... } do all[f] = true end
    return all
end
local height = 1000
local function show(files: any, broken: any, frames: number): any
    height += 1 -- another size: the fonts are looked for afresh
    local ui = fake(files, broken, 1920, height)
    for _ = 1, frames do Look.prepare(ui) end
    Look.draw(ui, 1920, height, 0.016, { alpha = 1, up = 5, away = "0:45", sign = 1, minimap = false,
        pages = { { title = "This session", rows = { { label = "Distance", value = "0.4", unit = "km" } } } } })
    return ui.drawn
end
T.test("without the player's fonts the free ones are used", function()
    local d = show(FREE, nil, 3)
    T.equal(d["Gone for a bit"], "afk_screen/fonts/title.ttf")
    T.equal(d["0.4"], "afk_screen/fonts/numbers.ttf")
    T.equal(d["Distance"], "afk_screen/fonts/labels.ttf")
end)
T.test("each of the player's fonts counts on its own", function()
    local d = show(with("afk_screen/own/Pricedown Bl.otf"), nil, 3)
    T.equal(d["0.4"], "afk_screen/own/Pricedown Bl.otf")
    T.equal(d["Gone for a bit"], "afk_screen/fonts/title.ttf")
end)
T.test("a broken font of the player's is given up", function()
    local d = show(with("afk_screen/own/RAGE.TTF"), { ["afk_screen/own/RAGE.TTF"] = true }, 130)
    T.equal(d["Gone for a bit"], "afk_screen/fonts/title.ttf")
end)
T.test("with no font files at all there is still text", function()
    T.equal(show({}, nil, 3)["0.4"], "vise")
end)
local function at(up: number, many: boolean): any
    height += 1
    local ui = fake(FREE, nil, 1920, height)
    for _ = 1, 3 do Look.prepare(ui) end
    local pages = { { title = "This session", rows = { { label = "Distance", value = "0.4", unit = "km" } } } }
    if many then table.insert(pages, { title = "Since the mod was installed", rows = { { label = "Distance", value = "812.5", unit = "km" } } }) end
    Look.draw(ui, 1920, height, 0.016, { alpha = 1, up = up, away = "0:45", sign = 1, minimap = false, pages = pages })
    return ui.drawn
end
T.test("two pages take turns, each with its title", function()
    for _, up in { 5, 25 } do
        local d = at(up, true)
        T.truthy(d["This session"]) T.truthy(d["0.4"]) T.equal(d["812.5"], nil)
        d = at(up + 10, true)
        T.truthy(d["Since the mod was installed"]) T.truthy(d["812.5"]) T.equal(d["0.4"], nil)
    end
end)
T.test("a single page stays and has no title", function()
    for _, up in { 5, 15 } do
        local d = at(up, false)
        T.truthy(d["0.4"]) T.equal(d["This session"], nil)
    end
end)
