. tests/wl/lib.sh

if ! start; then
	not_ok "starts"
	finish
	exit 1
fi

cursor() {
	ask cursor | awk '$1 == "cursor"'
}

field_c() {
	cursor | tr ' ' '\n' | awk -v k="$1" 'f { print; exit } $0 == k { f = 1 }'
}

shape_is() {
	[ "$(cursor | cut -d' ' -f2)" = "$1" ]
}

waits() {
	i=0
	until "$@" || [ "$i" -gt 50 ]; do
		i=$((i + 1))
		sleep 0.1
	done
	"$@"
}

open a
wait_window a
ask move 2 700 >/dev/null
ask move 4 700 >/dev/null
check "over borealis, the arrow" shape_is arrow
check "a 45th of the screen's height: 16 on 720" [ "$(field_c size)" = 16 ]
check "black, with a white edge, without a theme" \
	[ "$(field_c fill)" = ff000000 ]
check "filled" [ "$(field_c painted)" -gt 20 ]

move_to a
ask cursor-shape text >/dev/null
check "a program asks for text, and gets the text shape" shape_is text
ask cursor-shape pointer >/dev/null
check "for a link, the hand" shape_is hand
ask cursor-shape progress >/dev/null
check "busy, the wait" shape_is wait
ask cursor-shape ew-resize >/dev/null
check "anything else, the arrow" shape_is arrow
ask move 4 700 >/dev/null
ask cursor-shape text >/dev/null
check "a program without the pointer cannot change it" shape_is arrow

mkdir -p "$XDG_CONFIG_HOME/tundra/borealis"
printf 'fill = ff0000\n' >"$XDG_CONFIG_HOME/tundra/borealis/cursor"
fill_is() {
	[ "$(field_c fill)" = "$1" ] && [ "$(field_c painted)" -gt 20 ]
}
check "the file cursor is read again when saved" waits fill_is ffff0000

mkdir -p "$WORK/cur"
printf '%s' 'iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAYAAADED76LAAAAFklEQVR4nGP8z8DwnwEPYMInOXwUAAASWwIOH0pJXQAAAABJRU5ErkJggg==' |
	base64 -d >"$WORK/cur/arrow.png"
printf 'style = png\ndir = %s\narrow = 0 0\n' "$WORK/cur" \
	>"$XDG_CONFIG_HOME/tundra/borealis/cursor"
png_on() {
	[ "$(field_c png)" = 1 ] && [ "$(field_c box)" = 16 ]
}
check "a PNG of its own, at the size of the screen" waits png_on
printf 'style = png\n' >"$XDG_CONFIG_HOME/tundra/borealis/cursor"
vector_again() {
	[ "$(field_c png)" = 0 ]
}
check "a wrong file leaves the vector cursor" waits vector_again
check "and says why" grep -q '^cursor: style png without dir' "$WORK/borealis.log"
check "stops cleanly" stop
finish
