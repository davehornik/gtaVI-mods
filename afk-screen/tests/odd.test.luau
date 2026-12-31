local T = require("vise_test")
T.test("odd numbers in the file are left out, the good ones stay", function()
    -- a file somebody edited
    T.storage_seed("afk_screen", { test_restart = true, totals = { played = -5, distance = "far", money = 1e300, wasted = 3 } })
    T.reload("afk_screen") T.wait(300)
    vise.events.emit("afk_screen:ask")
    local t = T.events("afk_screen:totals")[1].payload
    T.equal(t.played, 0) T.equal(t.distance, 0) T.equal(t.money, 0) T.equal(t.chase, 0) T.equal(t.wasted, 3)
end)
