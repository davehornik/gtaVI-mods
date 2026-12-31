local T = require("vise_test")
-- Every entry gives the same number: n ms played, n of all else, no kills once the animals are taken away.
local INT = "STATS::STAT_ID_GET_INT"
local function look(): any
    T.clear_events()
    vise.events.emit("afk_screen:ask")
    local e = T.events("afk_screen:story")
    return e[#e].payload
end
local function stats(n: number)
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake(INT, "b", true) T.fake_out_buf(INT, 2, "i32", n)
end
local function first(): string
    local p = look().pages[1]
    local out = {}
    for _, r in p.rows do table.insert(out, r.label .. "=" .. r.value .. r.unit) end
    return p.title .. ": " .. table.concat(out, ", ")
end
local function away() T.press("E") T.wait(46500) end
T.test("the first look at a story is no milestone", function()
    stats(297) away()
    T.equal(next(look().waiting), nil)
    T.truthy(string.find(first(), "^This session"))
end)
T.test("a round number passed while playing comes first", function()
    T.press("E") stats(301) T.wait(46500)
    T.equal(first(), "New milestones: Vehicles stolen=300, Stealth takedowns=300")
    T.equal(look().pages[2].title, "This session")
end)
T.test("once it was up for a while it is over", function()
    T.wait(6000)
    T.equal(next(look().waiting), nil)
    T.truthy(string.find(first(), "^New milestones")) -- it stays as long as this screen does
    away()
    T.truthy(string.find(first(), "^This session"))
end)
T.test("one that was not seen waits, also for the next start of the game", function()
    T.press("E") stats(351) T.wait(31000)
    T.equal(look().waiting.stolen, 350)
    T.wait(15500) T.press("E") T.wait(1000) -- up for a moment only
    T.equal(look().waiting.stolen, 350)
    T.storage_seed("afk_screen", { milestones = { stolen = 350, kills = -5, money = "x", nonsense = 3 }, test_restart = true })
    T.reload("afk_screen") T.wait(47000)
    T.equal(first(), "New milestone: Vehicles stolen=350")
end)
T.test("hours and money", function()
    T.storage_seed("afk_screen", { milestones = { played = 360000, money = 2000000 }, test_restart = true })
    T.reload("afk_screen") T.wait(47000)
    T.equal(first(), "New milestones: Time played=100h, Money made=$2,000,000")
end)
T.test("another save does not bring any", function()
    T.press("E") T.wait(31000)
    T.wait(20000)
    stats(90000000) T.press("E") T.wait(31000)
    T.equal(next(look().waiting), nil)
end)
T.test("the sign is never the same twice in a row", function()
    local last, seen, kinds = 0, {}, 0
    for _ = 1, 25 do
        away()
        local sign = look().sign
        T.truthy(sign >= 1 and sign <= 7) T.truthy(sign ~= last)
        if not seen[sign] then seen[sign] = true kinds += 1 end
        last = sign
    end
    T.truthy(kinds >= 4)
end)
