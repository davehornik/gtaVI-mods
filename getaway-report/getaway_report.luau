--!strict
-- Getaway Report 1.0.1 for VISE (GTA VI 1.0.2.1)
--
-- When the police lose you, or get you, a card says how it went: how long, how many stars, and how you got away or what it cost.
-- In between shots fired and cops killed, or without any the distance and the top speed. It only reads: the numbers are the game's
-- own statistics, now less what they were at the first star; distance and speed are measured here.
-- Settings: VISE menu -> Extensions & Custom Menus -> Getaway Report.

local MenuBridge = require("menu_bridge")
local Look = require("getaway_report_look")
local VERSION = "1.0.1"

local SHORTEST = 10 -- seconds; a chase shorter than this is not worth a card
local SETTLE = 3 -- seconds without stars before it is over; also gives the game time to write its statistics
local LONGEST_WAIT = 90 -- seconds a finished chase may wait to be shown (the hospital, a loading screen)
local MAX_SPEED = 250.0 -- m/s; a jump faster than this is a teleport, not travel
local STAY = { 5, 8, 12, 20 } -- seconds the card stays, to choose from

-- ---- settings ----------------------------------------------------------------------------------
local cfg = { enabled = true, metric = true, stay = 8, potato = vise.storage.get("potato") == true }
Look.set_potato(cfg.potato)
do
    local on, metric, stay = vise.storage.get("enabled"), vise.storage.get("metric"), vise.storage.get("stay")
    if type(metric) == "boolean" then
        cfg.metric = metric
    end
    if type(on) == "boolean" then
        cfg.enabled = on
    end
    if type(stay) == "number" and table.find(STAY, stay) then
        cfg.stay = stay
    end
end

local function ask(name: string, sig: string, ...: any): any
    local ok, v = pcall(vise.native.call, name, sig, ...)
    return if ok then v else nil
end

-- ---- the game's own statistics -------------------------------------------------------------------
-- A statistic's id is three hashes: what, of what, whose. Whose is Jason and Lucia together here. Found by their values.
local BOTH = 0x5B5EEFFE
local LAW, EVADED, EVADED_BY = 0x11CA4541, 0x60D17E5D, 0xCC1794F6
local STATS: { [string]: { number } } = {
    played = { 0xFCF37417, 0 }, -- ms; tells another save
    shots = { 0x0213173C, 0x125B4637 },
    killed = { 0x9752184E, LAW },
    down = { 0x993C7B64, LAW }, -- incapacitated; for the log
    lost = { 0x1AC5ED92, 0x37A41BB6 }, -- dollars, on death
    foot = { EVADED_BY, 0xF5A638B9 },
    land = { EVADED_BY, 0x8B00064C },
    evaded1 = { EVADED, 0xD52465D7 },
    evaded2 = { EVADED, 0x0655C839 },
    evaded3 = { EVADED, 0xB87EAC8C },
    evaded4 = { EVADED, 0x7E12B7B1 },
    evaded5 = { EVADED, 0x66A188CF },
}
type Numbers = { [string]: number }

local function read_stats(): Numbers
    local out: Numbers = {}
    for key, s in STATS do
        local id, value = buffer.create(12), buffer.create(8)
        buffer.writeu32(id, 0, s[1])
        buffer.writeu32(id, 4, s[2])
        buffer.writeu32(id, 8, BOTH)
        if ask("STATS::STAT_ID_GET_INT", "buf,buf->b", id, value) == true then
            out[key] = buffer.readu32(value, 0)
        end
    end
    return out
end

-- ---- the chase -----------------------------------------------------------------------------------
type Chase = {
    time: number, -- seconds with stars; pauses and cutscenes do not count
    stars: number, -- the most there were
    base: Numbers,
    who: any,
    distance: number, -- metres
    top_speed: number, -- m/s
    pos: { number }?, -- where it was last measured
    vehicle: boolean, -- in one when the stars were last there
    fate: string?, -- "wasted" or "busted"
    quiet: number?, -- since when there are no stars
    ended: number?, -- when it was clear how it ends
}
local time = 0.0
local last_sample, next_sample = 0.0, 0.0
local chase: Chase? = nil

