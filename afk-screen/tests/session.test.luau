local T = require("vise_test")
-- Every entry gives the same number here: time played is in ms, so 1000 more is one second and 1000 of all else,
-- and the kills, less the animals, stay at 0.
local INT = "STATS::STAT_ID_GET_INT"
local function look(): any
    T.clear_events()
    vise.events.emit("afk_screen:ask")
    local e = T.events("afk_screen:story")
    return e[#e].payload
end
local function page(): string
    local out = {}
    for _, r in look().pages[1].rows do table.insert(out, r.label .. "=" .. r.value .. r.unit) end
    return table.concat(out, ", ")
end
local function stats(n: number)
    T.fake(INT, "b", true) T.fake_out_buf(INT, 2, "i32", n)
    T.press("E") T.wait(31000)
end
T.test("nothing happened yet: no zeros", function()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1) T.wait(1000)
    T.truthy(string.find(page(), "^Time played=%d+min$"))
end)
T.test("what is there at the start does not count, what comes does", function()
    stats(500000)
    T.equal(look().counted.stolen, 0)
    stats(500003) stats(500007)
    local c = look().counted
    T.equal(c.stolen, 7) T.equal(c.take, 7) T.equal(c.stealth, 7) T.equal(c.kills, 0)
    T.truthy(string.find(page(), "Vehicles stolen=7, Robbery take=$7, Stealth takedowns=7", 1, true))
end)
T.test("it goes on after a reload", function()
    T.reload("afk_screen") T.wait(6000)
    T.equal(look().counted.stolen, 7)
    stats(500009)
    T.equal(look().counted.stolen, 9)
end)
T.test("another save is not something done now", function()
    stats(9000000) -- 8500 s played within half a minute
    T.equal(look().counted.stolen, 9)
    stats(9000002)
    T.equal(look().counted.stolen, 11)
    stats(400000) -- an older one
    T.equal(look().counted.stolen, 11)
    stats(400001)
    T.equal(look().counted.stolen, 12)
    T.fake("DLC::GET_IS_LOADING_SCREEN_ACTIVE", "b", true) T.wait(1000)
    T.fake_out_buf(INT, 2, "i32", 400500)
    T.fake("DLC::GET_IS_LOADING_SCREEN_ACTIVE", "b", false) T.wait(6500)
    T.equal(look().counted.stolen, 12)
end)
T.test("unreadable for a while: nothing is made up", function()
    T.fake(INT, "b", false) T.press("E") T.wait(31000)
    stats(400600)
    T.equal(look().counted.stolen, 12)
end)
T.test("six rows at most", function()
    T.fake("ENTITY::GET_ENTITY_SPEED", "f32", 20)
    T.fake("PLAYER::GET_PLAYER_WANTED_LEVEL", "i32", 2)
    for i = 1, 40 do T.fake("ENTITY::GET_ENTITY_COORDS", "v3", i * 5, 0, 0) T.wait(250) end
    T.fake("ENTITY::IS_ENTITY_DEAD", "b", true) T.wait(500)
    T.equal(#look().pages[1].rows, 6)
    T.truthy(string.find(page(), "^Time played=%d+min, Distance=0.%dkm, Vehicles stolen=12, Longest chase=0:%d+, Top speed=72km/h, Times wasted=1$"))
end)
