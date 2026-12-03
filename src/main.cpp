/**
 * Copyright (C) 2025, Bruce MacKinnon KC1FSZ
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <execinfo.h>
#include <signal.h>
#include <pthread.h>
#include <sys/syscall.h> 

#include <iostream>
#include <cmath> 
#include <queue>
#include <thread>
#include <memory>

// 3rd party
#include <curl/curl.h>

// KC1FSZ
#include "kc1fsz-tools/Log.h"
#include "kc1fsz-tools/MTLog2.h"
#include "kc1fsz-tools/linux/StdClock.h"
#include "kc1fsz-tools/fixedqueue.h"
#include "kc1fsz-tools/threadsafequeue.h"
#include "kc1fsz-tools/threadsafequeue2.h"
#include "kc1fsz-tools/linux/MTLog.h"
#include "kc1fsz-tools/copyableatomic.h"

// amp-core
#include "NullLog.h"
#include "LineIAX2.h"
#include "EventLoop.h"
#include "Bridge.h"
#include "NodeControl.h"
#ifdef AMP_ICECAST
#include "StreamService.h"
#endif
#include "MultiRouter.h"
#include "ThreadUtil.h"
#include "MultiRouter.h"
#include "Poker.h"
#include "TTSService.h"
#include "TimerTask.h"
#include "QueueConsumer.h"
#include "voter/LineVoter.h"
#include "IAX2Util.h"
#include "AppAuthValidatorCurl.h"
#include "AudioFile.h"
#include "LinksFile.h"
#include "HubActions.h"
#include "BridgeNodeActions.h"
#include "AmiServer.h"
#include "CentralLink.h"

// asl-hub
#include "service-thread.h"
#include "NumberAuthorizerStd.h"

#define MAX_CALLS (128)
#define LINE_ID_IAX (1)
#define LINE_ID_TTS (7)
#define LINE_ID_BRIDGE (10)
#define LINE_ID_STATS (12)
#define LINE_ID_VOTER (19)

using namespace std;
using namespace kc1fsz;

static const char* VERSION = "20260404.0";
// What is reported to the ASL stats server (shared with the service thread)
static amp::StatsCounters statsCounters;
// The squelch trim of each node (how much of the end of its transmissions is cut off)
static amp::SquelchTrim squelchTrim;
// The permanent links (app_rpt ilink 12/13/18)
static amp::LinksFile linksFile;
static const char* PUBLIC_USER = "radio";

static void sigHandler(int sig);

// This variable controls the maximum number of calls that the hub can accept.
static amp::BridgeCall bridgeCallSpace[MAX_CALLS];
static LineIAX2::Call iax2CallSpace[MAX_CALLS];
// Optional audio played to app callers (loaded once at startup)
static std::vector<PCM16Frame> appGreetingAudio;

int main(int argc, const char** argv) {

    amp::setThreadName("Hub");

    signal(SIGSEGV, sigHandler);
    MTLog2 log;

    log.info("KC1FSZ ASL Hub");
    log.info("Powered by the Ampersand ASL Project https://github.com/Ampersand-ASL");
    log.info("Version %s", VERSION);
    log.info("Call capacity: %u", MAX_CALLS);

    StdClock clock;
    NullLog traceLog;

    CURLcode res = curl_global_init(CURL_GLOBAL_ALL);
    if (res) {
        log.error("curl_global_init() failed");
        return -1;
    }

    // This is a shared string that is used to pass the poke address from
    // the service thread to the main thread.
    copyableatomic<std::string> pokeAddr;

    // Setup the message router for this thread
    threadsafequeue2<MessageCarrier> respQueue;
    MultiRouter router(respQueue);

    // Setup a way to pass messages over to the service thread
    threadsafequeue2<MessageCarrier> serviceThreadReqQueue;
    // Pass message from local router up to the service thread
    QueueConsumer serviceThreadReqQueueConsumer(serviceThreadReqQueue);
    router.addRoute(&serviceThreadReqQueueConsumer, LINE_ID_STATS);

    // Get the service thread running. This handles registration,
    // status, and the monitor.
    std::thread serviceThread(service_thread, &log, VERSION, &statsCounters, &pokeAddr, 
        &serviceThreadReqQueue);

    // Setup a background thread to do TTS. 
    // There are queues in/out to handle requests/response.
    // This is hard-coded as line #7.
    threadsafequeue2<MessageCarrier> ttsReqQueue;
    QueueConsumer ttsConsumer7(ttsReqQueue);
    router.addRoute(&ttsConsumer7, LINE_ID_TTS);
    std::atomic<bool> ttsRun(true);
    std::thread ttsThread(amp::ttsLoop, &log, &ttsReqQueue, &respQueue, &ttsRun);

    // Setup the conference bridge
    amp::Bridge bridge10(log, traceLog, clock, router, amp::BridgeCall::Mode::NORMAL, 
        LINE_ID_BRIDGE, 
        LINE_ID_TTS, 0, 0, 1, LINE_ID_STATS, 
        // No simple TTS
        0, 
        bridgeCallSpace, MAX_CALLS);
    router.addRoute(&bridge10, LINE_ID_BRIDGE);
    bridge10.setLocalNodeNumber(getenv("AMP_NODE0_NUMBER"));
    bridge10.setStats(&statsCounters);

    // Channels: calls can go off to a channel of their own (DTMF *0N, *00 to come back)
    {
        int channelMax = 9;
        int channelIdleSec = 300;
        if (getenv("AMP_CHANNEL_MAX") != 0 && getenv("AMP_CHANNEL_MAX")[0] != 0)
            channelMax = atoi(getenv("AMP_CHANNEL_MAX"));
        if (getenv("AMP_CHANNEL_IDLE_SEC") != 0 && getenv("AMP_CHANNEL_IDLE_SEC")[0] != 0)
            channelIdleSec = atoi(getenv("AMP_CHANNEL_IDLE_SEC"));
        bridge10.setChannels(channelMax < 0 ? 0 : channelMax, channelIdleSec < 0 ? 0 : channelIdleSec);
    }

    // What the parrot says after a recording, and how long it waits before it 
    // speaks. The file is read again when it changes.
    if (getenv("AMP_PARROT_SPEAK_DELAY_MS") != 0 && getenv("AMP_PARROT_SPEAK_DELAY_MS")[0] != 0) {
        const int ms = atoi(getenv("AMP_PARROT_SPEAK_DELAY_MS"));
        bridge10.setParrotSpeakDelayMs(ms < 0 ? 0 : (unsigned)ms);
        log.info("Parrot waits %d ms before it speaks", ms < 0 ? 0 : ms);
    }
    bridge10.setParrotSummaryFile(getenv("AMP_PARROT_SUMMARY_FILE"));

    // Archive of the audio that callers send to the parrot (off unless this is on)
    if (getenv("AMP_PARROT_ARCHIVE") != 0 && strcmp(getenv("AMP_PARROT_ARCHIVE"), "ON") == 0) {
        bridge10.setParrotArchive(getenv("AMP_PARROT_ARCHIVE_DIR") != 0 && getenv("AMP_PARROT_ARCHIVE_DIR")[0] != 0 ?
            getenv("AMP_PARROT_ARCHIVE_DIR") : "/var/lib/amp-hub/archive");
    }

    // The socket that scripts use to ask this node questions (amp-rx)
    // The squelch trim of nodes with a long squelch tail. It is kept in a file and can 
    // be changed from the control socket (amp-hub-rx "squelch trim <node> <ms>").
    {
        const char* file = getenv("AMP_SQUELCH_TRIM_FILE") != 0 && getenv("AMP_SQUELCH_TRIM_FILE")[0] != 0 ?
            getenv("AMP_SQUELCH_TRIM_FILE") : "/var/lib/amp-hub/squelch-trim.json";
        std::string err;
        if (!squelchTrim.load(file, err))
            log.error("Squelch trim not loaded: %s", err.c_str());
        else if (!squelchTrim.all().empty())
            log.info("Squelch trim for %u node(s) from %s", (unsigned)squelchTrim.all().size(), file);
        bridge10.setSquelchTrim(&squelchTrim);
    }
    // Sound files played to the conference (amp-hub-rx "rpt playback <node> [-h] <file> ...")
    amp::PlaybackQueue playback(log);
    {
        auto env = [](const char* name) { 
            return getenv(name) != 0 && getenv(name)[0] != 0 ? getenv(name) : nullptr; 
        };
        playback.setDirectory(env("AMP_PLAYBACK_DIR") ? env("AMP_PLAYBACK_DIR") : "/var/lib/amp-hub/sounds");
        if (env("AMP_PLAYBACK_LEAD_IN_MS"))
            playback.setLeadInMs((unsigned)std::max(0, atoi(env("AMP_PLAYBACK_LEAD_IN_MS"))));
        if (env("AMP_PLAYBACK_IDLE_MS"))
            playback.setIdleMs((unsigned)std::max(0, atoi(env("AMP_PLAYBACK_IDLE_MS"))));
        playback.start();
        bridge10.setPlayback(&playback);
    }
    amp::NodeControl control(log, getenv("AMP_NODE0_NUMBER") ? getenv("AMP_NODE0_NUMBER") : "", 
        statsCounters);
    control.setSquelchTrim(&squelchTrim);
    control.setPlayback(&playback);

    // Links to other nodes (ilink, DTMF *1/*2/*3) and the work that the control
    // socket and AMI hand to this thread
    amp::HubActions hubActions;
    bridge10.setActions(&hubActions);
    {
        const char* file = getenv("AMP_LINKS_FILE") != 0 && getenv("AMP_LINKS_FILE")[0] != 0 ?
            getenv("AMP_LINKS_FILE") : "/var/lib/amp-hub/links.json";
        std::string err;
        if (!linksFile.load(file, err))
            log.error("Links file not loaded: %s", err.c_str());
        else if (!linksFile.all().empty())
            log.info("%u permanent link(s) from %s", (unsigned)linksFile.all().size(), file);
        bridge10.setLinks(&linksFile);

        if (getenv("AMP_DTMF_LINK_NODES") != 0 && getenv("AMP_DTMF_LINK_NODES")[0] != 0) {
            std::vector<std::string> nodes;
            std::string s = getenv("AMP_DTMF_LINK_NODES"), t;
            for (char c : s + ",") {
                if (c == ',' || c == ' ') { if (!t.empty()) nodes.push_back(t); t.clear(); }
                else t += c;
            }
            bridge10.setDtmfLinkNodes(nodes);
            log.info("DTMF link functions only for %u node(s)", (unsigned)nodes.size());
        }
    }
    amp::BridgeNodeActions nodeActions(bridge10, hubActions);
    control.setActions(&nodeActions);
    control.setVersion(std::string("Ampersand amp-hub ") + VERSION);
    control.startFromEnv("/run/amp-hub/control.sock");

    // The Asterisk Manager Interface (for allmon3), when there are users for it
    std::unique_ptr<amp::AmiServer> ami;
    if (getenv("AMP_AMI_USERS_FILE") != 0 && getenv("AMP_AMI_USERS_FILE")[0] != 0) {
        ami = std::make_unique<amp::AmiServer>(log, control.commands(), statsCounters,
            getenv("AMP_NODE0_NUMBER") ? getenv("AMP_NODE0_NUMBER") : "");
        const std::string bind = getenv("AMP_AMI_BIND") != 0 && getenv("AMP_AMI_BIND")[0] != 0 ?
            getenv("AMP_AMI_BIND") : "127.0.0.1:5038";
        std::string err;
        if (!ami->loadUsers(getenv("AMP_AMI_USERS_FILE"), err) || !ami->start(bind, err)) {
            log.error("AMI not started: %s", err.c_str());
            ami.reset();
        } else
            log.info("AMI on %s", bind.c_str());
    }

    // The central management server (amp-central), if there is one
    std::unique_ptr<amp::CentralLink> central;
    if (getenv("AMP_CENTRAL_URL") != 0 && getenv("AMP_CENTRAL_URL")[0] != 0) {
        auto env = [](const char* n) { return std::string(getenv(n) ? getenv(n) : ""); };
        central = std::make_unique<amp::CentralLink>(log, control.commands(), statsCounters,
            env("AMP_NODE0_NUMBER"), std::string("Ampersand amp-hub ") + VERSION);
        std::string err;
        if (!central->start(env("AMP_CENTRAL_URL"), env("AMP_CENTRAL_TOKEN"), env("AMP_CENTRAL_CA_FILE"),
            env("AMP_CENTRAL_WRITE") != "OFF", err)) {
            log.error("Central link not started: %s", err.c_str());
            central.reset();
        }
    }
    bridge10.setGreeting(getenv("AMP_NODE0_GREETING"));

    // Icecast streams (AMP_ICECAST_<n>_*), if any are configured
#ifdef AMP_ICECAST
    amp::StreamService streams(log);
    if (streams.configureFromEnv("Ampersand Hub") > 0)
        bridge10.setTap(streams.tap());
#else
    if (getenv("AMP_ICECAST_1_HOST") != 0)
        log.warn("Icecast streaming is not available in this build (needs libmp3lame and libshout)");
#endif

    // Setup the IAX line
    amp::NumberAuthorizerStd destVal(getenv("AMP_NODE0_NUMBER"));
    amp::NumberAuthorizerStd sourceVal(getenv("AMP_IAX_ALLOWLIST"));
    // IMPORTANT: The directed POKE feature is turned on here!
    LineIAX2 iax2Channel1(log, traceLog, clock, LINE_ID_IAX, router, &destVal, &sourceVal, 
        // No local registry or local (private) authenticator
        0, 0, 
        LINE_ID_BRIDGE, PUBLIC_USER, iax2CallSpace, MAX_CALLS);
    router.addRoute(&iax2Channel1, LINE_ID_IAX);
    {
        // Shared channels: trunks between hubs. A hub with a trunk link (in the links
        // file) is a spoke; a hub with AMP_TRUNK_SPOKES is the core they dial.
        auto envs = [](const char* n, const char* d) { 
            return std::string(getenv(n) && getenv(n)[0] ? getenv(n) : d); };
        std::vector<std::string> spokes;
        {
            std::string s = envs("AMP_TRUNK_SPOKES", ""), t;
            for (char c : s + ",") {
                if (c == ',' || c == ' ') { if (!t.empty()) spokes.push_back(t); t.clear(); }
                else t += c;
            }
        }
        bool isSpoke = false;
        for (const auto& l : linksFile.all())
            isSpoke |= l.trunk;
        const std::string trunkSecret = envs("AMP_TRUNK_SECRET", "");
        if (!spokes.empty() && isSpoke)
            log.error("This hub has a trunk link and AMP_TRUNK_SPOKES: hubs are a star, so it "
                "won't take channel calls from spokes (it is a spoke itself)");
        if (!spokes.empty() && trunkSecret.empty())
            log.error("AMP_TRUNK_SPOKES is set but AMP_TRUNK_SECRET isn't: no trunks");
        iax2Channel1.setTrunk(envs("AMP_TRUNK_USER", "amptrunk"), trunkSecret, spokes, 
            !spokes.empty() && !isSpoke);
        if (!spokes.empty() && !isSpoke && !trunkSecret.empty())
            log.info("Trunk core for %u spoke(s)", (unsigned)spokes.size());
        if (getenv("AMP_TRUNK_CHANNEL_IDLE_SEC") && getenv("AMP_TRUNK_CHANNEL_IDLE_SEC")[0])
            bridge10.setTrunkChannelIdleSec((unsigned)std::max(1, atoi(getenv("AMP_TRUNK_CHANNEL_IDLE_SEC"))));
    }
    //iax2Channel0.setTrace(true);
    iax2Channel1.setPrivateKey(getenv("AMP_PRIVATE_KEY"));
    iax2Channel1.setASLDNSRoot(getenv("AMP_ASL_DNS_ROOT"));
    // OPEN = no authentication. REQUIRED = public callers are authenticated
    // with an ED25519 challenge if they support it, otherwise by checking 
    // their source IP against the ASL registry. SOURCE_IP and 
    // CHALLENGE_ED25519 are the older names and both mean REQUIRED now, 
    // since amp-core picks the method per call.
    if (getenv("AMP_IAX_AUTHMODE")) {
        const char* mode = getenv("AMP_IAX_AUTHMODE");
        if (strcmp(mode, "OPEN") == 0) {
            iax2Channel1.setAuthenticationRequired(false);
            iax2Channel1.setAuthenticationChecked(false);
        }
        else if (strcmp(mode, "REQUIRED") == 0 ||
                 strcmp(mode, "SOURCE_IP") == 0 ||
                 strcmp(mode, "CHALLENGE_ED25519") == 0) {
            iax2Channel1.setAuthenticationRequired(true);
            iax2Channel1.setAuthenticationChecked(true);
        }
        else 
            log.error("Unrecognized AMP_IAX_AUTHMODE %s", mode);
    }

    // Optional CODECs. The order of preference is SLIN48 (Ampersand peers 
    // only), Opus, SLIN16, G.722, SLIN8, ULAW, G.726.
    if (getenv("AMP_CODEC_G722") != 0 && strcmp(getenv("AMP_CODEC_G722"), "ON") == 0) {
        log.info("G.722 CODEC enabled");
        setCodecEnabled(CODECType::IAX2_CODEC_G722, true);
    }
    if (getenv("AMP_CODEC_SLIN48") != 0 && strcmp(getenv("AMP_CODEC_SLIN48"), "ON") == 0) {
        log.info("SLIN48 CODEC enabled");
        setCodecEnabled(CODECType::IAX2_CODEC_SLIN_48K, true);
    }
    if (getenv("AMP_CODEC_OPUS") != 0 && strcmp(getenv("AMP_CODEC_OPUS"), "ON") == 0) {
        log.info("Opus CODEC enabled");
        setCodecEnabled(CODECType::IAX2_CODEC_OPUS, true);
    }

    // AllStarLink App Authentication (ASL002) so that apps (RepeaterPhone, 
    // DVSwitch Mobile, etc.) can connect using the "allstar-public" user.
    std::unique_ptr<AppAuthValidatorCurl> appAuthValidator;
    if (getenv("AMP_IAX_APPAUTH") != 0 && strcmp(getenv("AMP_IAX_APPAUTH"), "ON") == 0) {
        appAuthValidator = std::make_unique<AppAuthValidatorCurl>(log, 
            getenv("AMP_APPAUTH_URL"));
        iax2Channel1.setAppAuthValidator(appAuthValidator.get());
        log.info("App authentication enabled");
    }

    // Optional sound file played to each app caller after a delay (ASL3 
    // waits 3 seconds and then plays "connected to node ...").
    if (getenv("AMP_APP_GREETING_FILE") != 0 && getenv("AMP_APP_GREETING_FILE")[0] != 0) {
        const char* file = getenv("AMP_APP_GREETING_FILE");
        unsigned delayMs = 3000;
        if (getenv("AMP_APP_GREETING_DELAY_MS") != 0)
            delayMs = atoi(getenv("AMP_APP_GREETING_DELAY_MS"));
        std::string err;
        if (amp::loadAudioFile48K(file, appGreetingAudio, err)) {
            if (!err.empty())
                log.info("App greeting %s: %s", file, err.c_str());
            bridge10.setAppGreetingAudio(&appGreetingAudio, delayMs);
            log.info("App greeting %s (%u ms) after %u ms", file, 
                (unsigned)appGreetingAudio.size() * 20, delayMs);
            if (!appAuthValidator)
                log.info("App greeting is only used when AMP_IAX_APPAUTH=ON");
        } else {
            log.error("Unable to load app greeting %s: %s", file, err.c_str());
        }
    }

    // Determine the address family, defaulting to IPv4
    short iaxAddrFamily = getenv("AMP_IAX_PROTO") != 0 && 
        strcmp(getenv("AMP_IAX_PROTO"), "IPV6") == 0 ? AF_INET6 : AF_INET;
    // Open up the IAX2 network connection
    iax2Channel1.open(iaxAddrFamily, atoi(getenv("AMP_IAX_PORT")));
    iax2Channel1.setPokeEnabled(true);
    iax2Channel1.setDirectedPokeEnabled(true);
    iax2Channel1.setPokeNodeNumber(getenv("AMP_NODE0_NUMBER"));
    
    // Setup the voter line
    LineVoter voter19(log, clock, LINE_ID_VOTER, router, LINE_ID_BRIDGE);
    router.addRoute(&voter19, LINE_ID_VOTER);
    //voter19.setTrace(true);

    if (getenv("AMP_VOTER_PORT") != 0) {
        // Determine the address family, defaulting to IPv4
        short voterAddrFamily = getenv("AMP_VOTER_PROTO") != 0 && 
            strcmp(getenv("AMP_VOTER_PROTO"), "IPV6") == 0 ? AF_INET6 : AF_INET;
        // Open up the IAX2 network connection
        voter19.setServerPassword(getenv("AMP_VOTER_SERVER_PASSWORD"));
        voter19.setClientPasswords(getenv("AMP_VOTER_CLIENT_PASSWORDS"));
        voter19.open(voterAddrFamily, atoi(getenv("AMP_VOTER_PORT")));
    }

    // Setup a timer that takes the poke address generated from the service
    // thread and puts it into the IAX line.
    TimerTask timer1(log, clock, 10, 
        [&log, &pokeAddr, &iax2Channel1]() {
            // Log stats
            //log.info("Log timing %lu", log.getSlowestUs());
            // Poke address
            std::string addr = pokeAddr.getCopy();
            if (!addr.empty())
                iax2Channel1.setPokeAddr(addr.c_str());
        }
    );

    // Main loop        
    Runnable2* tasks2[] = { &iax2Channel1, &voter19, &bridge10, &router, &timer1 };
    EventLoop::run(log, clock, 0, 0, tasks2, std::size(tasks2), nullptr, true);

    return 0;
}

// A crash signal handler that displays stack information
static void sigHandler(int sig) {
    void *array[32];
    // get void*'s for all entries on the stack
    size_t size = backtrace(array, 32);
    // print out all the frames to stderr
    fprintf(stderr, "Error: signal %d:\n", sig);
    backtrace_symbols_fd(array, size, STDERR_FILENO);
    // Now do the regular thing
    signal(sig, SIG_DFL); 
    raise(sig);
}
