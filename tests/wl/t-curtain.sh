. tests/wl/lib.sh

LOCKER=$ROOT/build/test/tools/locker
for how in fade now; do
	cat >"$WORK/lock-$how" <<EOS
#!/bin/sh
echo $how >>$WORK/lock.how
exec $LOCKER 1500 >>$WORK/lock.out
EOS
	chmod 755 "$WORK/lock-$how"
done
export TUNDRA_BOREALIS_LOCK="$WORK/lock-fade"
export TUNDRA_BOREALIS_LOCK_NOW="$WORK/lock-now"
export TUNDRA_BOREALIS_SLOW_CURTAIN=10

if ! start; then
	not_ok "starts"
	finish
	exit 1
fi

curtain() {
	ask curtain | awk '$1 == "curtain" { print $2 }'
}

field_k() {
	ask curtain | tr ' ' '\n' | awk -v k="$1" 'f { print; exit } $0 == k { f = 1 }'
}

away() {
	ask head-away | awk '$1 == "head-away" { print $2 }'
}

waits() {
	i=0
	until "$@" || [ "$i" -gt 80 ]; do
		i=$((i + 1))
		sleep 0.1
	done
	"$@"
}

clear_now() { [ "$(curtain)" = 0 ]; }
covered() { [ "$(curtain)" = 100 ]; }
head_home() { [ "$(away)" = 0 ]; }
locker_up() { [ "$(field_k locker)" = 1 ]; }
unlocked() { [ "$(field_k locked)" = 0 ]; }

check "the session starts under the plain color" [ "$(curtain)" -gt 50 ]
check "with the header up, out of sight" [ "$(away)" = 100 ]
chord 125 38
check "the keys work from the start" [ "$(canvas)" = 21 ]
chord 125 35
check "the color fades to the gradient" waits clear_now
check "the header waits for it" [ "$(away)" -gt 50 ]
check "and then comes down" waits head_home

chord 125 1
sleep 0.5
check "Super + Esc fades the desktop to the color" \
	[ "$(curtain)" -gt 0 -a "$(curtain)" -lt 100 ]
check "the session counts as locked at once" [ "$(field_k locked)" = 1 ]
check "but not yet shown" [ "$(field_k shown)" = 0 ]
refute "the lock screen waits for the color" test -e "$WORK/lock.how"
check "once covered, it is shown" waits covered
check "and the lock screen starts, with its in" waits locker_up
check "the lock was the faded one" grep -qx fade "$WORK/lock.how"
check "when it unlocks" waits unlocked
check "the color fades back to the desktop" waits clear_now

rm -f "$WORK/lock.how"
ask lid close >/dev/null
check "closing the lid cuts to the color at once" covered
check "shown at once" [ "$(field_k shown)" = 1 ]
check "and the lock screen goes without its in" \
	waits grep -qx now "$WORK/lock.how"
ask lid open >/dev/null
waits unlocked
waits clear_now

kill -TERM "$PID"
sleep 0.5
check "on leaving, the desktop fades to the color first" kill -0 "$PID"
wait "$PID"
check "and borealis ends with 0" [ $? -eq 0 ]
PID=
finish
