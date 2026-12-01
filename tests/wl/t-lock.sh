. tests/wl/lib.sh

LOCKER=$ROOT/build/test/tools/locker
cat >"$WORK/lock" <<EOS
#!/bin/sh
echo run >>$WORK/lock.runs
if [ -e $WORK/die ]; then
	rm -f $WORK/die
	exec $LOCKER 400 die >>$WORK/lock.out
fi
exec $LOCKER 1500 >>$WORK/lock.out
EOS
chmod 755 "$WORK/lock"
export TUNDRA_BOREALIS_LOCK="$WORK/lock"
export TUNDRA_BOREALIS_TERMINAL="touch $WORK/terminal"

if ! start; then
	not_ok "starts"
	finish
	exit 1
fi

"$CLIENT" list >"$WORK/list.normal" 2>&1 &
CLIENTS="$CLIENTS $!"
"$CLIENT" window under >/dev/null 2>&1 &
CLIENTS="$CLIENTS $!"
sleep 0.5
refute "a client of its own does not see the lock" \
	grep -q '^global ext_session_lock_manager_v1$' "$WORK/list.normal"

state() {
	ask lock | grep -q "^lock $1\$"
}

waits() {
	i=0
	until "$@" || [ "$i" -gt 60 ]; do
		i=$((i + 1))
		sleep 0.1
	done
	"$@"
}

super() {
	ask key 125 down >/dev/null
	ask key "$1" down >/dev/null
	ask key "$1" up >/dev/null
	ask key 125 up >/dev/null
}

super 1
check "Super + Esc starts the lock, which locks" \
	waits grep -q '^locked$' "$WORK/lock.out"
check "the lock has the keyboard" state "locked=1 client=1 keyboard=1"
super 20
sleep 0.3
refute "no shortcut works while locked" test -e "$WORK/terminal"
check "unlocking gives the session back" waits state "locked=0 client=0 keyboard=0"
check "and its window gets the keyboard back" sh -c \
	"$ASK focus | grep -q under"

touch "$WORK/die"
super 1
check "a lock that dies" waits grep -q '^dying$' "$WORK/lock.out"
check "leaves the session covered" state "locked=1 client=0 keyboard=0"
check "and borealis starts it again" waits sh -c \
	"[ \$(wc -l <$WORK/lock.runs) -eq 3 ]"
check "until it unlocks" waits state "locked=0 client=0 keyboard=0"

finish

