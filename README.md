# tundra-borealis

Compositor of Tundra OS, on wlroots. Its design is in ADR-036 of
[Tundra-OS](https://github.com/CarlosDZ/Tundra-OS).

## Requirements

- wlroots 0.20, wayland, wayland-protocols, xkbcommon, libinput and pixman.
- tundra-libconf, and tundra-libdraw, which paints the header and reads the
  theme and the fonts. Built checkouts of tundra-libconf, tundra-libdraw and
  tundra-libtoa next to this one are used instead of installed ones.

## Usage

```
tundra-borealis
tundra-borealis --entry program [argument...]
tundra-borealis screens [mirror | extended]
tundra-borealis --version
```

Started from a text console, it takes the screen until SIGTERM or SIGINT.
Ctrl + Alt + F1 to F12 switch to another console, with no animation.

The session starts on the theme's plain background, which fades to the
gradient in 200 ms; then the header comes down in 150 ms, and then the fixed
programs appear. The keys work from the start. On SIGTERM or SIGINT the
desktop fades to the plain background in 200 ms before borealis ends; a second
one ends it at once.

The keyboard layout comes from `XKB_DEFAULT_LAYOUT` and the like; Caps Lock is
Esc. Super + T starts `frost`, or the command in `TUNDRA_BOREALIS_TERMINAL`.

With `--entry`, borealis shows only that program, as the login of
tundra-icegate does: no header, no fixed programs and no shortcuts but the
consoles, nor pixel art in the holes, and it ends with 0 when the program does. That program, and no other,
may lock the session to show itself on every screen.

## Canvases and shortcuts

Sixteen canvases, four across by four deep; `23` is the second across, third
deep. Each one is tiled after how many of its windows prefer a horizontal or a
vertical place. The keys are found by their place on the keyboard, whatever the
layout:

| Keys | What they do |
|------|--------------|
| Super + Tab | Focus to the next window, clockwise |
| Super + Shift + Tab | The focused window one place on among those of its kind |
| Super + `h` / `l` | Canvas to the left or right |
| Super + `j` / `k` | Next or previous depth |
| Super + Shift + `h j k l` | The focused window to the canvas beside, and the view with it |
| Super + two digits | To that canvas |
| Super + Shift + two digits | The focused window to that canvas, and the view with it |
| Super + Backspace | Closes the focused window; never a program of a fixed canvas |
| Super + F | Fullscreen |
| Super + T | Terminal |
| Super + O | Focus to the other screen |
| Super + R | Horizontal or vertical for the focused window, while it lives |
| Super + M | Locks or frees the pointer |
| Super + Esc | Locks the session |
| Super + A | Attends the next notice of tundra-flare |
| Super + S | What closing the lid does: suspend, or go on |

The focus follows the pointer. Three fingers swipe from canvas to canvas: up is
the next depth. Neither axis wraps around.

A canvas slides in from its side in 150 ms: from the side with `h` and `l`,
from below or above with `j` and `k`, diagonally on a jump. Three fingers move
it with them, and on letting go it goes on or comes back. At the edge of the
grid it leans the way it would go and comes back. No animation holds a key or
the pointer: they act on the final places at once. With two screens extended,
both canvases move as one.

Each window has a border of 2 pixels, with its corners and its content rounded
to 8 pixels, and 8 pixels between windows. Dialogs and fullscreen windows stay
square. The borders show a color wheel turning around the centre of the
screen; the one with the focus is brighter, and the change takes 105 ms. A new
window appears from under the background, its centre at 90 ms and its edges at
150 ms; a closed one goes the other way, and the others slide to their new
places in 150 ms. In fullscreen the header goes up fading and the other
windows of the canvas leave by their nearest side but the top; all come back
the same way.

Each screen has a floating header, 8 pixels from the sides and 4 from the top,
with its border like a window's, all in pixel art: the depth and its four
canvases on the left (`P3`, the shown one in `place`, those with windows in
`dim`), the date in `dim` and the time in `text` in the middle, repainted as
each minute starts, and on the right the room of the network indicator, the
battery and the brightness. A pixel of the header is a seventh of its line,
which is 1/45 of the screen's height (24 at 1080 pixels, 48 at 2160), with a
sixth of it above and below. Without its pixel font, it writes in the
`ui.bold` fonts of `/etc/tundra/fonts`, or in `ui`.

The battery and the brightness are read from `/sys` when the kernel says that
something changed there, and each minute for batteries that do not; a computer
without one shows nothing. Each number has its room left of its icon, and
comes down into it for 3 s after its value changes, and for as long as the
battery charges or is at 20 % or less.

The colors come from the theme of libdraw, `/etc/tundra/theme` and
`~/.config/tundra/theme`, each one as `borealis.name` and then `name`; a theme
saved is painted at once. The background is a gradient from `background` at
the top to `background.low`, or `background` 30 % darker, at the bottom.

The drawings of the header are of the toa format:

| Drawing | What |
|---------|------|
| `battery` | `empty` up to 15 %, `low` to 35, `half` to 60, `high` to 85, `full`; `charging` |
| `brightness` | `low` up to 25 %, `half` to 50, `high` to 75, `full` |
| `lid` | `suspend` or `screen`, halfway between the clock and the battery |
| `font` | An animation per character, named as it, and `colon` and `percent` |
| `cells` | `current`, `used` and `empty` |

They are installed in `/usr/share/tundra/borealis/art`, built from
`data/art/*.toas` by the `toa` command of tundra-libtoa; one of the same name
in `~/.config/tundra/borealis/art` goes instead. A drawing missing or broken
leaves its place empty and says why.

Holes are filled with pixel art: an empty canvas, the places beside windows
that no window takes, and the place of a fixed program that fell. Each kind
has its drawings, in `empty`, `free` and `fallen` under those directories of
drawings. A hole takes, at random, one of those of its kind that, at the
largest whole scale that fits it, cover at least 4/5 of what the best one
covers, and keeps it while it keeps its size. The scene scales the drawing,
centred, fades in for 150 ms, and its first animation plays only while it is
seen. The drawings
that come with borealis are for development: a frame with a letter that
blinks, `E`, `F` or a red `!`.

Super + Esc fades the desktop to the theme's plain background in 200 ms and
then starts `/usr/libexec/tundra-icegate/screen lock`, the only program
besides a fixed one with the `lock` privilege that sees `ext-session-lock-v1`.
Closing the lid or going to sleep cuts to the background at once, and starts it
with `ICEGATE_NOW=1`, without its `in`. The session counts as locked once the
background covers it: the lock has the keyboard and no shortcut works but the
consoles. On unlocking, the background fades back to the desktop in 200 ms. If
the lock dies without unlocking, the session stays covered and borealis starts
it again. Without tundra-icegate installed, nothing locks and the lid suspends
at once.

borealis takes the lid from logind with an inhibitor, `logind.conf` is left
as it is. Each session starts in suspend: closing the lid locks, and once the
lock is shown asks logind to suspend. With Super + S, closing it only turns off
the inner screen, and locks too when no other screen is on; opening it turns
the inner screen on. A sleep asked from elsewhere waits, with a delay
inhibitor, until the lock is shown. Without the system bus, or inside another
compositor, the lid is left to logind.

borealis starts `/usr/bin/tundra-flare` with the session, and again if it dies,
the same three times in 10 s as a fixed program. Only that connection sees
`zwlr_layer_shell_v1` and `tundra_flare_v1`: it draws above everything, the lock
included, is told by `tundra_flare_v1` of Super + A and of the lock, and gets
the keyboard while one of its surfaces asks for it and the session is not
locked. Its notices go 8 pixels under the header, in a strip that reaches the
right edge of the screen; flare keeps them 8 pixels from it, under the header,
and slides them in and out across that edge. flare says where each notice is,
and borealis draws its border with the wheel of the windows, brighter while it
has the keyboard, and blinking when flare asks.

Still to come: volume in the header and captures.

## Configuration

The files of `$XDG_CONFIG_HOME/tundra/borealis`, or the same under
`~/.config`; `borders` and `cursor` are read again when saved. A wrong one is
reported and the defaults stay.

`borders` turns the wheel of the borders (DR-276):

```
animate = active
turn = 35
fps = 15
idle = 10
colors = f4dcf4 dcb2ec b07fdb 7a4cb5
focused = 125
unfocused = 55
battery = 20
```

`animate` is `off`, `active` (it turns while the keys or the pointer were used
within `idle` seconds), `always` or `ac` (always, but on battery as `active`).
`turn` is the seconds of a whole turn, `fps` its frames per second, `colors` 2
to 8 RGBs or names of the theme. `focused` and `unfocused` go from 0 to 200:
up to 100 the color over the background, beyond it towards white. Under
`battery` percent it does not turn.

`cursor` sets the cursor (DR-283):

```
fill = cursor
outline = cursor.outline
```

Black with a white edge by default, as names of the theme or RGBs. The shapes
are polygons in `cursor.shapes` of the directories of drawings: `arrow`,
`text`, `hand` and `wait`, painted at 1/45 of the height of the screen under
the pointer. Programs ask for them by name with `cursor-shape-v1`. With
`style = png` and `dir = /a/folder`, `arrow.png`, `text.png`, `hand.png` and
`wait.png` of that folder go instead, scaled to that height, each with its hot
point as `arrow = 3 2`; a shape without its PNG stays vector.

`windows` says which programs prefer a vertical place, in the format of
ADR-033. A program not listed is horizontal:

```
v = org.example.tall
h = frost
```

`screens` says how two screens start:

```
mode = extended
second = left
```

`mirror` shows the same canvas on both; `right` puts the second screen on the
right. `tundra-borealis screens` changes the mode of the running borealis, and
without a mode it prints the current one.

### Fixed canvases

`/etc/tundra/borealis/canvas-HD`, owned by root and writable by no one else,
makes canvas HD fixed (ADR-036, DR-126). One block per program:

```
recursos {
	command = "frost -e btop"
	place = 50 0
	size = 50 50
	level = 1
	privileges = none
}
```

`place` and `size` are whole percents of the canvas. `level` goes from 0 to 9,
0 by default; a higher one covers what lies under it, and two programs on one
level cannot overlap. `privileges` is `none` or a comma separated list of
`overlay`, `capture`, `virtual-input`, `window-control` and `lock`.

Only the program started from the file gets its privileges, not the ones it
starts in turn: any other client never sees the screen capture, the virtual
keyboard and pointer, or the other privileged globals. A program that dies is
started again; after three deaths within 10 s its place is covered. A canvas
whose file is wrong stays a working one, and at least one of the 16 always
does.

## Tests

```
make check-unit
make check
```

`check` runs the compositor without a screen (`WLR_BACKENDS=headless`), drawing
in software, and needs no privileges.
