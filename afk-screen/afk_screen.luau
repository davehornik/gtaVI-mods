--!strict
-- AFK Screen 1.0.3 for VISE (GTA VI 1.0.2.1)
--
-- Leave the controller, keyboard and mouse buttons alone for a while: what you did this session, and in
-- the whole story, slides in. Any input takes it away. The game is NOT paused, and its own HUD stays: no command that hides it
-- is known. HUD::_SET_HUD_ENABLED (0xE51744387071BD00) is misnamed in VISE's docs, it switches something
-- else off when TRUE, and MAP::_SET_SHOW_MINIMAP_OVERRIDE can only force the minimap on. Do not use them.
-- Settings: VISE menu -> Extensions & Custom Menus -> AFK Screen.

local MenuBridge = require("menu_bridge")
local Look = require("afk_screen_look")
local VERSION = "1.0.3"

local STEP, LONGEST = 15, 900 -- the wait, in seconds
local STICK = 0.15 -- a worn stick that rests a little off its middle is not input
local MAX_SPEED = 250.0 -- m/s; a jump faster than this is a teleport, not travel
-- "Show Now" is chosen in a menu that has to be closed first: it waits for one more press and this long
-- after it, or for PREVIEW_ALONE seconds when nothing more is pressed.
local PREVIEW_QUIET = 1.5
local PREVIEW_ALONE = 8.0

local PAD_BUTTONS = {
    "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "LS", "RS", "START", "BACK", "GUIDE", "TOUCHPAD",
    "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT",
}
local PAD_AXES = { "LX", "LY", "RX", "RY", "LT", "RT" }

