# Ampersand Hub Installation/User Instructions

These are the instructions for deploying the Ampersand Hub on AWS. These instructions
are based on a manual deployment. 

Send comments/questions to Bruce MacKinnon (KC1FSZ) using the e-mail address in [QRZ](https://www.qrz.com/db/KC1FSZ).

This is experimental work that explores the potential of ASL linking 
without the use of the Asterisk PBX system. [Project documentation is here](https://mackinnon.info/ampersand/). 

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
    AMP_NODE0_GREETING="Welcome to node 9 9 9 9 9 9."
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

There are a limited number of DTMF commands supported at the moment:

| DTMF     | Function                        |
|----------|---------------------------------|
| *3nnnnn  | Calls a specific node           |
| *71      | Disconnects all outbound calls  |
| *70      | Reports all active calls        |
| *76      | Enter parrot mode (your connection only) |
| *0N      | Move your connection to channel N (1 to 9) |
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

# Asking The Hub Questions From A Script

Scripts on the same machine can ask the hub what it is doing, the same way
they would use `asterisk -rx` with app_rpt:

    amp-hub-rx "rpt show variables 672731"
    amp-hub-rx "rpt stats 672731"

`rpt show variables` prints `RPT_RXKEYED` (1 while any connection is
transmitting to the hub), `RPT_TXKEYED` (1 while the hub is sending audio to any
connection), `RPT_NUMLINKS`, `RPT_LINKS` (ex: `2,T1234,T5678`), `RPT_NUMALINKS`, 
`RPT_ALINKS` (ex: `2,1234TK,5678TU`, K = keyed, U = unkeyed), `RPT_ETXKEYED` and 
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
