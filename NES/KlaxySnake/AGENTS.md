# KlaxySnake development

Run commands from this directory. The local NES toolchain is installed at
`$HOME/.nes-rust`: `rust-mos` targets `mos-unknown-none`, and llvm-mos provides
`mos-nes-nrom-clang`. `.cargo/config.toml` configures the target and linker.
`./build.sh` sources `$HOME/.nes-rust/env.sh`, builds the release ROM and copies
it to `KlaxySnake.nes`. It accepts an alternate installation directory as its
first argument. Use `./setup.sh` only if the toolchain is missing.

Useful checks:

```sh
./build.sh
cargo fmt -- --check
file KlaxySnake.nes
```

The ROM header check alone does not verify rendering. FCEUX 2.6.5 is available
as `fceux` (here `/usr/games/fceux`); `xvfb-run` provides a headless display.
The following captures a real emulated frame without changing FCEUX's config:

```sh
test_dir="$(mktemp -d)"
cat > "$test_dir/capture.lua" <<'LUA'
emu.speedmode("maximum")
for _ = 1, 1030 do emu.frameadvance() end
local output = assert(io.open(os.getenv("NES_SCREENSHOT"), "wb"))
output:write(gui.gdscreenshot())
output:close()
os.exit(0)
LUA
NES_SCREENSHOT="$test_dir/frame.gd" timeout 30 xvfb-run -a fceux \
  --no-config 1 --sound 0 --loadlua "$test_dir/capture.lua" KlaxySnake.nes
echo "Screenshot: $test_dir/frame.gd"
```

The screenshot is GD raw true-color data, not PNG: an 11-byte header followed
by 256 × 240 pixels, four bytes per pixel (alpha, red, green, blue). For example,
convert it to a PPM image using Python 3:

```sh
python3 - "$test_dir/frame.gd" "$test_dir/frame.ppm" <<'PY'
import sys
from pathlib import Path

data = Path(sys.argv[1]).read_bytes()
assert len(data) == 11 + 256 * 240 * 4
rgb = bytearray()
for i in range(11, len(data), 4):
    rgb.extend(data[i + 1:i + 4])
Path(sys.argv[2]).write_bytes(b"P6\n256 240\n255\n" + rgb)
PY
echo "Image: $test_dir/frame.ppm"
```

Inspect the image, then remove the specific temporary files and directory.
For automated checks, capture multiple frames and compare pixels against
`Alpha.chr` (ASCII tile indices, 16 bytes per tile). The frame counter starts at
pixel `(64, 112)`, with digits at `(112, 112)`; consecutive frames should
increment by one and `99999` wraps to `00000`. FCEUX can overlay status messages
near the bottom of screenshots and may print Qt warnings when the Lua script
exits. FCEUX may change its working directory, so use absolute paths for Lua
input/output files.
