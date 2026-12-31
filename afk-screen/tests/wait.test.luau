local T = require("vise_test")
local CAM = "CAMERA::IS_CINEMATIC_IDLE_CAM_RENDERING"
local down = true
local away = 0
vise.events.on("afk_screen:up", function(p: any)
    down = p.up == 0
    away = p.away or away
end)
local function start()
    T.reset()
    down = true
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.press("E") T.wait(300)
end
T.test("45 seconds unless set otherwise", function()
    start()
    T.wait(43500) T.equal(down, true)
    T.wait(2000) T.equal(down, false)
    T.near(away, 45, 0.3) -- the counter starts there, not at zero
end)
T.test("comes up with the game's idle camera, once", function()
    start()
    T.wait(20000) T.equal(down, true)
    T.fake(CAM, "b", true) T.wait(200)
    T.equal(down, false)
    T.near(away, 20.2, 0.4)
    T.press("E") T.wait(3000) -- the camera is still on for a moment: do not come back at once
    T.equal(down, true)
end)
T.test("the camera can be left out", function()
    start()
    vise.events.emit("afk_screen:set", { key = "cinematic", value = 0 })
    T.fake(CAM, "b", false) T.wait(1000)
    T.fake(CAM, "b", true) T.wait(20000)
    T.equal(down, true)
    T.wait(26000)
    T.equal(down, false)
    vise.events.emit("afk_screen:set", { key = "cinematic", value = 1 })
end)
