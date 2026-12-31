# Ampersand Hub Installation/User Instructions

These are the instructions for deploying the Ampersand Hub on AWS. These instructions
are based on a manual deployment. 

Send comments/questions to Bruce MacKinnon (KC1FSZ) using the e-mail address in [QRZ](https://www.qrz.com/db/KC1FSZ).

This is experimental work that explores the potential of ASL linking 
without the use of the Asterisk PBX system. [Project documentation is here](https://mackinnon.info/ampersand/). 

> [!IMPORTANT]
> **To install this fork** (with the features in its CHANGELOG), on Debian 13 (amd64 or
> arm64) run:
>
>     curl -fsSL https://borris84.github.io/ampersand/install.sh | sudo bash
>
> It asks what to install and the few settings needed, and installs it as a service.
> Run it again to upgrade. See <https://borris84.github.io/ampersand/>.
>
> The packages linked below (and the steps that use them) are upstream Ampersand's,
> without this fork's changes.

# Things You Need To Deploy

These instructions assume you are starting from nothing except:
* A server on which to run the hub with suitable network/firewall configuration.
* A user ID on the server that has sudo access.
* The URL of the binary package (listed below).
* The ASL node number and password for the hub node.

Latest packages: 
* [https://ampersand-asl.s3.us-west-1.amazonaws.com/releases/amp-hub-20260225-x86_64.tar.gz](https://ampersand-asl.s3.us-west-1.amazonaws.com/releases/amp-hub-20260225-x86_64.tar.gz)
* [https://ampersand-asl.s3.us-west-1.amazonaws.com/releases/amp-hub-20260225-aarch64.tar.gz](https://ampersand-asl.s3.us-west-1.amazonaws.com/releases/amp-hub-20260225-aarch64.tar.gz)

# Steps to Upgrade

Most of the time the upgrade process only involves updating the `amp-hub`
binary. As such, a shorter process can be used. **This will not touch
your /usr/etc/amp-hub.env so the previous configuration should remain.** 

    export AMP_HUB_VERSION=20260225
    export AMP_ARCH=$(uname -m)
    wget https://ampersand-asl.s3.us-west-1.amazonaws.com/releases/amp-hub-${AMP_HUB_VERSION}-${AMP_ARCH}.tar.gz
    tar xvf amp-hub-${AMP_HUB_VERSION}-${AMP_ARCH}.tar.gz
    cd amp-hub-${AMP_HUB_VERSION}-${AMP_ARCH}
    # Run this script to perform the upgrade, or just read it and replicate
    # the steps (not too complicated)
    ./upgrade.sh

# Steps To Install (AWS Pre-Install)

NOTE: These steps will be different for other cloud providers.

Network setup:
* Create a Security Groups that allows IAX/SSH inbound.
* If desired, create an Elastic IP so that the public IPv4 address stays fixed.

Here's what the firewall rules look like:

![Security Group](sg1.jpg)

IAM Setup:
* Create an IAM role for EC2 that grants `AdministratorAccess`. This may be useful
later when you want to run AWS CLI commands.

Create an EC2 instance:
* Debian 13, x86-64 using t3.micro instance type.
* If you don't already have a keypair, create one called "amp-hub-key"
* If necessary, download the private half of the keypair to ~/.ssh/amp-hub-key.pem so that you can log in using SSH.
* Accept the default EBS size of 8G.
* Associate the IAM role that grants administrator access.
* Associate the Elastic IP with the instance.
* Start and wait for the instance to come up.

If not created previously, get the public IPv4 address from the EC2 console. Use SSH to log into the new instance as admin:

    ssh -i ~/.ssh/amp-hub-key.pem admin@xxx.xxx.xxx.xxx

Or update your ~/.ssh/config file to register the new server and credentials:

    Host amp-hub
        Hostname amp-hub
        User admin
        IdentityFile C:\\Users\\bruce\\.ssh\\amp-hub-key.pem
        IdentitiesOnly yes

(The rest of the steps are executed on the new EC2 instance,
all from the admin home directory.)

# Steps To Install

Once you have a running Debian server these are the steps to install the 
software. 

Add the required Linux packages:

    sudo apt update
    sudo apt -y upgrade
    sudo apt -y install net-tools wget libcurl4-gnutls-dev

Install the binary package:

    export AMP_HUB_VERSION=20260225
    export AMP_ARCH=$(uname -m)
    wget https://ampersand-asl.s3.us-west-1.amazonaws.com/releases/amp-hub-${AMP_HUB_VERSION}-${AMP_ARCH}.tar.gz
    tar xvf amp-hub-${AMP_HUB_VERSION}-${AMP_ARCH}.tar.gz
    cd amp-hub-${AMP_HUB_VERSION}-${AMP_ARCH}
    # Run this script to perform the install, or just read it and replicate
    # the steps (not too complicated)
    ./install.sh

**Before starting the service** make a few adjustments /usr/etc/amp-hub.env file. This
file contains the settings of the environment variables that the server needs to operate.
These lines will probably need to change:

    # ===========================================================
    # Configure these settings before starting your node.
    AMP_NODE0_NUMBER=999999
    AMP_NODE0_PASSWORD=xxx
    # NOTE: Spaces are needed to get the numeric read-back to sound right.
    AMP_APP_GREETING_TEXT="Welcome to node 9 9 9 9 9 9. There are $links stations connected."
    AMP_APP_GREETING_TEXT_ALONE="Welcome to node 9 9 9 9 9 9. You are the only one connected."
    AMP_IAX_PORT=4569
    # A comma-separated list of nodes that are allowed to connect, if 
    # restrictions are desired, otherwise commend out this line.
    AMP_IAX_ALLOWLIST=672731,581610,581611,581612,581613
    # ===========================================================

Start the Linux service:

    sudo systemctl start amp-hub

Check the log file for errors:

    journalctl -u amp-hub -f

# DTMF Commands Supported

There are a limited number of DTMF commands supported at the moment. They all start with `*`:

| DTMF     | Function                        |
|----------|---------------------------------|
| *1nnnnn  | Disconnects a node              |
| *2nnnnn  | Connects to a node in monitor mode (we hear it, it doesn't hear us) |
| *3nnnnn  | Connects to a node (transceive) |
| *71, *806 | Disconnects everything except the permanent links (and `AMP_DISCONNECT_ALL_KEEP`) |
| *811nnnnn | Removes a permanent link, and disconnects the node (only the nodes in `AMP_DTMF_LINK_NODES`) |
| *812nnnnn | Makes a permanent link in monitor mode (the same) |
| *813nnnnn | Makes a permanent link, transceive (the same) |
| *70      | Reports all active calls        |
| *76      | Enter parrot mode (your connection only). In it, 6 is a real time echo and 6 again goes back to the parrot. `#` or `*76` ends it |
| *0N      | Move your connection to channel N (1 to 9) |
| *77      | Turn the node's archive on (see below; only the nodes in `AMP_DTMF_LINK_NODES`) |
| *78      | Turn the node's archive off |
| *00      | Move your connection back to the main channel |

# Channels

If two or more nodes want to talk for a while without tying up everyone who is 
connected to the hub, they can move off to a channel of their own. Each node sends 
`*0N` from its radio, where N is the channel (`*01` for channel 1, up to `*09`). 
A node in a channel only hears (and is only heard by) the other nodes in the same 
channel. The hub tells the node, for example, "You are now in channel 1. There is 1 other 
node here." or "You are the only node here.", and sends `*00` to go back to the main 
channel. A channel that nobody has talked in for 5 minutes sends everyone in it back to
the main channel ("Channel 1 has been idle. You are now back in the main channel.").

Nothing outside of the hub can tell: a node in a channel is still just connected to 
the hub, the same as before, and nothing is reported to AllStarLink by channel. What is 
said in a channel isn't included in the Icecast streams (only the main channel is), and
the main channel can't hear the channels. `AMP_CHANNEL_MAX` (default 9, 0 turns channels
off) and `AMP_CHANNEL_IDLE_SEC` (default 300, 0 means never) in `/etc/amp-hub.env` set the 
number of channels and the idle time.



# Squelch Trim For A Node With A Long Squelch Tail

Some nodes send a burst of noise at the end of every transmission (a long squelch tail) 
and can't do anything about it. Instead of making them change their configuration, 
the hub can trim the end of their transmissions. Give the node a squelch trim, for example 
300 ms: the hub delays everything the node sends by 300 ms, and when the node stops sending
it throws away whatever is still waiting. So the node's transmissions start 300 ms later
and end when the node stops, minus their last 300 ms, which is the tail. Pick a trim that is 
about as long as the tail: a trim that is longer takes some of the end of the speech off too. 
The trim can be 0 to 2000 ms, in steps of 20 ms.

The trims are set from the command socket (see below), by node number, or call sign for
an app. A change is in effect from that node's next transmission, with no restart:

    amp-hub-rx "squelch trim 1999 300"      # set it
    amp-hub-rx "squelch trim 1999"          # see it
    amp-hub-rx "squelch trim"               # see all of them
    amp-hub-rx "squelch trim 1999 off"      # take it away

They are kept in `AMP_SQUELCH_TRIM_FILE` (default `/var/lib/amp-hub/squelch-trim.json`), 
which looks like `{"trims": {"1999": 300, "W1AW": 150}}` and is written whenever a trim is
changed, so they stay when the hub is restarted. You can also write the file yourself, with
as many nodes as you like, and the hub reads it again (within a second) whenever it changes, 
with no restart. If there is a mistake in the file (it isn't valid JSON, a node or a number isn't right)
the hub says so in its log, once, and keeps using the trims it had. `amp-hub-rx "squelch trim reload"`
reads it right away and says how many nodes it found. The hub rewrites the file when a trim is
changed through the socket (keeping all the others), so a change that you make to the file and
a change from the socket at the same moment can overwrite each other.
Changes are only accepted through the socket if it isn't one that anybody on the machine can 
write to (`AMP_CONTROL_SOCKET_MODE=666`); the trims can still be looked at. The trim is only
exact for a node that says when it unkeys, as nodes on AllStarLink do; for one that just stops
sending, up to about 60 ms of its tail gets through. What the node sent is still what is
counted in the statistics and kept in the archive (the trim only changes what the other
nodes hear).

# Correcting A Node's Emphasis

FM radios make high sounds louder when they transmit (pre-emphasis) and turn them down again when they
receive (de-emphasis). A node that is wired or set up wrong misses one of these, or does it twice. The hub can correct
that for the nodes you choose, by node number, or call sign for an app, from that node's next transmission:

    amp-hub-rx "emphasis 1999 deemph"       # it sounds thin and sharp: turn the high sounds down
    amp-hub-rx "emphasis 2000 preemph"      # it sounds muffled: turn them up
    amp-hub-rx "emphasis 1999"              # see it
    amp-hub-rx "emphasis"                   # see all of them
    amp-hub-rx "emphasis 1999 off"          # stop it

The curves are the ones in amp-server's audio processing with their usual settings: 6 dB an octave from 300 Hz on, and no
change at 1 kHz. `preemph` also cuts what is above 5000 Hz, which would mostly be noise. A limiter keeps the result from
distorting. `deemph` makes sounds below 1 kHz louder (up to 11 dB), so hum or a PL tone that the node lets through gets louder too.

They are kept in `AMP_EMPHASIS_FILE` (default `/var/lib/amp-hub/emphasis.json`), which looks like
`{"emphasis": {"1999": "deemph", "W1AW": "preemph"}}`. As with the squelch trims you can edit it while the hub runs,
`amp-hub-rx "emphasis reload"` reads it right away, and it can't be changed through a socket that anybody can write to.
It comes before the noise reduction, the DTMF mute and the noise check, so those work with the corrected sound. The
archive and the APRS decoder get what the node sent, and the parrot's echo mode doesn't use it. If the node is a hub, 
everybody who is heard through it is changed. The audio is 1 ms later.

# Noise Reduction For A Noisy Node

The hub can take the background noise out of what chosen nodes send, with RNNoise. It is made
for voices, so don't use it for a node that sends music or data. By node number, or
call sign for an app, from that node's next transmission:

    amp-hub-rx "denoise 1999 on"            # turn it on
    amp-hub-rx "denoise 1999"               # see it
    amp-hub-rx "denoise"                    # see all of them
    amp-hub-rx "denoise 1999 off"           # turn it off

They are kept in `AMP_DENOISE_FILE` (default `/var/lib/amp-hub/denoise.json`), which looks like
`{"denoise": {"1999": true, "W1AW": true}}`. As with the squelch trims you can edit it while the
hub runs, `amp-hub-rx "denoise reload"` reads it right away, and it can't be changed through a
socket that anybody can write to. A node can have both. The audio is 10 ms later. The archive
keeps what the node sent, and the parrot's echo mode doesn't use it. Each of these nodes takes
some CPU while it is transmitting: about 1% of a core of a fast computer, and 15% on a
Raspberry Pi Zero 2 W.

`*1`, `*2`, `*3`, `*71` and `*806` can be pressed by anybody on the hub unless
`AMP_DTMF_LINK_NODES` lists the nodes (or call signs) that may use them.

`AMP_DISCONNECT_ALL_KEEP` lists nodes (or call signs) that "disconnect all" (`*71`,
`ilink 6`) leaves connected, though they aren't permanent links: a user's own node
(ex. the one QSO One connects with), when AllScan's "disconnect before connect" is on.
Only `*1` or `ilink 1` drops them.

    AMP_DISCONNECT_ALL_KEEP=552613,W1AW

# Several Nodes On One Port

One amp-hub can run several nodes (up to 8) on the same IAX port, like several nodes on
an ASL3 server. Each node is a conference of its own: callers only hear the other
callers of the node they called, unless the nodes are linked.

    AMP_NODE0_NUMBER=506317
    AMP_NODE0_PASSWORD=...
    AMP_NODE1_NUMBER=506318
    AMP_NODE1_PASSWORD=...
    AMP_NODE2_NUMBER=506319
    AMP_NODE2_PASSWORD=...

The number that a caller dials picks the node. Every node is registered with
AllStarLink (with its own password) and reported to the stats server.

**Settings for each node.** A node's own setting is `AMP_NODE<n>_<setting>`; without one,
the usual `AMP_<setting>` is used, so settings can be shared. For example
`AMP_NODE1_CHANNEL_MAX=3` gives node 1 three channels while the others use
`AMP_CHANNEL_MAX`. This works for `CHANNEL_MAX`, `CHANNEL_IDLE_SEC`,
`PLAYBACK_DIR`, `PLAYBACK_LEAD_IN_MS`, `PLAYBACK_IDLE_MS`, `DTMF_LINK_NODES`, `DTMF_MUTE`, `AMI_HIDE_KEYED`,
the `NOISE_...` settings,
`TRUNK_CHANNEL_IDLE_SEC`, `APP_GREETING_FILE`, `APP_GREETING_TEXT`, `APP_GREETING_TEXT_ALONE`,
`APP_GREETING_DELAY_MS`, `ASL_STAT_URL` and the
`PARROT_...` settings. `AMP_NODE<n>_ASL_STAT_URL=OFF` keeps a node out of the
AllStarLink stats (it is still registered), for example:

    AMP_ASL_STAT_URL=http://stats.allstarlink.org/uhandler.php
    AMP_NODE2_ASL_STAT_URL=OFF     # 506319 isn't reported, 506317 and 506318 are
 Some are never shared (`AMP_NODE<n>_GREETING` is each node's own too):

| Setting | Node 0 | Other nodes |
|---|---|---|
| Links file | `AMP_LINKS_FILE` (`/var/lib/amp-hub/links.json`) | `AMP_NODE<n>_LINKS_FILE` (`/var/lib/amp-hub/links-<number>.json`) |
| Squelch trims | `AMP_SQUELCH_TRIM_FILE` (`squelch-trim.json`) | `AMP_NODE<n>_SQUELCH_TRIM_FILE` (`squelch-trim-<number>.json`) |
| Emphasis correction | `AMP_EMPHASIS_FILE` (`emphasis.json`) | `AMP_NODE<n>_EMPHASIS_FILE` (`emphasis-<number>.json`) |
| Noise reduction | `AMP_DENOISE_FILE` (`denoise.json`) | `AMP_NODE<n>_DENOISE_FILE` (`denoise-<number>.json`) |
| Icecast streams | `AMP_ICECAST_<s>_...`, `AMP_STREAM_POSITIONS` | `AMP_NODE<n>_ICECAST_<s>_...`, `AMP_NODE<n>_STREAM_POSITIONS` |
| amp-central | `AMP_CENTRAL_TOKEN` | `AMP_NODE<n>_CENTRAL_TOKEN` (each node is its own hub in amp-central: `hubadd` each number) |

The IAX port and authentication, codecs, app authentication, AMI, the control socket,
the voter (it feeds node 0) and the trunk settings are for the whole server.

**Commands.** `amp-hub-rx` and AMI send a command to the node it names
(`rpt stats 506318`, `rpt cmd 506318 ilink 3 2000`, `rpt playback 506318 ...`), and
`node <number> <command>` runs any command for a node (`node 506318 calls`). Commands
that don't name a node are for node 0. `rpt localnodes` lists the nodes. In allmon3,
list each node in `allmon3.ini` with the same host, port and login (its "multinodes").

Nodes on the same server are linked like any others, ex:
`rpt cmd 506317 ilink 13 iax:radio@127.0.0.1:4569/506318,NONE`.

# Shared Channels Between Hubs

Several hubs can share their channels, so that a node on one hub that goes to channel 2
hears everyone in channel 2 on all of them. The hubs are a star: one **core** and any
number of **spokes**, each linked to the core by a **trunk**.

         506310 (spoke) ──trunk──┐
                                 ├── 506317 (core)
         506311 (spoke) ──trunk──┘

On the core, in `/etc/amp-hub.env`:

    AMP_TRUNK_SPOKES=506310,506311
    AMP_TRUNK_SECRET=<a long random secret>

On each spoke, the trunk is a permanent link to the core with `"trunk": true` and a
target that logs in with the trunk user and the same secret (`AMP_LINKS_FILE`):

    {"links": [{"node": "506317", "mode": "T", "trunk": true,
                "target": "iax:amptrunk@core.example.com:4569/506317,<the secret>"}]}

The trunk carries the main channel like any link. When one of a spoke's nodes goes to
channel N, the spoke opens another call to the core for that channel (it dials
`506317+chN`), and closes it `AMP_TRUNK_CHANNEL_IDLE_SEC` (default 60) after the last of
its nodes has left. The core mixes each channel's calls together, so everyone in the
channel hears everyone else in it and nobody hears themselves. Use the same 
`AMP_CHANNEL_MAX` on every hub.

- The hubs tell each other who is in each channel. "You are now in channel 2" counts the
  nodes on the other hubs too, `amp-hub-rx channels` lists everyone in every channel
  network-wide, and amp-central shows it.
- A channel only counts as idle (`AMP_CHANNEL_IDLE_SEC`) when nobody has talked in it on
  any of the hubs.
- Channel calls aren't nodes: they don't show in `RPT_LINKS`, allmon3 or the AllStarLink
  stats, can't be moved, and aren't counted. `amp-hub-rx calls` shows them as "trunk ch N".
- Trunks always log in with the secret (user `AMP_TRUNK_USER`, default `amptrunk`), in
  any `AMP_IAX_AUTHMODE`. The core only takes channel calls from the nodes in
  `AMP_TRUNK_SPOKES`. A hub that has a trunk link is a spoke, and won't act as a core 
  as well, so the trunks can't make a loop.

# Fixed Stereo Positions In The Stream

In a stereo Icecast stream each caller is placed by when it connected: the first in the
centre, then hard left, hard right, half left, half right, a third left, and so on (a
place that is freed is taken by the next node to connect). `AMP_STREAM_POSITIONS` puts
chosen nodes in a place of their own, always. On a core hub with six spokes, for example:

    AMP_STREAM_POSITIONS=506310:-100,506311:100,506315:0,506312:-50,506313:50,506314:25

| Node   | Position | What the listener hears |
|--------|----------|--------------------------|
| 506310 | -100     | hard left |
| 506312 | -50      | half left (the right side about 7.7 dB down) |
| 506315 | 0        | the centre |
| 506314 | 25       | a little right (the left side about 3.5 dB down) |
| 506313 | 50       | half right |
| 506311 | 100      | hard right |

Positions go from -100 (hard left) to 100 (hard right); the level is the same wherever a
node is placed. A spoke is one call to the core, so everyone on that spoke is heard at
the spoke's place.

Nodes that aren't listed (callers connected to the core itself, sound file playback)
take the next free place in the usual order, skipping the places that listed nodes are
using. In the example, while 506315 is connected the first such node doesn't get the
centre: it goes hard left, unless 506310 is connected too, and so on down the order.
If a node that isn't listed is sitting in a listed node's place when that node
connects, it moves to the next free place. When the listed node goes, its place is free
for anyone until it comes back.

Positions only affect stereo streams (a mono stream has everyone in the middle anyway).
They can be changed while the hub runs, and the change is heard within 20 ms (a node
whose fixed place goes takes the next free one):

    amp-hub-rx "stream positions"               # the fixed positions
    amp-hub-rx "stream position 506314 -25"     # move 506314 a little left
    amp-hub-rx "stream position 506314 off"     # not fixed any more

They are kept in `AMP_STREAM_POSITIONS_FILE` (default
`/var/lib/amp-hub/stream-positions.json`, or `stream-positions-<number>.json` for the
other nodes), which can also be written by hand and is read again within 2 seconds of a
change:

    {"positions": {"506310": -100, "506311": 100, "506315": 0}}

`AMP_STREAM_POSITIONS` is only used when there is no such file yet (the first command
writes one, and from then on the file is what counts).

# RX Timeout

A connection that transmits for too long (a stuck key, a phone in a pocket) can be
muted until it stops:

    AMP_RX_TIMEOUT_SEC=180          # the limit (0 or unset: off)
    AMP_RX_TIMEOUT_DROP_SEC=600     # still transmitting this long after: dropped

When a node or app user transmits for longer than the limit:

1. Its call is muted both ways: nobody hears it, and it hears nothing but its own messages.
2. It gets the timeout message, and everyone else in its channel gets a short beep.
3. When it stops transmitting it gets the message again (a half-duplex node couldn't
   hear it the first time), and once that has played it is unmuted.
4. If it is still transmitting `AMP_RX_TIMEOUT_DROP_SEC` after it was muted, it is
   dropped.

The message and the beep can each be words to speak or a sound file:

    AMP_RX_TIMEOUT_MESSAGE="Your transmission timed out. Please check your radio."
    AMP_RX_TIMEOUT_BEEP=/var/lib/amp-hub/sounds/timeout-beep.wav

(default: "Your transmission timed out." and a short 1 kHz tone). Time-outs are counted
in the AllStarLink stats, and a muted call shows as "timed out" in `amp-hub-rx calls` and
amp-central. Trunk calls between hubs never time out: on a spoke, set the limit there so
the spoke times out its own nodes; on a core it covers only what is connected to the core
itself (app users, nodes), not the spokes. Each node can have its own settings
(`AMP_NODE<n>_RX_TIMEOUT_SEC` and so on).

# Audio Delay (Jitter Buffer)

The audio that comes in is held for a moment, so that packets that are late still get here in 
time to be played. How long follows what each connection needs: about 40 to 60 ms on a good one,
up to 200 ms on a bad one. It was always 200 ms before.

    AMP_JITTER_MIN_MS=40        # the default; 20 to 500
    AMP_JITTER_MAX_MS=200       # the default; AMP_NODE<n>_JITTER_... for one node

- It is set at the start of each transmission, from how late the packets were before. The first
  transmission of a call starts at 100 ms, because nothing is known yet.
- When packets keep coming too late in the middle of a transmission, the delay goes up at once.
- If you hear short dropouts on a bad connection, raise the minimum. The same number for both is
  a fixed delay: `200` and `200` is how it was.
- The log says what it is: "Start TS ..., delay 40 ms".
- Each hub on the way adds its own delay, so it counts twice for nodes that are on two hubs.
- The parrot's real time echo has its own setting, `AMP_PARROT_ECHO_JITTER_MS`.

# DTMF Mute

Someone who keys in a command slowly holds up everybody else, above all on simplex nodes, 
and an ASL node only mutes the tones after a moment, so a blip of each one is heard. The hub
can mute a caller as soon as it sends DTMF, for the rest of that transmission:

    AMP_DTMF_MUTE=ON        # default OFF; AMP_NODE<n>_DTMF_MUTE for one node

- **None of the tones are heard,** not even the start of the first one: the audio of every 
  caller is held for 60 ms, which is longer than it takes to recognize a digit, and what is 
  held then is thrown away. That is also the cost: with this on, everyone is heard 60 ms later.
- The others stop receiving that caller, so their nodes unkey and the net can go on. 
- It is heard again the next time it transmits (after it unkeys, or after half a second with
  no audio from a node or app that doesn't say when it unkeys).
- The commands still work, and nothing changes in the parrot.
- Digits that a node or app sends as data, with no tones in the audio, mute it in the same
  way if it is transmitting at that moment.
- A voice can be taken for a digit, but very rarely: in tests with 5 hours of recorded speech
  it never happened, and with the same speech made to sound like five kinds of poor radio (26
  hours in all) it happened twice. The caller is then muted until it unkeys.
- A digit in a lot of noise takes longer to recognize (about 0.1 s), so a little of it can be
  heard. So can a blip shorter than about 1/20 s from a node that uses the GSM codec.
- A link to another system is one caller: if somebody there sends DTMF, everything from that 
  link is muted until it unkeys. Trunks between hubs are never muted: turn this on on each hub.
- While it is muted a caller shows as "DTMF mute" in `amp-hub-rx calls`, and the log says who 
  sent which digit. The archive still has all that it sent.

# Noise Check

A node with its squelch open, or with a bad cable, can fill the conference with noise for 
minutes. The hub can mute it, and in the end tell it so and disconnect it:

    AMP_NOISE_CHECK=ON          # default OFF

What counts as noise: an open squelch (with the filters that radios have, or without), other
steady hash, and the buzz of the mains (50 or 60 Hz with harmonics), when there is nothing 
else in the audio. A voice with noise or hum behind it is fine, and so are test tones, quiet
backgrounds and pauses.

1. After 2 seconds of it (`AMP_NOISE_SEC`, at least 1) the caller is muted until it stops 
   transmitting. Those 2 seconds are heard by the others. After a voice in the same 
   transmission it takes 3 seconds more, as somebody may only be thinking.
2. The same happens the second time.
3. The third time (`AMP_NOISE_STRIKES`) it is muted too, and when it has stopped transmitting
   it gets a message that only it hears, and is disconnected.

The times count for one connection, and are forgotten when there is no noise for an hour 
(`AMP_NOISE_FORGET_MIN`). `AMP_NOISE_STRIKES=0` only mutes, and never disconnects anybody.

The message is `AMP_NOISE_WARNING`. `$node`, `$call` and `$our_node` are filled in as in the
bridging warning (see below), and **`$clip` is where the caller's own noise is played back**: 
put it first, last or in the middle, or leave it out for no playback. The default is

    AMP_NOISE_WARNING="Attention, node $node $call. You are sending noise to $our_node, which is potentially harmful interference to the network. This is what we hear from you. $clip Please check your equipment. You are now being disconnected."

`AMP_NOISE_CLIP_SEC` (default 3, up to 10) is how much is played. It is only kept in memory, so 
this works without the archive, and it isn't played louder than the speech.

**Hubs.** A node that has 4 or more others behind it (`AMP_NOISE_HUB_NODES`) is treated as a hub, 
since the noise is probably from somebody who is connected to it. It is muted each time, as 
all others, but:

1. The first two times nothing is said.
2. The third and fourth time (from `AMP_NOISE_HUB_WARN_FROM` on) it gets a warning when it has 
   stopped transmitting, and stays connected. It is heard, and hears the others, during that.
3. The fifth time (`AMP_NOISE_HUB_STRIKES`) it is told so, hears its noise and is disconnected.

Everybody on that hub hears what is said to it. The messages are

    AMP_NOISE_HUB_WARNING="Attention, node $node $call. Your hub is sending noise to $our_node, which is potentially harmful interference to the network. It may come from one of the $count nodes that are connected to you. Please find it, and disconnect it. If this goes on, your hub will be disconnected."
    AMP_NOISE_HUB_DROP_WARNING="Attention, node $node $call. Your hub is still sending noise to $our_node. This is what we hear from you. $clip Please check the nodes that are connected to you. Your hub is now being disconnected."

`$count` is how many nodes are behind it, and `$left` how many times more it can happen until it is 
disconnected. `$clip` works in both. 

- The count is from the list that nodes send of everything that they reach, so a small node that
  is connected to a big hub counts as a hub too. App users have no list, and are never hubs.
- `AMP_NOISE_HUB_NODES=0` turns this off: hubs are like all others. `AMP_NOISE_HUB_STRIKES=0` 
  only warns them, and never disconnects them.
- If `AMP_NOISE_STRIKES` is changed, hubs are warned from that time on, and disconnected two 
  times later, unless their own settings say something else.

**Good to know**

- Noise under -36 dBFS (`AMP_NOISE_LEVEL_DB`) is left alone. 
- `AMP_NOISE_IGNORE=503681,503682` are nodes or call signs that are never checked. Trunks
  between hubs aren't either (turn this on on each hub), and permanent links are muted but not
  disconnected.
- A caller whose voice is as weak as the noise behind it can be taken for noise.
- A node that never stops transmitting stays muted, and isn't told anything, since it couldn't 
  hear it. `AMP_RX_TIMEOUT_DROP_SEC` (see RX Timeout) disconnects it.
- Noise in bursts that are shorter than `AMP_NOISE_SEC` isn't muted.
- A muted caller shows as "noise mute" in `amp-hub-rx calls`, and the log says who and why.

# Allow And Deny Lists

Each node has an **allowlist** and a **denylist**, used the way ASL3 uses them, and two
policies: one for nodes and one for app users (RepeaterPhone, DVSwitch Mobile, ...).

    AMP_NODE_POLICY=allowlist    # only nodes on the allowlist may connect
    AMP_APP_POLICY=open          # any app user may connect, except the denylist

`open` (the default) lets anyone in but the denylist; `allowlist` lets in only the
allowlist. The denylist always wins. Node numbers on a list match nodes, call signs
match app users (in any case). Our own links to a node on the denylist are refused too.
Every node has its own lists and policies (`AMP_NODE<n>_NODE_POLICY`, `AMP_NODE<n>_APP_POLICY`).

The lists are changed with ASL3's commands, so allmon3's menu items work as they are:

    amp-hub-rx 'database put allowlist/672731 506310 "spoke"'
    amp-hub-rx 'database put denylist/672731 N0CALL "abuse"'
    amp-hub-rx 'database del denylist/672731 N0CALL'
    amp-hub-rx 'database show allowlist/672731'
    amp-hub-rx 'database deltree denylist/672731'
    amp-hub-rx lists                      # the policies and the lists

They are kept in `AMP_LISTS_FILE` (default `/var/lib/amp-hub/lists.json`, or
`lists-<number>.json` for the other nodes), which can be written by hand and is read
again when it changes:

    {"allowlist": {"506310": "spoke", "506311": "spoke"}, "denylist": {"N0CALL": "abuse"}}

A call that isn't let in is refused before it is answered, and logged. A node or app
user that is already connected is dropped within a second when the lists stop letting
it in (put on the denylist, or taken off the allowlist with the `allowlist` policy),
whether the change is a command, amp-central or the file. That is only for callers that
came in: links we made (the links file decides those), trunks between hubs and links
between this hub's own nodes are left alone. EchoLink stations are checked against the
EchoLink node's lists the same way.

**With amp-central** the lists are kept there and are the same on every hub: an entry
added or removed on the Lists page goes to every hub at once, and a hub that was offline
gets the changes when it comes back. To start, import a hub's lists on the Lists page
(or add an entry); until then amp-central doesn't touch the hubs' lists. Each hub keeps
its own policies. Changes made on a hub directly are replaced by amp-central's lists the
next time it sends them, so make them in amp-central.

# Speech

What the hub says (greetings, warnings, announcements) comes from Piper, on the hub
itself, or from ElevenLabs:

    AMP_TTS_ENGINE=ELEVENLABS
    AMP_ELEVENLABS_API_KEY=sk_...
    AMP_ELEVENLABS_VOICE_ID=<the voice ID from your ElevenLabs voice library>
    AMP_ELEVENLABS_MODEL=eleven_v4_turbo     # the default

- The hub asks for 48 kHz PCM, so nothing is lost on the way.
- What was said before is kept on disk, in the service's cache folder
  (`/var/cache/amp-hub`), so each piece of speech is paid for only once, also after a
  restart. `AMP_TTS_CACHE_DIR` puts it elsewhere (`OFF`: only the last 64, in memory),
  and `AMP_TTS_CACHE_MB` (1024) is the most it may take: what was used longest ago
  goes first. A piece is kept with its voice, model, speed and language, so changing
  any of them never plays the old speech.
- Speech is asked for a sentence or a clause (up to a comma) at a time, and the pieces
  are joined with a short pause (300 ms after a sentence, 150 ms after a comma). What
  repeats ("Parrot connected.", "CODEC is Opus.", "Peak is minus 8db,") is then paid
  for once, whatever it is said with. `AMP_TTS_PIECES=SENTENCES` cuts only at the end
  of sentences; `OFF` asks for the whole text at once: the voice flows best across it,
  but every new combination is paid for.
- If ElevenLabs can't be reached or says no (a wrong key, no credits, a model the
  account can't use), the hub logs why and Piper says it instead.
- The text that is spoken goes to ElevenLabs (node numbers, call signs), and the key is
  in the settings file: keep that file readable by root only.

Whichever it comes from, speech is brought to **-23 LUFS** (EBU R 128: the loudness
is measured over the whole phrase, with BS.1770's gates), with the peaks kept under
-1 dBFS, so every voice is as loud as the others. `AMP_TTS_LUFS=-20` sets another
loudness, `AMP_TTS_LUFS=OFF` leaves speech as it comes.

**"Node ... connected/disconnected"** is only said to the callers who just gave a
link command (`*3`, `ilink`), never to everyone, and is off unless
`AMP_LINK_ANNOUNCEMENTS=ON`.

**Telling the other nodes.** `AMP_LINK_TELEMETRY=ON` tells the nodes that are connected about each one that connects or 
disconnects, and passes on what they say about theirs, as AllStarLink nodes do. It is text, not audio: each node decides
whether it says it ("523790 connected to 506311"). Ampersand for a node does if **Announce Connections** includes the nodes
behind its links. An AllStarLink node does if its telemetry is on (`telemdefault = 1`; with 2, only for a short time after a 
command), and may then transmit it, so on a busy hub this can be a lot of talk on the air. It is off by default. Every hub 
between two nodes needs it, trunk spokes and the core included.

# Greeting App Callers

Callers who come in through an app (ASL App Authentication: RepeaterPhone, DVSwitch
Mobile, ...) can be greeted, after `AMP_APP_GREETING_DELAY_MS` (3000 by default), with a
sound file (`AMP_APP_GREETING_FILE`) or with words. Only app callers hear it: not nodes,
not EchoLink stations, not links. The words can say how many are connected, with one
text for when there are others and one for when the caller is alone:

    AMP_APP_GREETING_TEXT="This is the blind hams east coast hub. There are $links stations connected."
    AMP_APP_GREETING_TEXT_ALONE="This is the blind hams east coast hub. You are currently the only connected station."

`$links` is how many are connected, the caller included (so the alone text is used when
it would be 1); a link to another node of this hub, such as EchoLink's node, counts as
the stations on that node. `$alinks` is that and every node behind the links as well
(the nodes that each linked node says it is linked to, each one once): the whole
network the caller will hear. It can be a few seconds behind a node that has just
linked, until that node has sent its link list. `$node` is the node's number and `$callsign` the caller's
call sign. Without the alone text, the first is said then too.

The caller hears only the greeting: the conference is heard when the greeting is over
(nothing is heard during the delay before it either). Other messages to one caller, such
as the bridging warning and the answers to commands, also replace the conference while
they are said. Everyone else goes on hearing the conference, and the caller is heard.

The installer sets both to "Welcome to node" and the node's number. 

`AMP_NODE0_GREETING` (`AMP_NODE<n>_GREETING` for the other nodes) is something else:
words said to **every** caller as it connects, nodes that link in included, so the
linking node's radio transmits it. It is off unless set. (Hubs installed before
2026-12-13 have it set to "Welcome to node ..."; comment it out to greet only app
callers.)

# IAX Users (Clients Without App Authentication)

An IAX client (iaxRpt, DVSwitch Mobile in IAX mode, a softphone) can log in with a name
and secret of its own, like a `[user]` with `auth=md5` in Asterisk's `iax.conf` and
the `[iaxclient]` example of ASL3, instead of App Authentication. The users are in
`/etc/amp-hub-users.conf` (`AMP_IAX_USERS` for another place), not in the env file:

    [n2dyi]
    secret = a-long-random-secret
    callsign = N2DYI

    ; one login that a few people share: the callsign comes from the caller ID
    [iaxuser]
    secret = another-long-random-secret
    callsigns = N2DYI, K6DLK

    [kd2abc]
    secret = a-third-long-random-secret
    callsign = KD2ABC
    nodes = 506314        ; only this node of the hub (default: all of them)
    calltoken = no        ; an older client that can't do call tokens

    sudo chown root:amp-hub /etc/amp-hub-users.conf
    sudo chmod 640 /etc/amp-hub-users.conf

The hub reads the file again when it changes (no restart) and logs "Local IAX users: 3
from /etc/amp-hub-users.conf: iaxuser, kd2abc, n2dyi", with any line it didn't
understand. `etc/amp-hub-users.conf` has the template.

In the client the server is the hub's address and IAX port, the user name and secret as
in the file, and the number to dial is the node's number.

- **Always the secret.** A user gives its secret on every call, whatever
  `AMP_IAX_AUTHMODE` is, and a wrong one is refused. The secret has to be kept as it is
  (IAX's MD5 login needs it), so the file is readable by the hub only. Make them long
  and random: the hub logs a warning for one under 12 characters.
- **Who it is.** With `callsign`, that is who the user is on the node: the app greeting
  (`AMP_APP_GREETING_TEXT`), "User N 2 D Y I connected", the link list, the allow and
  deny lists (as an app caller's callsign is) and the logs. Without it, the callsign
  is taken from the caller ID: the first word of the caller name ("N2DYI Dustin"), or
  else the calling number. With `callsigns`, only those are let in. Anyone who has a
  shared login's secret can give any of its callsigns: a login of one's own is better.
- **Again.** A user that calls in again with the same callsign (its network changed,
  say) replaces its call that is still up.
- **Registration.** A client that registers (`REGREQ`) is answered after the same
  secret, every 60 s to 3600 s as it asks. Registering isn't needed to call in; it's
  answered so that a client that wants to register doesn't report an error.

# Broadcasts

A broadcast node is one whose connection takes over the main channel, for example a node
that plays a news bulletin. While it is connected, only it and the nodes allowed to
transmit are heard there:

    AMP_BROADCAST_NODES=506316
    AMP_BROADCAST_ALLOWED=506310,N0CALL     # optional: node numbers or call signs

- It counts as soon as it is connected to the main channel, whichever end dialed.
- Everyone else still hears the broadcast and the allowed nodes. What they send isn't
  heard, recorded or streamed, and doesn't key anyone. Nothing is said to them.
- Their DTMF commands still work: they can go to another channel or to the parrot, where
  they are heard as usual. The other channels aren't touched.
- **Hubs that share channels** (trunks) are told, and keep their own callers out of the
  main channel too, so a caller on a spoke can't be heard by the others on that spoke
  either. The allowed nodes are allowed on every hub. Set the broadcast nodes on the hub
  they connect to; the others need nothing (the spokes have to be this version or later).
- When it disconnects, everyone is heard again. If a spoke stops hearing from the hub
  with the broadcast (it stops answering), the spoke ends the broadcast itself after
  20 s.
- `amp-hub-rx calls` shows the calls that aren't heard as "not heard". The log says when
  a broadcast starts and ends (`Broadcast:` lines), and when a caller who isn't heard
  transmits.

# Loops

When two nodes that are linked here are also linked to each other, directly or through
others, what is said goes round and round. The hub finds this in the link lists that the
nodes send: two links that each lead to the other, or both to the same node. The one that
reaches fewer nodes (a node that is linked elsewhere too, rather than another hub's
network; of two that reach as many, the one that connected last) is told, and dropped if
the loop is still there after
`AMP_LOOP_GRACE_SEC` (20 by default) and up to 9 s more, which depends on the hub's node
number so that two hubs don't both break the same loop. It is all in the log ("Loop: ..."). 

- Nobody is exempt, the bridgeignore list included. A permanent link, a trunk, another
  node of this server or a node in `AMP_LOOP_KEEP` is only kept in preference to the other
  link; if both are, the loop is only logged. `AMP_LOOP_KEEP` is for the links that
  another hub dials to this one (they aren't permanent links here):
  `AMP_LOOP_KEEP=503681,503682`.
- A node that is in the network already, behind another link, isn't dialed (`ilink 3`,
  `*3`). A permanent link waits until it isn't.
- Private nodes (under 2000), app users and monitor links don't count, nor do links in
  different channels. A node that doesn't send its link list can't be checked.

It is on by default: `AMP_LOOP_CHECK=OFF` (or `AMP_NODE<n>_LOOP_CHECK=OFF`) turns it off.

# Nodes That Bridge Others To Us

ASL nodes regularly say what they are linked to. A connected node whose list has nodes
in it that aren't ours (this node, the other nodes on this server, and the nodes
connected here directly) is bringing them into this node. With

    AMP_BRIDGE_CHECK=ON
    AMP_BRIDGE_GRACE_SEC=60

such a node is told so, and only that node hears it; if it is still bringing them in
`AMP_BRIDGE_GRACE_SEC` later it is dropped (if it unlinks in time, it stays). The warning
is set per node with `AMP_BRIDGE_WARNING` (or `AMP_NODE<n>_BRIDGE_WARNING`), so it can say
whom to contact. `$node`, `$call`, `$nodes`, `$our_node` and `$seconds` are filled in:

    AMP_BRIDGE_WARNING="Attention, node $node $call. You are bridging node $nodes to $our_node. Please disconnect them within $seconds seconds to stay connected to us. To be added to our trusted list, contact N2DYI. Thank you."

(numbers and call signs are read out a character at a time). `$call` comes from
AllStarLink's list of nodes, which the hub fetches once a day while the check is on
(`AMP_ASTDB_URL`, default `https://allmondb.allstarlink.org/`, `OFF` not to fetch; kept in
`AMP_ASTDB_FILE`, default `/var/lib/amp-hub/astdb.txt`).

Never checked: nodes on the **bridgeignore** list (trusted hubs and repeaters, kept apart
from the allowlist: `database put bridgeignore/672731 506320 "club hub"`, or amp-central's
Lists page), our own permanent links, trunks between hubs, and app users. A node being
warned shows as "bridging" in `amp-hub-rx calls` and amp-central.

# EchoLink

EchoLink stations connect to a node of their own on the hub (a private node, for
example 1999, set up like any other node: `AMP_NODE1_NUMBER=1999`), and that node is
linked to the conference with an ordinary permanent link, so it shows in allmon3 and
amp-central, can be dropped with `ilink 1` and is dialed again if it goes. A node on
the same hub is linked by its number alone:

    amp-hub-rx "rpt cmd 506311 ilink 13 1999"

The settings (the call sign and password are the ones EchoLink validated for you):

    AMP_NODE1_NUMBER=1999
    AMP_ECHOLINK_NODE=1999
    AMP_ECHOLINK_CALL=N0CALL-L
    AMP_ECHOLINK_PASSWORD=secret
    AMP_ECHOLINK_LOCATION="Blind Hams hub"
    AMP_ECHOLINK_INFO="Blind Hams hub, AllStar node 506311"
    AMP_ECHOLINK_MAX=10

- **The firewall:** UDP 5198 and 5199 in (`AMP_ECHOLINK_PORT`, the control port is the
  next one), and TCP 5200 out to the directory. EchoLink's ports are fixed, so **one IP
  address can have only one EchoLink station**: a hub and thebridge each need an
  address of their own.
- **The directory:** the hub logs in every 6 minutes, ONLINE, or BUSY when all
  `AMP_ECHOLINK_MAX` connections are in use, with `[connected/max]` after the location.
  It fetches the list of stations every 10 minutes (`AMP_ECHOLINK_LIST_SEC`) from
  `AMP_ECHOLINK_SERVERS` (default naeast, nasouth, servers and backup.echolink.org).
- **Who gets in:** a station that is in the directory at the address it comes from (as
  EchoLink's own software checks), that the private node's allow/deny lists let in (by
  its node number or its call sign: `database put denylist/1999 3123456 ...` or
  `database put denylist/1999 N0CALL ...`), while there is room. A station that is
  refused for lack of room is told why. These lists are EchoLink's own (the private
  node's file, `AMP_NODE1_LISTS_FILE`, and its policy, `AMP_NODE1_NODE_POLICY`): your
  conference node's lists are for its IAX callers, and the hub's own nodes always get
  through each other's lists (the link to the conference).
- **Node numbers:** a station is a call to the private node numbered 3 and its EchoLink
  number in 6 digits, as on ASL: EchoLink 12345 is 3012345 (in `calls`, allmon3 and
  amp-central). `ilink 3 3012345` (or DTMF `*33012345`) on the private node connects to a
  station.
- **Staying connected to a station:** `ilink 13 3012345` on the private node makes it
  a permanent link, kept in the private node's links file (`links-<node>.json`). The
  hub connects to it when it starts, and again whenever it isn't connected: right
  away after the station says goodbye, and after a station that just goes quiet is
  dropped (60 s without hearing from it). It tries every 5 s at first, then less
  often, up to once a minute. `ilink 11 3012345` takes the link away.
- **Levels:** a tone goes through to and from the stations within 1 dB of its level,
  for every CODEC (checked with 1 kHz at -16 dBFS).
- **Limiter:** `AMP_ECHOLINK_LIMITER=ON` puts a brick wall limiter on the audio from
  the stations and on what goes to them: no peak goes over `AMP_ECHOLINK_LIMITER_DBFS`
  (default -5). It looks ahead 2 ms, so it turns the audio down smoothly instead of
  clipping it, and it comes back up over 100 ms. Audio under the ceiling is left alone.
- **Chat:** what one station types goes to the others and to the log;
  `echolink chat <text>` sends some. Stations are shown the info text and who is
  connected.
- **Commands:** `echolink` (the directory and who is connected), `echolink find
  <number|call>`, `echolink connect <number|call>`, `echolink drop <number|call>`,
  `echolink chat <text>`.

# USRP (DVSwitch)

A node can have a USRP partner, as ASL3's `chan_usrp` gives a node one with
`rxchannel = USRP/...`: DVSwitch's Analog_Bridge, or another program that speaks USRP. It
is a call into the node that is always there, as the node's own radio would be. Each
node can have its own (`AMP_NODE1_USRP_...` for the second node, and so on).

    AMP_USRP_RXPORT=32001
    AMP_USRP_TXPORT=34001

`RXPORT` is where the hub takes packets: Analog_Bridge's `txPort`. `TXPORT` is where the
hub sends them: Analog_Bridge's `rxPort`. The partner is on this computer unless
`AMP_USRP_HOST` says where it is. Or copy the setting from rpt.conf, which has the ports
the other way around (host, the port the hub sends to, the port it takes packets on):

    AMP_USRP=127.0.0.1:34001:32001

In Analog_Bridge.ini that is:

    [USRP]
    address = 127.0.0.1
    txPort = 32001
    rxPort = 34001

Restart the hub after you change these. The log says what it listens on:
`USRP 506311: "usrp", in on 127.0.0.1:32001, out to 127.0.0.1:34001`.

- **Audio:** 16 bit linear at 8 kHz, 20 ms a packet, as chan_usrp (DVSwitch's mu-law
  and ADPCM USRP audio aren't taken, as chan_usrp doesn't take them). What the partner sends is heard on the node; what the
  node hears goes to the partner, keyed, and a keyup 0 packet when it stops. The partner
  doesn't hear itself.
- **Who is talking (metadata):** DVSwitch's SET_INFO packet (the call sign, DMR ID and
  talk group of a station on the digital side) is the call's talker ID, and goes into the
  log: `USRP 506311: talker N0CALL, DMR ID 3112345, talk group 91, slot 1`. The other
  way, the hub sends the partner a SET_INFO with whoever is talking on the node, within a
  second of the start of a transmission and whenever the talker changes: the call sign
  that node sent, or else its node number (an app user's call sign). The DMR ID and talk
  group in it are 0, so Analog_Bridge keeps its own. `AMP_USRP_METADATA=OFF` stops it.
  Other text from the partner goes into the log.
- **DTMF:** DTMF packets, and DTMF tones in the partner's audio (as chan_usrp with DTMF
  decoding on), are commands on the node, as from any caller: `*3`, `*0N` for a channel,
  and so on. `AMP_USRP_DTMF=OFF` stops the tones being taken as commands.
- **Not a link:** it isn't in the link lists, `calls`, allmon3 or the stats, isn't
  dropped by `ilink 6`, and has no time limit or RX timeout, as a node's own radio.
  During a broadcast it is kept out of the main channel like any caller unless its name
  (`AMP_USRP_NAME`, default `usrp`) is in `AMP_BROADCAST_ALLOWED`.
- **Who may send:** with the partner on this computer, the hub listens on 127.0.0.1 only
  (as chan_usrp). With a partner elsewhere it listens on every address
  (`AMP_USRP_BIND` to choose one) and takes packets from the partner's address only;
  open the RX port in the firewall to that address alone.
- **Asking how it is doing:** `amp-hub-rx usrp` (or `amp-hub-rx "node 1999 usrp"` for
  another node) gives its ports, whether each side is keyed, the packet counts, and the
  talkers each way.

# Private Nodes

With `AMP_IAX_AUTHMODE=REQUIRED` a node that calls in has to be registered with
AllStarLink (its key, or the address its number is registered at). Private nodes, which
aren't, can be listed the way rpt.conf's `[nodes]` lists them: the node number and the
URI it is reached at. The same entry works both ways:

- **calling it:** `ilink 3 1999` (and the links file) goes to that URI. A host name is
  looked up for each call. The URI can ask for another number than the node's own (ex:
  `51018` at `radio@host.example.com:4569/151018,NONE`): it is 51018 to this hub;
- **its calls:** a call that says it is 1999 is let in if it comes from that URI's host
  (a host name is looked up again every 5 minutes), and refused if it doesn't.

    amp-hub-rx "private put 1999 radio@192.0.2.5:4569/1999,NONE"
    amp-hub-rx "private del 1999"
    amp-hub-rx private            # the table, with the addresses the hosts are at

They are kept in `AMP_PRIVATE_NODES_FILE` (default `/var/lib/amp-hub/private-nodes.json`),
which can be written by hand and is read again when it changes:

    {"nodes": {"1999": "iax:radio@192.0.2.5:4569/1999,NONE"}}

The allow/deny lists still apply to private nodes.

**One node open, the others not** (the `x` of extensions.conf): `AMP_NODE<n>_AUTHMODE=OPEN`
lets unregistered nodes call that node while the others follow `AMP_IAX_AUTHMODE`
(`AMP_NODE<n>_AUTHMODE=REQUIRED` does the opposite). The hub's own nodes always take
each other's calls (ex: the link to EchoLink's node).

# Back Door Numbers

A back door number is another number for a node, for a node that shouldn't get
everything the node has to tell, for example a large legacy (HamVoIP) node during a net
with 200 connections, which a "telemetry storm" is too much for:

    AMP_BACKDOOR_NODES=1666        # node 0; AMP_NODE<n>_BACKDOOR_NODES for the others

The legacy node connects to 1666 (in its rpt.conf:
`506310=radio@506310.nodes.allstarlink.org:4569/1666,NONE`). Then:

- **Audio** goes both ways: a call to 1666 is in 506310's conference.
- **What it is told:** that it is connected to 1666, and of the other nodes connected to
  1666 in its link list: nothing about 506310's other links, no announcements (no
  greeting, no "node ... connected"), no text. (What is meant for it alone still is,
  ex: an RX timeout.)
- **What everyone else sees:** the nodes on 1666 are 506310's own links, in the link
  lists 506310's other links are told, in `calls`, allmon3, amp-central and the stats
  AllStarLink gets.
- **The rules** are 506310's: the same authentication and allow/deny lists. A node on a
  back door isn't checked for bridging (it is there to bring its network in).

# Links To Other Nodes

The hub can connect out to other nodes, with app_rpt's `ilink` functions:

    amp-hub-rx "rpt cmd 672731 ilink 3 2000"       # connect to 2000
    amp-hub-rx "rpt cmd 672731 ilink 2 2000"       # monitor 2000 (it doesn't hear the hub)
    amp-hub-rx "rpt cmd 672731 ilink 1 2000"       # disconnect 2000
    amp-hub-rx "rpt cmd 672731 ilink 13 2000"      # a permanent link to 2000
    amp-hub-rx "rpt cmd 672731 ilink 11 2000"      # 2000 isn't permanent any more (and is dropped)
    amp-hub-rx "rpt cmd 672731 ilink 6 0"          # disconnect everything but the permanent links
    amp-hub-rx "rpt fun 672731 *32000"             # the same as pressing *32000

| ilink | Function |
|-------|----------|
| 1     | Disconnect a node |
| 2     | Connect in monitor mode |
| 3     | Connect (transceive) |
| 6     | Disconnect everything except the permanent links (callers too, as app_rpt does) |
| 8     | Connect in local monitor mode (the same as 2 on a hub, which has no local radio) |
| 11, 12, 13, 18 | The permanent forms of 1, 2, 3 and 8 |

Connecting to a node that is already connected only changes its mode. Instead of a
node number, the target can be given in full (`iax:user@host:port/node,secret`), for a
node that isn't to be looked up in AllStarLink's DNS.

**Permanent links** are kept in `AMP_LINKS_FILE` (default `/var/lib/amp-hub/links.json`).
They are dialed when the hub starts and dialed again when they drop, after 5 seconds and
then less and less often (up to a minute apart). The file can be written by hand (it is
read again when it changes, and a mistake in it is reported and leaves the links as they 
were):

    {"links": [
      {"node": "506310", "mode": "T", "trunk": true},
      {"node": "2000", "mode": "R", "target": "iax:radio@hub2.example.com:4569/2000,NONE"}
    ]}

`mode` is `T` (transceive) or `R` (monitor). `trunk` marks a link to another Ampersand
hub; it is kept for the channels that will be shared between hubs (it changes nothing
yet). `amp-hub-rx links` shows the permanent links and whether each one is up. When a
node that the hub is linked to restarts, the hub finds out at once (the node says it
doesn't know the call) and dials again, rather than waiting a minute for the call to
time out.

Other commands for the calls:

    amp-hub-rx calls                       # every call: mode, channel, keyed, address, times
    amp-hub-rx "call drop 2000"            # drop a node (or a call sign)
    amp-hub-rx "call channel 2000 3"       # move a node to channel 3 (0: the main channel)
    amp-hub-rx "rpt lstats 672731"         # app_rpt's list of connections
    amp-hub-rx "rpt nodes 672731"          # the connected nodes

The hub's own commands (`calls`, `call ...`, `links`, `playback ...`, `squelch trim ...`,
`emphasis ...`, `denoise ...`)
also work with `rpt` in front, for tools that only let `rpt` commands through.

# Allmon3 (AMI)

The hub can answer the Asterisk Manager Interface the way an ASL3 node does, enough for
an unmodified allmon3 to show who is connected and who is talking, and to connect and 
disconnect nodes. It is off unless `AMP_AMI_USERS_FILE` names a file of users:

    {"users": [
      {"username": "allmon", "secret": "a long secret", "permit": ["192.168.1.10"]},
      {"username": "viewer", "secret": "another", "write": false}
    ]}

`permit` lists the addresses (or IPv4 networks, ex: `10.0.0.0/8`) that the user may connect
from (anywhere when it isn't there). `"write": false` lets a user look but not change 
anything. `AMP_AMI_BIND` is where it listens (default `127.0.0.1:5038`; use 
`0.0.0.0:5038` for an allmon3 on another machine, and keep the port behind a firewall: 
like Asterisk's, the protocol isn't encrypted).

In allmon3's `allmon3.ini` the hub is set up like any node:

    [672731]
    host=hub.example.com
    port=5038
    user=allmon
    pass=a long secret

What it answers: `Login`, `Logoff`, `Ping`, `Command` (any `amp-hub-rx` command,
plus `core show version` and `core show uptime`), and `RptStatus` with `XStat` and
`SawStat`. There are no events.

**Nodes that never show as transmitting.** When nodes are linked together, each one shows the
link to the next one as transmitting whenever anybody behind it talks. `AMP_AMI_HIDE_KEYED` 
lists connected nodes (or call signs) that are never shown as transmitting, so that only the 
station that is really talking stands out. For example, when 503681 links 503680 and 503682 together:

    AMP_AMI_HIDE_KEYED=503680,503681,503682

If the nodes are on the same hub, that one line is enough. Otherwise each hub lists the nodes that 
are linked to it. `AMP_NODE<n>_AMI_HIDE_KEYED` is for one node only. These nodes are still in the 
list of connections and are heard as usual, but the time since they last transmitted isn't shown 
either. This is for the manager (allmon3, Supermon) and the `rpt` commands: the hub's own `calls`, 
its web page and amp-central still show everything. The node's own status (`RPT_RXKEYED` and
`RPT_TXKEYED`) doesn't change either: it still says that something is received or sent.

# Connection Log (Supermon)

The hub can write who connects and disconnects to a file, in the format of Supermon's own 
connection log (the one that its `smlogger` script writes from `connpgm` and `discpgm`). No script is 
needed:

    AMP_CONNECT_LOG=/var/log/amp-hub/connectlog

A line is added for each one:

    Tue Dec 29 09:15:02 EST 2026 == 503681 Connected AllStar 2000 <=IN== W1AW ARRL Newington, CT (192.0.2.1)
    Tue Dec 29 09:20:41 EST 2026 == 503681 Disconnected AllStar 2000 =v= W1AW ARRL Newington, CT (192.0.2.1)

`<=IN==` means that they connected to the hub, `=OUT=>` that the hub connected to them. Apps and phones are
`Callsign`, and EchoLink stations `EchoLink`. All of the hub's nodes can use one file (each line says 
which node it was), or a node can have its own with `AMP_NODE<n>_CONNECT_LOG`. A channel's calls between 
hubs aren't logged. When the hub itself stops, the ones that were connected get no line.

Who a node belongs to comes from AllStarLink's list, which the hub fetches once a day when this is on 
(see `AMP_ASTDB_URL`).

Supermon shows `/var/log/asterisk/connectlog` on the computer that it runs on. If that is the hub's:

    sudo mkdir -p /var/log/asterisk
    sudo ln -s /var/log/amp-hub/connectlog /var/log/asterisk/connectlog

(Move a log that is there already out of the way first.) If Supermon is on another computer, the file has 
to be copied or shared there.

The file isn't emptied by the hub. It can be moved away or rotated at any time, and the hub starts a new one. For 
example, `/etc/logrotate.d/amp-hub`:

    /var/log/amp-hub/connectlog /var/log/amp-hub/aprs.csv {
        monthly
        rotate 12
        missingok
        notifempty
    }

# APRS Packets (Direwolf)

The hub can decode the APRS packets (AX.25, 1200 bit/s) that callers send, and log them to a file. Each 
caller is decoded by itself, before anything is mixed, so a packet isn't lost because somebody else is 
talking, or sending noise, at the same time. Two callers can even send one at the same time. Direwolf does the decoding, and 
has to be installed:

    sudo apt install direwolf

Then, in `/etc/amp-hub.env`:

    AMP_APRS_LOG=/var/log/amp-hub/aprs.csv

It doesn't need a sound card, a virtual audio device or a configuration of its own. The file is Direwolf's own CSV log, with 
one difference: the first column (`chan`) is the node number, or call sign, of the caller that sent it:

    chan,utime,isotime,source,heard,level,error,dti,name,symbol,latitude,longitude,speed,...
    2000,1798549765,2026-12-29T13:09:25Z,W1AW-9,W1AW-9,51(14/14),0,!,W1AW-9,/>,41.714667,-72.727000,...

- `AMP_APRS_NODES=2000,2001` decodes only those callers. Without it, all of them are.
- `AMP_APRS_IGNORE=503681,503682` leaves those callers out (see "Several hubs" below).
- `AMP_NODE<n>_APRS_LOG` and `AMP_NODE<n>_APRS_NODES` are for one node. When several of the hub's nodes have this on,
  the links between them aren't decoded, so a packet is logged once, for the caller that sent it. 
- A packet that comes in through two other nodes is logged for each of them.
- Packets are decoded even if the caller is muted (`AMP_DTMF_MUTE`, `AMP_NOISE_CHECK`). They are still heard, as before: 
  this doesn't take them out of the audio.
- A Direwolf is started for a caller when it transmits, and ends after a minute of quiet. Each one takes about 12 MB of 
  memory, and little processor time. There are at most 32 at a time.
- The CODEC matters: ulaw and better are fine, while GSM can spoil packets.
- `AMP_NODE<n>_...` works for all of these settings.
- `AMP_DIREWOLF` is where the program is, if it isn't `/usr/bin/direwolf`.

**Announcing them.** The hub can also say who sent a packet, to everybody in the main channel. This is off unless 
you turn it on, and needs `AMP_APRS_LOG` too. (The text here is the default, so it can be left out.)

    AMP_APRS_ANNOUNCE=ON
    AMP_APRS_ANNOUNCE_TEXT=Attention! APRS beacon detected from $call.

It is only said when nobody is transmitting (and has been quiet for `AMP_PLAYBACK_IDLE_MS`, half a second). If the 
channel stays busy it waits, for `AMP_APRS_ANNOUNCE_WAIT_SEC` (120) at most, and is then left out. If somebody starts to 
transmit while it is being said, it finishes. 

In the text, `$call` is the station that the packet is from, spelled out (W1AW-9 is "W 1 A W dash 9"), and `$node` is the 
caller that sent it to the hub. A station isn't announced again within `AMP_APRS_ANNOUNCE_AGAIN_SEC` (30), so that a 
packet that comes in twice is said once. Set it higher for stations that send often. The log always has all of them.

The linked nodes hear the announcements as well.

**Several hubs.** When hubs that are linked to each other (ex: a core and its spokes) all decode packets, a packet 
gets to each of them, and each would log and announce it. So every hub should ignore the other hubs that it is linked to, 
and only decode its own callers. For example, with a core 503681 and the spokes 503680 and 503682:

    # on the core
    AMP_APRS_IGNORE=503680,503682
    # on each spoke
    AMP_APRS_IGNORE=503681

A packet is then logged once, on the hub that it came in on, and announced once: everybody hears it over the links. 
If only the core has Direwolf, it shouldn't ignore the spokes. It then gets what each spoke sends, which is already the mix 
of that spoke's callers.

# Central Management (amp-central)

Several hubs can be watched and run from one web page, amp-central, which runs on a
server of its own (see the amp-central README). The hub dials out to it, so nothing has
to be opened on the hub:

    AMP_CENTRAL_URL=wss://central.example.com/hub
    AMP_CENTRAL_TOKEN=<the token that "amp_central hubadd" printed>

The hub sends who is connected (and who is talking) whenever it changes, its emphasis corrections, noise reduction, squelch trims, permanent 
links and stereo positions, and what is turned on in its settings (no passwords or secrets), and runs the
commands that people send from the page (the same commands as `amp-hub-rx`; the server
decides who may send which). The connection is dialed again when it drops.
`AMP_CENTRAL_WRITE=OFF` lets the server look but not change anything. The server's
certificate is checked against the system's certificate authorities, or against
`AMP_CENTRAL_CA_FILE`.

# Checking The Node

When the node isn't registered or can't be called, this looks for the reason (as ASL3's `asl-node-auth-check`):

    sudo amp-hub --check

It changes nothing, and takes some seconds. Each line is OK, Info, WARNING or ERROR, with what to do about it below. It looks at:

* **The settings**: names that aren't known (typing mistakes), values that aren't ON or OFF, lines that do nothing, nodes without a
  password, and JSON files (ex: the manager's users) with a mistake in them, with the line.
* **This computer**: whether amp-hub runs (and is the installed version), whether it has the IAX port or another program
  took it, the address that others see, over the web and over UDP (two different ones mean a shared address, CGNAT), and the clock.
* **Each node**: whether it is registered and what the registration server said, where other nodes find it (DNS), 
  whether somebody else registers the same number, and whether other nodes can call it. For that AllStarLink's
  test server (nodeprobe.allstarlink.org) sends it a few packets.

The other options: `--node <node>` for only one node, `--json` for programs (the format is that of ASL's tool), and `--env <file>` for
another file. The exit status is 0 (no errors; there can be warnings), 1 (errors) or 2 (it couldn't be done).

`amp-hub-rx "rpt show registrations"` shows only the registrations.

# Asking The Hub Questions From A Script

Scripts on the same machine can ask the hub what it is doing, the same way
they would use `asterisk -rx` with app_rpt:

    amp-hub-rx "rpt show variables 672731"
    amp-hub-rx "rpt stats 672731"

`rpt show variables` prints `RPT_RXKEYED` (1 while any connection is
transmitting to the hub), `RPT_TXKEYED` (1 while the hub is sending audio to any
connection), `RPT_NUMLINKS`, `RPT_LINKS` (every node in the network, ex: `3,T1234,T5678,T9012`), 
`RPT_NUMALINKS`, `RPT_ALINKS` (the nodes linked here directly, ex: `2,1234TK,5678TU`, K = keyed, U = unkeyed), `RPT_ETXKEYED` and 
`RPT_AUTOPATCHUP` (these two are always 0). `rpt stats` prints the key-ups, TX 
time, kerchunks, time outs, commands run and the connected nodes. An example:

    if amp-hub-rx "rpt show variables 672731" | grep -q "RPT_RXKEYED=1"; then
        echo "someone is talking"
    fi

The command talks to a Unix socket, `/run/amp-hub/control.sock` by default
(`AMP_CONTROL_SOCKET` in `/etc/amp-hub.env`, `OFF` turns it off). By default only 
root and the hub's user and group can use it (`AMP_CONTROL_SOCKET_MODE=666` 
lets any user on the machine).

# Playing Sound Files

Sound files can be played to everyone in the conference, like app_rpt's 
`rpt playback`:

    amp-hub-rx "rpt playback 672731 /etc/asterisk/local/net-start"

(`playback 672731 ...` works too.) The file plays right away, over anyone who is 
talking. With `-h` it is held until nobody is transmitting:

    amp-hub-rx "rpt playback 672731 -h /etc/asterisk/local/id"

Several files can be given, and they play one right after the other. `-h` holds the
files after it, so a countdown can play at once and the announcement after it when
the channel is clear:

    amp-hub-rx "rpt playback 672731 countdown -h net-announcement"

Once held files start they all play through, even if somebody keys up. Each 
command is queued behind the ones before it: immediate files after the immediate 
files of earlier commands, held files after earlier held files. An immediate file
doesn't wait for held files that are still waiting for the channel to be clear.

- **Lead-in.** When audio starts from silence the hub first sends
  `AMP_PLAYBACK_LEAD_IN_MS` (default 500) of silence, so radios on the far end key up
  and their tone (CTCSS/DCS) decoders open before the first word. Files that follow
  each other don't get one.
- **Quiet before held files.** Held files wait for `AMP_PLAYBACK_IDLE_MS` (default 500)
  with nobody transmitting in the main channel.
- **Formats.** `.wav` (PCM 8, 16, 24 or 32-bit, 32/64-bit float, mu-law or A-law, any
  sample rate and number of channels), raw 16-bit signed linear `.sln48` (48 kHz), `.sln16`
  (16 kHz), `.sln`/`.raw` (8 kHz) and the other Asterisk rates (`.sln12`, `.sln24`,
  `.sln32`, `.sln44`, `.sln96`, `.sln192`), `.ulaw`/`.ul`/`.pcm` and `.alaw`. Everything 
  is resampled to the hub's 48 kHz, so the full range of the file reaches the nodes that 
  can take it, whatever their CODEC. GSM isn't supported.
- **Names.** Without an extension the hub looks for the file the way Asterisk does, best
  quality first: `.sln48`, `.wav`, `.sln96`, ..., `.sln16`, `.sln`, `.ulaw`, ... A name
  that doesn't start with `/` is looked for in `AMP_PLAYBACK_DIR` (default 
  `/var/lib/amp-hub/sounds`). If any file of a command can't be played, none of it is 
  queued.
- **Long files** are fine: they are read as they play.

`amp-hub-rx playback` shows what is playing and waiting, and `amp-hub-rx "playback stop"`
stops it and empties the queue. Playback goes to the main channel (not to nodes that 
have moved to a channel of their own) and to the Icecast streams. Playback can't be used
through a socket that any user can write to (`AMP_CONTROL_SOCKET_MODE=666`).

# Archiving What Callers Send To The Parrot

The hub's parrot (DTMF *76) can keep the audio that callers send to it (not what the 
parrot plays back). Set `AMP_PARROT_ARCHIVE=ON` in `/etc/amp-hub.env`. A WAV file is
made for each transmission, in the sampling rate of the caller's CODEC (8000, 16000 
or 48000 Hz), in the folder `AMP_PARROT_ARCHIVE_DIR` (default `/var/lib/amp-hub/archive`). 
The files are named `YYYY-MM-DD-HH-MM-SS-NODE.wav` (local time), where NODE is the 
caller's node number, or the call sign if the caller is an app. It is off unless you
turn it on. Nothing deletes the files; they take about 60 MB an hour of talking at 8 kHz,
115 MB at 16 kHz and 350 MB at 48 kHz.

# Recording What Is Heard On A Node (Archive)

A node can record what is heard on it: everybody in its main channel, mixed, and the
node's own playback, much like app_rpt's `archivedir`. It is set up per node in
`/etc/amp-hub.env` (`AMP_ARCHIVE...` for the first node, `AMP_NODE1_ARCHIVE...` and
so on for the others):

    AMP_ARCHIVE=ON              # ON: recording from the start; OFF (default): until
                                # it is turned on; NEVER: it can't be turned on
    AMP_ARCHIVE_MODE=TRANSMISSION
    AMP_ARCHIVE_FORMAT=NATIVE

* **When:** `ON` records from the moment the hub starts, but it can still be turned
  off and on. `OFF` (the default) doesn't record until someone turns it on. `NEVER`
  can't be turned on at all, for a node that must never be recorded. Turning it on
  or off lasts until the hub restarts, then the setting applies again.
* **Turning it on and off:** `amp-hub-rx "archive on"` / `"archive off"`, or the
  Archive page of amp-central (operators). `amp-hub-rx archive` says what it is
  doing, `archive list` lists the recordings and `archive delete <file>` deletes one.
* **By DTMF:** `*77` turns it on and `*78` off ("Archive on.", "Archive off."), the same
  as `archive on|off`. Only the nodes in the node's `AMP_DTMF_LINK_NODES` can use them
  (others hear "Not allowed."), and only if `AMP_ARCHIVE` (or `AMP_NODE<n>_ARCHIVE`) is
  set to `ON` or `OFF` for that node: with no list, or no setting (or `NEVER`), they do
  nothing.
* **Files:** with `TRANSMISSION` (the default) a file is made for each transmission:
  it starts when anybody is heard and ends after `AMP_ARCHIVE_HANG_MS` (2000) of
  quiet. With `CONTINUOUS` everything goes into one file without the quiet between
  transmissions (`AMP_ARCHIVE_GAP_MS` of it is kept, default none). A new file starts
  each day (`AMP_ARCHIVE_ROTATE=HOUR`: each hour), or after `AMP_ARCHIVE_IDLE_SEC`
  (600) with nothing heard. Files are named `YYYY-MM-DD-HH-MM-SS-<who>.wav` (local
  time, when they started), where who is the first caller heard, or the node for
  continuous files, and go in `AMP_ARCHIVE_DIR` (default
  `/var/lib/amp-hub/recordings/<node>`).
* **Format:** `NATIVE` (the default) is mono at the highest CODEC rate of the callers
  heard in that file: 8 kHz if they were all on ulaw, 16 kHz with a G.722 or 16K
  linear caller, 48 kHz with Opus or 48K linear (or the node's playback). `STEREO`
  is the same with each caller placed as in the Icecast stream, fixed positions
  included (see Fixed Stereo Positions In The Stream). `8K` is 8 kHz 16-bit mono.
* **Space:** the oldest files are deleted to keep the folder under
  `AMP_ARCHIVE_MAX_MB` (default 5000) and to remove files older than
  `AMP_ARCHIVE_DAYS` (default 30). Either can be 0 for no limit. An hour of talking
  takes about 60 MB at 8 kHz, 115 MB at 16 kHz and 350 MB at 48 kHz (twice that in
  stereo).
* **Downloading:** amp-central's Archive page lists each hub's recordings, and
  operators can download them there. The hub sends the file over the connection it
  already keeps to amp-central, so nothing is opened on the hub. A hub with
  `AMP_CENTRAL_WRITE=OFF` doesn't send recordings.

A file that was being made when the hub stopped is finished when it starts again
(at 48 kHz, since the callers' rates aren't known any more).

## A node of its own that records whatever it is connected to

Like an ASL node with `archivedir` that you connect to another node to record it,
give the hub a node just for this and turn its archive on:

    AMP_NODE1_NUMBER=506399
    AMP_NODE1_PASSWORD=...
    AMP_NODE1_ARCHIVE=ON

Then connect it to the node to record (`rpt cmd 506399 ilink 3 <node>`, or from
amp-central or DTMF), and drop the link to stop. While it is connected it records
each transmission it hears.

# Changing What The Parrot Says

The hub's parrot (DTMF *76) says something about a caller's recording and then
plays it back. What it says can be changed with a JSON file: the words, the
order, lists of phrases that it picks from at random, and where the recording is
played. Set `AMP_PARROT_SUMMARY_FILE` in `/etc/amp-hub.env` to the file. It is read
again whenever it is saved. The format is described in the asl-parrot project's
[docs/parrot-summary.md](https://github.com/borris84/asl-parrot/blob/codec-64bit/docs/parrot-summary.md)
(with an example in `etc/parrot-summary.example.json`). `AMP_PARROT_SPEAK_DELAY_MS` 
(default 500) is how long the parrot waits after it starts transmitting before it
speaks, for radios that need a moment to key up.

The parrot judges the level from the average (of the loudest second, in dBFS), which follows how
loud a voice sounds: way, way too high (-16 and up), critically high (-19), high (-22), good (-30), 
low (-39), very low (-59), and below that "Sorry, I didn't hear anything." with nothing played back. The 
peak is said too. It starts right away, without the `greeting.connected` and `greeting.unregistered` 
blocks and the network test of a parrot that is called.

DTMF 6 in the parrot is a real time echo: it says "Real time echo mode." (the `echo`
block) and then sends back whatever the caller sends, about 80 ms later, with no
recording and nothing said about it. DTMF 6 again says "Back to the parrot." (the
`parrot.back` block) and the parrot records and plays back again. 
`AMP_PARROT_ECHO=OFF` turns it off, and `AMP_PARROT_ECHO_JITTER_MS` (default 60) is 
its jitter buffer: less comes back sooner, but has gaps on a network with more 
jitter than that.
