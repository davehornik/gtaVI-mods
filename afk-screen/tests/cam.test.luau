local T = require("vise_test")
T.test("tells when the game's idle camera comes on", function()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.press("E") T.wait(30000)
    T.fake("CAMERA::IS_CINEMATIC_IDLE_CAM_RENDERING", "b", true) T.wait(3000)
    -- the press itself lasts a tick or two, so 29.9 or 30.0
    T.equal(T.log_count("idle camera came on 29.9 s") + T.log_count("idle camera came on 30.0 s"), 1)
end)
