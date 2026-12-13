# Load testing a hub

`amp-load` opens many calls to one node of a hub. Some of them talk, each sending its
own steady tone, and the tool measures how much of that audio reaches every call that
should hear it, and how big the gaps are. `load-test.sh` runs it in steps: for each
CODEC and number of talkers, more and more calls. It writes one CSV row per step, with
the hub's own timing if the script can read the hub's log.

## What limits a hub

- **128 calls per hub** by default (`AMP_MAX_CALLS`, up to 1000). More than that are
  refused, so to test past 128, raise it first (and the socket buffer limits, below).
- **One thread does all of the audio.** Every 20 ms the hub's main loop receives each
  caller's audio, mixes it, encodes a mix for every caller and sends it. The other
  cores only run side jobs (speech, stats, streams), so the speed of one core is what
  counts, not how many cores there are.
- **The CODEC matters most.** μ-law and linear cost little per call. Opus costs much
  more, because each caller's mix is encoded separately. Many talkers at once cost
  more than one.

## Setting up

**The hub** (the machine under test):

1. Install amp-hub as usual.
2. In `/etc/amp-hub.env`, set:

       AMP_LOOP_STATS=ON
       AMP_IAX_AUTHMODE=OPEN

   `AMP_LOOP_STATS=ON` logs the main loop's timing every 10 s. `OPEN` is needed
   because the test calls come from node numbers that aren't registered (1001 and up).
   On a hub that is also in real use, set `AMP_NODE<n>_AUTHMODE=OPEN` for a test node
   only.
3. Make sure the CODECs you want to test are in `AMP_CODEC_PRIORITY` (Opus has to be
   in it to be tested).
4. Restart: `sudo systemctl restart amp-hub`.

**The machine that makes the calls** (another computer on the same network; Debian or
Ubuntu):

    sudo apt install g++ git libopus-dev libgsm1-dev python3
    git clone --recurse-submodules -b codec-48k https://github.com/borris84/amp-hub
    amp-hub/tools/load-test/build.sh

The hub's port has to be reachable from this machine, and the machine uses UDP ports
5000 and up for the calls. For `--hub-ssh`, an ssh key that gets into the hub without
a password, as a user who can read the hub's journal:

    sudo usermod -aG systemd-journal <user>      # on the hub

For more than 128 calls, on the hub: `AMP_MAX_CALLS=384` in `/etc/amp-hub.env`, and
room for the bigger socket buffers the hub then asks for (it logs "The IAX socket's
receive buffer is ... KB of the ... KB asked for" when the system caps them):

    echo -e "net.core.rmem_max=8388608\nnet.core.wmem_max=4194304" | sudo tee /etc/sysctl.d/90-amp-hub.conf
    sudo sysctl --system && sudo systemctl restart amp-hub

The target is an IP address, not a name (`hub.example:4569` doesn't work):
`$(getent hosts hub.example | awk '{print $1; exit}'):4569/506314` looks it up.

## Running it

    amp-hub/tools/load-test/load-test.sh 192.168.1.50:4569/506314 --hub-ssh me@192.168.1.50

By default, for μ-law and then Opus, first with one caller talking and then with all
of them talking, it runs 16, 32, 64, 96 and 128 calls, 120 s each. A step that fails
skips the bigger ones for that CODEC and number of talkers. Some options:

    --steps "16 32 48 64 80 96 112 128"   finer steps
    --steps "128 256 384"                 past 128 (with AMP_MAX_CALLS=384 on the hub)
    --codecs "ulaw slin16 opus"           ulaw slin8 slin16 g722 slin48 opus
    --talkers "1 4 all"                   calls talking at the same time
    --seconds 300                         a longer hold for each step
    --keep-going                          run every step, even after one that failed

amp-load runs one process for each 32 calls, as many as the machine has cores: a
client with one core is itself busy past about 100 calls (its `client_busy` column),
and its results there say more about it than about the hub. Use one with 4 cores or
more for 256 calls and up.

The run takes a while: with the defaults, 20 steps of about 2.5 minutes each.

## The results

Each run goes in a folder `load-<date>`: `results.csv` has one row per step, and each
step has a folder with the logs of its `amp-load` processes. After each step it says,
for example:

    === 96 calls, opus, all talking, 120 s (3 processes)
        OK: 96 of 96 up, 0 dropped; the 96 listening got 99.98% of the audio (99.90% at worst), 0 gaps, longest 26 ms
        hub loop: 41.0% busy on average, 55.2% at most, slowest pass 9.8 ms, 0 passes over 20 ms; amp-load: 21.0% busy at most

**verdict** (the last column):

- **ok:** every call came up and stayed up, every call heard at least 99% of the audio
  with no gap of 60 ms or more, and the hub's loop never took over 20 ms and was at
  most 80% busy.
- **strained:** it still worked, but some audio was lost or late, or the hub's loop
  went over 20 ms or was over 80% busy. That is the edge.
- **failed:** calls didn't come up or were dropped, or the calls heard less than 95%
  of the audio on average.
- **+client_busy:** an `amp-load` process was over 70% busy, so the numbers may be
  about the calling machine, not the hub. Run it again with more processes
  (`--procs`).

The other columns:

| Column | What it is |
|---|---|
| `up`, `ended` | Calls that came up; calls that were dropped during the step |
| `listeners` | Calls that should have heard audio |
| `audio_pct_avg`, `audio_pct_min` | How much of the audio (20 ms frames) arrived: on average, and for the worst call |
| `calls_under_99pct` | Calls that heard less than 99% of it |
| `gaps`, `calls_with_gaps`, `max_gap_ms` | Gaps of 60 ms or more between frames, and the longest |
| `client_busy_max` | How busy the busiest `amp-load` process was (%) |
| `hub_busy_avg`, `hub_busy_max` | How much of the time the hub's main loop was working (%) |
| `hub_slowest_ms` | The hub's slowest pass of its loop |
| `hub_passes_over_20ms` | Passes that took longer than an audio frame: audio is late |
| `hub_tick_late_max_ms` | How late the hub's 20 ms audio tick ran, at worst |

The hub's columns are `-` without `--hub-ssh`. Then read the lines yourself:

    journalctl -u amp-hub --since "10 min ago" | grep "Loop:"

The answer is the biggest step that is still **ok** for each CODEC and number of
talkers, along with how busy the hub was there. The busy figure shows how much room
was left.

## amp-load on its own

    amp-load <host:port/node> --calls 64 --codec opus --talkers all --seconds 60 --csv out.csv

It prints a `STATUS` line every 10 s and a `RESULT` line at the end (see the comment at
the top of `amp-core/src/tools/amp-load.cpp` for all of the options).
