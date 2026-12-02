. tests/wl/lib.sh

export TUNDRA_BOREALIS_SLOW=20

if ! start; then
	not_ok "starts"
	finish
	exit 1
fi

shown() {
	ask motion | awk '$1 == "canvas" { print $2, $3, $4 }' | sort | tr '\n' ' ' | sed 's/ $//'
}

busy() {
	ask motion | awk '$1 == "motion" { print $7 }'
}

settled() {
	i=0
	until [ "$(busy)" = 0 ] || [ "$i" -gt 80 ]; do
		i=$((i + 1))
		sleep 0.1
	done
	[ "$(busy)" = 0 ]
}

x_of() {
	ask motion | awk -v c="$1" '$1 == "canvas" && $2 == c { print $3 }'
}

y_of() {
	ask motion | awk -v c="$1" '$1 == "canvas" && $2 == c { print $4 }'
}

check "at rest, only the canvas in view" [ "$(shown)" = "11 0 0" ]

chord 125 38
check "a key moves the focus at once" [ "$(canvas)" = 21 ]
sleep 0.1
check "the old canvas leaves to the left" [ "$(x_of 11)" -lt 0 ]
check "the new one comes from the right" [ "$(x_of 21)" -gt 0 ]
gap=$(ask motion | awk '$1 == "canvas" { x[$2] = $3 } END { print x[21] - x[11] }')
check "side by side" [ "$gap" -ge 1279 -a "$gap" -le 1281 ]
check "and settles alone in its place" settled
check "at 0 0" [ "$(shown)" = "21 0 0" ]

chord 125 36
sleep 0.1
check "deeper comes from below" [ "$(y_of 22)" -gt 0 ]
check "the old one leaves upwards" [ "$(y_of 21)" -lt 0 ]
chord 125 37
check "a key during a slide acts at once" [ "$(canvas)" = 21 ]
sleep 0.1
check "and the slide turns back from where it was" [ "$(y_of 21)" -lt 0 ]
settled

chord 125 35
settled
chord 125 35
check "at the left edge the canvas does not change" [ "$(canvas)" = 11 ]
sleep 0.5
check "it leans the way it would go" [ "$(x_of 11)" -gt 0 ]
check "with no other canvas" [ "$(shown | wc -w)" -eq 3 ]
check "and comes back" settled
check "to its place" [ "$(shown)" = "11 0 0" ]

ask swipe-begin 3 >/dev/null
ask swipe-move 3 100 0 >/dev/null
check "three fingers right move the canvas with them" [ "$(x_of 11)" -eq -200 ]
check "the next one beside it" [ "$(x_of 21)" -eq 1080 ]
ask swipe-end 3 >/dev/null
check "let go past the threshold, it goes on" [ "$(canvas)" = 21 ]
check "from where the fingers left it" [ "$(x_of 21)" -le 1080 ]
settled

ask swipe-begin 3 >/dev/null
ask swipe-move 3 -10 0 >/dev/null
ask swipe-move 3 -10 0 >/dev/null
check "a short swipe moves it a little" [ "$(x_of 21)" -eq 40 ]
ask swipe-end 3 >/dev/null
check "let go, it stays on its canvas" [ "$(canvas)" = 21 ]
check "and settles back" settled
check "in its place" [ "$(shown)" = "21 0 0" ]

ask swipe-begin 3 >/dev/null
ask swipe-move 3 0 100 >/dev/null
check "towards no canvas, it gives only a little" [ "$(y_of 21)" -eq 50 ]
ask swipe-end 3 >/dev/null
settled

super_digits 4 4
sleep 0.1
check "a jump slides towards the destination" \
	sh -c "[ \"\$($ASK motion | awk '\$1 == \"canvas\" && \$2 == 44 { print (\$3 > 0 && \$4 > 0) }')\" = 1 ]"
settled
check "stops cleanly" stop
finish
