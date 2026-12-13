#!/bin/bash
# A load test of an amp-hub node, in steps: for each CODEC and number of talkers,
# more and more calls, each step held for a while. Runs on another machine than
# the hub (it would take the hub's CPU, and the traffic should cross a network).
# One CSV row a step, with what the calls heard and (with --hub-ssh) how busy the
# hub's main loop was. See README.md.
#
#   load-test.sh <host:port/node> [options]
#     --steps "16 32 64 96 128"   numbers of calls (the hub takes 128 at most)
#     --codecs "ulaw opus"        ulaw slin8 slin16 g722 slin48 opus
#     --talkers "1 all"           calls talking at once: a number, or all
#     --seconds 120               each step, after all of its calls are up
#     --rate 10                   calls started a second
#     --procs auto                amp-load processes a step (auto: one a 32 calls)
#     --hub-ssh user@host         reads the hub's "Loop:" lines (AMP_LOOP_STATS=ON) for each step
#     --hub-service amp-hub       its systemd service
#     --pause 15                  seconds between steps
#     --keep-going                don't skip the bigger steps after one that failed
#     --out DIR                   where the results go (default: load-<date>)
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
LOAD="${AMP_LOAD:-$HERE/amp-load}"
[ $# -ge 1 ] && [[ $1 != -* ]] || { sed -n '2,23p' "$0"; exit 2; }
TARGET=$1; shift
STEPS="16 32 64 96 128"; CODECS="ulaw opus"; TALKERS="1 all"; SECONDS_EACH=120; RATE=10
PROCS=auto; HUB_SSH=""; HUB_SERVICE=amp-hub; PAUSE=15; KEEP_GOING=0
OUT="load-$(date +%Y%m%d-%H%M%S)"
while [ $# -gt 0 ]; do
    case $1 in
        --steps) STEPS=$2; shift 2 ;;
        --codecs) CODECS=$2; shift 2 ;;
        --talkers) TALKERS=$2; shift 2 ;;
        --seconds) SECONDS_EACH=$2; shift 2 ;;
        --rate) RATE=$2; shift 2 ;;
        --procs) PROCS=$2; shift 2 ;;
        --hub-ssh) HUB_SSH=$2; shift 2 ;;
        --hub-service) HUB_SERVICE=$2; shift 2 ;;
        --pause) PAUSE=$2; shift 2 ;;
        --keep-going) KEEP_GOING=1; shift ;;
        --out) OUT=$2; shift 2 ;;
        *) echo "Unknown option $1"; exit 2 ;;
    esac
done
[ -x "$LOAD" ] || { echo "No amp-load at $LOAD: run $HERE/build.sh first"; exit 1; }
command -v python3 > /dev/null || { echo "python3 is needed"; exit 1; }
mkdir -p "$OUT"
CSV="$OUT/results.csv"
CORES=$(nproc)
echo "Results in $OUT (results.csv, and a log for each step)"
if [ -n "$HUB_SSH" ]; then
    if ssh -o BatchMode=yes "$HUB_SSH" "journalctl -u $HUB_SERVICE -n 200 -o cat 2>/dev/null || sudo -n journalctl -u $HUB_SERVICE -n 200 -o cat" \
        | grep -q "AMP_LOOP_STATS\|Loop: "; then
        echo "The hub's loop timing comes from $HUB_SSH"
    else
        echo "Note: no \"Loop:\" lines in $HUB_SERVICE's log on $HUB_SSH: set AMP_LOOP_STATS=ON in its settings"
        echo "and restart it, and the ssh user has to be able to read its journal (the adm or systemd-journal group)."
    fi
fi

hub_loop() {  # since until (epoch seconds) -> "busy_avg busy_max slowest_ms over20 late_ms"
    [ -z "$HUB_SSH" ] && { echo "- - - - -"; return; }
    local cmd="journalctl -u $HUB_SERVICE --since @$1 --until @$2 -o cat"
    ssh -o BatchMode=yes "$HUB_SSH" "$cmd 2>/dev/null || sudo -n $cmd" 2>/dev/null | python3 -c '
import re, sys
r = [tuple(map(float, m.groups())) for m in (re.search(
    r"Loop: ([0-9.]+)% busy, passes [0-9.]+ ms on average, slowest ([0-9.]+) ms, ([0-9]+) over 20 ms, "
    r"20 ms tick up to ([0-9.]+) ms late", l) for l in sys.stdin) if m]
if not r: print("- - - - -")
else: print("%.1f %.1f %.1f %d %.1f" % (sum(x[0] for x in r) / len(r), max(x[0] for x in r),
    max(x[1] for x in r), sum(x[2] for x in r), max(x[3] for x in r)))'
}

