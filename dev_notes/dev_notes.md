# developer notes — Senxin Aleste PC

## Layout

| Path | Role |
|------|------|
| `src\shim\apm_shim.c` | The replacement `apm_x86.dll` |
| `src\tools\pe.py` | Strings, import call sites and disassembly of the game exe (needs `llvm-objdump`) |
| `build.ps1` | Builds the DLL into `work\build\` and installs it into `roms\Senxin Aleste` |
| `roms\` | Your dump. Git-ignored, never modified |
| `roms\`, `work\` | Your game folder (where the shim runs) and scratch. Git-ignored |

Keep everything inside the repo; nothing should be written to AppData.

The template files (`index.html`, `patch.py`, `mister\`) are not used by this project.

## Game

- 32-bit Windows exe (M2, 2021), Sega ALLS APM3. Imports 41 functions from `apm_x86.dll`, all stdcall.
- `-a` is the normal game, `-t` the game's test menu.
- It has its own `SHGetSpecialFolderPathW` call; the shim redirects that import to `userdata` in the game folder.
- Saves (`save.dat`, `ranking_*.dat`, `replay\`) and `config.txt` are written next to the exe.

## Things the game requires from APM

- `System_getKeychipId` returns two 17-wchar strings. The one at offset 17 must be **11 characters**,
  or startup fails with `SDL2_wheel_APMInitAfterFramework() == false` in `Log.txt`. A dummy value is used.
- `System_getAppRootPath` is a wide string with a trailing backslash.
- `Core_exitGame(1)` is the Test switch. The shim relaunches with `-t`, and relaunches with `-a` on leaving.

## Video

The shim hooks `Direct3DCreate9`, then `CreateDevice`, `Reset` and `Present`.

- Rotation and borderless draw the frame onto an extra swap chain the size of the window (windowed
  devices only). Scanlines are drawn last, on whatever reaches the screen. These objects are released
  before every `Reset`.
- `PlayzoneOnly` shows the middle 672x864 of the 1920x1080 frame (224x288 at 3x). Menus and gameplay
  fit it. The Aime question and "starting the game" screens are about 1700 wide: the game leaves the
  strips beside the playzone black otherwise, so the shim reads six pixels there each frame and shows
  the whole frame while all are lit.
- Exclusive fullscreen has no extra swap chain: rotation and crop copy the back buffer to a texture and
  redraw onto it.
- An ini without `PlayzoneOnly` is from an older shim and is rewritten, keeping its values.
- Scanline spacing and thickness are rounded to whole screen pixels; fractions gave uneven lines. The
  game's `DISP_SCANLINE=1` adds a second set that clashes with the shim's.
- The bottom "Aime play is not available" line is a UTF-8 string at exe RVA 0x26748c; the shim empties
  it in memory. It would also go away if `AllnetAuth_isGood` and `Aime_isDBAlive` returned true, but that
  could make the game offer card login.
- The game's own `DISP_ROTATION` had no visible effect in `-a` mode, so the shim rotates.

- The game calls `Reset` at the window's size whenever it changes, which crashed it (1x1 when minimised
  in fullscreen). The shim swallows `WM_SIZE` and keeps the backbuffer at its first size.
- The game advances one step per frame. Exclusive fullscreen ran at about 950 fps on the test PC despite
  asking for vsync, so the shim limits frames itself.
- With `SENXIN_DEBUG=1` the log records the measured frame rate every 5 seconds.

## Input ids (`Input_isOn`)

0 Test, 1 Service, 2 Up, 3 Down, 4 Left, 5 Right, 6 Start, 7-14 cabinet buttons 1-8 (game defaults: 1 shot, 2 power up, 3 rapid, 5 blow)
(cabinet buttons 1, 2, 3 and 5).

## Debugging

Set `SENXIN_DEBUG=1` before starting the exe. The shim then writes `senxin_shim.log` in the game folder (first call
of each API) and holds down whatever input ids are listed in `senxin_inject.txt` there, which works
without the window having focus. `Log=1` in the ini turns on the same.

## Credits

With `FreePlay=0` the game appends `Credit_toString` to its own "CREDIT(S)" label, so return the number
only. The coin hook from `Credit_setCoinInHook` plays the coin sound when called with `1`.

## Not yet tested

Real gamepads (XInput and WinMM), sound output, a full clear, replay saving.

## Gadgets (input display)

- All gadgets share one switch, `Gadgets` under `[Video]`.
- Upright, the draw functions are called for a narrow virtual tate screen and moved into the side bars with `g_ox`/`g_oy`; figure and logo are placed directly (`g_side`).

- Drawn by `draw_gadgets` in viewer orientation in the bar under the picture, between
  `Sequence_beginPlay` and `Sequence_endPlay` (so menus after Start show them too), not on wide screens.
- Art is read at run time from `windata/resource/graphic/boot_0.png` and `boot_1.png` with d3dx9_43;
  none is in the shim. Sprite rectangles are in `g_stick` (3x3 directions) and `g_button` (up/down).
- In a window with a turned playzone the window is widened 38% to make the bars.

## Item carrier gauges (game 1.02.00)

- Change carrier: int at RVA 0xC3621C. Bomb carrier: RVA 0xC361D8. 0 to 18000; at 18000 the item drops and it resets.
- Per frame (function at VA 0x46aef0): change +6, +2 more if the value at 0xecb034 is 1 (taken to be the leader).
  Bomb +2, +1 if 0xecb034 is 0, +2 while powered up; none of that in game mode 2 (0x1036258), which fills it from damage.
- Destroying enemies adds to both (VA 0x458566). The game's debug menu calls them CHANGE/BOMB CARRIER (0-100).
- Drawn by `draw_carriers` after the scanlines, in Calibri rendered to a texture with GDI.

## Ship panels

Drawn from sprites, not copied from the screen (the game's panel shakes and flashes). `boot_1.png`: the TYPE labels at x 104+50n, y 445, 30x9. `boot_0.png`: gold frame 1276,2025 (30x9, round the ACTIVE ship's label; the wings either side are left out); 47x11 boxes for the 46 refill lengths, ACTIVE (1365/1417,1972) and READY (1213,2024). The game's rule (0x43D940): refill below 100000 shows the bar, else ACTIVE when player+0x1E8 is that ship, else READY.

## Player data (game 1.02.00)

`*(*(exe+0x526F38)+0x50)` is the player. `+0x1FC` power up energy (0-10000). `+0x264` four ints, the ships' refill (100000 is full; a hit ship restarts at 0). Stage number 1-5 is at `exe+0xAC32DC`.

## Enemy health

The game's bar is at frame x 1293, y 114-908: orange (255,163,0) is left, (75,13,17) is gone. `read_enemy_health` walks up that column from the foot to the top of the orange, skipping gaps of up to 54 px (part dividers, shots), and takes the highest of the last ten readings. The empty part is see-through once bosses lose parts, so it is only checked at the foot, for zero. With no reading the last value is kept for 3 s. The value itself is in the enemy's heap object (hp at +0x118); the code tying it to the HUD was not traced.

## Stage progress

The stage's clock is the int at RVA 0xAC32D4; the spawn index is at 0xACB12C. Each stage has a table of 36-byte records {type, param, time, x, y, ...}, ending where the second int is -1: tables at VA 0x5D6CE0 (stage 0), 0x5EAD60, 0x5FF0B0, 0x6151A0, 0x62B2C0 and 0x6429D0 (stages 1-5). Type 134 is the boss WARNING task (0x4ADCF0), at 5753, 7180, 11977, 15300 and 21300; the boss itself is the last record. The bar is clock / warning time. Read from the code and checked early in stage 1 only. The clock also runs in the tutorial (stage 0) and keeps that value until stage 1 resets it, so the shim shows 0 until it has seen the clock below 10 in stages 1-5.

## Blow cool-off

Player data `+0x900` is set to 300 when blow is used (`exe+0x54282`) and counts down once a frame. The bar is 300 minus that.

## Leader figure

`draw_leader` draws one of four figures from `modeselect_1.png`, chosen by the leader int at RVA 0xACB034 (0..3, TYPE-A first) and then by each change of the player's current ship. `ship_rows` moves the panels left to make room.

## Fairies

One per stage, shown only during a power up. Sprites in `enemy_0.png` (ids 0x1597-0x15A7). The collision handler at `exe+0x7D3C0` marks a pickup with `mov [esi+0x29C],3` at `+0x7D3F6`, which the shim turns into a call to `fairy_stub`.
