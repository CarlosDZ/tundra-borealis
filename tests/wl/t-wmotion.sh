. tests/wl/lib.sh

export TUNDRA_BOREALIS_SLOW=20

if ! start; then
	not_ok "starts"
	finish
	exit 1
fi

moving() {
	ask moving | awk -v a="$1" '$1 == "moving" && $2 == a { print $3, $4, $5, $6, $7 }'
}

veil() {
	moving "$1" | cut -d' ' -f5
}

ghosts() {
	ask moving | awk '$1 == "ghosts" { print $2 }'
}

in_place() {
	set -- $(moving "$1")
	[ "$1" = "$3" ] && [ "$2" = "$4" ]
}

waits() {
	i=0
	until "$@" || [ "$i" -gt 80 ]; do
		i=$((i + 1))
		sleep 0.1
	done
	"$@"
}

clear_of() {
	[ "$(veil "$1")" = 0 ]
}

no_ghosts() {
	[ "$(ghosts)" = 0 ]
}

open a
wait_window a
check "a new window starts under a veil of the background" [ "$(veil a)" -gt 50 ]
check "which clears" waits clear_of a
check "a window placed for the first time does not slide" in_place a

open b
wait_window b
sleep 0.3
set -- $(moving a)
check "a is on its way" [ "$1 $2" != "$3 $4" ]
check "the size is not animated, only the place" settled 2
check "and gets there" waits in_place a

move_to b
chord 125 14
check "a window closed leaves a fading copy" waits sh -c "[ \"\$($ASK moving | awk '\$1 == \"ghosts\" { print \$2 }')\" = 1 ]"
check "the copy goes" waits no_ghosts
check "and a slides back to fill the canvas" waits in_place a

head_is() {
	[ "$(ask head-away | awk '$1 == "head-away" { print $2, $3 }')" = "$1 $2" ]
}

gone() {
	set -- $(moving "$1")
	[ "$1" -ge 1280 ] || [ "$2" -ge 720 ] || [ "$1" -le -300 ]
}

open c
wait_window c
waits clear_of c
waits in_place a
move_to a
chord 125 33
sleep 0.2
check "fullscreen, the window shows under a veil" [ "$(veil a)" -gt 50 ]
check "the header leaves upwards, fading" waits head_is 100 -26
check "the other window leaves by its nearest side, never the top" waits gone c
chord 125 33
sleep 0.2
check "back, the window comes to its place under a veil" [ "$(veil a)" -gt 50 ]
check "the header comes down again" waits head_is 0 4
check "and the other window comes back" waits in_place c
check "stops cleanly" stop
finish