local card: Look.Card? = nil -- the last one
local shown_at: number? = nil
local show_next: number? = nil -- "Show Last Report" waits for the menu to be closed

local function show(now: number)
    shown_at, show_next = now, nil
    vise.events.emit("getaway_report:up", { up = 1 })
end
local function hide()
    if shown_at ~= nil then
        shown_at = nil
        vise.events.emit("getaway_report:up", { up = 0 })
    end
end

local function clock_text(s: number): string
    local t = math.floor(s)
    return if t >= 3600 then string.format("%d:%02d:%02d", t // 3600, t // 60 % 60, t % 60) else string.format("%d:%02d", t // 60, t % 60)
end

local function grouped(n: number): string
    local s = string.reverse(string.format("%d", n))
    return (string.gsub(string.reverse((string.gsub(s, "(%d%d%d)", "%1,"))), "^,", ""))
end

local function drop(why: string)
    if chase ~= nil then
        chase = nil
        vise.log("getaway_report: chase forgotten: " .. why)
    end
end

local function finish(c: Chase, now: number)
    chase = nil
    local new = read_stats()
    local function more(key: string): number?
        local a, b = c.base[key], new[key]
        return if a ~= nil and b ~= nil and b >= a then b - a else nil
    end
    local evaded = 0
    for i = 1, 5 do
        evaded += more("evaded" .. i) or 0
    end
    local foot, land = more("foot") or 0, more("land") or 0
    local kind = c.fate or (if evaded + foot + land > 0 then "escaped" else "off")
    vise.log(string.format("getaway_report: %s after %.0f s, %d stars, %.0f m, top %.0f km/h, shots %s, cops killed %s, down %s, lost %s, evaded %d, on foot %d, by land %d, in a vehicle %s",
        kind, c.time, c.stars, c.distance, c.top_speed * 3.6, tostring(more("shots")), tostring(more("killed")), tostring(more("down")), tostring(more("lost")), evaded, foot, land, tostring(c.vehicle)))
    if c.base.played ~= nil and new.played ~= nil and new.played < c.base.played then
        vise.log("getaway_report: another save, no card")
        return
    end
    if c.time < SHORTEST then
        return
    end
    local rows: { Look.Row } = { { label = "Chase", value = clock_text(c.time) } }
    local shots, killed, lost = more("shots"), more("killed"), more("lost")
    local last: Look.Row? = nil
    if c.fate == nil then
        -- the game's own word first; when it says both or nothing, what was seen
        local wheels = if (foot > 0) ~= (land > 0) then land > 0 else c.vehicle
        last = { label = "Got away", value = if not wheels then "On foot" elseif land > 0 then "On wheels" else "In a vehicle", small = true }
    elseif lost ~= nil and lost > 0 then
        last = { label = "Money lost", value = "$" .. grouped(lost) }
    end
    -- the most telling first, as many as there is room for; what did not happen is left out
    local function add(there: boolean, label: string, value: string, unit: string?)
        if there and #rows < (if last ~= nil then 3 else 4) then
            table.insert(rows, { label = label, value = value, unit = unit })
        end
    end
    add((shots or 0) > 0, "Shots fired", grouped(shots or 0))
    add((killed or 0) > 0, "Cops killed", grouped(killed or 0))
    -- a short way in metres or feet: 0.1 km says nothing
    local far = c.distance / (if cfg.metric then 1000 else 1609.344)
    local short = far < (if cfg.metric then 1 else 0.2)
    add(c.distance >= 50, "Distance", if short then grouped(math.floor(c.distance * (if cfg.metric then 1 else 3.28084))) else string.format("%.1f", far),
        if cfg.metric then (if short then "m" else "km") else (if short then "ft" else "mi"))
    local fast = math.round(c.top_speed * (if cfg.metric then 3.6 else 2.236936))
    add(fast > 0, "Top speed", grouped(fast), if cfg.metric then "km/h" else "mph")
    if last ~= nil then
        table.insert(rows, last)
    end
    card = { kind = kind, stars = c.stars, rows = rows }
    if cfg.enabled then
        show(now)
    end
end

local function sample(now: number)
    local dt = now - last_sample
    last_sample = now
    local c = chase
    if c ~= nil and c.ended ~= nil and now - c.ended > LONGEST_WAIT then
        return drop("it took too long to show")
    end
    if ask("DLC::GET_IS_INITIAL_LOADING_SCREEN_ACTIVE", "->b") == true or ask("DLC::GET_IS_LOADING_SCREEN_ACTIVE", "->b") == true then
        if c ~= nil and c.fate == nil then
            drop("loading")
        end
        return hide()
    end
    if ask("MISC::_GET_PAUSE_STATE_FLAGS", "->b") == true or ask("ANIMSCENE::_IS_CUTSCENE_PLAYING", "->b") == true then
        return hide()
    end
    local ped = ask("PLAYER::PLAYER_PED_ID", "->h")
    if ped == nil or not vise.native.handle_valid(ped) then
        return hide()
    end
    if ask("ENTITY::IS_ENTITY_DEAD", "h->b", ped) == true or ask("PLAYER::IS_PLAYER_DEAD", "i32->b", 0) == true then
        if c ~= nil and c.fate == nil then
            c.fate, c.ended, c.quiet = "wasted", now, nil
        end
        return hide()
    end
    -- PLAYER's is the real one and takes the ped. TASK::IS_PED_BEING_ARRESTED always says no in this build.
    if c ~= nil and ask("PLAYER::IS_PLAYER_BEING_ARRESTED", "h,b->b", ped, false) == true then
        if c.fate == nil then
            c.fate, c.ended = "busted", now
        end
        c.quiet = nil
        return hide()
    end
    local who = ask("PLAYER::_GET_PLAYER_CHARACTER_HASH", "i32->u32", 0)
    if c ~= nil and c.who ~= who then
        return drop("somebody else is played now")
    end
    local stars = ask("PLAYER::GET_PLAYER_WANTED_LEVEL", "h->i32", ped)
    if type(stars) ~= "number" then
        return
    end

    if stars > 0 and (c == nil or c.fate == nil) then
        if c == nil then
            c = { time = 0, stars = 0, base = read_stats(), who = who, vehicle = false, distance = 0, top_speed = 0, pos = nil }
            chase = c
            vise.log("getaway_report: chase, " .. stars .. " stars")
        end
        local running = c :: Chase
        local steady = dt > 0 and dt < 2
        if steady then
            running.time += dt
        end
        running.stars = math.max(running.stars, stars)
        running.quiet, running.ended = nil, nil
        local veh = ask("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", ped, false)
        running.vehicle = veh ~= nil and vise.native.handle_valid(veh)
        local speed = ask("ENTITY::GET_ENTITY_SPEED", "h->f32", if running.vehicle then veh else ped)
        if type(speed) == "number" and speed == speed and speed < MAX_SPEED then
            running.top_speed = math.max(running.top_speed, speed)
        end
        local ok, x, y, z = pcall(vise.native.call, "ENTITY::GET_ENTITY_COORDS", "h,b->v3", ped, true)
        if ok and type(x) == "number" and type(y) == "number" and type(z) == "number" then
            local p = running.pos
            if p ~= nil and steady then
                local d = math.sqrt((x - p[1]) ^ 2 + (y - p[2]) ^ 2 + (z - p[3]) ^ 2)
                if d > 0.05 and d / dt < MAX_SPEED then -- NaN fails both
                    running.distance += d
                end
            end
            running.pos = { x, y, z }
        end
        return hide()
    end
    if c ~= nil then
        c.quiet = c.quiet or now
        c.ended = c.ended or now
        if now - c.quiet :: number >= SETTLE then
            finish(c, now)
        end
    end
end

-- ---- menu ----------------------------------------------------------------------------------------
local bridge = MenuBridge.new()
local page = bridge:add_menu("getaway_report", "Getaway Report", "How it went, after the police lose you or get you.")
local function stay_text(): string
    return "Stays For: " .. cfg.stay .. " s"
end
page:add_toggle("enabled", "Getaway Report", "Show a card when a chase is over.", cfg.enabled, function(on: boolean)
    cfg.enabled = on
    vise.storage.set("enabled", on)
    if not on then
        hide()
    end
end)
page:add_toggle("metric", "Kilometres", "Off: miles. From the next chase on.", cfg.metric, function(on: boolean)
    cfg.metric = on
    vise.storage.set("metric", on)
end)
page:add_action("stay", stay_text(), "How long the card stays. Select: the next choice.", function()
    cfg.stay = STAY[(table.find(STAY, cfg.stay) or 1) % #STAY + 1]
    vise.storage.set("stay", cfg.stay)
    page:set_label("stay", stay_text())
end)
page:add_toggle("potato", "Potato Mode", "No neon glow: less to draw, for slow computers.", cfg.potato, function(on: boolean)
    cfg.potato = on
    vise.storage.set("potato", on)
    Look.set_potato(on)
end)
local function show_last()
    show_next = time + 2
end
page:add_action("last", "Show Last Report", "Close the menu: it comes up in 2 seconds. Before the first chase there is an example.", show_last)
vise.events.on("getaway_report:last", show_last)

local EXAMPLE: Look.Card = { kind = "escaped", stars = 3, rows = {
    { label = "Chase", value = "4:12" }, { label = "Shots fired", value = "86" },
    { label = "Cops killed", value = "3" }, { label = "Got away", value = "On wheels", small = true },
} }

-- ---- drawing (render thread: no natives here) -------------------------------------------------------
local alpha, up = 0.0, 0.0
local clock = vise.time.clock
local last_frame = clock()
local told_look = false
vise.ui.on_hud(function()
    local now = clock()
    local dt = math.clamp(now - last_frame, 0, 0.1)
    last_frame = now
    local on = shown_at ~= nil
    up = if on then up + dt elseif alpha <= 0 then 0 else up
    alpha = math.clamp(alpha + (if on then dt / 0.35 else -dt / 0.4), 0, 1)
    local w, h = Look.prepare(vise.ui)
    if alpha <= 0 or w <= 0 then
        return
    end
    if not told_look then
        told_look = true
        vise.log("getaway_report: " .. Look.sources())
    end
    Look.draw(vise.ui, h, card or EXAMPLE, alpha, up)
end)

-- ---- run -----------------------------------------------------------------------------------------
vise.events.on("getaway_report:ask", function() -- for the tests
    vise.events.emit("getaway_report:card", { card = card, running = chase ~= nil })
end)
local told_error, synced = false, false
vise.on_tick(function(dt: number)
    time += math.clamp(dt, 0, 0.5)
    if vise.native.available() then
        if time >= next_sample then
            next_sample = time + 0.25
            local ok, err = pcall(sample, time)
            if not ok and not told_error then
                told_error = true
                vise.log("getaway_report: error: " .. tostring(err))
            end
        end
        if show_next ~= nil and time >= show_next then
            show(time)
        end
        if shown_at ~= nil and time - shown_at >= cfg.stay then
            hide()
        end
    end
    if not synced then
        synced = bridge:sync(true)
    else
        bridge:poll()
        bridge:sync()
    end
end)
vise.log("getaway_report: " .. VERSION .. " ready")
