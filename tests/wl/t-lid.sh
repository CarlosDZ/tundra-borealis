. tests/wl/lib.sh

LOCKER=$ROOT/build/test/tools/locker
export TUNDRA_BOREALIS_LOCK="$LOCKER 1200 >>$WORK/lock.out"

if ! start; then
	not_ok "starts"
	finish
	exit 1
fi

power() {
	ask power | grep -q "^power $1\$"
}

waits() {
	i=0
	until "$@" || [ "$i" -gt 60 ]; do
		i=$((i + 1))
		sleep 0.1
	done
	"$@"
}

check "each session starts in suspend" power "mode=suspend suspends=0 releases=0"
ask lid close >/dev/null
check "closing the lid locks first" waits grep -q '^locked$' "$WORK/lock.out"
check "and then asks to suspend" waits power "mode=suspend suspends=1 releases=0"
check "once" sh -c "sleep 0.3; $ASK power | grep -q 'suspends=1 '"
ask lid open >/dev/null
waits grep -q '^unlocked$' "$WORK/lock.out"

ask key 125 down >/dev/null
ask key 31 down >/dev/null
ask key 31 up >/dev/null
ask key 125 up >/dev/null
check "Super + S keeps going with the lid closed" \
	power "mode=screen suspends=1 releases=0"
check "and the header draws it" sh -c "$ASK header | grep -q '^header'"

ask sleep going >/dev/null
check "a sleep from elsewhere locks before it lets go" \
	waits power "mode=screen suspends=1 releases=1"
ask sleep done >/dev/null
check "the lock is up when it comes back" sh -c \
	"$ASK lock | grep -q 'locked=1'"
waits sh -c "$ASK lock | grep -q 'locked=0'"
ask sleep going >/dev/null
sleep 0.3
check "a sleep while unlocked waits for the lock" \
	waits power "mode=screen suspends=1 releases=2"

finish