run_step() {  # codec calls talkers -> 0 if it went well
    local codec=$1 calls=$2 talk=$3 procs=$PROCS
    [ "$procs" = auto ] && procs=$(( (calls + 31) / 32 ))
    (( procs > CORES )) && procs=$CORES
    (( procs > calls )) && procs=$calls
    local total_talkers=$talk
    [ "$talk" = all ] && total_talkers=$calls
    local name="$codec-$calls-calls-$talk-talking"
    local dir="$OUT/$name"
    mkdir -p "$dir"
    echo
    echo "=== $calls calls, $codec, $talk talking, $SECONDS_EACH s ($procs processes)"
    local start=$(date +%s) pids=() p first=0 assigned=0
    for ((p = 0; p < procs; p++)); do
        local n=$(( calls / procs + (p < calls % procs ? 1 : 0) ))
        local own=$(( total_talkers - assigned )); (( own > n )) && own=$n; (( own < 0 )) && own=0
        assigned=$(( assigned + own ))
        "$LOAD" "$TARGET" --calls $n --codec $codec --talkers $own --others-talking $(( total_talkers - own )) \
            --seconds "$SECONDS_EACH" --rate "$(python3 -c "print($RATE / $procs)")" \
            --port-base $(( 5000 + first )) --first-node $(( 1001 + first )) --label "$name" \
            > "$dir/amp-load-$p.log" 2>&1 &
        pids+=($!)
        first=$(( first + n ))
    done
    for p in "${pids[@]}"; do wait $p; done
    local end=$(date +%s)
    # (the hub's last "Loop:" line of the step comes up to 10 s after it)
    sleep 3
    local hub; hub=$(hub_loop "$start" "$(( end + 1 ))")
    python3 - "$dir" "$CSV" "$codec" "$calls" "$talk" "$procs" "$SECONDS_EACH" $hub <<'PY'
import glob, os, re, sys, time
d, csv, codec, calls, talk, procs, secs = sys.argv[1:8]
hub = sys.argv[8:13]
res, client_busy = [], 0.0
for f in sorted(glob.glob(os.path.join(d, "amp-load-*.log"))):
    for l in open(f, errors="replace"):
        if l.startswith("RESULT "):
            res.append(dict(kv.split("=", 1) for kv in l.split()[1:]))
        m = re.search(r"Loop: ([0-9.]+)% busy", l)
        if m:
            client_busy = max(client_busy, float(m.group(1)))
n = int(procs)
outcome = "ok" if len(res) == n and all(r["outcome"] == "ok" for r in res) else \
    ("not_all_up" if any(r["outcome"] == "not_all_up" for r in res) else "no_result")
S = lambda k: sum(int(r[k]) for r in res)
listeners = S("listeners") if res else 0
avg = sum(float(r["audio_pct_avg"]) * int(r["listeners"]) for r in res) / listeners if listeners else 0
mn = min((float(r["audio_pct_min"]) for r in res if int(r["listeners"])), default=0)
row = dict(time=time.strftime("%Y-%m-%dT%H:%M:%S"), codec=codec, calls=calls, talkers=talk, procs=procs,
    seconds=secs, outcome=outcome, up=S("up") if res else 0, ended=S("ended") if res else 0,
    listeners=listeners, audio_pct_avg="%.2f" % avg, audio_pct_min="%.2f" % mn,
    calls_under_99pct=S("calls_under_99pct") if res else 0, gaps=S("gaps") if res else 0,
    calls_with_gaps=S("calls_with_gaps") if res else 0,
    max_gap_ms=max((int(r["max_gap_ms"]) for r in res), default=0),
    client_busy_max="%.1f" % client_busy, hub_busy_avg=hub[0], hub_busy_max=hub[1],
    hub_slowest_ms=hub[2], hub_passes_over_20ms=hub[3], hub_tick_late_max_ms=hub[4])
# Failed: calls didn't come up or were dropped, or a lot of audio was lost.
# Strained: some was lost, or the hub's loop went over 20 ms or was busy most of the time.
num = lambda v: float(v) if v not in ("-", "") else 0.0
if outcome != "ok" or row["ended"] or avg < 95:
    verdict = "failed"
elif mn < 99 or row["gaps"] or num(hub[3]) > 0 or num(hub[1]) > 80:
    verdict = "strained"
else:
    verdict = "ok"
if client_busy > 70:
    verdict += "+client_busy"
row["verdict"] = verdict
new = not os.path.exists(csv)
with open(csv, "a") as f:
    if new:
        f.write(",".join(row) + "\n")
    f.write(",".join(str(v) for v in row.values()) + "\n")
print("    %s: %s of %s up, %s dropped; the %s listening got %.2f%% of the audio (%.2f%% at worst), "
      "%s gaps, longest %s ms" % (verdict.upper(), row["up"], calls, row["ended"], listeners, avg, mn,
      row["gaps"], row["max_gap_ms"]))
print("    hub loop: %s%% busy on average, %s%% at most, slowest pass %s ms, %s passes over 20 ms; "
      "amp-load: %s%% busy at most" % (hub[0], hub[1], hub[2], hub[3], row["client_busy_max"]))
sys.exit(0 if verdict.startswith(("ok", "strained")) else 1)
PY
}

for codec in $CODECS; do
    for talk in $TALKERS; do
        for calls in $STEPS; do
            if ! run_step "$codec" "$calls" "$talk" && [ $KEEP_GOING = 0 ]; then
                echo "    (the bigger steps for $codec, $talk talking are skipped: --keep-going runs them)"
                sleep "$PAUSE"
                break
            fi
            sleep "$PAUSE"
        done
    done
done
echo
echo "Done: $CSV"
if command -v column > /dev/null; then column -s, -t < "$CSV"; else cat "$CSV"; fi
