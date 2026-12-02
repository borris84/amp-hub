# Amp Hub Change Log

## Unreleased (borris84 fork)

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



