--!strict
-- How Getaway Report looks: a neon word, a police light bar with the stars next to it, and up to four numbers.
-- Laid out for a screen 1080 high and scaled. Render thread: no natives here.
--   getaway_report/own/    goes first: the words as pictures, Pricedown Bl.otf (not under this mod's licence)
--   getaway_report/fonts/  the free ones, for when one of those is missing

export type Row = { label: string, value: string, unit: string?, small: boolean? } -- small: words, not a number
export type Card = { kind: string, stars: number, rows: { Row } } -- kind: a key of WORDS
type Face = { path: string, em: number, line: number, base: number }
type Slot = { faces: { Face }, at: number, id: number?, ready: boolean, waited: number }
type Colour = { number }

local DIR = "getaway_report/"
local WORDS: { [string]: string } = { escaped = "Lost 'em", off = "Heat's off", wasted = "Wasted", busted = "Busted" }
local KINDS = { "escaped", "off", "wasted", "busted" }
local STARS = 5
local MAX_LINE = 128 -- VISE allows a line of text no higher
local PICTURE = { w = 600, h = 230, x = 60, base = 150 } -- where the word starts in it

local LEFT, FIRST = 100, 596 -- the left edge, and the first number's baseline: the last one stays above the minimap
local ROW, COLUMN = 106, 250
local BAR, GAP = 128, 10 -- one half of the light bar, and what is between them
local STAR, STAR_STEP = 34, 38

local PINK: Colour = { 1, 0.18, 0.55 }
local RED: Colour = { 1, 0.10, 0.18 }
local BLUE: Colour = { 0.16, 0.36, 1 }
local CYAN: Colour = { 0.08, 0.84, 0.93 }
local LIGHT_PINK: Colour = { 1, 0.77, 0.87 }
local LABEL: Colour = { 0.50, 0.90, 0.95 }
local WHITE: Colour = { 1, 1, 1 }
-- The dark behind the card: the soft spot, stretched. It is gone before it gets to the minimap.
local SHADE = { x = 250, y = 556, wide = 270, tall = 140, strength = 0.88 } -- the middle, and one sigma each way

-- The glow: the same text many times, almost clear, strewn like a Gaussian blur, and a soft bar of light
-- further out (make_glow.py in AFK Screen).
local COPIES, NEAR, NEAR_ALPHA = 40, 3.6, 0.045
local STREWN: { { number } } = {}
for i = 1, COPIES do
    local r = math.sqrt(-2 * math.log(1 - (i - 0.5) / COPIES))
    STREWN[i] = { r * math.cos(i * 2.39996), r * math.sin(i * 2.39996) }
end
local SPOT, SPOT_EDGE, STEP = DIR .. "glow.png", 3.2, 1.5 -- the picture's edge, and up to what length a bar is a spot, in sigmas
local BAR_FILE, BARS = DIR .. "bar", { 2, 3, 4.5, 6.5, 9, 13, 18, 25 } -- how long bar1.png, bar2.png ... are, in sigmas

local function slot(faces: { Face }): Slot
    return { faces = faces, at = 1, id = nil, ready = false, waited = 0 }
end
-- line and base: the font's line height in ems, and how far down it the baseline is.
local function slots(): { [string]: Slot }
    return {
        numbers = slot({
            { path = DIR .. "own/Pricedown Bl.otf", em = 52, line = 1.2, base = 5 / 6 },
            { path = DIR .. "fonts/numbers.ttf", em = 62, line = 0.6, base = 5 / 6 },
        }),
        words = slot({
            { path = DIR .. "own/Pricedown Bl.otf", em = 30, line = 1.2, base = 5 / 6 },
            { path = DIR .. "fonts/numbers.ttf", em = 36, line = 0.6, base = 5 / 6 },
        }),
        labels = slot({ { path = DIR .. "fonts/labels.ttf", em = 24, line = 1.2, base = 5 / 6 } }),
        title = slot({ { path = DIR .. "fonts/title.ttf", em = 72, line = 0.6, base = 5 / 6 } }), -- only without the pictures
    }
end

local fonts = slots()
local height, resizes = 0, 0
local pictures: { [string]: boolean }, tries = {}, 0

local function size_of(face: Face, u: number): number
    return math.clamp(math.round(face.em * face.line * u), 6, MAX_LINE)
end

-- One step at a time. A missing file gives no handle, a broken one never measures anything.
local function load(ui: any, s: Slot, u: number)
    if s.ready then
        return
    end
    while s.id == nil and s.at <= #s.faces do
        local id = ui.load_font(s.faces[s.at].path, size_of(s.faces[s.at], u))
        if id ~= nil and id ~= 0 then
            s.id = id
        else
            s.at += 1
        end
    end
    if s.id ~= nil then
        s.ready = ui.measure_text("0", s.id) > 0
        s.waited += 1
        if not s.ready and s.waited > 120 then
            s.id, s.waited = nil, 0
            s.at += 1
        end
    end
end

-- To be called every frame, also while nothing is shown: fonts and pictures take a few frames.
local function prepare(ui: any): (number, number)
    local w, h = ui.viewport_size()
    if w <= 0 or h <= 0 then
        return 0, 0
    end
    if h ~= height and resizes < 4 then -- VISE keeps 32 fonts at most, for all the mods together
        height = h
        resizes += 1
        fonts = slots()
    end
    local waiting = tries < 30 * #KINDS
    if waiting then -- one a frame
        local kind = KINDS[tries % #KINDS + 1]
        tries += 1
        for _, name in { "glow.png", "star.png", "star-off.png" } do
            ui.draw_image(DIR .. name, 0, 0, 1, 1, 1, 1, 1, 0)
        end
        ui.draw_image(BAR_FILE .. tries % #BARS + 1 .. ".png", 0, 0, 1, 1, 1, 1, 1, 0)
        pictures[kind] = pictures[kind] or ui.draw_image(DIR .. "own/" .. kind .. ".png", 0, 0, 1, 1, 1, 1, 1, 0) == true
    end
    local all = true
    for _, kind in KINDS do
        all = all and pictures[kind] == true
    end
    for name, s in fonts do
        if name ~= "title" or not (all or waiting) then
            load(ui, s, h / 1080)
        end
    end
    return w, h
end

-- Potato Mode: no glow. The picture of the neon words has its own, and stays.
local potato = false
local function set_potato(on: boolean)
    potato = on
end

-- A blurred bar of light from x to x + long, as one picture: VISE may look for the file at every call, so the
-- fewer calls the better. strength is its opacity in the middle.
local function halo(ui: any, x: number, y: number, long: number, sigma: number, c: Colour, strength: number)
    if potato or strength <= 0 then
        return
    end
    local edge, a, file = SPOT_EDGE * sigma, math.min(strength, 0.9), SPOT
    if long <= STEP * sigma then -- as good as a spot
        x, long, a = x + long / 2, 0, 1 - (1 - a) ^ (STEP / 2.5066)
    else
        local best, off = 1, math.huge
        for i, r in BARS do
            local d = math.abs(math.log(long / (sigma * r)))
            if d < off then
                best, off = i, d
            end
        end
        file = BAR_FILE .. best .. ".png"
    end
    ui.draw_image(file, x - edge, y - edge, long + 2 * edge, 2 * edge, c[1], c[2], c[3], a)
end

-- Draws with the baseline at y and gives back the width. All in real pixels.
local function text(ui: any, s: Slot, u: number, x: number, y: number, words: string, c: Colour, a: number, glow: Colour?): number
    local face = s.faces[math.min(s.at, #s.faces)]
    local id = if s.ready then s.id else nil
    if id == nil then -- not even the free font: VISE's own
        local px = face.em * 0.8 * u
        ui.draw_text_px(x, y - px, words, px, c[1], c[2], c[3], a, 2, 0)
        return (ui.measure_text_px(words, px, 2))
    end
    local top = y - size_of(face, u) * face.base
    if glow ~= nil and not potato then
        local wide, tall = ui.measure_text(words, id), face.em * 0.66 * u
        halo(ui, x + tall * 0.2, y - tall * 0.5, wide - tall * 0.4, tall * 0.55, glow, 0.32 * a)
        for _, spot in STREWN do
            ui.draw_text(x + spot[1] * NEAR * u, top + spot[2] * NEAR * u, words, glow[1], glow[2], glow[3], NEAR_ALPHA * a, id)
        end
    end
    ui.draw_text(x, top, words, c[1], c[2], c[3], a, id)
    return (ui.measure_text(words, id))
end

local function ease(t: number): number
    local c = 1 - math.clamp(t, 0, 1)
    return 1 - c * c * c
end

-- A neon sign catches on the second try.
local function strike(t: number): number
    if t < 0.15 then
        return 0
    elseif t < 0.23 then
        return 0.7
    elseif t < 0.38 then
        return 0.12
    end
    return 0.55 + 0.45 * ease((t - 0.38) / 0.4)
end

local CALM = 2.6 -- seconds until the light bar gives up on somebody who got away
-- One half of the bar: how bright, 0 to 1. The halves take turns, slowly enough not to be a strobe (1.25 a second).
local function flash(t: number, half: number): number
    local d = (t * 1.25 + half * 0.5) % 1
    return 0.2 + 0.8 * (0.5 + 0.5 * math.clamp(math.sin(d * 2 * math.pi) * 3, -1, 1)) -- one comes up as the other goes
end

local function mix(a: Colour, b: Colour, k: number): Colour
    return { a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k, a[3] + (b[3] - a[3]) * k }
end

-- alpha: the whole card, 0 to 1; up: seconds it has been there.
local function draw(ui: any, h: number, card: Card, alpha: number, up: number)
    local u, a = h / 1080, alpha
    local wide, tall = SHADE.wide * SPOT_EDGE * u, SHADE.tall * SPOT_EDGE * u
    ui.draw_image(SPOT, SHADE.x * u - wide, SHADE.y * u - tall, 2 * wide, 2 * tall, 0.055, 0.016, 0.118, SHADE.strength * a)
    local bar = FIRST - 104
    local lit = strike(up) * a
    if pictures[card.kind] then
        ui.draw_image(DIR .. "own/" .. card.kind .. ".png", (LEFT - PICTURE.x) * u, (bar - 44 - PICTURE.base) * u, PICTURE.w * u, PICTURE.h * u, 1, 1, 1, lit)
    else
        text(ui, fonts.title, u, LEFT * u, (bar - 44) * u, WORDS[card.kind] or card.kind, { 1, 0.94, 0.97 }, lit, PINK)
    end

    local calm = if card.kind == "escaped" or card.kind == "off" then ease((up - CALM) / 0.8) else 0
    for half = 0, 1 do
        local c = mix(if half == 0 then RED else BLUE, CYAN, calm)
        local on = flash(up, half)
        on = (on + (1 - on) * calm) * a * ease(up / 0.4)
        local x = LEFT + half * (BAR + GAP)
        halo(ui, (x + 6) * u, bar * u, (BAR - 12) * u, 13 * u, c, 0.40 * on)
        halo(ui, (x + 3) * u, bar * u, (BAR - 6) * u, 5 * u, c, 0.60 * on)
        local core = mix(c, WHITE, 0.72 * on)
        ui.draw_rect(x * u, (bar - 3) * u, BAR * u, 6 * u, core[1], core[2], core[3], a * (0.45 + 0.55 * on), 3 * u)
    end
    for i = 1, STARS do -- one after another
        local k = ease((up - 0.5 - 0.12 * i) / 0.25)
        local x, y = LEFT + 2 * BAR + GAP + 20 + (i - 1) * STAR_STEP, bar - STAR / 2
        if i <= card.stars then
            halo(ui, (x + STAR / 2) * u, bar * u, 0, 13 * u, PINK, 0.60 * k * a)
            ui.draw_image(DIR .. "star.png", x * u, y * u, STAR * u, STAR * u, 1, 0.96, 0.98, k * a)
        else
            ui.draw_image(DIR .. "star-off.png", x * u, y * u, STAR * u, STAR * u, 1, 0.77, 0.87, 0.45 * k * a)
        end
    end

    for i, row in card.rows do
        local k = ease((up - 0.7 - 0.14 * i) / 0.6)
        if k > 0 then
            local column, line = (i - 1) % 2, (i - 1) // 2
            local x, y = LEFT + column * COLUMN - (1 - k) * 24, FIRST + line * ROW
            text(ui, fonts.labels, u, x * u, (y - 54) * u, row.label, LABEL, a * k, nil)
            local wide = text(ui, if row.small then fonts.words else fonts.numbers, u, x * u, (y - if row.small then 12 else 0) * u, row.value, WHITE, a * k, PINK)
            if row.unit ~= nil then
                text(ui, fonts.words, u, x * u + wide + 7 * u, y * u, row.unit, LIGHT_PINK, a * k, PINK)
            end
        end
    end
end

-- For the log: which files are in use.
local function sources(): string
    local n = 0
    for _, there in pictures do
        n += if there then 1 else 0
    end
    local s = fonts.numbers
    return n .. " of " .. #KINDS .. " words are pictures, numbers " .. (if s.ready then s.faces[s.at].path else "none")
end

return { prepare = prepare, set_potato = set_potato, draw = draw, sources = sources }
