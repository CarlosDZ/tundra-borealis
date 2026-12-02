. tests/wl/lib.sh

STUB=$ROOT/build/test/tools/flare-stub
export TUNDRA_BOREALIS_FLARE="$STUB >>$WORK/flare.out"
LOCKER=$ROOT/build/test/tools/locker
export TUNDRA_BOREALIS_LOCK="$LOCKER 1500 >>$WORK/lock.out"
export FLARE_STUB_CARDS="0 0 200 28 0, 0 32 200 28 2"

if ! start; then
	not_ok "starts"
	finish
	exit 1
fi

flare() {
	ask flare | grep -q "^flare $1"
}

waits() {
	i=0
	until "$@" >/dev/null 2>&1 || [ "$i" -gt 50 ]; do
		i=$((i + 1))
		sleep 0.1
	done
	"$@" >/dev/null 2>&1
}

check "borealis starts flare, which may draw above everything" \
	waits flare "client=1 bound=1 surfaces=1 keyboard=0 runs=1"
check "it sees both protocols" grep -q "^shell 1" "$WORK/flare.out"
check "its notices go 8 px under the header, up to the edge of the screen" \
	sh -c "$ASK flare | grep -q ' at 1280 38\$'"
"$CLIENT" list >"$WORK/list" 2>&1 &
CLIENTS="$CLIENTS $!"
sleep 0.5
refute "no other program sees them" \
	grep -q "zwlr_layer_shell_v1\|tundra_flare_v1" "$WORK/list"
check "flare is told the session is open" grep -qx "locked 0" "$WORK/flare.out"
check "and the line of the header" waits grep -qx "line 16" "$WORK/flare.out"

cards() {
	ask cards | awk '$1 == "card" { print $3, $4, $5, $6, $7 }' | tr '\n' ' '
}

card_dark() {
	ask cards | awk -v i="$1" '$1 == "card" && $2 == i { print $8 }'
}

check "borealis rings each card where flare says, dim without focus" \
	[ "$(cards)" = "1080 38 200 28 55 1080 70 200 28 55 " ]
d1=$(card_dark 1)
sleep 0.6
check "a card that blinks goes dark and back" [ "$(card_dark 1)" != "$d1" ]
check "the others stay lit" [ "$(card_dark 0)" = 0 ]

open a
wait_window a
win=$(windows | awk '$3 == "a" { print $2 }')
win_in() {
	[ "$(ask intensity "$win" | awk '$1 == "intensity" { print $3 }')" = "$1" ]
}
check "the window has the focus" waits win_in 125

chord 125 30
check "Super + A reaches flare" waits grep -qx attend "$WORK/flare.out"
check "which takes the keyboard when it asks for it" \
	waits flare "client=1 bound=1 surfaces=1 keyboard=1"
card_in() {
	[ "$(ask cards | awk '$1 == "card" && $2 == 0 { print $7 }')" = "$1" ]
}
check "its card shines like a window with the focus" waits card_in 125
check "and the window goes dim" waits win_in 55
ask key 2 down >/dev/null
ask key 2 up >/dev/null
check "and gets the keys" waits grep -qx "key 2" "$WORK/flare.out"
ask key 1 down >/dev/null
ask key 1 up >/dev/null
check "until it lets go" waits flare "client=1 bound=1 surfaces=1 keyboard=0"
check "and the window shines again" waits win_in 125

chord 125 1
check "locking tells flare" waits grep -qx "locked 1" "$WORK/flare.out"
chord 125 30
check "over the lock it never takes the keyboard" \
	sh -c "sleep 0.5; ! $ASK flare | grep -q keyboard=1"
waits grep -q unlocked "$WORK/lock.out"

pkill -x flare-stub
check "killed, it comes back" waits flare "client=1 bound=1 surfaces=1 keyboard=0 runs=2"

finish

