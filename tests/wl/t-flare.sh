. tests/wl/lib.sh

STUB=$ROOT/build/test/tools/flare-stub
export TUNDRA_BOREALIS_FLARE="$STUB >>$WORK/flare.out"
LOCKER=$ROOT/build/test/tools/locker
export TUNDRA_BOREALIS_LOCK="$LOCKER 1500 >>$WORK/lock.out"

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
check "its notices go 8 px under the header, its right edge with the header's" \
	sh -c "$ASK flare | grep -q ' at 1272 38\$'"
"$CLIENT" list >"$WORK/list" 2>&1 &
CLIENTS="$CLIENTS $!"
sleep 0.5
refute "no other program sees them" \
	grep -q "zwlr_layer_shell_v1\|tundra_flare_v1" "$WORK/list"
check "flare is told the session is open" grep -qx "locked 0" "$WORK/flare.out"

chord 125 30
check "Super + A reaches flare" waits grep -qx attend "$WORK/flare.out"
check "which takes the keyboard when it asks for it" \
	waits flare "client=1 bound=1 surfaces=1 keyboard=1"
ask key 2 down >/dev/null
ask key 2 up >/dev/null
check "and gets the keys" waits grep -qx "key 2" "$WORK/flare.out"
ask key 1 down >/dev/null
ask key 1 up >/dev/null
check "until it lets go" waits flare "client=1 bound=1 surfaces=1 keyboard=0"

chord 125 1
check "locking tells flare" waits grep -qx "locked 1" "$WORK/flare.out"
chord 125 30
check "over the lock it never takes the keyboard" \
	sh -c "sleep 0.5; ! $ASK flare | grep -q keyboard=1"
waits grep -q unlocked "$WORK/lock.out"

pkill -x flare-stub
check "killed, it comes back" waits flare "client=1 bound=1 surfaces=1 keyboard=0 runs=2"

finish

