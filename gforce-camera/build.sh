#!/bin/sh
# Builds the plugin and the tests with Zig 0.17.1 (path to zig.exe in ZIG).
cd "$(dirname "$0")"; mkdir -p build
CC="cc -target x86_64-windows-gnu -O2"
"$ZIG" $CC -mcx16 -shared -s -Wall -Wextra -Wno-c23-extensions -o build/GForceCamera.asi gforce_camera.c -lkernel32 -lpsapi &
"$ZIG" $CC -Wall -Wextra -o build/test_motion.exe test/test_motion.c &
"$ZIG" $CC -w -o build/test_plugin.exe test/test_plugin.c -lkernel32 -lwinmm &
"$ZIG" $CC -w -shared -o build/vise-menu.asi test/mock_menu.c -lkernel32 &
"$ZIG" $CC -w -shared -o build/ViceHook.dll test/mock_vicehook.c -lkernel32 &
wait
