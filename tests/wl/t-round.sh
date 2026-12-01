. tests/wl/lib.sh

if ! start; then
	not_ok "starts"
	finish
	exit 1
fi

id_of() {
	windows | awk -v a="$1" '$3 == a { print $2 }'
}

corner() {
	ask corner "$(id_of "$1")" | awk '$1 == "corner"'
}

color() {
	ask colors | awk -v k="$1" '{ for (i = 1; i < NF; i++) if ($i == k) print $(i + 1) }'
}

open a
wait_count 1
wait_settled 1
w=$(($(field a 8) + 2 * 2))
h=$(($(field a 9) + 2 * 2))
check "the four corners of a window are round" sh -c \
	"$ASK corner $(id_of a) | grep -q 'shown=4 br=$((w - 8)),$((h - 8)) '"
check "outside the arc, the background" sh -c \
	"$ASK corner $(id_of a) | grep -q 'outside=$(color background) '"
check "the arc of the focused one, in the focus color" sh -c \
	"$ASK corner $(id_of a) | grep -q 'line=$(color focus)\$'"

open b
wait_settled 2
check "the others, in the border color" sh -c \
	"$ASK corner $(id_of a) | grep -q 'line=$(color border)\$' ||
	 $ASK corner $(id_of b) | grep -q 'line=$(color border)\$'"

chord 125 33
sleep 0.3
check "a fullscreen window is square" sh -c \
	"$ASK corner $(id_of "$(focused)") | grep -q 'shown=0 '"
chord 125 33
sleep 0.3

open p dialog=200x100
wait_window p-dialog
check "a dialog is square" sh -c \
	"$ASK corner $(id_of p-dialog) | grep -q 'shown=0 '"

finish

