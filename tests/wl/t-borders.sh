. tests/wl/lib.sh

mkdir -p "$XDG_CONFIG_HOME/tundra/borealis"
CONF=$XDG_CONFIG_HOME/tundra/borealis/borders
printf 'idle = 1\nturn = 2\nfocused = 100\nunfocused = 30\n' >"$CONF"

if ! start; then
	not_ok "starts"
	finish
	exit 1
fi

field_of() {
	ask borders | tr ' ' '\n' | awk -F= -v k="$1" '$1 == k { print $2 }'
}

waits() {
	i=0
	until "$@" >/dev/null 2>&1 || [ "$i" -gt 50 ]; do
		i=$((i + 1))
		sleep 0.1
	done
	"$@" >/dev/null 2>&1
}

is() {
	[ "$(field_of "$1")" = "$2" ]
}

inten() {
	ask intensity "$1" | awk '$1 == "intensity" { print $3 }'
}

inten_is() {
	[ "$(inten "$1")" = "$2" ]
}

moved() {
	[ "$(field_of rot)" != "$1" ] && [ "$(field_of sample)" != "$2" ]
}

both() {
	inten_is "$1" 100 && inten_is "$2" "$3"
}

dipped() {
	[ "$1" -lt 100 ] && inten_is "$2" 100
}

open a
open b
wait_settled 2
id_a=$(windows | awk '$3 == "a" { print $2 }')
id_b=$(windows | awk '$3 == "b" { print $2 }')

check "the borders read their file: active, idle 1 s" is animate active
ask key 30 down >/dev/null
ask key 30 up >/dev/null
check "a key sets the wheel turning" waits is turning 1
r0=$(field_of rot)
s0=$(field_of sample)
sleep 0.6
ask key 30 down >/dev/null
ask key 30 up >/dev/null
check "and it turns, and the border changes color with it" moved "$r0" "$s0"
check "after the idle seconds it stops" waits is turning 0

f=$(field_of window)
other=$id_a
[ "$f" = "$id_a" ] && other=$id_b
check "the focused border at full, the other dimmed" both "$f" "$other" 30
chord 125 15
mid=$(inten "$other")
sleep 0.25
check "the focus changes over a short time" dipped "$mid" "$other"

printf 'animate = off\nfps = 30\nfocused = 100\nunfocused = 50\n' >"$CONF"
check "the file is read again when saved" waits is fps 30
waits is turning 0
ask key 30 down >/dev/null
ask key 30 up >/dev/null
sleep 0.3
check "off: no key turns it" is turning 0
check "and the dimmed border follows the new intensity" waits inten_is "$f" 50

printf 'fps = 0\n' >"$CONF"
check "a wrong file leaves the defaults" waits is fps 15
check "SIGTERM ends it with status 0" stop
finish
