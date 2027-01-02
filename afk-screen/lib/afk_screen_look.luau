--!strict
-- How AFK Screen looks: a neon sign, the time away, and what was done this session.
--
-- Fonts, each looked for on its own:
--   afk_screen/own/    go first: RAGE.TTF, Pricedown Bl.otf (not under this mod's licence)
--   afk_screen/fonts/  the free ones, for when one of those is missing
-- VISE allows a line of text 128 px at most. The free fonts were given short lines so that they are big
-- enough on a 4K screen (make_fonts.py). RAGE.TTF is not, so own/title.png, title-2.png and so on, the signs as
-- finished pictures, go before it.
--
-- Everything is laid out for a screen 1080 high and scaled. Render thread: no natives here.

export type Row = { label: string, value: string, unit: string, small: boolean? } -- small: words, not a number
export type Page = { title: string, rows: { Row } }
export type State = {
    alpha: number, -- the whole screen, 0 to 1
    up: number, -- seconds it has been up
    away: string,
    sign: number, -- which of SIGNS
    pages: { Page }, -- they take turns; the title is only there when there is more than one
    minimap: boolean, -- the game's HUD is there: stay above it
}
type Face = { path: string, em: number, line: number, base: number }
type Slot = { faces: { Face }, at: number, id: number?, ready: boolean, waited: number }
type Colour = { number }

local OWN, FREE = "afk_screen/own/", "afk_screen/fonts/"
-- The pictures are numbered like these. About 580 wide at most: there is no more room in a picture.
local SIGNS = { "Gone for a bit", "Be right back", "Coffee break", "Gone fishing", "Laying low", "At the beach", "Back in a few" }
local MAX_LINE = 128
local PICTURE = { w = 760, h = 260, x = 60, base = 170 } -- where the words start in it

local LEFT, BOTTOM = 116, 972 -- the left edge, and the last number's baseline
local ROW, COLUMN = 120, 300
local ABOVE_MINIMAP = 250
local WORDS = 480 -- the widest a row's words may be before they go smaller
local TITLE = 58 -- the room a page's title takes
local TURN, FADE = 10, 0.35 -- seconds a page stays, and how long it takes to go

local PINK: Colour = { 1, 0.18, 0.55 }
local CYAN: Colour = { 0.08, 0.84, 0.93 }
local LIGHT_PINK: Colour = { 1, 0.77, 0.87 }
local LABEL: Colour = { 0.50, 0.90, 0.95 }
local WHITE: Colour = { 1, 1, 1 }

-- The glow has two parts. Close to the letters it is the same text many times over, almost clear, strewn
-- like a Gaussian blur: rings of copies would be seen as outlines. Further out it is a soft bar of light
-- (make_glow.py) along the words.
local COPIES, NEAR, NEAR_ALPHA = 60, 4.2, 0.030 -- how many, the blur's sigma, the strength of one
local STREWN: { { number } } = {}
for i = 1, COPIES do
    local r = math.sqrt(-2 * math.log(1 - (i - 0.5) / COPIES))
    STREWN[i] = { r * math.cos(i * 2.39996), r * math.sin(i * 2.39996), i * 0.61803 % 1 }
end
local SPOT, SPOT_EDGE = "afk_screen/glow.png", 3.2 -- the picture's edge, in sigmas
local STEP = 1.5 -- up to this length a bar is a spot, in sigmas
local BAR_FILE, BARS = "afk_screen/bar", { 2, 3, 4.5, 6.5, 9, 13, 18, 25, 36, 52, 75, 104 } -- how long bar1.png, bar2.png ... are, in sigmas
local SHADE = { { 0, 0.88 }, { 0.22, 0.74 }, { 0.38, 0.36 }, { 0.50, 0.10 }, { 0.60, 0 } }

local function slot(faces: { Face }): Slot
    return { faces = faces, at = 1, id = nil, ready = false, waited = 0 }
end
-- line and base: the font's line height in ems, and how far down it the baseline is.
local function slots(): { [string]: Slot }
    return {
        title = slot({
            { path = OWN .. "RAGE.TTF", em = 108, line = 1.2563, base = 0.6735 },
            { path = FREE .. "title.ttf", em = 78, line = 0.6, base = 5 / 6 },
        }),
        numbers = slot({
            { path = OWN .. "Pricedown Bl.otf", em = 62, line = 1.2, base = 5 / 6 },
            { path = FREE .. "numbers.ttf", em = 74, line = 0.6, base = 5 / 6 },
        }),
        units = slot({
            { path = OWN .. "Pricedown Bl.otf", em = 32, line = 1.2, base = 5 / 6 },
            { path = FREE .. "numbers.ttf", em = 38, line = 0.6, base = 5 / 6 },
        }),
        labels = slot({ { path = FREE .. "labels.ttf", em = 26, line = 1.2, base = 5 / 6 } }),
    }
end

local fonts = slots()
local height, resizes = 0, 0
local pictures: { [number]: boolean }, picture_tries = {}, 0
local function picture_path(sign: number): string
    return OWN .. (if sign == 1 then "title.png" else "title-" .. sign .. ".png")
end
local lift = 0.0

local function size_of(face: Face, u: number): number
    return math.clamp(math.round(face.em * face.line * u), 6, MAX_LINE)
end

-- Loads one font a step at a time. A missing file gives no handle, a broken one never measures anything.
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

-- To be called every frame, also while nothing is shown: fonts take a few frames.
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
    for _, s in fonts do
        load(ui, s, h / 1080)
    end
    if picture_tries < 30 * #SIGNS then -- one a frame
        local sign = picture_tries % #SIGNS + 1
        picture_tries += 1
        ui.draw_image(SPOT, 0, 0, 1, 1, 1, 1, 1, 0)
        ui.draw_image(BAR_FILE .. picture_tries % #BARS + 1 .. ".png", 0, 0, 1, 1, 1, 1, 1, 0)
        pictures[sign] = pictures[sign] or ui.draw_image(picture_path(sign), 0, 0, 1, 1, 1, 1, 1, 0) == true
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
local function text(ui: any, s: Slot, u: number, x: number, y: number, words: string, c: Colour, a: number, glow: Colour?, reach: number, strength: number): number
    if words == "" then
        return 0
    end
    local face = s.faces[math.min(s.at, #s.faces)]
    local id = if s.ready then s.id else nil
    local top = y - size_of(face, u) * face.base
    if id == nil then -- not even the free font: VISE's own
        local px = face.em * 0.8 * u
        ui.draw_text_px(x, y - px, words, px, c[1], c[2], c[3], a, 2, 0)
        return (ui.measure_text_px(words, px, 2))
    end
    if glow ~= nil and not potato then
        local wide, tall = ui.measure_text(words, id), size_of(face, u) / face.line * 0.66 -- not face.em: MAX_LINE may have cut it
        halo(ui, x + tall * 0.2, y - tall * 0.5, wide - tall * 0.4, tall * 0.55, glow, 0.34 * reach * a * strength)
        -- Colours have 256 steps, and one copy is only a few of them: some copies get one step more, so
        -- that the glow does not jump while it breathes.
        local level = NEAR_ALPHA * a * strength * 255
        local whole = math.floor(level)
        for _, spot in STREWN do
            local step = if spot[3] < level - whole then whole + 1 else whole
            if step > 0 then
                ui.draw_text(x + spot[1] * NEAR * reach * u, top + spot[2] * NEAR * reach * u, words, glow[1], glow[2], glow[3], step / 255, id)
            end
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
    if t < 0.25 then
        return 0
    elseif t < 0.33 then
        return 0.7
    elseif t < 0.50 then
        return 0.12
    end
    return 0.55 + 0.45 * ease((t - 0.5) / 0.5)
end

-- The sign is alive: its glow breathes, and now and then the current drops for a moment.
-- how strong the glow is, about 1
local function breath(t: number, shift: number): number
    return 1 + 0.34 * math.sin(t * 1.9 + shift) + 0.08 * math.sin(t * 4.7 + shift * 2)
end
-- how much light is missing, 0 to 1
local function dip(t: number): number
    if t < 2.5 then
        return 0
    end
    local turn = t // 6
    local d = t % 6 - (0.6 + turn * 0.618) % 1 * 5 -- not at the same moment every time
    if d < 0 or d >= 0.36 then
        return 0
    end
    return if d < 0.11 then 1 elseif d < 0.20 then 0.1 else 0.65 -- off, a try, half, and on again
end

local function draw(ui: any, w: number, h: number, dt: number, s: State)
    local u, a = h / 1080, s.alpha
    local want = if s.minimap then ABOVE_MINIMAP else 0
    lift = if s.up <= 0.1 then want else lift + (want - lift) * math.min(1, dt * 4)

    for i = 1, #SHADE - 1 do
        local x0, x1 = math.round(SHADE[i][1] * w), math.round(SHADE[i + 1][1] * w)
        ui.draw_rect_gradient(x0, 0, x1 - x0, h, 0.055, 0.016, 0.118, SHADE[i][2] * a, 0.055, 0.016, 0.118, SHADE[i + 1][2] * a, 0)
    end

    -- which page, how long it has been there, and how much of it is still there
    local many = #s.pages > 1
    local page, since, stay = s.pages[1], s.up, 1
    if many then
        page = s.pages[s.up // TURN % #s.pages + 1]
        since = if s.up < TURN then s.up else s.up % TURN + 0.6 -- only the first one waits for the sign
        stay = math.clamp((TURN - s.up % TURN) / FADE, 0, 1)
    end
    local rows = page.rows
    local function lines(p: Page): number
        return if #p.rows > 3 then math.ceil(#p.rows / 2) else #p.rows
    end
    local per, tall = lines(page), 1
    for _, p in s.pages do -- the sign stays where it is, whatever page it is
        tall = math.max(tall, lines(p))
    end
    local first = BOTTOM - lift - (tall - 1) * ROW -- the first number's baseline
    local tube = first - 124 - (if many then TITLE else 0)
    local low = dip(s.up)
    local lit = strike(s.up) * a * (1 - 0.60 * low)
    local glow = breath(s.up, 0) * (1 - 0.8 * low)

    local sign = if SIGNS[s.sign] then s.sign else 1
    if pictures[sign] then
        local file = picture_path(sign)
        local x, y = (LEFT - PICTURE.x) * u, (tube - 56 - PICTURE.base) * u
        ui.draw_image(file, x, y, PICTURE.w * u, PICTURE.h * u, 1, 1, 1, lit)
        -- once more, faintly: the letters are full already, only the glow gets stronger
        if not potato then
            ui.draw_image(file, x, y, PICTURE.w * u, PICTURE.h * u, 1, 1, 1, lit * math.clamp(glow - 0.6, 0, 0.8))
        end
    else
        text(ui, fonts.title, u, LEFT * u, (tube - 56) * u, SIGNS[sign], { 1, 0.94, 0.97 }, lit, PINK, 1, glow)
    end

    local long = 420 * ease((s.up - 0.4) / 0.9)
    if long > 1 then
        local shine = a * breath(s.up, 2)
        halo(ui, (LEFT + 4) * u, tube * u, (long - 8) * u, 11 * u, CYAN, 0.22 * shine)
        halo(ui, (LEFT + 2) * u, tube * u, (long - 4) * u, 4 * u, CYAN, 0.55 * shine)
        ui.draw_rect(LEFT * u, (tube - 2) * u, long * u, 4 * u, 0.92, 1, 1, a, 2 * u)
    end
    text(ui, fonts.units, u, (LEFT + 444) * u, (tube + 12) * u, s.away, { 0.92, 1, 1 }, a * ease((s.up - 1) / 0.5), CYAN, 0.7, breath(s.up, 2))

    if many then
        text(ui, fonts.labels, u, LEFT * u, (first - 66 - TITLE) * u, page.title, LIGHT_PINK, a * stay * ease((since - 0.6) / 0.5), nil, 0, 0)
    end
    for i, row in rows do
        local k = ease((since - 0.7 - 0.15 * i) / 0.7) -- one after another
        if k > 0 then
            local column, line = (i - 1) // per, (i - 1) % per
            local x, y = LEFT + column * COLUMN - (1 - k) * 30, first + line * ROW
            text(ui, fonts.labels, u, x * u, (y - 66) * u, row.label, LABEL, a * k * stay, nil, 0, 0)
            local face, up = fonts.numbers, 0
            if row.small then -- smaller letters: as far below the label as the numbers are
                face = fonts.units
                if face.ready and face.id ~= nil and ui.measure_text(row.value, face.id) > WORDS * u then
                    face = fonts.labels
                end
                local function em(f: Slot): number
                    return f.faces[math.min(f.at, #f.faces)].em
                end
                up = 0.6 * (em(fonts.numbers) - em(face))
            end
            local wide = text(ui, face, u, x * u, (y - up) * u, row.value, WHITE, a * k * stay, PINK, 1, breath(s.up, i))
            text(ui, fonts.units, u, (x + 8) * u + wide, y * u, row.unit, LIGHT_PINK, a * k * stay, PINK, 0.7, breath(s.up, i))
        end
    end
end

-- For the log: which files are in use.
local function sources(): string
    local function name(s: Slot): string
        return if s.ready then s.faces[s.at].path else "none"
    end
    local n = 0
    for _, there in pictures do
        n += if there then 1 else 0
    end
    return "signs " .. (if n > 0 then n .. " pictures of " .. #SIGNS else name(fonts.title)) .. ", numbers " .. name(fonts.numbers)
        .. ", labels " .. name(fonts.labels)
end

return { SIGNS = SIGNS, set_potato = set_potato, prepare = prepare, draw = draw, sources = sources }
