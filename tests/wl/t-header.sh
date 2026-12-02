. tests/wl/lib.sh

FONT=/usr/share/fonts/TTF/DejaVuSansMono.ttf
mkdir -p "$HOME/.config/tundra"
[ -e "$FONT" ] && printf 'ui = %s\n' "$FONT" >"$HOME/.config/tundra/fonts"

if ! start; then
	not_ok "starts"
	finish
	exit 1
fi

header() {
	ask header | awk -F '\t' -v r="$1" -v f="${2:-1}" '$1 ~ "^header " r " " { print $f }'
}

check "a 1280x720 screen has a floating header 26 high, for a line of 16" \
	[ "$(header main | cut -d' ' -f3-8)" = "8 4 1264 26 16 1" ]
check "it shows the depth" [ "$(header main 2)" = "P1" ]
check "written with the pixel font" [ "$(header main | cut -d' ' -f9)" = font ]
check "and its four cells, the first lit, none with windows" \
	[ "$(header main 4)" = 10 ]
check "its border shows the wheel, dimmed like a window without focus" \
	[ "$(ask nums | awk '$1 == "nums" { print $(NF - 1), $NF }')" = "1 55" ]
either() {
	[ "$1" = "$2" ] || [ "$1" = "$3" ]
}

before=$(date '+%Y-%m-%d  %H:%M')
shown=$(header main 3)
after=$(date '+%Y-%m-%d  %H:%M')
check "and the date and time, in ISO 8601" either "$shown" "$before" "$after"

open a
wait_window a
check "a window lies 8 px below the header" [ "$(field a 7)" -ge 38 ]
check "its canvas cell turns dimmer, not empty" [ "$(header main 4)" = 11 ]
super_digits 2 1
check "going to 21 lights the second cell" [ "$(header main 4)" = 21 ]
super_digits 1 2
check "going to 12 changes the depth, and the cells with it" \
	[ "$(header main 2) $(header main 4)" = "P2 10" ]
super_digits 1 1

check "without a theme, the colors of Tundra" \
	[ "$(ask colors | awk '$1 == "colors" { print $5 }')" = ff1f2529 ]
check "the header is painted in them" [ "$(pixel 0 0)" = ff1f2529 ]
check "the background runs down from background to a darker one" \
	[ "$(ask background | awk '$1 == "background" { print $2, $4 }')" = "ff141a1e ff0e1215" ]
check "smoothly" sh -c "$ASK background | awk '\$1 == \"background\" && \$3 != \$2 && \$3 != \$4 { ok = 1 } END { exit !ok }'"
if [ -e "$FONT" ]; then
	check "it writes the place on the left" [ "$(ink 0 200)" -gt 0 ]
	check "and the clock in the middle" [ "$(ink 540 200)" -gt 0 ]
	check "and nothing else yet on the right" [ "$(ink 1000 280)" -eq 0 ]
else
	printf '# no %s: the text is not checked\n' "$FONT"
fi

themed() {
	i=0
	until [ "$(pixel 0 0)" = "$1" ]; do
		i=$((i + 1))
		[ "$i" -gt 50 ] && return 1
		sleep 0.1
	done
}

printf 'surface = 123456\n' >"$HOME/.config/tundra/theme"
check "a theme saved is painted without a restart" themed ff123456
printf 'surface = 123456\nborealis.surface = 654321\n' >"$HOME/.config/tundra/theme"
check "borealis.surface goes before surface" themed ff654321
printf 'surface = 1234\n' >"$HOME/.config/tundra/theme"
sleep 0.3
check "a broken theme keeps the colors" [ "$(pixel 0 0)" = ff654321 ]
check "and says why" grep -q '^theme: .*theme:1:' "$WORK/borealis.log"

super_digits 1 1
chord 125 33
check "a fullscreen window covers the header" [ "$(box a)" = "0 0 1280 720" ]
chord 125 33

check "stops cleanly" stop

BOLD=/usr/share/fonts/TTF/DejaVuSansMono-Bold.ttf
if [ -e "$FONT" ] && [ -e "$BOLD" ]; then
	printf 'ui = %s\nui.bold = %s\n' "$FONT" "$BOLD" >"$HOME/.config/tundra/fonts"
	mkdir -p "$XDG_CONFIG_HOME/tundra/borealis/art"
	printf 'not a toa\n' >"$XDG_CONFIG_HOME/tundra/borealis/art/font.toa"
	check "starts again with a broken pixel font" start
	check "the header falls back to ui.bold" \
		[ "$(header main | cut -d' ' -f9)" = ui.bold ]
	check "and still shows the place" [ "$(ink 0 200)" -gt 0 ]
	check "stops cleanly" stop
	printf 'ui = %s\nui.bold = /nonexistent.ttf\n' "$FONT" \
		>"$HOME/.config/tundra/fonts"
	check "starts again with no font of ui.bold" start
	check "the header takes ui" [ "$(header main | cut -d' ' -f9)" = ui ]
	check "stops cleanly" stop
else
	printf '# no %s or %s: ui.bold is not checked\n' "$FONT" "$BOLD"
fi
finish
