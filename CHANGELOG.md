# Amp Hub Change Log

## Unreleased (borris84 fork)

- The emphasis of a node that isn't set up right can be corrected: `amp-hub-rx "emphasis 1999 deemph"` for one that sounds thin 
  and sharp, `preemph` for one that sounds muffled. The curves are those of amp-server's audio processing. See "Correcting A 
  Node's Emphasis" in docs/user.md.

- `sudo amp-hub --check` looks for problems, as ASL3's asl-node-auth-check does: mistakes in the settings file, whether each node 
  is registered, the address that others see, DNS, and whether other nodes can call it. It says what to do about what it 
  finds. See "Checking The Node" in docs/user.md. `amp-hub-rx "rpt show registrations"` shows the registrations.

- The settings file that we ship had `AMP_ASL_DNS_BASE`, which was never used. The setting is `AMP_ASL_DNS_ROOT`.

- The answer to a POKE ("are you there?") is the same as Asterisk's. Transceive (the Mac app) didn't take ours, so its 
  connect button stayed off for these nodes.

- Text, key-up and other messages from nodes are acknowledged right away, and again when they are sent again. Without that, 
  a SharkRF M1KE with newer firmware gave up on its call after some seconds and called again, over and over.

- A node that calls again without having hung up replaces its earlier call (from the same address only). The log says why a
  node hung up, when it gives a reason.

- Noise check: a caller with 4 or more nodes behind it (`AMP_NOISE_HUB_NODES`) is treated as a hub. It is warned the third 
  and fourth time, in words of its own, and only disconnected after the fifth. See "Noise Check" in docs/user.md.

- Connection log: `AMP_CONNECT_LOG` is a file that gets a line for everybody who connects or disconnects, in the format of 
  Supermon's own log. See "Connection Log" in docs/user.md.

- APRS: `AMP_APRS_LOG` is a file that gets the APRS packets that callers send. Direwolf decodes them (it has to be 
  installed), for each caller by itself, so that others who transmit at the same time don't spoil them. See "APRS Packets" 
  in docs/user.md. `AMP_APRS_ANNOUNCE=ON` (off by default) also says who sent one, when nobody is transmitting.

- `AMP_AMI_HIDE_KEYED` lists connected nodes that never show as transmitting in the manager (allmon3, Supermon), ex: 
  the ones that only link other nodes together. See "Nodes that never show as transmitting" in docs/user.md.

- Link telemetry (`AMP_LINK_TELEMETRY=ON`) goes over the trunks between hubs too. Without it, a node on another hub 
  of the same network was only announced as "behind" the hub that you are connected to.

- amp-central gets more from the hub: which callers aren't heard and why (DTMF mute, noise check, a broadcast), the
  nodes behind each link, noise reduction, squelch trims, permanent links, stereo positions, and what is turned on in 
  the hub's settings. It needs the amp-central of the same time to show them.

- Link telemetry (`AMP_LINK_TELEMETRY=ON`, off by default): the nodes that are connected are told about each one that 
  connects or disconnects, and what they say about theirs is passed on, as AllStarLink nodes do. See "Telling the other 
  nodes" in docs/user.md.

- DTMF commands for the permanent links, with AllStarLink 3's numbers: `*811` and a node removes one, `*812` makes one in 
  monitor mode and `*813` in transceive mode, only for the nodes in `AMP_DTMF_LINK_NODES`. `*806` is the same as `*71`.

- Less delay: what comes in was always held for 200 ms, so that late packets could still be 
  played. Now it is held for as long as each connection needs, 40 to 200 ms 
  (`AMP_JITTER_MIN_MS`, `AMP_JITTER_MAX_MS`). See "Audio Delay" in docs/user.md.

- Noise check (`AMP_NOISE_CHECK=ON`, off by default): a caller that sends nothing but noise (open 
  squelch, hash, 50 or 60 Hz buzz) for 2 seconds is muted until it stops transmitting. After the 
  third time it is told so, hears a few seconds of its own noise, and is disconnected. The message 
  and where the noise is played in it can be set. See "Noise Check" in docs/user.md.

