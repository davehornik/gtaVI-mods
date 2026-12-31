local T = require("vise_test")
local down: boolean? = nil -- what the script last said: true gone, false up, nil nothing since the start of the test
vise.events.on("afk_screen:up", function(p: any) down = p.up == 0 end)
-- vise_test only presses keys that exist, so what the script asks about is looked at instead.
T.test("every ordinary key wakes the screen", function()
    for _, key in { "A", "Z", "0", "9", "SPACE", "ESC", "ENTER", "TAB", "F1", "F12", "SHIFT", "LEFT", "NUMPAD5" } do
        T.reset()
        vise.events.emit("afk_screen:set", { key = "delay", value = 120 })
        T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
        T.press("E") T.wait(300)
        T.wait(121000)
        T.equal(down, false)
        T.press(key) T.wait(200)
        T.equal(down, true)
    end
end)
