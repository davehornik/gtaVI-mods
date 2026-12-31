local T = require("vise_test")
local down: boolean? = nil -- what the script last said: true gone, false up, nil nothing since the start of the test
vise.events.on("afk_screen:up", function(p: any) down = p.up == 0 end)
local function choose() -- the way a menu does it: while Cross is down
    T.reset()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.pad_hold("CROSS") T.wait(50)
    vise.events.emit("afk_screen:show")
    T.wait(100) T.pad_release("CROSS")
end
local function up(): boolean
    return down == false
end
T.test("Show Now waits until the menu is closed, however slowly", function()
    choose()
    T.wait(4000)
    T.equal(up(), false)
    T.pad_press("CIRCLE") T.wait(500) T.pad_press("CIRCLE") -- two steps back
    T.wait(1000)
    T.equal(up(), false)
    T.wait(1000)
    T.equal(up(), true)
    T.wait(20000)
    T.equal(up(), true)
    T.pad_press("CROSS") T.wait(100)
    T.equal(up(), false)
end)
T.test("Show Now comes up without another press too", function()
    choose()
    T.wait(8500)
    T.equal(up(), true)
end)