- DTMF mute (`AMP_DTMF_MUTE=ON`, off by default): a caller that sends DTMF is muted from the
  first digit until it stops transmitting, and nobody hears any of the tones. Its commands still
  work. All audio is 60 ms later when this is on. See "DTMF Mute" in docs/user.md.

- The version that AllStarLink's stats show says which program it is: "amp-hub-2026.12.28", not only "2026.12.28".

- A node that is keyed very often sends fewer key and unkey reports to AllStarLink: a burst of 25,
  then one every 10 seconds, and none for at least a minute if the server says there are too many.
  It allows 60 in 5 minutes, and blocks an address that keeps going over that.

- The parrot (`*76`) judges the level from the average (the loudest second) in place of the peak, 
  which follows how loud a voice sounds. There are seven levels: way, way too high (-16 dBFS and up), 
  critically high (-19), high (-22), good (-30), low (-39), very low (-59), and below that "Sorry, I didn't 
  hear anything." The peak is still said.
- The parrot (`*76`) is ready right away: it no longer says "Parrot connected. Stand by." and 
  "Node is unregistered" first, only the CODEC and "Ready to record."

- The parrot (`*76`) can be left with `#` or `*76` again, and says how loud the recording was
  ("Level is good.") after the peak and the average, before it plays it. Its white noise
  (DTMF 3) was silent.

- DTMF commands need their `*`: 111 was taken as `*11` (disconnect node 1). The digits in
  the parrot (0 to 6) don't have one, as before.

- DTMF tones in a USRP partner's audio are recognized much more reliably. The digits 3, B and C
  were mostly missed unless their lower tone was the stronger one, and others were lost to a
  short dropout. Voices are taken for a digit less often too.

- Opus: the last few milliseconds of a transmission were heard at the start of the next one
  (a click, or a bit of a word). Fixed for what is sent and what is received; it is gone 
  completely when the other end has this version too.

- Noise reduction (RNNoise) for chosen nodes: `amp-hub-rx "denoise <node> on"`, from the
  node's next transmission. Kept in `AMP_DENOISE_FILE` (default 
  `/var/lib/amp-hub/denoise.json`), which can be edited while the hub runs. 

