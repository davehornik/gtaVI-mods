local T = require("vise_test")
local Look = require("afk_screen_look")
-- A file of its own: the drawing library looks for fonts and pictures only so many times.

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
local ui = fake(FREE)
local own = 0 -- the one sign there is a picture of
local shown: { [string]: number } = {} -- the words and pictures on the screen, and how high
local function file(i: number): string
    return if i == 1 then "afk_screen/own/title.png" else "afk_screen/own/title-" .. i .. ".png"
end
ui.draw_image = function(path: string, _, y: number, _, _, _, _, _, a: number)
    if a > 0 then shown[path] = y end
    return own > 0 and path == file(own)
end
ui.draw_text = function(_, y: number, words: string) shown[words] = y end
local function draw(sign: number, up: number, pages: any)
    shown = {}
    for _ = 1, 8 do Look.prepare(ui) end
    Look.draw(ui, 2560, 1440, 0.016, { alpha = 1, up = up, away = "0:45", sign = sign, minimap = false, pages = pages })
end
local function row(n: number): any
    local out = {}
    for i = 1, n do out[i] = { label = "l" .. i, value = "v" .. i, unit = "" } end
    return out
end
T.test("the sign keeps its place on every page", function()
    local pages = { { title = "a", rows = row(1) }, { title = "b", rows = row(6) } }
    draw(1, 5, pages)
    local y = shown[Look.SIGNS[1]]
    T.truthy(y) T.truthy(shown.v1) T.equal(shown.v6, nil)
    draw(1, 15, pages)
    T.truthy(shown.v6) T.equal(shown[Look.SIGNS[1]], y)
end)
T.test("each sign has its own words, and its picture goes before them", function()
    for i, words in Look.SIGNS do
        T.wait(50)
        own = 0 -- a picture once found stays: the words go first
        draw(i, 5, { { title = "x", rows = {} } })
        T.truthy(shown[words]) T.equal(shown[file(i)], nil)
        own = i
        draw(i, 5, { { title = "x", rows = {} } })
        T.truthy(shown[file(i)]) T.equal(shown[words], nil)
    end
end)
