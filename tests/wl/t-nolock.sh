. tests/wl/lib.sh

export TUNDRA_BOREALIS_LOCK="$WORK/none lock"

if ! start; then
	not_ok "starts"
	finish
	exit 1
fi

chord 125 1
sleep 0.3
check "without a lock screen, Super + Esc leaves the session open" sh -c \
	"$ASK lock | grep -q 'locked=0'"
check "and says why" grep -q "no lock screen" "$WORK/borealis.log"
ask lid close >/dev/null
sleep 0.3
check "the lid suspends at once" sh -c "$ASK power | grep -q 'suspends=1 '"
ask sleep going >/dev/null
sleep 0.3
check "and a sleep from elsewhere is let go" sh -c \
	"$ASK power | grep -q 'releases=1'"

finish