- `AMP_DISCONNECT_ALL_KEEP`: nodes (or call signs) that "disconnect all" (`ilink 6`, `*71`,
  AllScan's "disconnect before connect") leaves connected, though they aren't permanent
  links. `ilink 1` still drops them.

- Loop check: of two links in a loop, the one that reaches fewer nodes is dropped (of two
  that reach as many, the newer one, as before). A hub's link that another hub dials again
  each time was the newer one, and was dropped every 40 s in favour of a single node that
  made the loop. `AMP_LOOP_KEEP` lists links that are kept, as permanent links are.

- IAX2: frames that wait to be sent again are all kept (40 KB a call, from 4 KB). With 48K
  linear between hubs or a long link list a frame didn't fit, and when it was lost the
  other end asked for it (VNAK) until the call ended.
- IAX2: the same VNAK is answered once every 100 ms (app_rpt sends one for every frame past
  a gap, and each resent everything): with a big net that was hundreds of thousands of
  packets and log lines a minute, journald dropped most of the log, and the hub stalled
  for up to half a second. VNAKs, full retransmit buffers and a full socket buffer are
  logged as a count every 10 s (1 s) instead of each one.

- USRP, as ASL3's chan_usrp, for DVSwitch's Analog_Bridge (`AMP_USRP_RXPORT`,
  `AMP_USRP_TXPORT`, or `AMP_USRP=host:txport:rxport`; per node). The partner is a call
  into the node that is always there: 8 kHz audio both ways, keyup and unkey, DTMF packets
  and tones, and DVSwitch's metadata both ways (the SET_INFO call sign is the talker
  from it, and the hub's talker goes to it). `usrp` tells how it is doing.

- The talker shown to the calls is the one keyed now, and is settled before it is sent
  (the first one sent in a transmission was the last one's). A caller that gives no
  call sign is shown by its node number.

- Broadcast nodes (`AMP_BROADCAST_NODES`, `AMP_BROADCAST_ALLOWED`): while one is connected,
  only it and the allowed nodes are heard in the main channel, on this hub and on the hubs
  that share channels with it (trunks). The others still hear it, and their DTMF commands
  still work.

- Private nodes can be at a host name (`private put 51018 radio@host.example.com/151018,NONE`):
  calls to one went to 0.0.0.0, only an address worked. The name is looked up for each
  call. The same goes for the full targets of `ilink` and the links file.

- A private node whose URI has another number than its own (51018 above) is known by its
  own number everywhere: `calls`, link lists, `ilink` 1, 2 and 13. It was known by the
  number in the URI, so `ilink 2` linked both ways and a permanent link was dialed again
  while it was up.

- Loop check (`AMP_LOOP_CHECK`, on by default, `AMP_LOOP_GRACE_SEC`): of two links that
  lead to each other the newer one is told and dropped, and a node that is in the network
  already isn't dialed. The bridgeignore list isn't exempt.

- Link lists are sent to the other nodes within a second or so of a change, not only
  every 10 s.

- `RPT_LINKS` and `RPT_NUMLINKS` have the whole network, as app_rpt's do (they only had 
  the nodes linked here directly, like `RPT_ALINKS`).

- A pause of complete silence in a transmission (ex: from a noise gate) no longer unkeys
  everyone who is listening. It is kept until the station unkeys or stops sending (3 
  minutes at most), or for 5 s from a station that never unkeys.

- What the hub says to one caller (greetings, the bridging warning, answers to commands)
  is heard instead of the conference, not over it. A caller with a greeting hears the
  conference once the greeting is over.

- Opus encoding can be set for every Opus call: `AMP_OPUS_COMPLEXITY` (0 fastest to 10
  best; the default stays 9, libopus's own) and `AMP_OPUS_BITRATE` (default 64 kbps). A lower
  complexity saves some CPU with many Opus callers. The log shows both at startup.

- Audio at full scale from 8K and 16K CODECs (ulaw, 8K linear, GSM, G.722, 16K linear):
  the filters that take it to and from 48K go over full scale on it (up to about +2 dBFS,
  ex: a sound at 0 dBFS), and that came out as cracks (the sample wrapped around to
  the other sign). It now goes through a look-ahead limiter at -0.1 dBFS instead;
  anything under full scale is unchanged (2 ms later).

- No more pokes to 61057.nodes.allstarlink.org: the hub looked it up every 2 minutes
  (and logged an error whenever it couldn't) to keep a firewall hole open, which a hub
  doesn't need. Pokes from other nodes are still answered.

- App greeting: `$alinks`, every node that is connected, the ones behind the links too
  (from their link lists, each node once), next to `$links` (only the direct ones).

- EchoLink: `AMP_ECHOLINK_LIMITER=ON`, a brick wall limiter on the audio to and from the
  stations (`AMP_ECHOLINK_LIMITER_DBFS`, default -5 dBFS peak, 2 ms look-ahead). Tests
  that levels are within 1 dB both ways for every CODEC, and that a permanent link to a
  station (`ilink 13 3012345` on the EchoLink node) connects again when it drops.

- The parrot's real time echo (DTMF 6 in the parrot, 6 again to go back): what the
  caller sends comes straight back, about 80 ms later, after "Real time echo mode."
  (the `echo` block of the summary file; "Back to the parrot." is the `parrot.back`
  block). `AMP_PARROT_ECHO=OFF` turns it off; `AMP_PARROT_ECHO_JITTER_MS` (default 60)
  is its jitter buffer.

- IAX users: IAX clients (iaxRpt, DVSwitch Mobile in IAX mode, softphones) can log in
  with a name and secret of their own instead of App Authentication, like a [user] in
  Asterisk's iax.conf, and dial a node's number. The users are in
  `/etc/amp-hub-users.conf` (`AMP_IAX_USERS`), read again when it changes: each with
  its callsign, or for a shared login the callsign from the caller ID (`callsigns` to
  limit it), the nodes it may call, and `calltoken = no` for older clients. Clients
  that register are answered. A refused call now says why in the standard CAUSE.

- `AMP_MAX_CALLS`: how many calls the hub takes (default 128, up to 1000). Above 128 it
  asks for socket buffers big enough for the traffic and logs it if the system caps
  them (net.core.rmem_max / wmem_max). The stats report is no longer cut off with
  many nodes connected, and a list of more than about 240 nodes no longer trips the
  queue to the stats thread.

- Load testing: `tools/load-test` (amp-load, and load-test.sh to run it in steps, with
  a CSV of the results), and `AMP_LOOP_STATS=ON` to log how busy the hub's main loop is.

- ElevenLabs speech is kept on disk (`/var/cache/amp-hub`, up to 1 GB) and asked for a
  sentence or clause at a time, so each piece is paid for only once, also after a
  restart (`AMP_TTS_CACHE_DIR`, `AMP_TTS_CACHE_MB`, `AMP_TTS_PIECES`).
- Long speech is cut only between characters (it could stop the program with text in
  Thai, for example), and one speech request that fails no longer stops the others.
- App callers: one CODEC when several are asked for, and a call without a CAPABILITY
  is taken on its FORMAT, as ASL3 does.

- New hubs greet only app callers ("Welcome to node ... There are $links stations
  connected.", `AMP_APP_GREETING_TEXT` and `_ALONE`). `AMP_NODE0_GREETING`, said to
  every caller including nodes that link in (on their radios), is no longer set by
  the env template or the installer. Existing settings files are not changed.

- Hubs link to each other with 48K linear: it is now on, and first, by default (a
link to a node without it, ASL3 or an Ampersand server, uses the next CODEC both 
have). Before, a link always asked for 16K linear, even with 48K linear on at both 
ends. `AMP_CODEC_PRIORITY` (ex: `slin48,opus,slin16,g722,slin8,ulaw,g726`) sets which 
CODECs are offered and their order; `AMP_CODEC_SLIN48=OFF` leaves 48K linear out.

- The AllStarLink stats count a node's key-up as ending when it unkeys (they
were counting 300 ms past its last audio: the unkey time was read wrongly).

- `AMP_NODE<n>_ASL_STAT_URL`: a node's own stats server, or `OFF` for a node that
isn't reported to the stats server (it is still registered).

- Link lists include the nodes behind each link, as app_rpt's do: a node connected
to the hub is told of the hub's other links and of everything linked to them (so an
app or allmon on a node two hops away sees the whole network, not just the hub's own
links), and so are `rpt nodes` and AMI's `LinkedNodes`. Each node is listed once (a
node linked to the hub directly keeps its own mode). In the status commands the nodes
behind a monitor link show as R. The AllStarLink stats only have a node's direct links
(as app_rpt's do), so a node's stats page shows the nodes that it is connected to. A back door call is still
only told of the other calls on its back door number, and of the nodes behind them.

- DTMF `*77` turns a node's archive on and `*78` off, for the nodes in
`AMP_DTMF_LINK_NODES` only, and only if the node's `AMP_ARCHIVE` is set to `ON` or
`OFF` (otherwise they do nothing).

- Parrot: DTMF 4 plays a calibration tone (1 kHz at -16 dBFS peak) until DTMF 4 again,
or for a minute.

- Parrot: at level 1 (very low) all of the recording is played back (it may be too
quiet for the start of the sound to be found). The session limit is no longer counted as
a timeout in the AllStarLink stats; a transmission cut off after 10 minutes is.

- No click at the start of a transmission: the last few ms of a caller's previous
transmission (held by the loss concealment, the resampler and the G.722/G.726/GSM
decoders) were heard at the start of its next one, and the same when sending.

- Parrot: the greeting says mu-law as "mew law" (ElevenLabs read "mulaw" as "moolaw").

- Parrot: a transmission is everything from key-up to unkey, sound or not. A
transmission with no sound in it (a broken audio path) now gets "nothing heard" or
the level 0 sound instead of no reply; kerchunks (under `AMP_PARROT_MIN_RECORD_MS`
of transmission) still get none. The level is measured on the whole transmission,
the playback still starts at the first sound.

- Recording what is heard on a node (`AMP_ARCHIVE`, `AMP_NODE<n>_ARCHIVE`, like
app_rpt's archivedir): a WAV file for each transmission, or continuous files without
the quiet; mono at the callers' highest CODEC rate, stereo with the stream's
positions, or 8 kHz. Turned on and off with `amp-hub-rx archive on|off` or from
amp-central, which also lists the recordings and downloads them through the hub's
connection. Old files are deleted past a size and an age limit.

- Upgrade to the current amp-core (Asterisk-compatible codec negotiation,
64-bit codec masks, ASL App Authentication).
- Optional CODECs, off by default: 48K linear (`AMP_CODEC_SLIN48`, 
Ampersand peers only, intended for hub-to-hub links), Opus 
(`AMP_CODEC_OPUS`) and G.722 (`AMP_CODEC_G722`). Preference order is 
48K linear, Opus, 16K linear, G.722, 8K linear, mu-law, G.726.
- Packet loss concealment for 48K linear.
- App authentication (`AMP_IAX_APPAUTH=ON`) for RepeaterPhone, DVSwitch
Mobile, etc. Apps whose token can't be validated are always rejected (as on 
ASL3), and app calls are rejected when app authentication is off. 
Unregistered nodes are still allowed with `AMP_IAX_AUTHMODE=OPEN`.
- Optional sound file played to each app caller after a delay, like the 
ASL3 `[allstar-public]` dialplan (`AMP_APP_GREETING_FILE`, 
`AMP_APP_GREETING_DELAY_MS`, default 3000).
- `AMP_IAX_AUTHMODE` is now `OPEN` or `REQUIRED`. The old `SOURCE_IP` and 
`CHALLENGE_ED25519` values mean `REQUIRED` (the method is picked per call).
- Icecast streaming (`AMP_ICECAST_<n>_*`): MP3 at a configurable bit rate, 
mono or stereo, at 48, 16 or 8 kHz (16 kbps/8 kHz mono for Broadcastify). 
Several streams at once, each kept connected quietly. Stereo places callers 
by connection order. A -0.1 dBFS limiter protects the stream from clipping. 
Needs `libmp3lame-dev` and `libshout3-dev` to build (without them the hub still
builds, with streaming off).
- The stats report to ASL now has real values for everything that an ASL 
node reports (it sent zeros before): total key-ups, TX time, kerchunks (a 
transmission under half a second), time outs, commands run (DTMF), whether a 
call is keyed right now and the time since the last key or unkey. A key-up and 
an unkey are reported right away, as on ASL. The node list is kept current (it 
used to keep showing a node after it hung up). These are counted per connection, not in 
real time: two callers talking for 10 seconds at once count as 20 seconds. 
`AMP_ASL_STAT_INTERVAL_SEC` sets how often the full report goes (default 180).
- Local commands for scripts, like `asterisk -rx` with app_rpt: 
`amp-hub-rx "rpt show variables <node>"` (the `RPT_RXKEYED`, `RPT_TXKEYED`, 
`RPT_LINKS`, `RPT_NUMLINKS`, `RPT_ALINKS`, `RPT_NUMALINKS`, `RPT_ETXKEYED` and 
`RPT_AUTOPATCHUP` variables) and `amp-hub-rx "rpt stats <node>"`, over a Unix 
socket (`AMP_CONTROL_SOCKET`, default `/run/amp-hub/control.sock`).
- The parrot (DTMF *76) says when a recording has a PL tone (CTCSS) or a DCS code
under the audio, and which one: it is often the loudest thing in the recording and 
makes the levels read high.
- The parrot (DTMF *76): what it says after a recording can be changed with a JSON file 
(`AMP_PARROT_SUMMARY_FILE`: the words, the order, phrases picked at random, where the 
recording goes). It no longer says "Playback". It waits `AMP_PARROT_SPEAK_DELAY_MS` (default
500) after it starts transmitting before it speaks. See asl-parrot's docs/parrot-summary.md.
- The parrot (DTMF *76) can archive the audio that callers send to it (not what it plays
back): a WAV file for each transmission at the sampling rate of the caller's CODEC, named
`YYYY-MM-DD-HH-MM-SS-NODE.wav` (the node number, or the call sign of an app). Off by 
default: `AMP_PARROT_ARCHIVE=ON`, `AMP_PARROT_ARCHIVE_DIR` (default `/var/lib/amp-hub/archive`).
- Channels: a node can move off to a channel of its own with DTMF `*0N` (`*00` to come 
back) and only hear, and be heard by, the other nodes in that channel, so that a few 
nodes can talk without tying up the main one. The hub says which channel and how many other
nodes are there, and sends everyone in a channel that has been quiet for `AMP_CHANNEL_IDLE_SEC` 
(default 300) back to the main channel. What is reported outside (to AllStarLink, and the 
list of linked nodes that each node gets) doesn't change. `AMP_CHANNEL_MAX` (default 9, 0 
is off). Icecast streams only have the main channel.
- Squelch trim: a node with a long squelch tail that can't be shortened at the node can 
have the end of its transmissions cut off. Its audio is delayed by the trim (0 to 2000 ms), 
and when it stops sending, what is still being held is thrown away: it starts the trim later 
and ends when it stopped, minus the tail. Set, by node number or call sign, from the control 
socket (`amp-hub-rx "squelch trim <node> <ms>"`, in effect from the node's next transmission), 
and kept in `AMP_SQUELCH_TRIM_FILE` (default `/var/lib/amp-hub/squelch-trim.json`) so it 
stays when the hub is restarted. The file can also be written by hand with any number of nodes,
and is read again when it changes (a mistake in it is reported and the trims that work stay), or 
with `squelch trim reload`.
- Playback of sound files to the conference, like app_rpt's `rpt playback`: 
`amp-hub-rx "rpt playback <node> [-h] <file> ..."`. The files after `-h` wait until 
nobody is transmitting (`AMP_PLAYBACK_IDLE_MS` of quiet, default 500), the others play 
at once, so a countdown can play right away and the announcement after it when the 
channel is clear. The files of one command play back to back, and a lead-in of silence 
(`AMP_PLAYBACK_LEAD_IN_MS`, default 500) is sent before audio that starts from silence so 
slow tone decoders open in time. `.wav` (PCM 8/16/24/32-bit, float, mu-law or A-law, any 
rate, any number of channels), `.sln48`/`.sln16`/`.sln` and the other `.slnNN` rates, 
`.ulaw`/`.pcm` and `.alaw`, all resampled to 48 kHz with a band-limited resampler. A name 
without an extension is looked for the way Asterisk does, and a relative one in 
`AMP_PLAYBACK_DIR` (default `/var/lib/amp-hub/sounds`). Long files are read as they play. 
`playback` shows what is playing and waiting, `playback stop` stops it all. The app 
greeting file takes the same formats now.
- Links to other nodes with app_rpt's ilink functions (`amp-hub-rx "rpt cmd <node> ilink
<n> <node>"`: 1, 2, 3, 6, 8 and the permanent 11, 12, 13, 18), `rpt fun`, and DTMF `*1`, `*2`, 
`*3`, `*71`. Monitor links hear the hub's nodes but aren't heard. Permanent links are kept in
`AMP_LINKS_FILE` (hand-editable, read again when it changes), dialed at startup and dialed
again when they drop. A `trunk` flag marks links to other Ampersand hubs for later.
`AMP_DTMF_LINK_NODES` limits who may use the DTMF link functions. `*71` now leaves the 
permanent links up.
- IAX2: a frame for a call that we don't have gets INVAL back, and INVAL ends a call, as in
Asterisk. A node that restarts is noticed at once instead of after a minute.
- `calls`, `call drop <node>`, `call channel <node> <n>`, `links`, `rpt lstats`, `rpt nodes`,
`core show version`, `core show uptime`; the hub's commands also work with `rpt` in front.
- AMI for allmon3 (`AMP_AMI_USERS_FILE`, `AMP_AMI_BIND`): Login, Command, RptStatus XStat
and SawStat, answered as ASL3 does. Users can be limited to addresses and to looking.
- Central management: the hub dials out to amp-central (`AMP_CENTRAL_URL`, 
`AMP_CENTRAL_TOKEN`) over a WebSocket, sends its status when it changes and runs the
commands sent from the page. `AMP_CENTRAL_WRITE=OFF` makes it look-only. Needs a libcurl
with WebSocket support (Debian 13's has it).
- Status of each call now includes its talker ID.
- Shared channels between hubs: a core hub (`AMP_TRUNK_SPOKES`, `AMP_TRUNK_SECRET`) and
spokes with a trunk link to it (`"trunk": true` in the links file). Spokes open a call
to the core for each channel their nodes are in, on demand, so a channel is shared by
every hub; the hubs tell each other who is in each channel (`amp-hub-rx channels`,
announcements, amp-central), and a channel is only idle when it is quiet on every hub.
Channel calls are hidden from ASL tools. Trunks log in with an IAX2 user and secret.
- EchoLink (`AMP_ECHOLINK_NODE`, `AMP_ECHOLINK_CALL`, `AMP_ECHOLINK_PASSWORD`, ...):
stations connect to a private node of their own, linked to the conference like any
node. Directory login (ONLINE/BUSY with the count) and station list; stations are let
in if they are in the directory at their address and the node's allow/deny lists let
them (node number 3 + 6 digits, or call sign); several at once up to
`AMP_ECHOLINK_MAX`; connecting out with `ilink 3 3<number>`; chat between stations and
`echolink chat`; `echolink` status, find, connect and drop commands. GSM codec (libgsm:
`libgsm1-dev` to build).
- EchoLink calls end a transmission on a whole packet, with silence from
the call's own encoder (a steady tone after other padding came out quiet).
- The example settings (`etc/amp-hub.env`, which the installer starts from) have
`AMP_IAX_AUTHMODE=REQUIRED`: callers have to be registered with AllStarLink (the
program's own default was already REQUIRED). An existing /etc/amp-hub.env is kept as
it is: change it there.
- ElevenLabs speech (`AMP_TTS_ENGINE=ELEVENLABS`, `AMP_ELEVENLABS_API_KEY`,
`AMP_ELEVENLABS_VOICE_ID`, `AMP_ELEVENLABS_MODEL`, default eleven_v4_turbo), 48 kHz PCM,
phrases said before kept; Piper when it fails.
- Speech is brought to -23 LUFS (`AMP_TTS_LUFS`, OFF to leave it), peaks under -1 dBFS.
- "Node ... connected/disconnected" is off unless `AMP_LINK_ANNOUNCEMENTS=ON`.
- Private nodes (rpt.conf's [nodes]): `private put <node> <uri>`, kept in
`AMP_PRIVATE_NODES_FILE`; called at their URI and let in from their host even with
`AMP_IAX_AUTHMODE=REQUIRED`.
- A node's own authentication mode (`AMP_NODE<n>_AUTHMODE=OPEN|REQUIRED`).
- Back door numbers (`AMP_BACKDOOR_NODES`): calls to them are in the node's conference
but only told of each other (no telemetry, no link list of the node), and are the node's
own links for everyone else; not checked for bridging.
- Fixed: the hub's own nodes now take each other's calls with `AMP_IAX_AUTHMODE=REQUIRED`
(the link to EchoLink's node never came up), and a link from another of the hub's nodes
isn't checked for bridging (it was warned, then dropped).
- A bare "L" (an empty link list) from a node no longer has a length of -2.
- A connected caller is dropped within a second when the allow/deny lists stop letting it
in (callers that came in only: not our links, trunks or the hub's own nodes); EchoLink
stations against EchoLink's lists the same way.
- Stereo positions can change while the hub runs (`stream positions`, `stream position
<node> <n>|off`), kept in `AMP_STREAM_POSITIONS_FILE` (read again when edited by hand).
- App greeting words for a caller who is alone (`AMP_APP_GREETING_TEXT_ALONE`), so the
greeting can leave the number out or say "you are the only one connected". `$links`
counts the stations on another node of this hub that is linked (ex: EchoLink's) instead
of the link itself.
- The hub's own nodes always get through each other's allow/deny lists (so EchoLink's
node can have an allowlist for stations and still be linked to the conference).
- A node on the same port can be linked by its number alone (`ilink 13 1999`): it is
dialed over the loopback.
- Bridging check (`AMP_BRIDGE_CHECK`, `AMP_BRIDGE_GRACE_SEC`, `AMP_BRIDGE_WARNING`): a node
whose link list brings other nodes into ours is warned (that node only, a per-node
template with `$node`, `$call`, `$nodes`, `$our_node`, `$seconds`) and dropped after the
grace period unless it unlinks; the bridgeignore list, our permanent links, trunks and
apps are exempt. Call signs from AllStarLink's node list (fetched daily).
- The link list sent to each connection ("L") is now, as app_rpt's, the node's other
links: not the connection itself, not another local node's calls, not channel calls.
- RX timeout (`AMP_RX_TIMEOUT_SEC`, `AMP_RX_TIMEOUT_DROP_SEC`, `AMP_RX_TIMEOUT_MESSAGE`,
`AMP_RX_TIMEOUT_BEEP`): a connection that transmits too long is muted both ways, told so
(the others get a beep), told again when it stops, then unmuted; dropped if it never
stops. Trunks are exempt. Counted as time-outs in the stats.
- Fixed a crash in the jitter buffer when every frame waiting in it had arrived too late.
- Allow and deny lists per node, with ASL3's `database put/del/get/show/deltree
allowlist/<node>` commands (so allmon3's menu works), kept in `AMP_LISTS_FILE`, and two
policies: `AMP_NODE_POLICY` and `AMP_APP_POLICY` (`open` or `allowlist`). Node numbers
match nodes, call signs match app users. Refused calls are rejected before they are
answered. amp-central keeps the lists the same on every hub.
- A spoken greeting for app callers when there is no greeting sound file
(`AMP_APP_GREETING_TEXT`, per node `AMP_NODE<n>_APP_GREETING_TEXT`), with `$links` (the
connections, the caller included), `$node` and `$callsign` filled in when it is spoken.
- Several nodes on one IAX port (`AMP_NODE1_*` ... `AMP_NODE7_*`), each its own conference
with its own links, trunk role, channels, playback, squelch trims, streams and amp-central
connection; settings are per node or shared. Every node is registered and reported.
`amp-hub-rx` and AMI send a command to the node it names (`node <number> <command>` for
any command, `rpt localnodes`), so allmon3's multinodes work.
- Fixed stereo positions in the Icecast streams for chosen nodes (`AMP_STREAM_POSITIONS`,
ex: each spoke of a core hub always in the same place). Other nodes take the next free
place in the usual order and stay clear of the fixed ones.
- Builds need libopus (`libopus-dev`).

## 2026-02-25

- Upgrade to the latest core that has some audio speed improvements.
- Added support for the G.726 CODEC.
- Fixed a problem with the SLIN 8K CODEC.
- Added outbound L telemetry text message to allow other nodes to see the linked stations
- Node statistics have been added.

## 2026-02-04

- More work cleaning up excessive announcements.
- An announcement has been added when a connection fails. This will 
only be directed th the originator of the DTMF connection request
and anyone who has entered DTMF commands within the last 30 seconds.
- Talker ID feature has been added to pass call sign/name through
the network. 
- Updated the coefficients on the various low-pass filters to improve
audio performance.
- DTMF *76 will put the hub channel into parrot mode (not audible to 
any other connections)

## 2026-01-30

- Per Frank (KG9M), not announcing connect/disconnect events to non-initiating
connections. This is particularly important to prevent conference participants
(or worse, repeater users) from being bothered by announcements. Only the call
that initiated the connect/disconnect operation will receive the announcement.
- Changed shape of low-pass filters used for decimation/interpolation
to improve audio quality. See https://mackinnon.info/ampersand/#improvements-on-app_rpt-resampling-filter
- Improved logging around registration errors



