local T = require("vise_test")
local INT = "STATS::STAT_ID_GET_INT"
local BOND = "PLAYER::_GET_RELATIONSHIP_VALUE" -- 0 unless it is told otherwise, and that is a value too
local WHO = "PLAYER::_GET_PLAYER_CHARACTER_HASH"
-- fake_out_buf counts the arguments from 1, whatever the docs say
local function story(): any
    T.clear_events() -- all of them together would be too much for one answer
    vise.events.emit("afk_screen:ask")
    local e = T.events("afk_screen:story")
    return e[#e].payload
end
T.test("without the game's statistics there are no story pages", function()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1) T.wait(1000)
    T.equal(story().both, nil) T.equal(story().own, nil)
    T.logged("cannot be read")
end)
-- "label=value unit" of every row of a page
local function page(at: number): string
    local out = {}
    local p = story().pages[at]
    for _, r in p.rows do table.insert(out, r.label .. "=" .. r.value .. r.unit) end
    return p.title .. ": " .. table.concat(out, ", ")
end
local function answers()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake(INT, "b", true) T.fake_out_buf(INT, 2, "i32", 72000)
    T.fake(WHO, "u32", 0x072B3FF4) T.fake(BOND, "f32", -1)
end
T.test("reads each number from its own entry", function()
    answers()
    T.press("E") T.wait(31000)
    local s = story().both
    T.equal(s.title, "Jason & Lucia") T.equal(s.kills, nil) T.equal(s.stealth, nil) T.equal(s.car, nil)
    T.near(s.numbers.played, 72, 0.01) T.near(s.numbers.chase, 72, 0.01) T.equal(s.numbers.money, 72000) T.equal(s.numbers.wasted, 72000)
    T.equal(s.stolen, 72000) T.equal(s.take, 72000)
    local o = story().own
    T.equal(o.title, "As Jason") T.equal(o.stolen, 72000) T.equal(o.stealth, 72000) T.equal(o.take, nil)
    T.equal(o.kills, 0) -- all of them less the animals
    T.reset() answers() T.wait(30500) -- the calls of one look only: more do not fit in one answer
    local seen: { [string]: boolean } = {}
    for _, c in T.calls(INT, "buf:12,buf") do
        local id = buffer.fromstring(string.char(table.unpack(c[1])))
        seen[string.format("%08X/%X/%08X", buffer.readu32(id, 0), buffer.readu32(id, 4), buffer.readu32(id, 8))] = true
    end
    for _, id in { "FCF37417/0/", "D5188146/0/", "A34C03A5/DF3407B5/", "C17AF4B3/0/", "18A68431/DD245B9C/" } do
        T.truthy(seen[id .. "5B5EEFFE"]) T.truthy(seen[id .. "25350E5C"])
    end
    T.truthy(seen["D5188146/C347B104/5B5EEFFE"])
    for _, id in { "9752184E/0/", "9752184E/3A0EB4FD/", "C6F6A787/E13E7922/" } do T.truthy(seen[id .. "5B5EEFFE"]) end
    for _, id in { "9752184E/0/", "9752184E/3A0EB4FD/", "C6F6A787/E13E7922/", "70E5CD16/DD245B9C/" } do T.truthy(seen[id .. "25350E5C"]) end
    local n = 0
    for id in seen do n += 1 assert(string.find(id, "B3634B85") == nil, "asked for Lucia: " .. id) end
    T.equal(n, 18) -- the session is counted from three more of both
end)
T.test("the pages, without a name for the car", function()
    T.equal(page(2), "Jason & Lucia: Time played=1min, Vehicles stolen=72000, Robbery take=$72,000, Money made=$72,000, Longest chase=1:12, Times wasted=72000")
    T.equal(page(3), "As Jason: Time played=1min, Vehicles stolen=72000, Kills=0, Money made=$72,000, Stealth takedowns=72000, Times wasted=72000")
end)
local LABEL = "VISE::_GET_TEXT_LABEL"
local function car(words: string): any
    T.fake(LABEL, "i32", #words) T.fake_out_buf(LABEL, 2, "bytes", string.byte(words, 1, -1))
    T.press("E") T.wait(31000)
    return story().own.car
end
T.test("the favourite car", function()
    T.equal(car("Invetero Coquette"), "Invetero Coquette")
    T.equal(T.calls(LABEL, "u32,buf,i32")[1][1], 72000)
    T.truthy(string.find(page(3), "Stealth takedowns=72000, Favorite ride=Invetero Coquette", 1, true))
    T.equal(car("\208\154\208\190"), nil) -- letters the fonts do not have
    T.fake(LABEL, "i32", 0) T.press("E") T.wait(31000)
    T.equal(story().own.car, nil)
end)
local LEVEL, CONDITION = "PLAYER::_GET_STORY_CHARACTER_TEMPERAMENT_LEVEL", "PLAYER::_GET_STORY_CHARACTER_TEMPERAMENT_CONDITION"
T.test("the criminal profile goes with the name", function()
    for level, name in { [7] = "As Jason · Professional", [5] = "As Jason · Hardened", [4] = "As Jason · Violent", [2] = "As Jason · Psycho", [6] = "As Jason" } do
        T.fake(LEVEL, "i32", level) T.press("E") T.wait(31000)
        T.equal(story().own.title, name)
    end
    T.fake(LEVEL, "i32", 2) T.fake(CONDITION, "i32", 3) T.press("E") T.wait(31000)
    T.equal(story().own.title, "As Jason · Irredeemable")
    local c = T.calls(LEVEL, "u32")
    T.equal(c[#c][1], 0x257E5BAC)
    T.unfake(LEVEL) T.unfake(CONDITION)
end)
T.test("the relationship is in place of the deaths, on the page of both only", function()
    T.fake(BOND, "f32", 84.4) T.press("E") T.wait(31000)
    T.truthy(string.find(page(2), "Longest chase=1:12, Relationship=84%%$")) T.equal(string.find(page(3), "Relationship"), nil)
    T.fake(BOND, "f32", 1e9) T.press("E") T.wait(31000)
    T.truthy(string.find(page(2), "Times wasted=72000$"))
    T.fake(BOND, "f32", -1) T.press("E") T.wait(31000)
end)
T.test("switches: distance and speed are the session's, the shared ones count everywhere", function()
    for _, k in { "show_distance", "show_speed", "show_chase", "show_wasted" } do vise.events.emit("afk_screen:set", { key = k, value = false }) end
    T.truthy(string.find(page(1), "^This session: Time played=%d+min$"))
    T.equal(page(2), "Jason & Lucia: Time played=1min, Vehicles stolen=72000, Robbery take=$72,000, Money made=$72,000")
    T.equal(page(3), "As Jason: Time played=1min, Vehicles stolen=72000, Kills=0, Money made=$72,000, Stealth takedowns=72000")
end)
T.test("Lucia, and somebody else", function()
    T.fake(WHO, "u32", 0xD058819F) T.press("E") T.wait(31000)
    T.equal(story().own.title, "As Lucia")
    T.fake(WHO, "u32", 12345) T.press("E") T.wait(31000)
    T.equal(story().own, nil) T.truthy(story().both)
end)
T.test("a loading screen forgets it, then it is read again", function()
    T.fake("DLC::GET_IS_LOADING_SCREEN_ACTIVE", "b", true) T.wait(1000)
    T.equal(story().both, nil)
    T.fake("DLC::GET_IS_LOADING_SCREEN_ACTIVE", "b", false) T.wait(6500)
    T.near(story().both.numbers.played, 72, 0.01)
end)
T.test("one unreadable entry: no page rather than a wrong one", function()
    T.fake(INT, "b", false) T.press("E") T.wait(31000)
    T.equal(story().both, nil)
end)
