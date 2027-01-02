#!/bin/bash
# The whole engine self-test: every group, in two processes, so that it is done sooner on a build Mac. Nothing is left out.
#
#   scripts/self-test-all.sh <TonkoriSelfTest> [selftest.txt]
#
# The build Mac has three cores, and most of the self-test uses one. Most groups run in the first process, one after the other, as
# they always did. The groups in BESIDE run in a second one: they calculate or draw, and measure no speed. It begins after the
# groups that measure what the immersive renderer costs (START is the first header after them), and where speed is measured again
# (groups 202 and 229) the first process waits until it is alone.
#
# It passes only when every process says ALL PASS and every group that was left to the second one did run there.
set -u
T=$1; OUT=${2:-selftest.txt}
BESIDE=(${TONKORI_SETS:-241 118,250,251,255})       # one process after the other: 241 measures its own memory, so it has a process to itself
START=${TONKORI_START:-[90] }
W=$(mktemp -d); BUSY="$W/beside-is-running"; touch "$BUSY" "$W/main.txt"
MARK=.tonkori-self-test-beside

# the engine's device chatter goes, never a test's own line (those start with spaces or "["); line by line, so that the times in
# the job's log are the tests' own (held back in blocks, twelve minutes of four groups once looked like one group's)
quiet() { grep --line-buffered -vE "^(MIDI|Audio|Rebuilding|Wave |Default Wave|Settings file|Creating Default|Cleaning up)"; }

beside() {
  local k=0 set home t0
  until grep -qF -- "$START" "$W/main.txt" || [ -e "$W/main-ended" ]; do sleep 2; done
  for set in "${BESIDE[@]}"; do
    k=$((k + 1)); home="$W/home$k"; mkdir -p "$home/Library/Caches" "$home/tmp"; touch "$home/$MARK"; t0=$SECONDS
    echo "== beside: groups $set begin"
    # a home, settings and temporary files of its own (CFFIXED_USER_HOME is where a Mac looks for the home first)
    HOME="$home" CFFIXED_USER_HOME="$home" TMPDIR="$home/tmp" TONKORI_HOME_MARK="$MARK" TONKORI_ONLY="$set" "$T" 2>&1 | quiet > "$W/beside$k.txt"
    echo "== beside: groups $set ended after $((SECONDS - t0)) s: $(grep -E '^ALL PASS|FAILURE\(S\)$' "$W/beside$k.txt" || echo 'it did not come to its end')"
  done
  rm -f "$BUSY"
}

beside & B=$!
LEAVE=$(IFS=,; echo "${BESIDE[*]}")
TONKORI_LEAVE="$LEAVE" TONKORI_BESIDE="$BUSY" "$T" 2>&1 | quiet | tee "$W/main.txt"
touch "$W/main-ended"; wait "$B"

{ cat "$W/main.txt"; for k in $(seq 1 ${#BESIDE[@]}); do echo; echo "== the self-test beside, groups ${BESIDE[$((k - 1))]}"; cat "$W/beside$k.txt"; done; } > "$OUT"
for k in $(seq 1 ${#BESIDE[@]}); do echo; echo "== the self-test beside, groups ${BESIDE[$((k - 1))]}"; cat "$W/beside$k.txt"; done

bad=0
echo "== failed checks:"; grep -E "^  FAIL" "$OUT" && bad=1 || echo "(none)"
grep -q "^ALL PASS" "$W/main.txt" || { echo "== the first process did not say ALL PASS"; bad=1; }
for k in $(seq 1 ${#BESIDE[@]}); do
  grep -q "^ALL PASS" "$W/beside$k.txt" || { echo "== the one beside, groups ${BESIDE[$((k - 1))]}, did not say ALL PASS"; bad=1; }
  for n in $(echo "${BESIDE[$((k - 1))]}" | tr ',' ' '); do
    grep -qF "[$n] " "$W/beside$k.txt" || { echo "== group $n was left to the one beside, and did not run there"; bad=1; }
    awk -v h="[$n] " 'index($0, h) == 1 { on = 1; next } /^\[[0-9]+\] / { on = 0 } on && /^  PASS/ { ok = 1 } END { exit ! ok }' "$W/beside$k.txt" || { echo "== group $n says nothing that passed"; bad=1; }
  done
done
rm -rf "$W"
exit $bad
