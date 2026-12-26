# Senxin Aleste PC

**TeknoParrot are a bunch of scammers so don't support them!**<br>
A shim for Senxin Aleste 1.02 to play on the PC without TeknoParrot<br>
This repository holds only source, tools and notes. **No ROM data is included**; you patch your own legally owned dump.<br><br>
The name of this game is Senxin Aleste, not Senjin Aleste
## About

This is not a recomp, decomp or whatever the fuck comp you can think of. This is a native Windows game.

## AI Slop

Cry about it


## Change Notes

- PC shim (`apm_x86.dll`) to play the Sega ALLS `senxin_aleste_apm3.exe` on Windows, see "Playing on a PC"
- Web patcher (`index.html`): drop in your game zip and get back a zip of only the modded files
- Playzone-only view with rotation, for a monitor turned on its side
- Display options: window with or without a border, borderless or exclusive fullscreen, monitor choice, 60 FPS limiter and scanlines
- Input gadgets: the tutorial's joystick and buttons under the playzone, showing what you press
- Gauge gadgets: how full the character change and bomb gauges are, above the playzone
- Eight remappable buttons, coins or free play, and a working test menu
- The "Aime cannot be used" warning at the bottom of the screen is removed

## Patching the game (web patcher)

Patch your own copy with the **[Web Patcher](https://iamthechuckster.github.io/Senxin_Aleste_PC/)** . Everything runs in your browser; nothing is uploaded, and the page holds no game data.

1. Zip your whole game folder (the one with `senxin_aleste_apm3.exe` and `windata`) and drop the zip on the page.
2. The page checks `senxin_aleste_apm3.exe` by SHA-256. Only the version the shim was made for is accepted.
3. Download the result: a zip with the `apm_x86.dll` shim, `senxin_shim.ini`, `config.txt` (the game's default settings with its own scanlines off) and `README.txt`.
4. Keep your original zip, then unzip the download over your game folder. It replaces `apm_x86.dll`, and also any `senxin_shim.ini` and `config.txt` you already have.

## Playing on a PC (shim)

The web patcher above already includes this DLL. It takes the place of the arcade's `apm_x86.dll` so that the game runs on a normal Windows PC. It contains no game code, and `senxin_aleste_apm3.exe` is not modified on disk.<br>
The game also needs the DirectX 9 end-user runtime (`d3dx9_43.dll`, `xinput1_3.dll`).

Run `senxin_aleste_apm3.exe`. `senxin_shim.ini` is created on first run so you can change the settings. Delete it to restore the defaults.

### What it does

- Answers the arcade's I/O, driven by XInput pads, generic USB pads (`[Joystick]`, off by default) and the keyboard.
- Saves, rankings and replays stay in the game folder. Online play, ALL.Net and Aime cards report "not available".
- **Playzone only** (`PlayzoneOnly=1`, the default): shows just the upright playfield, zoomed to fit. Wider screens, such as the Aime question, are shrunk to fit whole.
- **Tate mode** (`TateMode=1`, the default): turns the picture 270 degrees for a monitor turned on its side. `0` is off.
- **Display**: `Windowed=1` is a window (`Border=1` adds a title bar, `WindowScale` sets the size). `Windowed=0` is fullscreen, with `Exclusive=1` (the default) or borderless with `Exclusive=0`.
- Picks a monitor (`Monitor=`, the default is `2`) and limits the frame rate (`FrameRate=60`).
- **Sharp pixels** (`Smoothing=0`, the default): no smoothing when the picture is stretched, by the shim or by the game's own filter. `1` smooths it.
- **Scanlines** (`Scanlines=1`, the default): dark lines over the playzone only, with `ScanlineStrength`, `ScanlineSpacing`, `ScanlineThickness` and `ScanlineDirection`. They are rounded to whole screen pixels so they stay even. Set `DISP_SCANLINE=0` in the game's `config.txt` so that the two sets do not clash.
- **Gadgets** (`Gadgets=1`, the default, shows all the gadgets below; `0` none): the joystick and four buttons (1, 2, 3 and 5) from the game's tutorial light up in the black bar under the playzone, from the start of a game. It needs `PlayzoneOnly=1`. With `TateMode=1` the gadgets are above and below the playzone; upright, the playzone fills the screen height and they are in the side bars. A window is widened to make the bars. The pictures are loaded from your own game files.
- **Gauges**: a bar and percentage at the top for the character change item and the bomb item, which drop when their gauge reaches 100%. Both fill over time and faster as you destroy enemies; powering up and the leader bonus change the speed.
- **Power up**: a third bar and percentage for the power up gauge.
- **Blow system**: a fourth bar for blow's cool-off: 100% when it can be used, refilling over 5 seconds after.
- **Enemy health**: a fifth bar with the health of the big enemy being fought, read from the game's bar on the right.
- **Stage progress**: a sixth bar, from 0% at the start of a stage to 100% when the boss WARNING comes up.
- **Fairies**: the five hidden fairies, one a stage, faint until picked up. They stay solid until the run ends.
- **Logo:** the game's logo at the bottom right
- **Leader:** the standing figure of the character you are flying, in the top right corner, with their name as the leader select writes it (at the top beside the clock in Tate mode, above the figure upright)
- **Change item clock**: A, B, C and D round a clock at the top right. The letters stay dimmed; when a change item is out, its current letter is lit and the clock counts down, in seconds and milliseconds, the 3 seconds to the next one.
- **Ship percentages**: while a ship refills, the game itself draws its percentage on the ship's TYPE panel, in an off-white copy of the score's digits, so it moves and disappears with the panel.
- **Ruler lines**: each bar is marked at every quarter, with small marks every 2.5%.
- **Main menu**: press F3 on the title or demo screens to open the home-style main menu that the arcade game carries but never shows: Game Start, Score Attack, Ranking, Replay, Training, Config, Credit, Title and Exit Game. A pad button can be set with `ConsoleMode=` under `[Pad]`.
- **Coins**: `FreePlay=0` (the default) needs a coin before Start; `FreePlay=1` is free play.

For an ordinary screen that is not turned, set `PlayzoneOnly=0`, `TateMode=0` and `Monitor=1`.

### Default controls for the PC

| Input | Keyboard | Xbox pad |
|---|---|---|
| Move | Arrow keys | D-pad / left stick |
| Button 1 (shot) | Z | X |
| Button 2 (power up) | X | Y |
| Button 3 (rapid shot) | C | RB |
| Button 4 | A | LB |
| Button 5 (blow) | V | A |
| Button 6 | S | B |
| Button 7 | D | RT |
| Button 8 | F | BACK |
| Start | 1 | Start |
| Coin | 5 | LT (left trigger) |
| Service / Test menu | F1 / F2 | RS / LS (stick clicks) |
| Quit | Esc | - |

Generic USB pads use button numbers set in the `[Joystick]` section. Logging is off by default; set `Log=1` under `[Debug]` to write `senxin_shim.log`. `ForceTest=1` opens the test menu at startup.

### Building the shim

Put your game folder at `roms\Senxin Aleste\` and run `build.ps1` (needs [LLVM](https://llvm.org); no Visual Studio or Windows SDK). It builds the shim from `src/`, installs it into the game folder (the arcade's file is first saved as `apm_x86.dll.original`), and updates the copy inside `index.html`.

## Credits

- [IAmTheChuckster](https://github.com/IAmTheChuckster) — project, testing
- [Claude](https://claude.ai) (Anthropic) — reverse engineering and web patcher code

## Disclaimer

This repository contains fan-made tools for research and technical analysis: a compatibility shim (`apm_x86.dll`) that lets your own copy of Senxin Aleste's Sega ALLS `senxin_aleste_apm3.exe` run on a PC. The shim contains no code or data from the game; it stands in for the arcade library and replaces some Windows calls while the game runs, and `senxin_aleste_apm3.exe` is not modified on disk. The repository does not intentionally distribute the original game ROM, executable, or game assets. Users must obtain their own copy of the original game. This project is unofficial and is not affiliated with, endorsed by, or authorized by **M2**, **SEGA**, or any other developer, publisher or rights holder of Senxin Aleste or the ALLS hardware. All rights to the original game and its associated intellectual property remain with their respective rights holders. No license to third-party copyrighted material is granted by this repository. Use it at your own risk and only with software you legally own.
