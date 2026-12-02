. tests/wl/lib.sh

export TUNDRA_BOREALIS_TERMINAL="touch $WORK/terminal"
"$BOREALIS" --entry "$CLIENT" window entry >"$WORK/borealis.out" \
	2>"$WORK/borealis.log" &
PID=$!
i=0
while [ ! -S "$WORK/borealis-test" ] && [ $i -lt 50 ]; do
	i=$((i + 1))
	sleep 0.1
done
sleep 0.5
check "the entry mode shows its program" sh -c "$ASK windows | grep -q entry"
refute "and no pixel art in the empty canvases" sh -c "$ASK fills | grep -q '^fill '"
refute "with no header" sh -c "$ASK header | grep -q '^header '"
check "and the background flat, with no gradient" \
	[ "$(ask background | awk '$1 == "background" { print $2, $3, $4 }')" = "ff141a1e ff141a1e ff141a1e" ]
ask key 125 down >/dev/null
ask key 20 down >/dev/null
ask key 20 up >/dev/null
ask key 125 up >/dev/null
sleep 0.3
refute "and no shortcuts" test -e "$WORK/terminal"
kill $(pgrep -f "$CLIENT window entry") 2>/dev/null
i=0
while kill -0 "$PID" 2>/dev/null && [ $i -lt 50 ]; do
	i=$((i + 1))
	sleep 0.1
done
refute "it ends when its program ends" kill -0 "$PID"
wait "$PID"
check "with 0" test "$?" = 0

rm -f "$WORK/borealis-test"
"$BOREALIS" --entry "$ROOT/build/test/tools/locker" 1200 \
	>"$WORK/locker.out" 2>"$WORK/borealis.log" &
PID=$!
i=0
while [ ! -S "$WORK/borealis-test" ] && [ $i -lt 50 ]; do
	i=$((i + 1))
	sleep 0.1
done
sleep 0.5
check "its program may lock, as the login does, with a surface on each screen" \
	sh -c "$ASK lock | grep -q 'locked=1 client=1 keyboard=1'"
i=0
while kill -0 "$PID" 2>/dev/null && [ $i -lt 50 ]; do
	i=$((i + 1))
	sleep 0.1
done
refute "and borealis ends with it" kill -0 "$PID"
PID=
finish