-- Mouse buttons and ordinary keys only. NEVER ask for other key codes: mods talk to each other through
-- the unused ones. The Contractor's plugins answer them as if held (0x0A, 0x86), and take the very
-- question as a request (0x9E, 0x9F: weapon patches; 0xBA, 0xDA, 0xDB: hold the game's controls; 0xE8).
-- These are the codes its own contractor_keys.luau calls safe, plus left mouse, Backspace and Escape.
local KEYS: { number } = {
    0x01, 0x02, 0x04, 0x05, 0x06, 0x08, 0x09, 0x0D, 0x10, 0x11, 0x12, 0x14, 0x1B, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25,
    0x26, 0x27, 0x28, 0x2D, 0x2E, 0x6A, 0x6B, 0x6D, 0x6E, 0x6F, 0xBB, 0xBC, 0xBD, 0xBE, 0xBF, 0xC0, 0xDD, 0xDE,
}
for _, span in { { 0x30, 0x39 }, { 0x41, 0x5A }, { 0x60, 0x69 }, { 0x70, 0x7B } } do
    for vk = span[1], span[2] do
        table.insert(KEYS, vk)
    end
end

-- ---- settings ----------------------------------------------------------------------------------
local function stored_bool(key: string, default: boolean): boolean
    local v = vise.storage.get(key)
    return if type(v) == "boolean" then v else default
end

local cfg = {
    enabled = stored_bool("enabled", true),
    metric = stored_bool("metric", true),
    show_time = stored_bool("show_time", true),
    show_distance = stored_bool("show_distance", true),
    show_speed = stored_bool("show_speed", true),
    show_money = stored_bool("show_money", true),
    show_chase = stored_bool("show_chase", true),
    show_wasted = stored_bool("show_wasted", true),
    show_total = stored_bool("show_total", true),
    cinematic = stored_bool("cinematic", true), -- come up with the game's idle camera
    potato = stored_bool("potato", false), -- no glow
    delay = 45, -- seconds; the game's idle camera takes as long
}
Look.set_potato(cfg.potato)
do
    local v = vise.storage.get("wait") -- "delay" and "delay_s" are from older versions
    if type(v) == "number" and v >= STEP and v <= LONGEST then
        cfg.delay = v
    end
end

-- ---- this session (kept when the script is reloaded, new with every start of the game) -----------
type Session = { played: number, distance: number, top_speed: number, money: number, chase: number, wasted: number }
local kept: any = vise.hot.take()

-- Takes over what is there and makes sense: an older version kept fewer, and a file can be edited.
local function numbers_from(t: any): Session
    local out: Session = { played = 0, distance = 0, top_speed = 0, money = 0, chase = 0, wasted = 0 }
    if type(t) == "table" then
        for key in table.clone(out) :: any do
            local v = t[key]
            if type(v) == "number" and v >= 0 and v < 1e15 then -- NaN fails both
                (out :: any)[key] = v
            end
        end
    end
    return out
end
local session = numbers_from(kept)
-- What went up this session in the game's own statistics (see count_session).
type Counted = { stolen: number, kills: number, take: number, stealth: number }
local counted: Counted = { stolen = 0, kills = 0, take = 0, stealth = 0 }
if type(kept) == "table" and type(kept.counted) == "table" then
    for key in table.clone(counted) :: any do
        local v = kept.counted[key]
        if type(v) == "number" and v >= 0 and v < 1e15 then
            (counted :: any)[key] = v
        end
    end
end

-- ---- all sessions (in this script's file, whatever story save is played) -----------------------------
-- before: all the sessions but this one. It goes along on a reload, because by then the file has part of
-- this session in it, and that part must not count twice.
local before_this: Session = numbers_from(
    if type(kept) == "table" and type(kept.before) == "table" then kept.before else vise.storage.get("totals"))
vise.hot.keep(function()
    local t: any = table.clone(session)
    t.before = before_this
    t.counted = counted
    return t
end)

local function totals(): Session
    local a, b = before_this, session
    return {
        played = a.played + b.played,
        distance = a.distance + b.distance,
        top_speed = math.max(a.top_speed, b.top_speed),
        money = a.money + b.money,
        chase = math.max(a.chase, b.chase),
        wasted = a.wasted + b.wasted,
    }
end

local SAVE_EVERY = 60 -- seconds; a crash costs this much at most
local save_next = SAVE_EVERY
local saved_played, saved_wasted = 0, 0
local save_failed = false

local function save_totals(now: number)
    save_next = now + SAVE_EVERY
    if session.played == saved_played and session.wasted == saved_wasted then
        return -- nobody played since
    end
    if vise.storage.set("totals", totals() :: any) then
        saved_played, saved_wasted = session.played, session.wasted
        save_failed = false
    elseif not save_failed then
        save_failed = true
        vise.log("afk_screen: the totals could not be saved, trying again every minute")
    end
end

-- ---- state ---------------------------------------------------------------------------------------
local time = 0.0 -- seconds of ticks since the script started
local last_input = 0.0
local shown = false
local shown_at = 0.0
local last_pressed = "none"
local preview_told = false
local preview_let_go = false
local preview_pressed = false
local preview: number? = nil -- when "Show Now" was chosen
local blocked: string? = "starting"
local last_health: number? = nil
local last_pos: { number }? = nil
local last_sample = 0.0
local next_sample = 0.0
local idle_cam = false -- the game's own camera for an idle player
local cam_started = false -- it came on and nothing was pressed since

local function ask(name: string, sig: string, ...: any): any
    local ok, v = pcall(vise.native.call, name, sig, ...)
    return if ok then v else nil
end

-- ---- input -----------------------------------------------------------------------------------------
-- What is pressed, or nil.
local function any_input(): string?
    local input = vise.input
    if input.pad_connected() then
        for _, b in PAD_BUTTONS do
            if input.pad_is_down(b) then
                return "pad " .. b
            end
        end
        for _, a in PAD_AXES do
            local v = input.pad_axis(a)
            if math.abs(v) > STICK then
                return string.format("pad %s %.2f", a, v)
            end
        end
    end
    for _, vk in KEYS do
        if input.is_down(vk) then
            return string.format("key 0x%02X", vk)
        end
    end
    return nil
end

-- ---- the cinematic camera for "Show Now" ----------------------------------------------------------------
-- The game hides its HUD by itself while its idle camera runs. "Show Now" does not wait for that camera,
-- so the cinematic one is asked for. The native only sets flags of the camera director (looked up in the
-- game's code); it has to be asked again every tick and is let go in every way out.
local FORCE_CAM = "CAMERA::_FORCE_CINEMATIC_CAM_RENDERING"
local forced_cam = false
local cam_told = false

local function force_cam(on: boolean)
    if on or forced_cam then
        ask(FORCE_CAM, "b,b->", on, false) -- what the second one does is not known
    end
    forced_cam = on
end

-- ---- up and down --------------------------------------------------------------------------------------
local function leave(why: string)
    force_cam(false)
    if shown then
        shown = false
        vise.events.emit("afk_screen:up", { up = 0 })
        vise.log("afk_screen: back after " .. math.floor(time - shown_at) .. " s on the screen (" .. why .. ")")
    end
end

-- Counted from the last input, not from when the screen came up.
local function away_now(): number
    return time - last_input
end

-- ---- the whole story, from the game's own statistics (the pause menu's Progress / Stats) ----------------
-- A statistic's id is three hashes: what, of what (0: all of it), whose. Read only. The entries were found by
-- their values: they are the numbers the pause menu shows.
local STORY_EVERY = 30 -- seconds
local BOTH, JASON, LUCIA = 0x5B5EEFFE, 0x25350E5C, 0xB3634B85 -- whose: BOTH is joaat("story000")
local PLAYED_AS: { [number]: { name: string, whose: number, key: number } } = { -- PLAYER::_GET_PLAYER_CHARACTER_HASH
    [0x072B3FF4] = { name = "Jason", whose = JASON, key = 0x257E5BAC },
    [0xD058819F] = { name = "Lucia", whose = LUCIA, key = 0x2FE5AF54 },
}
type Stat = { what: number, of: number, scale: number }
local STATS: { [string]: Stat } = {
    played = { what = 0xFCF37417, of = 0, scale = 0.001 }, -- Time Played, ms
    money = { what = 0xD5188146, of = 0, scale = 1 }, -- Money Earned
    chase = { what = 0xA34C03A5, of = 0xDF3407B5, scale = 0.001 }, -- Longest Wanted Duration, ms
    wasted = { what = 0xC17AF4B3, of = 0, scale = 1 }, -- Total Deaths
}
local VEHICLE = 0xDD245B9C -- joaat("vehicle")
local STATS_BOTH: { [string]: Stat } = {
    stolen = { what = 0x18A68431, of = VEHICLE, scale = 1 }, -- Vehicles Stolen
    take = { what = 0xD5188146, of = 0xC347B104, scale = 1 }, -- Total Robbery Take
}
local STATS_ONE: { [string]: Stat } = {
    stolen = STATS_BOTH.stolen,
    kills = { what = 0x9752184E, of = 0, scale = 1 }, -- all of them, animals too
    animals = { what = 0x9752184E, of = 0x3A0EB4FD, scale = 1 }, -- Animals Killed
    stealth = { what = 0xC6F6A787, of = 0xE13E7922, scale = 1 }, -- Stealth Takedowns
}
local FAVOURITE_NAME = 0x70E5CD16 -- its value is the label of the name; 0x875B5E28 has the model
-- Criminal Profile, by the level the game gives. Seen in the game: 7. The others are in the order VISE's menu has them.
local PROFILES: { [number]: string } = { [7] = "Professional", [5] = "Hardened", [4] = "Violent", [2] = "Psycho" }
type Story = { title: string, numbers: Session, stolen: number, take: number?, kills: number?, stealth: number?, car: string?, bond: number? }
local story: Story? = nil -- both of them
local own: Story? = nil -- the one being played
local story_next = 0.0
local story_told = ""

local function read_stat(what: number, of: number, whose: number): number?
    local id, out = buffer.create(12), buffer.create(8)
    buffer.writeu32(id, 0, what)
    buffer.writeu32(id, 4, of)
    buffer.writeu32(id, 8, whose)
    if ask("STATS::STAT_ID_GET_INT", "buf,buf->b", id, out) ~= true then
        return nil
    end
    return buffer.readu32(out, 0)
end

-- The game's own words for a label, or nil. Also when the bundled fonts do not have the letters (a game in Russian, say).
local function words(label: any): string?
    if type(label) ~= "number" or label == 0 then
        return nil
    end
    local out = buffer.create(128)
    local n = ask("VISE::_GET_TEXT_LABEL", "u32,buf,i32->i32", label, out, 128)
    if type(n) ~= "number" or n <= 0 or n >= 128 then
        return nil
    end
    local s = buffer.readstring(out, 0, n)
    return if string.find(s, "[\198-\255]") then nil else s
end

local function profile(key: number): string?
    if ask("PLAYER::_GET_STORY_CHARACTER_TEMPERAMENT_CONDITION", "u32->i32", key) == 3 then
        return "Irredeemable"
    end
    local level = ask("PLAYER::_GET_STORY_CHARACTER_TEMPERAMENT_LEVEL", "u32->i32", key)
    return if type(level) == "number" then PROFILES[level] else nil
end

-- How Jason and Lucia get on, 0 to 100.
local function relationship(): number?
    local v = ask("PLAYER::_GET_RELATIONSHIP_VALUE", "->f32")
    return if type(v) == "number" and v >= 0 and v <= 100 then v else nil
end

local function read_stats(title: string, whose: number, more: { [string]: Stat }): (Story?, string)
    local t: any = {}
    for _, list in { STATS, more } do
        for key, s in list do
            local v = read_stat(s.what, s.of, whose)
            if v == nil then
                return nil, key -- no page rather than half of one
            end
            t[key] = v * s.scale
        end
    end
    local n = numbers_from(t)
    if n.played <= 0 then
        return nil, "no time played"
    end
    local out: Story = { title = title, numbers = n, stolen = t.stolen, take = t.take, stealth = t.stealth }
    if t.take ~= nil then
        out.bond = relationship()
    end
    if t.kills ~= nil then
        out.kills = math.max(0, t.kills - t.animals)
        out.car = words(read_stat(FAVOURITE_NAME, VEHICLE, whose)) -- "Invetero Coquette"
    end
    return out, string.format("%.0f s, $%d made, chase %.0f s, wasted %d, stolen %d, take %s, kills %s, stealth %s, car %s, relationship %s", n.played, n.money,
        n.chase, n.wasted, out.stolen, tostring(out.take), tostring(out.kills), tostring(out.stealth), tostring(out.car), tostring(out.bond))
end

-- Adds what went up since the last look. Another save has other numbers, and that is not something done now: its time
-- played is lower, or higher than can have been played in the meantime. Then the count goes on from there.
local COUNTED: { [string]: Stat } = {
    played = STATS.played,
    stolen = STATS_BOTH.stolen,
    take = STATS_BOTH.take,
    kills = STATS_ONE.kills,
    animals = STATS_ONE.animals,
    stealth = STATS_ONE.stealth,
    money = STATS.money,
}

-- Round numbers of the whole story, reached while playing. One waits, also for the next start of the game, until it was on the
-- screen for a while. Every so many:
local ROUND: { { key: string, every: number, label: string } } = {
    { key = "played", every = 25 * 3600, label = "Time played" },
    { key = "stolen", every = 50, label = "Vehicles stolen" },
    { key = "kills", every = 100, label = "Kills" },
    { key = "money", every = 250000, label = "Money made" },
    { key = "take", every = 50000, label = "Robbery take" },
    { key = "stealth", every = 50, label = "Stealth takedowns" },
}
local MILESTONE_SEEN = 5 -- seconds on the screen
local reached: { [string]: number } = {} -- the ones that wait
local on_show: { [string]: number } = {} -- the ones on the screen
do
    local v = vise.storage.get("milestones")
    if type(v) == "table" then
        for _, r in ROUND do
            local n = (v :: any)[r.key]
            if type(n) == "number" and n >= r.every and n < 1e15 then
                reached[r.key] = n
            end
        end
    end
end

local function find_milestones(old: { [string]: number }, new: { [string]: number })
    local some = false
    for _, r in ROUND do
        local mark = new[r.key] // r.every * r.every
        if mark > old[r.key] then
            reached[r.key] = mark
            some = true
            vise.log(string.format("afk_screen: milestone: %s %d", r.key, mark))
        end
    end
    if some then
        vise.storage.set("milestones", table.clone(reached) :: any)
    end
end

local function milestones_seen()
    local some = false
    for key, mark in on_show do
        if reached[key] == mark then
            reached[key] = nil
            some = true
        end
    end
    if some then
        vise.storage.set("milestones", table.clone(reached) :: any)
    end
end

local seen: { [string]: number }? = nil
local seen_at = 0.0

local function count_session(now: number)
    local new: { [string]: number } = {}
    for key, s in COUNTED do
        local v = read_stat(s.what, s.of, BOTH)
        if v == nil then
            seen = nil
            return
        end
        new[key] = v * s.scale
    end
    new.kills = math.max(0, new.kills - new.animals)
    local old, waited = seen, now - seen_at
    seen, seen_at = new, now
    if old == nil or new.played < old.played or new.played - old.played > waited + 60 then
        return
    end
    for key in table.clone(counted) :: any do
        (counted :: any)[key] += math.max(0, new[key] - old[key])
    end
    find_milestones(old, new)
end

local function read_story(now: number)
    story_next = now + STORY_EVERY
    count_session(now)
    local who = ask("PLAYER::_GET_PLAYER_CHARACTER_HASH", "i32->u32", 0)
    local as = if type(who) == "number" then PLAYED_AS[who] else nil
    local both, one = "", ""
    story, both = read_stats("Jason & Lucia", BOTH, STATS_BOTH)
    own = nil
    if as ~= nil then
        local kind = profile(as.key)
        own, one = read_stats("As " .. as.name .. (if kind then " · " .. kind else ""), as.whose, STATS_ONE)
        one ..= ", profile " .. tostring(kind)
    end
    local sum = (if as then as.name else "nobody") .. tostring(story ~= nil) .. tostring(own ~= nil)
    if story_told ~= sum then -- after a load, a change of character or of luck
        story_told = sum
        vise.log("afk_screen: whole story: " .. (if story then both else "cannot be read (" .. both .. "), the mod's own numbers are used"))
        vise.log("afk_screen: as " .. (if as then as.name .. ": " .. one else "neither Jason nor Lucia: " .. tostring(who)))
    end
end

local sign = 0 -- which one is up; never the same twice in a row

local function enter(now: number)
    read_story(now)
    on_show = if cfg.show_total then table.clone(reached) else {}
    sign = if sign == 0 then math.random(#Look.SIGNS) else (sign + math.random(#Look.SIGNS - 1) - 1) % #Look.SIGNS + 1
    force_cam(preview ~= nil and not idle_cam)
    cam_told = false
    shown = true
    shown_at = now
    preview = nil
    vise.events.emit("afk_screen:up", { up = 1, away = away_now() })
    vise.log("afk_screen: on, " .. Look.SIGNS[sign])
    vise.log(string.format("afk_screen: session: %.0f min, %.1f km, top %.0f km/h, $%d made, chase %.0f s, wasted %d, stolen %d, kills %d, take %d, stealth %d", session.played / 60,
        session.distance / 1000, session.top_speed * 3.6, session.money, session.chase, session.wasted, counted.stolen, counted.kills, counted.take, counted.stealth))
end

-- ---- money made ----------------------------------------------------------------------------------------
-- Wallet, bank and stash together, so moving money between them is not income; what is spent does not
-- count against it. Adding 0 only reads (VISE's cash.hpp). A total counts once it was read twice, and it is
-- only compared with one of the same character, a while after loading: until then parts of it are missing.
local WALLET, STASH = 0x96F2DE61, 0xA1768710
local MONEY_EVERY, MONEY_SETTLE = 2, 10 -- seconds
type Purse = { total: number, who: string }
local purse: Purse? = nil -- the last total that counted
local purse_seen: Purse? = nil -- the last one read
local purse_next = 0.0

local function forget_money(now: number)
    purse, purse_seen = nil, nil
    purse_next = now + MONEY_SETTLE
end

local function count_money(now: number, ped: any)
    if now < purse_next then
        return
    end
    purse_next = now + MONEY_EVERY
    local wallet = ask("VISE::_ADD_CASH", "u32,i64->i64", WALLET, 0)
    local bank = ask("VISE::_GET_BANK_BALANCE", "u32->i64", 0)
    local stash = ask("VISE::_ADD_CASH", "u32,i64->i64", STASH, 0)
    if type(wallet) ~= "number" or type(bank) ~= "number" or wallet < 0 or bank < 0 then
        purse_seen = nil
        return
    end
    local hidden = type(stash) == "number" and stash >= 0
    local read: Purse = {
        total = wallet + bank + (if hidden then stash else 0),
        who = tostring(ask("ENTITY::GET_ENTITY_MODEL", "h->u64", ped)) .. tostring(hidden),
    }
    local before = purse_seen
    purse_seen = read
    if read.total <= 0 or before == nil or before.total ~= read.total or before.who ~= read.who then
        return
    end
    if purse ~= nil and purse.who == read.who and read.total > purse.total then
        session.money += read.total - purse.total
    end
    if purse == nil then
        vise.log("afk_screen: counting money from here on")
    end
    purse = read
end

-- ---- what goes on in the game, four times a second -----------------------------------------------------
-- Returns why the screen must not be up now, or nil.
local chase = 0.0 -- seconds wanted, so far
local lying = false -- dead, and counted

local function sample(now: number): string?
    local dt = now - last_sample
    last_sample = now
    local function stop(why: string): string
        last_pos = nil
        last_health = nil
        return why
    end

    if ask("DLC::GET_IS_INITIAL_LOADING_SCREEN_ACTIVE", "->b") == true
        or ask("DLC::GET_IS_LOADING_SCREEN_ACTIVE", "->b") == true
    then
        chase = 0
        forget_money(now)
        story, own, story_told = nil, nil, "" -- another save may come
        seen = nil
        story_next = now + 5
        return stop("loading")
    end
    if now >= story_next then
        read_story(now)
    end
    if ask("MISC::_GET_PAUSE_STATE_FLAGS", "->b") == true then
        return stop("paused")
    end
    local ped = ask("PLAYER::PLAYER_PED_ID", "->h")
    if ped == nil or not vise.native.handle_valid(ped) then
        return stop("no player")
    end
    if dt > 0 and dt < 2 and not shown then
        session.played += dt
    end
    if ask("ANIMSCENE::_IS_CUTSCENE_PLAYING", "->b") == true then
        return stop("cutscene")
    end
    if ask("ENTITY::IS_ENTITY_DEAD", "h->b", ped) == true or ask("PLAYER::IS_PLAYER_DEAD", "i32->b", 0) == true then
        if not lying then
            lying = true
            session.wasted += 1
        end
        chase = 0
        return stop("dead")
    end

    lying = false
    count_money(now, ped)
    local stars = ask("PLAYER::GET_PLAYER_WANTED_LEVEL", "h->i32", ped)
    local wanted = type(stars) == "number" and stars > 0
    if not wanted then
        chase = 0
    elseif dt > 0 and dt < 2 then
        chase += dt
        session.chase = math.max(session.chase, chase)
    end

    local speed = ask("ENTITY::GET_ENTITY_SPEED", "h->f32", ped)
    local veh = ask("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", ped, false)
    if veh ~= nil and vise.native.handle_valid(veh) then
        speed = ask("ENTITY::GET_ENTITY_SPEED", "h->f32", veh)
    end
    if type(speed) == "number" and speed == speed and speed < MAX_SPEED then
        session.top_speed = math.max(session.top_speed, speed)
    end

    local ok, x, y, z = pcall(vise.native.call, "ENTITY::GET_ENTITY_COORDS", "h,b->v3", ped, true)
    if ok and type(x) == "number" and type(y) == "number" and type(z) == "number" then
        local p = last_pos
        if p ~= nil and dt > 0 then
            local dx, dy, dz = x - p[1], y - p[2], z - p[3]
            local d = math.sqrt(dx * dx + dy * dy + dz * dz)
            if d > 0.05 and d / dt < MAX_SPEED then -- NaN fails both
                session.distance += d
            end
        end
        last_pos = { x, y, z }
    end

    local health = ask("ENTITY::GET_ENTITY_HEALTH", "h->i32", ped)
    local before = last_health
    last_health = if type(health) == "number" then health else nil
    if before ~= nil and last_health ~= nil and last_health < before then
        return "hurt"
    end
    if wanted then
        return "wanted"
    end
    return nil
end

local function step()
    local now = time
    if now >= next_sample then
        next_sample = now + 0.25
        local was = blocked
        blocked = sample(now)
        -- also on the way into a pause, a loading screen or a death: the game is often left from there
        if now >= save_next or (blocked ~= was and (blocked == "paused" or blocked == "loading" or blocked == "dead")) then
            save_totals(now)
        end
    end
    local pressed = any_input()
    if pressed ~= nil then
        last_input = now
        last_pressed = pressed
        cam_started = false
        preview_pressed = preview_pressed or preview_let_go
    else
        preview_let_go = true
    end
    local cam = ask("CAMERA::IS_CINEMATIC_IDLE_CAM_RENDERING", "->b") == true
    if cam ~= idle_cam then
        idle_cam = cam
        cam_started = cam and pressed == nil
        if cam then
            vise.log(string.format("afk_screen: the game's idle camera came on %.1f s after the last input", now - last_input))
        end
    end
    if preview ~= nil and now - preview > 12 and not preview_told then
        preview_told = true
        vise.log(string.format("afk_screen: Show Now is waiting: %s, last input %s %.1f s ago", blocked or "nothing in the game's way",
            last_pressed, now - last_input))
    end
    if blocked ~= nil then
        last_input = now -- the wait starts again once it is over
        cam_started = false
        leave(blocked)
        return
    end
    if shown then
        if now - shown_at >= MILESTONE_SEEN then
            milestones_seen()
        end
        if last_input >= shown_at then
            leave("input: " .. last_pressed)
        elseif forced_cam then
            force_cam(true)
            if not cam_told and now - shown_at > 3 then
                cam_told = true
                vise.log("afk_screen: cinematic camera asked for, rendering: "
                    .. tostring(ask("CAMERA::IS_CINEMATIC_CAM_RENDERING", "->b")) .. ", idle: " .. tostring(idle_cam))
            end
        end
        return
    end
    if preview ~= nil and now - preview > 30 then
        preview = nil -- it could not be shown: do not surprise the player later
    end
    local quiet = now - last_input
    if (preview ~= nil and quiet >= (if preview_pressed then PREVIEW_QUIET else PREVIEW_ALONE)) or (cfg.enabled and (quiet >= cfg.delay or (cfg.cinematic and cam_started))) then
        enter(now)
    end
end

-- ---- menu ------------------------------------------------------------------------------------------------
local bridge = MenuBridge.new()
local page = bridge:add_menu("afk_screen", "AFK Screen", "Your session on the screen while you are away.")

local function show_now()
    preview = time
    preview_told, preview_let_go, preview_pressed = false, false, false
    vise.log("afk_screen: Show Now chosen")
end
vise.events.on("afk_screen:show", show_now)

-- The page has two makers. AFKScreenMenu.asi draws it when it is installed, because only a plugin can
-- have a value the arrows change; without it the script makes a plainer page of its own.
local SWITCHES = { "enabled", "cinematic", "metric", "potato", "show_time", "show_distance", "show_speed", "show_money", "show_chase", "show_wasted", "show_total" }
local menu_seen = -100.0 -- when the plugin last said its page is up
local own_page = false
local next_tell = 0.0

local function delay_text(): string
    local m, s = cfg.delay // 60, cfg.delay % 60
    return if m == 0 then s .. " s" elseif s == 0 then m .. " min" else m .. " min " .. s .. " s"
end

local function change(key: string, value: any)
    if key == "delay" and type(value) == "number" and value == value then
        cfg.delay = math.clamp(math.round(value / STEP) * STEP, STEP, LONGEST)
        vise.storage.set("wait", cfg.delay)
        page:set_label("delay", "Wait: " .. delay_text())
    elseif table.find(SWITCHES, key) ~= nil then
        local on = value == true or value == 1
        ;(cfg :: any)[key] = on
        vise.storage.set(key, on)
        page:set_toggle(key, on)
        if key == "potato" then
            Look.set_potato(on)
        end
    elseif key == "preview" then
        show_now()
    end
    next_tell = 0
end

local function toggle(key: string, label: string, help: string)
    page:add_toggle(key, label, help, (cfg :: any)[key], function(on: boolean)
        change(key, on)
    end)
end

toggle("enabled", "AFK Screen", "Show the screen when nothing was pressed for a while. The game is not paused.")
page:add_action("delay", "Wait: " .. delay_text(), "How long nothing must be pressed. Select: 15 seconds longer.", function()
    change("delay", cfg.delay + STEP)
end)
page:add_action("shorter", "Wait 15 Seconds Less", "Shortens the wait above.", function()
    change("delay", cfg.delay - STEP)
end)
toggle("cinematic", "Start With Cinematic Camera", "Also comes up when the game's own idle camera does, if that is sooner.")
page:add_action("preview", "Show Now", "Close the menu and let go of the controller.", function()
    change("preview", true)
end)
toggle("metric", "Kilometres", "Off: miles.")
toggle("potato", "Potato Mode", "No neon glow: less to draw, for slow computers.")
toggle("show_time", "Show Time Played", "This session, without pauses and time away.")
toggle("show_distance", "Show Distance", "On foot and in vehicles, this session.")
toggle("show_speed", "Show Top Speed", "The fastest you went this session.")
toggle("show_money", "Show Money Made", "What came in, cash and bank. Spending is not taken off.")
toggle("show_chase", "Show Longest Chase", "The longest you were wanted without a break.")
toggle("show_wasted", "Show Times Wasted", "How often you died.")
toggle("show_total", "Show Whole Story", "Two more pages: Jason & Lucia together, and the one you play. From the game's own statistics.")

vise.events.on("afk_screen:menu", function()
    menu_seen = time
end)
vise.events.on("afk_screen:set", function(p: any)
    if type(p) == "table" and type(p.key) == "string" then
        change(p.key, p.value)
    end
end)

local function run_menu()
    if time >= next_tell then
        next_tell = time + 2
        local t: { [string]: number } = { delay = cfg.delay }
        for _, key in SWITCHES do
            t[key] = if (cfg :: any)[key] then 1 else 0
        end
        vise.events.emit("afk_screen:settings", t)
    end
    local plugin = time - menu_seen < 7
    if plugin and own_page then
        own_page = false
        vise.menu.sync('{"menus":[]}') -- takes back this script's page only
    elseif not plugin and not own_page and time > 5 then
        own_page = bridge:sync(true)
    end
    if own_page then
        bridge:poll()
        bridge:sync()
    end
end

-- ---- drawing (render thread: no natives here) ----------------------------------------------------------------
local function time_text(s: number): (string, string)
    local m = math.floor(s / 60)
    if m >= 6000 then
        return tostring(m // 60), "h"
    end
    return if m >= 60 then string.format("%d h %02d", m // 60, m % 60) else tostring(m), "min"
end

local function away_text(s: number): string
    local t = math.floor(s)
    return if t >= 3600
        then string.format("%d:%02d:%02d", t // 3600, t // 60 % 60, t % 60)
        else string.format("%d:%02d", t // 60, t % 60)
end

local function dollars(n: number): string
    if n >= 1e7 then
        return string.format("$%.2fM", math.floor(n / 1e4) / 100)
    end
    local s = string.reverse(string.format("%d", n))
    return "$" .. string.gsub(string.reverse((string.gsub(s, "(%d%d%d)", "%1,"))), "^,", "")
end

local function count(n: number): string
    return string.format("%d", n)
end

local MOST = 6 -- rows on a page

-- What has not happened is left out. The most telling first: what comes after the sixth is left out too.
local function session_rows(of: Session, more: Counted?): { Look.Row }
    local out: { Look.Row } = {}
    local function add(on: boolean, label: string, value: string, unit: string?)
        if on and #out < MOST then
            table.insert(out, { label = label, value = value, unit = unit or "" })
        end
    end
    local time_value, time_unit = time_text(of.played)
    add(cfg.show_time, "Time played", time_value, time_unit)
    local d = of.distance / (if cfg.metric then 1000 else 1609.344)
    add(cfg.show_distance and d >= 0.05, "Distance", string.format(if d >= 1000 then "%.0f" else "%.1f", d), if cfg.metric then "km" else "mi")
    add(cfg.show_money and of.money > 0, "Money made", dollars(of.money))
    if more ~= nil then
        add(more.stolen > 0, "Vehicles stolen", count(more.stolen))
        add(more.kills > 0, "Kills", count(more.kills))
    end
    add(cfg.show_chase and of.chase >= 1, "Longest chase", away_text(of.chase))
    local v = math.round(of.top_speed * (if cfg.metric then 3.6 else 2.236936))
    add(cfg.show_speed and v > 0, "Top speed", count(v), if cfg.metric then "km/h" else "mph")
    add(cfg.show_wasted and of.wasted > 0, "Times wasted", count(of.wasted))
    if more ~= nil then
        add(more.take > 0, "Robbery take", dollars(more.take))
        add(more.stealth > 0, "Stealth takedowns", count(more.stealth))
    end
    return out
end

local function story_rows(tale: Story): { Look.Row }
    local out: { Look.Row } = {}
    local of = tale.numbers
    local function add(label: string, value: string, unit: string?, small: boolean?)
        table.insert(out, { label = label, value = value, unit = unit or "", small = small })
    end
    if cfg.show_time then
        add("Time played", time_text(of.played))
    end
    add("Vehicles stolen", count(tale.stolen))
    if tale.take ~= nil then
        add("Robbery take", dollars(tale.take))
    end
    if tale.kills ~= nil then
        add("Kills", count(tale.kills))
    end
    if cfg.show_money then
        add("Money made", dollars(of.money))
    end
    if tale.stealth ~= nil then
        add("Stealth takedowns", count(tale.stealth))
    elseif cfg.show_chase then
        add("Longest chase", away_text(of.chase))
    end
    if tale.car ~= nil then
        add("Favorite ride", tale.car, nil, true)
    elseif tale.bond ~= nil then
        add("Relationship", count(math.round(tale.bond)), "%")
    elseif cfg.show_wasted then
        add("Times wasted", count(of.wasted))
    end
    return out
end

-- Then the whole story: both of them, and the one being played. If the game's statistics cannot be read, there is what the mod counted
-- itself since it was installed, once that is more than this session.
local function pages(): { Look.Page }
    local out: { Look.Page } = {}
    local round: { Look.Row } = {}
    for _, r in ROUND do
        local n = on_show[r.key]
        if n ~= nil then
            local hours = r.key == "played"
            table.insert(round, { label = r.label, unit = if hours then "h" else "",
                value = if hours then count(n // 3600) elseif r.key == "money" or r.key == "take" then dollars(n) else count(n) })
        end
    end
    if #round > 0 then
        table.insert(out, { title = if #round > 1 then "New milestones" else "New milestone", rows = round })
    end
    table.insert(out, { title = "This session", rows = session_rows(session, counted) })
    local s = story
    if cfg.show_total and s ~= nil then
        table.insert(out, { title = s.title, rows = story_rows(s) })
        local o = own
        if o ~= nil then
            table.insert(out, { title = o.title, rows = story_rows(o) })
        end
    elseif cfg.show_total and before_this.played > 0 then
        table.insert(out, { title = "Since the mod was installed", rows = session_rows(totals(), nil) })
    end
    return out
end

local alpha = 0.0
local away = 0.0
local clock = vise.time.clock
local last_frame = clock()
local up = 0.0 -- seconds the screen has been up, by the frame
local minimap = false
local look_told = false

vise.ui.on_hud(function()
    local now = clock()
    local dt = math.clamp(now - last_frame, 0, 0.1)
    last_frame = now
    up = if shown then up + dt elseif alpha <= 0 then 0 else up
    alpha = math.clamp(alpha + (if shown then dt / 0.8 else -dt / 0.25), 0, 1)
    local w, h = Look.prepare(vise.ui)
    if alpha <= 0 or w <= 0 then
        return
    end
    if shown then
        away = away_now()
        minimap = not (idle_cam or forced_cam)
    end
    if not look_told then
        look_told = true
        vise.log("afk_screen: " .. Look.sources())
    end
    Look.draw(vise.ui, w, h, dt, { alpha = alpha, up = up, away = away_text(away), sign = sign, pages = pages(), minimap = minimap })
end)

-- Other scripts (and the tests) can ask for the numbers: metres, m/s, seconds.
vise.events.on("afk_screen:ask", function()
    vise.events.emit("afk_screen:session", table.clone(session))
    vise.events.emit("afk_screen:totals", totals())
    vise.events.emit("afk_screen:story", { both = story, own = own, counted = table.clone(counted), pages = pages(), sign = sign, waiting = table.clone(reached) })
end)

-- ---- run -----------------------------------------------------------------------------------------------------
vise.on_unload(function(reason: string)
    force_cam(false)
    if reason ~= "reload" then -- by then the new version has the file and the numbers
        save_totals(time)
    end
end)

vise.events.emit("afk_screen:up", { up = 0 }) -- also after a reload while it was up
local told = false
vise.on_tick(function(dt: number)
    time += math.clamp(dt, 0, 0.5) -- a long stall is not time away
    if not vise.native.available() then
        return
    end
    local ok, err = pcall(step)
    if not ok then
        pcall(leave, "error")
        last_input = time
        if not told then
            told = true
            vise.log("afk_screen: error: " .. tostring(err))
        end
    end
    run_menu()
end)

vise.log("afk_screen: " .. VERSION .. " ready, after " .. delay_text())
