local T = require("vise_test")
local INT, STARS = "STATS::STAT_ID_GET_INT", "PLAYER::GET_PLAYER_WANTED_LEVEL"
local up: boolean = false
vise.events.on("getaway_report:up", function(p: any) up = p.up == 1 end)
local function state(): any
    T.clear_events()
    vise.events.emit("getaway_report:ask")
    local e = T.events("getaway_report:card")
    return e[#e].payload
end
local function said(): string
    local c = state().card
    if c == nil then return "none" end
    local out = {}
    for _, r in c.rows do table.insert(out, r.label .. "=" .. r.value .. (r.unit or "")) end
    return c.kind .. " " .. c.stars .. ": " .. table.concat(out, ", ")
end
local function stat(v: number) T.fake_out_buf(INT, 2, "i32", v) end
local function world()
    T.reset()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("PLAYER::_GET_PLAYER_CHARACTER_HASH", "u32", 0x072B3FF4)
    T.fake("DLC::GET_IS_LOADING_SCREEN_ACTIVE", "b", false) T.fake("DLC::GET_IS_INITIAL_LOADING_SCREEN_ACTIVE", "b", false)
    T.fake("ENTITY::IS_ENTITY_DEAD", "b", false) T.fake("PLAYER::IS_PLAYER_BEING_ARRESTED", "b", false)
    T.fake("MISC::_GET_PAUSE_STATE_FLAGS", "b", false)
    T.fake(INT, "b", true) stat(1000)
    T.fake(STARS, "i32", 0)
    T.wait(1000)
end
local function run(stars: number, ms: number) T.fake(STARS, "i32", stars) T.wait(ms) end
T.test("nothing without a chase", function()
    world() T.wait(20000)
    T.equal(up, false) T.equal(said(), "none")
end)
T.test("too short", function()
    world() run(1, 6000) run(0, 6000)
    T.equal(up, false) T.equal(said(), "none")
end)
T.test("got away: the most stars, the time with stars, what went up", function()
    world() run(2, 40000) run(3, 20000) run(1, 12500) -- half a second to spare: it is measured in quarters
    T.equal(up, false)
    stat(1007) run(0, 2000)
    T.equal(up, false)
    T.wait(2000)
    T.equal(up, true)
    -- every statistic went up by 7 here, on foot and by land too: then it is what was seen
    T.equal(said(), "escaped 3: Chase=1:12, Shots fired=7, Cops killed=7, Got away=On foot")
    T.wait(5000) T.equal(up, true)
    T.wait(3000) T.equal(up, false)
end)
T.test("a moment without stars does not end it, a new chase takes the card away", function()
    world() run(2, 15000) run(0, 2000) T.equal(state().running, true)
    run(2, 15700) run(0, 4000)
    T.equal(up, true) T.truthy(string.find(said(), "Chase=0:30", 1, true))
    run(1, 500) T.equal(up, false)
end)
T.test("the stars went by themselves", function()
    world() run(2, 15000) run(0, 4000)
    T.equal(said(), "off 2: Chase=0:15, Got away=On foot")
end)
T.test("in a vehicle", function()
    world() T.fake("PED::GET_VEHICLE_PED_IS_USING", "h", 5) run(4, 15000) run(0, 4000)
    T.truthy(string.find(said(), "Got away=In a vehicle", 1, true))
end)
T.test("wasted: comes up after the hospital, with the money", function()
    world() run(5, 30000)
    T.fake("ENTITY::IS_ENTITY_DEAD", "b", true) T.wait(5000) T.equal(up, false)
    T.fake("DLC::GET_IS_LOADING_SCREEN_ACTIVE", "b", true) T.fake(STARS, "i32", 0) T.wait(8000) T.equal(up, false)
    stat(2500) T.fake("ENTITY::IS_ENTITY_DEAD", "b", false) T.fake("DLC::GET_IS_LOADING_SCREEN_ACTIVE", "b", false)
    T.wait(4000) T.equal(up, true)
    T.equal(said(), "wasted 5: Chase=0:30, Shots fired=1,500, Cops killed=1,500, Money lost=$1,500")
end)
T.test("busted", function()
    world() run(2, 30000)
    T.fake("PLAYER::IS_PLAYER_BEING_ARRESTED", "b", true) T.wait(3000) T.equal(up, false)
    T.fake("PLAYER::IS_PLAYER_BEING_ARRESTED", "b", false) T.fake(STARS, "i32", 0) T.wait(4000)
    T.equal(up, true) T.equal(said(), "busted 2: Chase=0:30")
end)
T.test("a load, another save, another character: no card", function()
    world() run(2, 30000) T.fake("DLC::GET_IS_LOADING_SCREEN_ACTIVE", "b", true) T.wait(500) T.equal(state().running, false)
    world() run(2, 30000) stat(10) run(0, 5000) T.equal(up, false) T.logged("another save")
    world() run(2, 30000) T.fake("PLAYER::_GET_PLAYER_CHARACTER_HASH", "u32", 0xD058819F) T.wait(5000) T.equal(up, false) T.logged("somebody else")
end)
T.test("paused time does not count", function()
    world() run(2, 15000) T.fake("MISC::_GET_PAUSE_STATE_FLAGS", "b", true) T.wait(60000)
    T.fake("MISC::_GET_PAUSE_STATE_FLAGS", "b", false) T.wait(5000) run(0, 4000)
    T.truthy(string.find(said(), "Chase=0:20", 1, true) or string.find(said(), "Chase=0:19", 1, true), said())
end)
T.test("statistics that cannot be read are left out", function()
    world() T.fake(INT, "b", false) run(2, 15000) run(0, 4000)
    T.equal(up, true) T.equal(said(), "off 2: Chase=0:15, Got away=On foot")
end)
T.test("Show Last Report", function()
    world() T.wait(9000) -- until the card of the test before is gone
    vise.events.emit("getaway_report:last") T.wait(1000) T.equal(up, false)
    T.wait(2000) T.equal(up, true) T.wait(8000) T.equal(up, false)
end)
T.test("reads both of them, each number from its own entry", function()
    world() run(1, 1000)
    local seen: { [string]: boolean }, n = {}, 0
    for _, c in T.calls(INT, "buf:12,buf") do
        local id = buffer.fromstring(string.char(table.unpack(c[1])))
        local s = string.format("%08X/%X/%08X", buffer.readu32(id, 0), buffer.readu32(id, 4), buffer.readu32(id, 8))
        if not seen[s] then seen[s] = true n += 1 end
    end
    T.equal(n, 12)
    for _, id in { "0213173C/125B4637", "9752184E/11CA4541", "1AC5ED92/37A41BB6", "CC1794F6/F5A638B9", "CC1794F6/8B00064C" } do T.truthy(seen[id .. "/5B5EEFFE"], id) end
end)
T.test("without a shot: distance and top speed; with one the distance stays", function()
    local function drive()
        world() T.fake("PED::GET_VEHICLE_PED_IS_USING", "h", 5) T.fake("ENTITY::GET_ENTITY_SPEED", "f32", 50)
        T.fake(STARS, "i32", 2)
        for i = 0, 40 do T.fake("ENTITY::GET_ENTITY_COORDS", "v3", i * 50, 0, 0) T.wait(1000) end
    end
    drive() run(0, 4000)
    local function rest(): string return (string.gsub(said(), "Chase=[%d:]+, ", "")) end -- many short waits add up to more
    T.equal(rest(), "off 2: Distance=2.0km, Top speed=180km/h, Got away=In a vehicle")
    drive() stat(1003) T.fake(INT, "b", true) run(0, 4000)
    T.equal(rest(), "escaped 2: Shots fired=3, Cops killed=3, Got away=On wheels")
    world() T.fake("ENTITY::GET_ENTITY_COORDS", "v3", 0, 0, 0) run(2, 15000) -- a teleport is no distance
    T.fake("ENTITY::GET_ENTITY_COORDS", "v3", 9000, 0, 0) run(2, 1000) run(0, 4000)
    T.equal(string.find(said(), "Distance", 1, true), nil)
end)
T.test("a short way is in metres, from a kilometre on in kilometres", function()
    local function walk(step: number): string
        world() T.fake(STARS, "i32", 2)
        for i = 0, 28 do T.fake("ENTITY::GET_ENTITY_COORDS", "v3", i * step, 0, 0) T.wait(1000) end
        run(0, 4000)
        return string.match(said(), "Distance=([^,]+)") or "none"
    end
    T.equal(walk(4), "112m") T.equal(walk(1), "none") T.equal(walk(35.5), "994m") T.equal(walk(36), "1.0km")
end)
