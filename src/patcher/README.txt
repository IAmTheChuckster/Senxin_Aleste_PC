Senxin Aleste PC shim

INSTALL
1. Make a copy of your Senxin Aleste game folder (the one with senxin_aleste_apm3.exe).
2. Copy apm_x86.dll and senxin_shim.ini into the copy. Say yes to replacing apm_x86.dll.
3. Run senxin_aleste_apm3.exe in the copy.

Needs the DirectX 9 end-user runtime (d3dx9_43.dll, xinput1_3.dll).

SETTINGS
  senxin_shim.ini explains each one: window with or without a border, borderless or exclusive fullscreen,
  playzone only, rotation, window scale, monitor, frame limiter, smoothing (off by default), scanlines, free play or coins.
  It is written again if you delete it.

  If you turn on Scanlines, also set DISP_SCANLINE=0 in the game's config.txt,
  or the game's own lines clash with them.

GADGETS
  Gadgets=1 under [Video] in senxin_shim.ini shows everything below; Gadgets=0
  hides it all. They need PlayzoneOnly=1. In TateMode they sit above and below
  the playzone, as described here; upright, the logo, gauges, fairies and joystick
  go in the left bar and the change item clock and leader in the right.

  With the playzone on a turned monitor, the joystick and buttons you press show
  in the black bar under it during a game, with the fairies above the buttons and the logo at the right.

GAUGES
  The bars above the playzone show how full the character change and bomb
  gauges are.

POWER UP
  A third bar under those shows the power up gauge.

BLOW SYSTEM
  A fourth bar is full when blow can be used, and refills over 5 seconds after
  you use it.

ENEMY HEALTH
  A fifth bar shows the health of the big enemy being fought, the same as the
  game's bar on the right.

STAGE PROGRESS
  A sixth bar runs from 0% at the start of a stage to 100% when the boss WARNING
  comes up.

FAIRIES
  Five faint fairies, one a stage; each turns solid when you pick
  it up.

LEADER
  The character you are flying stands in the top right corner (your leader at
  the start), with their name and the change item clock. In TateMode the name
  is at the top, between the clock and the figure; upright, it is above the
  figure, under the clock.

LOGO
  The game's logo sits at the bottom right.

MAIN MENU
  Press F3 on the title or demo screens for the menu the arcade game never
  shows: Game Start, Score Attack, Ranking, Replay, Training, Config, Credit,
  Title and Exit Game. For a pad button, set ConsoleMode= under [Pad].

CHANGE ITEM CLOCK
  A, B, C and D sit dimmed round a clock at the top right. When a change item
  is out, its letter is lit and the clock counts down the 3 seconds to the next
  one.

SHIP PERCENTAGES
  A refilling ship's percentage shows on the game's own panels at the foot of
  the playzone, in an off-white copy of the score's digits.

CONTROLS (change them in senxin_shim.ini)
            Keyboard   Xbox pad
  Move      Arrows     D-pad / left stick
  Button 1  Z          X     shot
  Button 2  X          Y     power up
  Button 3  C          RB    rapid shot
  Button 4  A          LB
  Button 5  V          A     blow
  Button 6  S          B
  Button 7  D          RT
  Button 8  F          BACK
  Start     1          Start
  Coin      5          LT      (insert before Start; FreePlay=1 for free play)
  ConsoleMode F3               (main menu, from the title screens)
  Test      F2         LS
  Quit      Esc

No game files are included.
