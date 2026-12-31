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

#include <algorithm>
#include <iostream>
#include <cmath> 
#include <queue>
#include <thread>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <new>
#include <string>
#include <vector>

// 3rd party
#include <curl/curl.h>

// KC1FSZ
#include <nlohmann/json.hpp>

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
#include "Transcoder_Opus.h"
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
#include "NodeDirectory.h"
#include "NodeLists.h"
#include "NodeDatabase.h"
#include "AprsDecoder.h"
#include "ConnectLog.h"
#include "LogFile.h"
#include "EchoLinkDirectory.h"
#include "LineEchoLink.h"
#include "LineUsrp.h"
#include "PrivateNodes.h"
#include "NodeArchive.h"
#include "StreamMixer.h"
#include "PlaybackQueue.h"
#include "SquelchTrim.h"
#include "NoiseReducer.h"

// asl-hub
#include "node-check.h"
#include "service-thread.h"
#include "NumberAuthorizerStd.h"
#include "LocalUsersFile.h"

// How many calls the hub takes (AMP_MAX_CALLS): all of the nodes share them
static const unsigned DEFAULT_MAX_CALLS = 128;
static const unsigned MAX_CALLS_LIMIT = 1000;
#define LINE_ID_IAX (1)
#define LINE_ID_TTS (7)
#define LINE_ID_BRIDGE (10)
#define LINE_ID_STATS (12)
#define LINE_ID_VOTER (19)
#define LINE_ID_ECHOLINK (21)
// A node's USRP line is this + the node's index
#define LINE_ID_USRP_N (60)

using namespace std;
using namespace kc1fsz;

// A release build is given its version (cmake -DAMP_RELEASE_VERSION=...)
#ifdef AMP_RELEASE_VERSION
static const char* VERSION = AMP_RELEASE_VERSION;
#else
static const char* VERSION = "20260404.0";
#endif
static const char* PUBLIC_USER = "radio";
// Up to this many nodes share the IAX port (AMP_NODE0_*, AMP_NODE1_*, ...)
static const unsigned MAX_NODES = 8;
// The Bridge of node 0 is LINE_ID_BRIDGE; the others are this + their index
static const unsigned LINE_ID_BRIDGE_N = 40;

static void sigHandler(int sig);

/**
 * A node's settings: AMP_NODE<n>_<name>, or AMP_<name> (for node 0 always, and
 * for the other nodes when the setting can be shared).
 */
struct NodeEnv {
    unsigned index;
    const char* get(const char* name, bool shared = true) const {
        const string k = "AMP_NODE" + to_string(index) + "_" + name;
        const char* v = getenv(k.c_str());
        if (v && v[0])
            return v;
        if (index == 0 || shared) {
            const string g = string("AMP_") + name;
            v = getenv(g.c_str());
            if (v && v[0])
                return v;
        }
        return nullptr;
    }
    string str(const char* name, const string& def, bool shared = true) const {
        const char* v = get(name, shared);
        return v ? string(v) : def;
    }
    int getInt(const char* name, int def, bool shared = true) const {
        const char* v = get(name, shared);
        return v ? atoi(v) : def;
    }
};

static vector<string> splitList(const string& s) {
    vector<string> out;
    string t;
    for (char c : s + ",") {
        if (c == ',' || c == ' ') { if (!t.empty()) out.push_back(t); t.clear(); }
        else t += c;
    }
    return out;
}

/** 
 * What is turned on for a node, for amp-central's page: [{"key", "name", "value", "on"}]. The page
 * shows it as it is, so that a new setting only has to be added here.
 */
static string centralSettings(const NodeEnv& env) {
    nlohmann::json all = nlohmann::json::array();
    auto add = [&all](const char* key, const char* name, bool on, const string& value, 
        const string& off = "off") {
        all.push_back({ { "key", string("AMP_") + key }, { "name", name }, { "on", on }, 
            { "value", on ? value : off } });
    };
    auto isOn = [&env](const char* key) { return env.str(key, "") == "ON"; };
    auto list = [&env](const char* key) {
        string r;
        for (const auto& e : splitList(env.str(key, "")))
            r += (r.empty() ? "" : ", ") + e;
        return r;
    };
    auto sec = [&env](const char* key, int def) { return to_string(std::max(0, env.getInt(key, def))) + " s"; };

    const int strikes = std::max(0, env.getInt("NOISE_STRIKES", 3));
    add("NOISE_CHECK", "Noise check", isOn("NOISE_CHECK"), strikes == 0 ? string("on, callers are only muted") :
        "on, callers are dropped after " + to_string(strikes) + " time" + (strikes == 1 ? "" : "s") +
        (env.getInt("NOISE_HUB_NODES", 4) <= 0 ? "" : ", hubs after " + 
            to_string(std::max(0, env.getInt("NOISE_HUB_STRIKES", strikes + 2)))));
    add("DTMF_MUTE", "DTMF mute", isOn("DTMF_MUTE"), "on");
    add("RX_TIMEOUT_SEC", "RX timeout", env.getInt("RX_TIMEOUT_SEC", 0) > 0, "after " + sec("RX_TIMEOUT_SEC", 0));
    add("BRIDGE_CHECK", "Bridging check", isOn("BRIDGE_CHECK"), 
        "on, dropped " + sec("BRIDGE_GRACE_SEC", 60) + " after the warning");
    add("LOOP_CHECK", "Loop check", env.str("LOOP_CHECK", "ON") != "OFF", "on, dropped after " + sec("LOOP_GRACE_SEC", 20));
    add("BROADCAST_NODES", "Broadcast nodes", !list("BROADCAST_NODES").empty(), list("BROADCAST_NODES"), "none");
    add("CONNECT_LOG", "Connection log", !env.str("CONNECT_LOG", "").empty(), env.str("CONNECT_LOG", ""));
    add("APRS_LOG", "APRS log", !env.str("APRS_LOG", "").empty(), env.str("APRS_LOG", ""));
    add("APRS_ANNOUNCE", "APRS announcements", isOn("APRS_ANNOUNCE") && !env.str("APRS_LOG", "").empty(), "on");
    add("DTMF_LINK_NODES", "DTMF link commands", !list("DTMF_LINK_NODES").empty(), 
        "only from " + list("DTMF_LINK_NODES"), "from anybody (the permanent ones from nobody)");
    add("AMI_HIDE_KEYED", "Never transmitting in the manager", !list("AMI_HIDE_KEYED").empty(), 
        list("AMI_HIDE_KEYED"), "every node is shown as it is");
    add("DISCONNECT_ALL_KEEP", "Kept by \"disconnect all\"", !list("DISCONNECT_ALL_KEEP").empty(), 
        list("DISCONNECT_ALL_KEEP"), "only permanent links");
    const char* telemetry = getenv("AMP_LINK_TELEMETRY");
    add("LINK_TELEMETRY", "Link telemetry", telemetry && string(telemetry) == "ON", "on");
    add("LINK_ANNOUNCEMENTS", "Link announcements", isOn("LINK_ANNOUNCEMENTS"), "on");
    const int channels = env.getInt("CHANNEL_MAX", 9);
    add("CHANNEL_MAX", "Channels", channels > 0, "1 to " + to_string(channels));
    const int minMs = std::clamp(env.getInt("JITTER_MIN_MS", 40), 20, 500);
    add("JITTER_MIN_MS", "Jitter buffer", true, to_string(minMs) + " to " + 
        to_string(std::clamp(env.getInt("JITTER_MAX_MS", 200), minMs, 500)) + " ms");
    add("PARROT_ECHO", "Parrot's real time echo", env.str("PARROT_ECHO", "ON") != "OFF", "on");
    add("PARROT_ARCHIVE", "Parrot's archive", isOn("PARROT_ARCHIVE"), "on");
    return all.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

/** Everything that one node has of its own. */
struct HubNode {
    unsigned index = 0;
    NodeEnv env;
    string number;
    unsigned lineId = 0;
    amp::StatsCounters stats;
    amp::SquelchTrim trims;
    amp::EmphasisNodes emphasis;
    amp::DenoiseNodes denoise;
    amp::LinksFile links;
    // Who may connect (ASL3's allowlist/denylist, and the two policies)
    amp::NodeLists lists;
    // (lives as long as the program)
    amp::BridgeCall* callSpace = nullptr;
    unique_ptr<amp::Bridge> bridge;
    unique_ptr<amp::PlaybackQueue> playback;
    amp::HubActions actions;
    unique_ptr<amp::BridgeNodeActions> nodeActions;
    // Nodes after the first have their own commands (the first's are the control socket's)
    unique_ptr<amp::NodeCommands> ownCommands;
    amp::NodeCommands* commands = nullptr;
    vector<PCM16Frame> appGreeting;
#ifdef AMP_ICECAST
    unique_ptr<amp::StreamService> streams;
    // (there is at least one stream)
    bool streaming = false;
#endif
    bool usrp = false;
    unique_ptr<amp::CentralLink> central;
    unique_ptr<amp::NodeArchive> archive;
    unique_ptr<amp::AprsDecoder> aprs;
};

int main(int argc, const char** argv) {

    amp::setThreadName("Hub");

    // "amp-hub --check": looks for problems, and ends
    if (const int rc = amp::NodeCheck::commandLine(argc, argv, "env", [](const string& file) {
        return nodeCheckSetup(file, VERSION, MAX_NODES); }); rc >= 0)
        return rc;

    signal(SIGSEGV, sigHandler);
    MTLog2 log;

    log.info("KC1FSZ ASL Hub");
    log.info("Powered by the Ampersand ASL Project https://github.com/Ampersand-ASL");
    log.info("Version %s", VERSION);

    // Opus encoders: complexity (CPU) and bitrate, for every call
    {
        std::string err;
        if (!kc1fsz::Transcoder_Opus::configureFromEnv(err))
            log.error("%s (Opus keeps complexity %d, %d bps)", err.c_str(),
                kc1fsz::Transcoder_Opus::getDefaultComplexity(), kc1fsz::Transcoder_Opus::getDefaultBitrate());
        else
            log.info("Opus encoding: complexity %d, %d bps", kc1fsz::Transcoder_Opus::getDefaultComplexity(),
                kc1fsz::Transcoder_Opus::getDefaultBitrate());
    }
    unsigned MAX_CALLS = DEFAULT_MAX_CALLS;
    if (const char* v = getenv("AMP_MAX_CALLS"); v && *v) {
        const long n = atol(v);
        if (n < 2 || n > (long)MAX_CALLS_LIMIT)
            log.error("AMP_MAX_CALLS=%s isn't 2 to %u: %u it is", v, MAX_CALLS_LIMIT, DEFAULT_MAX_CALLS);
        else
            MAX_CALLS = (unsigned)n;
    }
    log.info("Call capacity: %u", MAX_CALLS);
    // The calls start zeroed, the way static storage is (they used to be static)
    LineIAX2::Call* iax2CallSpace = nullptr;
    {
        void* mem = calloc(MAX_CALLS, sizeof(LineIAX2::Call));
        if (!mem) {
            log.error("Out of memory");
            return -1;
        }
        iax2CallSpace = static_cast<LineIAX2::Call*>(mem);
        for (unsigned c = 0; c < MAX_CALLS; c++)
            new (&iax2CallSpace[c]) LineIAX2::Call();
    }

    StdClock clock;
    NullLog traceLog;

    CURLcode res = curl_global_init(CURL_GLOBAL_ALL);
    if (res) {
        log.error("curl_global_init() failed");
        return -1;
    }

    // The nodes: AMP_NODE0_NUMBER, and AMP_NODE1_NUMBER ... for more on the same port
    vector<unique_ptr<HubNode>> nodes;
    for (unsigned i = 0; i < MAX_NODES; i++) {
        NodeEnv env { i };
        const char* number = env.get("NUMBER", false);
        if (!number || !number[0]) {
            if (i == 0) {
                log.error("AMP_NODE0_NUMBER is required");
                return -1;
            }
            continue;
        }
        auto n = make_unique<HubNode>();
        n->index = i;
        n->env = env;
        n->number = number;
        n->lineId = (i == 0) ? LINE_ID_BRIDGE : LINE_ID_BRIDGE_N + i;
        for (const auto& o : nodes)
            if (o->number == n->number) {
                log.error("Node %s is configured twice (AMP_NODE%u_NUMBER)", number, i);
                return -1;
            }
        nodes.push_back(std::move(n));
    }
    if (nodes.size() > 1) {
        string list;
        for (const auto& n : nodes)
            list += (list.empty() ? "" : ", ") + n->number;
        log.info("%u nodes on one port: %s", (unsigned)nodes.size(), list.c_str());
    }

    // Setup the message router for this thread
    threadsafequeue2<MessageCarrier> respQueue;
    MultiRouter router(respQueue);

    // Setup a way to pass messages over to the service thread
    threadsafequeue2<MessageCarrier> serviceThreadReqQueue;
    // Pass message from local router up to the service thread
    QueueConsumer serviceThreadReqQueueConsumer(serviceThreadReqQueue);
    router.addRoute(&serviceThreadReqQueueConsumer, LINE_ID_STATS);

    // Get the service thread running. This handles registration and the stats
    // of every node.
    static vector<ServiceNode> serviceNodes;
    for (auto& n : nodes) {
        ServiceNode s;
        s.number = n->number;
        s.password = n->env.str("PASSWORD", "", false);
        // AMP_NODE<n>_ASL_STAT_URL (OFF: this node isn't reported), or AMP_ASL_STAT_URL
        s.statUrl = n->env.str("ASL_STAT_URL", "");
        if (s.statUrl == "OFF" || s.statUrl == "off") {
            s.statUrl.clear();
            log.info("Node %s: not reported to the stats server (ASL_STAT_URL=OFF)", n->number.c_str());
        }
        s.lineId = n->lineId;
        s.counters = &n->stats;
        serviceNodes.push_back(s);
    }
    std::thread serviceThread(service_thread, &log, VERSION, &serviceNodes, 
        &serviceThreadReqQueue);

    // Setup a background thread to do TTS. 
    // There are queues in/out to handle requests/response.
    // This is hard-coded as line #7.
    threadsafequeue2<MessageCarrier> ttsReqQueue;
    QueueConsumer ttsConsumer7(ttsReqQueue);
    router.addRoute(&ttsConsumer7, LINE_ID_TTS);
    std::atomic<bool> ttsRun(true);
    std::thread ttsThread(amp::ttsLoop, &log, &ttsReqQueue, &respQueue, &ttsRun);

    // The control socket (amp-hub-rx). The first node's commands are its own;
    // with several nodes a command goes to the node it names.
    amp::NodeControl control(log, nodes[0]->number, nodes[0]->stats);
    const bool socketAllows = amp::NodeControl::modeAllowsChanges(amp::NodeControl::modeFromEnv(log));
    amp::NodeDirectory directory;
    // AllStarLink's list of nodes (who a node belongs to), for the bridging warnings
    amp::NodeDatabase nodeDb(log);
    // The log files (connections, APRS): nodes can share one
    map<string, shared_ptr<amp::LogFile>> logFiles;
    auto logFile = [&log, &logFiles](const string& path, const string& header) {
        auto& f = logFiles[path];
        if (!f)
            f = make_shared<amp::LogFile>(log, path, header);
        return f;
    };
    // An EchoLink station's number (set when EchoLink is up)
    function<unsigned(const string&)> echoLinkNumber;
    vector<string> localNodes;
    for (const auto& n : nodes)
        localNodes.push_back(n->number);

    for (auto& np : nodes) {
        HubNode& n = *np;
        const NodeEnv& env = n.env;
        const char* num = n.number.c_str();

        // The conference
        // The calls start zeroed, the way static storage is: BridgeCall has
        // members that rely on that (the first node's calls used to be static)
        void* mem = calloc(MAX_CALLS, sizeof(amp::BridgeCall));
        if (!mem) {
            log.error("Out of memory");
            return -1;
        }
        n.callSpace = static_cast<amp::BridgeCall*>(mem);
        for (unsigned c = 0; c < MAX_CALLS; c++)
            new (&n.callSpace[c]) amp::BridgeCall();
        n.bridge = make_unique<amp::Bridge>(log, traceLog, clock, router, amp::BridgeCall::Mode::NORMAL, 
            n.lineId, 
            LINE_ID_TTS, 0, nullptr, 1, LINE_ID_STATS, 
            // No simple TTS
            0, 
            n.callSpace, MAX_CALLS);
        amp::Bridge& bridge = *n.bridge;
        router.addRoute(&bridge, n.lineId);
        bridge.setLocalNodeNumber(num);
        bridge.setStats(&n.stats);

        // Channels: calls can go off to a channel of their own (DTMF *0N, *00 to come back)
        const int channelMax = env.getInt("CHANNEL_MAX", 9);
        const int channelIdleSec = env.getInt("CHANNEL_IDLE_SEC", 300);
        bridge.setChannels(channelMax < 0 ? 0 : channelMax, channelIdleSec < 0 ? 0 : channelIdleSec);

        // What the parrot says after a recording, and how long it waits before it 
        // speaks. The file is read again when it changes.
        if (env.get("PARROT_SPEAK_DELAY_MS")) {
            const int ms = env.getInt("PARROT_SPEAK_DELAY_MS", 500);
            bridge.setParrotSpeakDelayMs(ms < 0 ? 0 : (unsigned)ms);
        }
        bridge.setParrotSummaryFile(env.get("PARROT_SUMMARY_FILE"));
        // The parrot's real time echo (DTMF 6): on unless OFF, and its jitter buffer
        {
            int ms = env.getInt("PARROT_ECHO_JITTER_MS", 60);
            if (ms < 20 || ms > 1000) {
                log.error("Node %s: AMP_PARROT_ECHO_JITTER_MS isn't from 20 to 1000: 60 is used", num);
                ms = 60;
            }
            bridge.setParrotEcho(env.str("PARROT_ECHO", "ON") != "OFF", (unsigned)ms);
        }
        // Archive of the audio that callers send to the parrot (off unless this is on)
        if (env.str("PARROT_ARCHIVE", "") == "ON")
            bridge.setParrotArchive(env.str("PARROT_ARCHIVE_DIR", "/var/lib/amp-hub/archive").c_str());

        // The squelch trim of nodes with a long squelch tail, kept in a file
        {
            const string file = env.str("SQUELCH_TRIM_FILE", n.index == 0 ? 
                "/var/lib/amp-hub/squelch-trim.json" : "/var/lib/amp-hub/squelch-trim-" + n.number + ".json", false);
            string err;
            if (!n.trims.load(file, err))
                log.error("Node %s: squelch trim not loaded: %s", num, err.c_str());
            else if (!n.trims.all().empty())
                log.info("Node %s: squelch trim for %u node(s) from %s", num, 
                    (unsigned)n.trims.all().size(), file.c_str());
            bridge.setSquelchTrim(&n.trims);
        }

        // The nodes whose emphasis is corrected, kept in a file too
        {
            const string file = env.str("EMPHASIS_FILE", n.index == 0 ? 
                "/var/lib/amp-hub/emphasis.json" : "/var/lib/amp-hub/emphasis-" + n.number + ".json", false);
            string err;
            if (!n.emphasis.load(file, err))
                log.error("Node %s: emphasis correction not loaded: %s", num, err.c_str());
            else if (!n.emphasis.all().empty())
                log.info("Node %s: emphasis correction for %u node(s) from %s", num, 
                    (unsigned)n.emphasis.all().size(), file.c_str());
            bridge.setEmphasis(&n.emphasis);
        }

        // The nodes whose audio goes through noise reduction, kept in a file too
        {
            const string file = env.str("DENOISE_FILE", n.index == 0 ? 
                "/var/lib/amp-hub/denoise.json" : "/var/lib/amp-hub/denoise-" + n.number + ".json", false);
            string err;
            if (!n.denoise.load(file, err))
                log.error("Node %s: noise reduction not loaded: %s", num, err.c_str());
            else if (!n.denoise.all().empty())
                log.info("Node %s: noise reduction for %u node(s) from %s", num, 
                    (unsigned)n.denoise.all().size(), file.c_str());
            bridge.setDenoise(&n.denoise, []() { return make_unique<amp::NoiseReducer>(); });
        }

        // The delay of what comes in, which gives late frames time to get here
        {
            const unsigned minMs = std::clamp(env.getInt("JITTER_MIN_MS", 40), 20, 500);
            const unsigned maxMs = std::clamp(env.getInt("JITTER_MAX_MS", 200), (int)minMs, 500);
            bridge.setJitterBuffer(minMs, maxMs);
            log.info("Node %s: jitter buffer %u to %u ms", num, minMs, maxMs);
        }

        // A caller that sends DTMF is muted until it stops transmitting
        if (env.str("DTMF_MUTE", "") == "ON") {
            bridge.setDtmfMute(true);
            log.info("Node %s: callers that send DTMF are muted until they stop transmitting", num);
        }

        // Sound files played to the conference (amp-hub-rx "rpt playback <node> [-h] <file> ...")
        n.playback = make_unique<amp::PlaybackQueue>(log);
        n.playback->setDirectory(env.str("PLAYBACK_DIR", "/var/lib/amp-hub/sounds"));
        if (env.get("PLAYBACK_LEAD_IN_MS"))
            n.playback->setLeadInMs((unsigned)std::max(0, env.getInt("PLAYBACK_LEAD_IN_MS", 500)));
        if (env.get("PLAYBACK_IDLE_MS"))
            n.playback->setIdleMs((unsigned)std::max(0, env.getInt("PLAYBACK_IDLE_MS", 500)));
        n.playback->start();
        bridge.setPlayback(n.playback.get());

        // Links to other nodes (ilink, DTMF *1/*2/*3) and the work that the control
        // socket and AMI hand to this thread
        bridge.setActions(&n.actions);
        {
            const string file = env.str("LINKS_FILE", n.index == 0 ? 
                "/var/lib/amp-hub/links.json" : "/var/lib/amp-hub/links-" + n.number + ".json", false);
            string err;
            if (!n.links.load(file, err))
                log.error("Node %s: links file not loaded: %s", num, err.c_str());
            else if (!n.links.all().empty())
                log.info("Node %s: %u permanent link(s) from %s", num, (unsigned)n.links.all().size(), 
                    file.c_str());
            bridge.setLinks(&n.links);
            if (env.get("DTMF_LINK_NODES")) {
                const auto list = splitList(env.get("DTMF_LINK_NODES"));
                bridge.setDtmfLinkNodes(list);
                log.info("Node %s: DTMF link functions only for %u node(s)", num, (unsigned)list.size());
            }
            // Shown as connected in the manager (allmon3, Supermon), but never as transmitting
            if (env.get("AMI_HIDE_KEYED")) {
                const auto list = splitList(env.get("AMI_HIDE_KEYED"));
                bridge.setHideKeyed(list);
                log.info("Node %s: %u node(s) never show as transmitting in the manager", num, (unsigned)list.size());
            }
            // Not dropped by "disconnect all" (ilink 6, *71, as AllScan's "disconnect 
            // before connect" does), but not permanent links: ilink 1 drops them
            if (env.get("DISCONNECT_ALL_KEEP")) {
                const auto list = splitList(env.get("DISCONNECT_ALL_KEEP"));
                bridge.setDisconnectAllKeep(list);
                string names;
                for (const auto& e : list)
                    names += (names.empty() ? "" : ", ") + e;
                log.info("Node %s: disconnect all (ilink 6) leaves %s", num, names.c_str());
            }
        }
        // Who may connect: the lists (a file, read again when it changes) and the 
        // policies for nodes and for apps (open, or allowlist only)
        {
            const string file = env.str("LISTS_FILE", n.index == 0 ? 
                "/var/lib/amp-hub/lists.json" : "/var/lib/amp-hub/lists-" + n.number + ".json", false);
            string err;
            if (!n.lists.load(file, err))
                log.error("Node %s: lists not loaded: %s", num, err.c_str());
            amp::NodeLists::Policy np = amp::NodeLists::Policy::OPEN, ap = amp::NodeLists::Policy::OPEN;
            if (env.get("NODE_POLICY") && !amp::NodeLists::parsePolicy(env.get("NODE_POLICY"), np))
                log.error("Node %s: NODE_POLICY is open or allowlist, using open", num);
            if (env.get("APP_POLICY") && !amp::NodeLists::parsePolicy(env.get("APP_POLICY"), ap))
                log.error("Node %s: APP_POLICY is open or allowlist, using open", num);
            n.lists.setPolicies(np, ap);
            log.info("Node %s: nodes %s, apps %s (%u allowed, %u denied)", num, 
                amp::NodeLists::policyName(np), amp::NodeLists::policyName(ap),
                (unsigned)n.lists.get("allowlist").size(), (unsigned)n.lists.get("denylist").size());
            bridge.setLists(&n.lists);
        }
        // RX timeout: a connection that transmits too long is muted until it stops.
        // The message and the beep are each a sound file or words to speak.
        if (env.getInt("RX_TIMEOUT_SEC", 0) > 0) {
            auto sound = [&log, num](const char* value, vector<PCM16Frame>& frames, string& text) {
                if (!value)
                    return;
                const string v = value;
                string err;
                if (amp::AudioFileReader::isSupportedName(v) || v.rfind('/', 0) == 0) {
                    const string path = amp::AudioFileReader::resolve(v, err);
                    if (!path.empty() && amp::loadAudioFile48K(path.c_str(), frames, err))
                        return;
                    log.error("Node %s: RX timeout sound %s not used: %s", num, value, err.c_str());
                    frames.clear();
                    return;
                }
                text = v;
            };
            vector<PCM16Frame> msgAudio, beepAudio;
            string msgText, beepText;
            sound(env.get("RX_TIMEOUT_MESSAGE"), msgAudio, msgText);
            sound(env.get("RX_TIMEOUT_BEEP"), beepAudio, beepText);
            const int limit = env.getInt("RX_TIMEOUT_SEC", 0);
            const int dropSec = env.getInt("RX_TIMEOUT_DROP_SEC", 600);
            bridge.setRxTimeout((unsigned)limit, (unsigned)std::max(0, dropSec), 
                msgAudio, msgText, beepAudio, beepText);
            log.info("Node %s: RX timeout %d s (dropped after %d s more)", num, limit, dropSec);
        }
        // Links that make a loop: the one that reaches fewer nodes (or the newer) is dropped
        if (env.str("LOOP_CHECK", "ON") != "OFF") {
            const int grace = std::max(0, env.getInt("LOOP_GRACE_SEC", 20));
            bridge.setLoopCheck(true, (unsigned)grace);
            log.info("Node %s: loop check on (dropped after %d s)", num, grace);
            if (env.get("LOOP_KEEP")) {
                const auto list = splitList(env.get("LOOP_KEEP"));
                bridge.setLoopKeep(list);
                log.info("Node %s: loop check keeps %u node(s) (LOOP_KEEP)", num, (unsigned)list.size());
            }
        }
        // Broadcast nodes: while one is connected, only it and the allowed nodes are
        // heard in the main channel (here and on the hubs trunked to this one)
        if (env.get("BROADCAST_NODES")) {
            const auto nodes = splitList(env.get("BROADCAST_NODES"));
            const auto allowed = env.get("BROADCAST_ALLOWED") ? splitList(env.get("BROADCAST_ALLOWED")) :
                vector<string>();
            bridge.setBroadcast(nodes, allowed);
            log.info("Node %s: %u broadcast node(s), %u allowed to transmit during a broadcast", num,
                (unsigned)nodes.size(), (unsigned)allowed.size());
        }
        // Callers that send nothing but noise are muted, and in the end told and dropped
        if (env.str("NOISE_CHECK", "") == "ON") {
            amp::Bridge::NoiseCheck check;
            check.on = true;
            const string sec = env.str("NOISE_SEC", ""), db = env.str("NOISE_LEVEL_DB", "");
            if (!sec.empty())
                check.periodMs = (unsigned)(std::clamp(atof(sec.c_str()), 1.0, 60.0) * 1000);
            if (!db.empty())
                check.minDb = (float)std::clamp(atof(db.c_str()), -60.0, 0.0);
            check.strikes = (unsigned)std::max(0, env.getInt("NOISE_STRIKES", 3));
            check.forgetMs = (unsigned)std::clamp(env.getInt("NOISE_FORGET_MIN", 60), 1, 24 * 60) * 60 * 1000;
            check.clipMs = (unsigned)std::clamp(env.getInt("NOISE_CLIP_SEC", 3), 0, 10) * 1000;
            check.warning = env.str("NOISE_WARNING", "");
            // Those with many nodes behind them are warned first, and dropped later. (If nobody
            // is dropped they are only muted too, unless these are set.)
            const int strikes = (int)check.strikes;
            check.hubNodes = (unsigned)std::max(0, env.getInt("NOISE_HUB_NODES", 4));
            check.hubWarnFrom = (unsigned)std::max(0, env.getInt("NOISE_HUB_WARN_FROM", strikes));
            check.hubStrikes = (unsigned)std::max(0, env.getInt("NOISE_HUB_STRIKES", strikes ? strikes + 2 : 0));
            check.hubWarning = env.str("NOISE_HUB_WARNING", "");
            check.hubDropWarning = env.str("NOISE_HUB_DROP_WARNING", "");
            if (env.get("NOISE_IGNORE"))
                check.ignore = splitList(env.get("NOISE_IGNORE"));
            bridge.setNoiseCheck(check, &nodeDb, localNodes);
            log.info("Node %s: noise check on (muted after %.1f s of noise over %.0f dB, %s)", num, 
                check.periodMs / 1000.0, check.minDb, check.strikes == 0 ? "never dropped" : 
                ("dropped after " + to_string(check.strikes) + " times").c_str());
            if (check.hubNodes > 0)
                log.info("Node %s: noise check: hubs (%u or more nodes behind them) are warned from time %u on, %s", 
                    num, check.hubNodes, check.hubWarnFrom, check.hubStrikes == 0 ? "never dropped" :
                    ("dropped after " + to_string(check.hubStrikes)).c_str());
        }
        // Who connects and disconnects, in a file as Supermon has it
        if (const string path = env.str("CONNECT_LOG", ""); !path.empty()) {
            const auto file = logFile(path, "");
            const string number = n.number;
            bridge.setConnectTap([file, number, &nodeDb, &echoLinkNumber](const amp::ConnectEvent& e) {
                file->write(amp::ConnectLog::line(e, number, &nodeDb, echoLinkNumber, time(nullptr)));
            });
            log.info("Node %s: connections are logged to %s", num, path.c_str());
        }
        // Packets (APRS) are decoded for each caller by itself, and logged to a file
        if (const string path = env.str("APRS_LOG", ""); !path.empty()) {
            amp::AprsDecoder::Config c;
            c.program = env.str("DIREWOLF", "/usr/bin/direwolf");
            auto names = [&env](const char* key) {
                set<string> r;
                for (string e : splitList(env.str(key, ""))) {
                    for (char& ch : e)
                        ch = (char)toupper((unsigned char)ch);
                    r.insert(e);
                }
                return r;
            };
            c.only = names("APRS_NODES");
            c.ignore = names("APRS_IGNORE");
            // Said to everybody when nobody transmits
            if (env.str("APRS_ANNOUNCE", "") == "ON") {
                const string text = env.str("APRS_ANNOUNCE_TEXT", "Attention! APRS beacon detected from $call.");
                const unsigned maxWaitMs = (unsigned)std::clamp(env.getInt("APRS_ANNOUNCE_WAIT_SEC", 120), 1, 3600) * 1000;
                c.againSec = (unsigned)std::max(0, env.getInt("APRS_ANNOUNCE_AGAIN_SEC", 30));
                amp::Bridge* b = &bridge;
                c.heard = [b, text, maxWaitMs](const string& station, const string& node) {
                    b->sayWhenClear(amp::AprsDecoder::announcement(text, station, node), maxWaitMs);
                };
            }
            // What another node here has decoded already isn't done again
            for (const auto& o : nodes)
                if (!o->env.str("APRS_LOG", "").empty())
                    c.ignore.insert(o->number);
            n.aprs = make_unique<amp::AprsDecoder>(log, logFile(path, amp::AprsDecoder::HEADER));
            string err;
            if (n.aprs->start(c, err)) {
                bridge.setCallAudio(n.aprs.get());
                log.info("Node %s: APRS packets are logged to %s%s", num, path.c_str(), 
                    c.heard ? ", and announced" : "");
            } else {
                log.error("Node %s: no APRS: %s", num, err.c_str());
                n.aprs.reset();
            }
        }
        else if (env.str("APRS_ANNOUNCE", "") == "ON")
            log.error("Node %s: APRS_ANNOUNCE needs APRS_LOG too: no APRS", num);
        // Nodes that bring other nodes into this one are warned, then dropped
        if (env.str("BRIDGE_CHECK", "") == "ON") {
            const int grace = env.getInt("BRIDGE_GRACE_SEC", 60);
            bridge.setBridgeCheck(true, (unsigned)std::max(0, grace), env.str("BRIDGE_WARNING", ""),
                &nodeDb, localNodes);
            log.info("Node %s: bridging check on (dropped %d s after the warning)", num, grace);
        }
        if (env.get("TRUNK_CHANNEL_IDLE_SEC"))
            bridge.setTrunkChannelIdleSec((unsigned)std::max(1, env.getInt("TRUNK_CHANNEL_IDLE_SEC", 60)));
        n.nodeActions = make_unique<amp::BridgeNodeActions>(bridge, n.actions);

        // The node's commands
        if (n.index == 0) {
            control.setSquelchTrim(&n.trims);
            control.setEmphasis(&n.emphasis);
            control.setDenoise(&n.denoise);
            control.setPlayback(n.playback.get());
            control.setActions(n.nodeActions.get());
            control.setLists(&n.lists);
            control.setVersion(string("Ampersand amp-hub ") + VERSION);
            n.commands = &control.commands();
        } else {
            n.ownCommands = make_unique<amp::NodeCommands>(n.number, n.stats, time(nullptr));
            n.ownCommands->setSquelchTrim(&n.trims, socketAllows);
            n.ownCommands->setEmphasis(&n.emphasis, socketAllows);
            n.ownCommands->setDenoise(&n.denoise, socketAllows);
            n.ownCommands->setPlayback(n.playback.get(), socketAllows);
            n.ownCommands->setActions(n.nodeActions.get(), socketAllows);
            n.ownCommands->setLists(&n.lists, socketAllows);
            n.ownCommands->setVersion(string("Ampersand amp-hub ") + VERSION);
            n.commands = n.ownCommands.get();
        }
        directory.add(n.number, n.commands, &n.stats);

        bridge.setGreeting(env.get("GREETING", false));
        // "Node ... connected/disconnected" to the callers who gave a command: off
        // unless AMP_LINK_ANNOUNCEMENTS=ON
        bridge.setLinkAnnouncements(env.str("LINK_ANNOUNCEMENTS", "OFF") == "ON");

        // Optional sound file played to each app caller after a delay (ASL3 
        // waits 3 seconds and then plays "connected to node ..."), or words when
        // there is no sound file ($links, $alinks, $node, $callsign are filled in)
        {
            const unsigned delayMs = (unsigned)env.getInt("APP_GREETING_DELAY_MS", 3000);
            bool haveFile = false;
            if (env.get("APP_GREETING_FILE")) {
                const char* file = env.get("APP_GREETING_FILE");
                string err;
                if (amp::loadAudioFile48K(file, n.appGreeting, err)) {
                    if (!err.empty())
                        log.info("App greeting %s: %s", file, err.c_str());
                    bridge.setAppGreetingAudio(&n.appGreeting, delayMs);
                    log.info("Node %s: app greeting %s (%u ms) after %u ms", num, file, 
                        (unsigned)n.appGreeting.size() * 20, delayMs);
                    haveFile = true;
                } else
                    log.error("Unable to load app greeting %s: %s", file, err.c_str());
            }
            // (APP_GREETING_TEXT_ALONE: said instead when the caller is the only one)
            if (!haveFile && (env.get("APP_GREETING_TEXT") || env.get("APP_GREETING_TEXT_ALONE"))) {
                bridge.setAppGreetingText(env.str("APP_GREETING_TEXT", ""), delayMs,
                    env.str("APP_GREETING_TEXT_ALONE", ""));
                log.info("Node %s: app greeting in words after %u ms", num, delayMs);
            }
        }

        // Icecast streams (AMP_ICECAST_<n>_*, or AMP_NODE<i>_ICECAST_<n>_* for the
        // nodes after the first), if any are configured
#ifdef AMP_ICECAST
        n.streams = make_unique<amp::StreamService>(log);
        const unsigned idx = n.index;
        auto streamEnv = [idx](const char* name) -> const char* {
            if (idx == 0)
                return getenv(name);
            // AMP_X -> AMP_NODE<i>_X
            const string k = "AMP_NODE" + to_string(idx) + "_" + string(name).substr(4);
            const char* v = getenv(k.c_str());
            return v;
        };
        // Fixed stereo positions, changed while running ("stream position <node> <n>"),
        // kept in a file (or AMP_STREAM_POSITIONS until there is one)
        n.streams->setPositionsFile(env.str("STREAM_POSITIONS_FILE", n.index == 0 ?
            "/var/lib/amp-hub/stream-positions.json" :
            "/var/lib/amp-hub/stream-positions-" + n.number + ".json", false));
        if (n.streams->configureFromEnv(n.index == 0 ? "Ampersand Hub" : "Ampersand Hub " + n.number, 
            streamEnv) > 0) {
            bridge.setTap(n.streams->tap());
            n.streaming = true;
            amp::StreamService* ss = n.streams.get();
            n.commands->addExtension("stream",
                "stream positions                The fixed stereo positions of the stream\n"
                "stream position <node> <n>|off  Put a node at -100 (left) to 100 (right), or not\n",
                [ss](const vector<string>& w, bool canChange) { return ss->positionsCommand(w, canChange); });
        }
#else
        if (env.get("ICECAST_1_HOST", false))
            log.warn("Icecast streaming is not available in this build (needs libmp3lame and libshout)");
#endif

        // The archive (AMP_ARCHIVE / AMP_NODE<i>_ARCHIVE...): what is heard on the 
        // node, as WAV files. Off unless ARCHIVE=ON, but it can be turned on and off.
        {
            amp::NodeArchive::Config cfg;
            string err;
            if (!amp::NodeArchive::configFrom([&env](const string& name) {
                    return env.str(name.c_str(), "", false); }, n.number, cfg, err)) {
                log.error("Node %s: archive: %s (the archive is off)", num, err.c_str());
                cfg.policy = amp::NodeArchive::Policy::NEVER;
            }
            n.archive = make_unique<amp::NodeArchive>(log);
            if (n.archive->start(cfg, err)) {
                // The same stereo places as the stream
                std::map<string, float> positions;
#ifdef AMP_ICECAST
                positions = n.streams->mixer().getPositions();
#endif
                if (positions.empty() && env.get("STREAM_POSITIONS", false)) {
                    vector<string> perr;
                    positions = amp::StreamMixer::parsePositions(env.str("STREAM_POSITIONS", "", false), perr);
                }
                n.archive->setPositions(positions);
                bridge.addTap(n.archive.get());
                amp::NodeArchive* a = n.archive.get();
                n.commands->addExtension("archive",
                    "archive                         Whether what is heard is recorded, and how\n"
                    "archive on|off                  Start or stop recording\n"
                    "archive list [n]                The newest recordings (archive json [n]: as JSON)\n"
                    "archive delete <file>           Delete a recording\n",
                    [a](const vector<string>& w, bool canChange) { return a->command(w, canChange); });
                // DTMF *77/*78 (for the nodes in DTMF_LINK_NODES), only if ARCHIVE is set
                // for this node (ON or OFF)
                string policy = env.str("ARCHIVE", "", false);
                for (char& c : policy) c = toupper((unsigned char)c);
                if (policy == "ON" || policy == "OFF")
                    bridge.setDtmfArchive([a](bool on) {
                        string err;
                        const bool was = a->isEnabled();
                        if (!a->setEnabled(on, err))
                            return string();
                        return string(was == on ? "Archive is already " : "Archive ") + (on ? "on." : "off.");
                    });
            } else {
                log.error("Node %s: archive not started: %s", num, err.c_str());
                n.archive.reset();
            }
        }
    }

    // The node list is only needed (and fetched) when a node checks for bridging or noise, or
    // logs its connections
    {
        bool any = false;
        for (const auto& n : nodes)
            any |= n->env.str("BRIDGE_CHECK", "") == "ON" || n->env.str("NOISE_CHECK", "") == "ON" ||
                !n->env.str("CONNECT_LOG", "").empty();
        if (any) {
            const char* url = getenv("AMP_ASTDB_URL");
            nodeDb.start(getenv("AMP_ASTDB_FILE") && getenv("AMP_ASTDB_FILE")[0] ? getenv("AMP_ASTDB_FILE") :
                "/var/lib/amp-hub/astdb.txt", url ? (strcmp(url, "OFF") == 0 ? "" : url) : 
                "https://allmondb.allstarlink.org/");
        }
    }

    // With several nodes the control socket's commands go to the node they name
    if (nodes.size() > 1)
        control.setDispatcher([&directory](const string& line) { return directory.execute(line); });
    // EchoLink: stations are calls into one node of their own (AMP_ECHOLINK_NODE),
    // which is linked to the conference like any other node
    auto envStr = [](const char* n, const char* d) {
        return std::string(getenv(n) && getenv(n)[0] ? getenv(n) : d); };
    amp::EchoLinkDirectory echoDir(log);
    unique_ptr<amp::LineEchoLink> echoLine;
    if (getenv("AMP_ECHOLINK_NODE") && getenv("AMP_ECHOLINK_NODE")[0]) {
        const string elNode = getenv("AMP_ECHOLINK_NODE");
        HubNode* home = nullptr;
        for (auto& n : nodes)
            if (n->number == elNode)
                home = n.get();
        const string call = envStr("AMP_ECHOLINK_CALL", "");
        if (!home)
            log.error("AMP_ECHOLINK_NODE %s isn't one of this hub's nodes (AMP_NODE<n>_NUMBER): "
                "no EchoLink", elNode.c_str());
        else if (call.empty() || envStr("AMP_ECHOLINK_PASSWORD", "").empty())
            log.error("EchoLink needs AMP_ECHOLINK_CALL and AMP_ECHOLINK_PASSWORD: no EchoLink");
        else {
            echoDir.configure(call, envStr("AMP_ECHOLINK_PASSWORD", ""), 
                envStr("AMP_ECHOLINK_LOCATION", "Ampersand hub"),
                splitList(envStr("AMP_ECHOLINK_SERVERS", 
                    "naeast.echolink.org,nasouth.echolink.org,servers.echolink.org,backup.echolink.org")),
                atoi(envStr("AMP_ECHOLINK_DIR_PORT", "5200").c_str()),
                (unsigned)std::max(60, atoi(envStr("AMP_ECHOLINK_LIST_SEC", "600").c_str())));
            echoLine = make_unique<amp::LineEchoLink>(log, clock, LINE_ID_ECHOLINK, router, 
                home->lineId, echoDir, &home->lists);
            amp::LineEchoLink::Config c;
            c.call = call;
            c.name = envStr("AMP_ECHOLINK_NAME", "Ampersand");
            c.node = elNode;
            c.info = envStr("AMP_ECHOLINK_INFO", "");
            c.maxStations = (unsigned)std::max(1, atoi(envStr("AMP_ECHOLINK_MAX", "10").c_str()));
            c.bindAddr = envStr("AMP_ECHOLINK_BIND", "");
            c.audioPort = atoi(envStr("AMP_ECHOLINK_PORT", "5198").c_str());
            if (echoLine->open(c) != 0) {
                log.error("EchoLink not started (ports %d/%d in use?)", c.audioPort, c.audioPort + 1);
                echoLine.reset();
            } else {
                router.addRoute(echoLine.get(), LINE_ID_ECHOLINK);
                home->bridge->setEchoLinkLine(LINE_ID_ECHOLINK);
                // The limiter on the stations' audio, both ways (off unless ON)
                if (envStr("AMP_ECHOLINK_LIMITER", "OFF") == "ON") {
                    const string d = envStr("AMP_ECHOLINK_LIMITER_DBFS", "-5");
                    float db = (float)atof(d.c_str());
                    if (d.empty() || db < -30 || db > 0) {
                        log.error("AMP_ECHOLINK_LIMITER_DBFS=%s isn't from -30 to 0: -5 is used", d.c_str());
                        db = -5;
                    }
                    home->bridge->setEchoLinkLimiter(true, db);
                    log.info("EchoLink: limiter at %.1f dBFS (peak), to and from the stations", db);
                }
                amp::LineEchoLink* el = echoLine.get();
                // "echolink ..." works from every node's commands
                for (auto& n : nodes)
                    n->commands->addExtension("echolink",
                        "echolink [status]               EchoLink: the directory, who is connected\n"
                        "echolink find <number|call>     Look a station up in the directory\n"
                        "echolink connect <number|call>  Connect to a station (or ilink 3 3<number>)\n"
                        "echolink drop <number|call>     Drop a station\n"
                        "echolink chat <text>            Send text to the stations\n",
                        [el](const vector<string>& w, bool canChange) { return el->command(w, canChange); });
                echoDir.start();
                echoLinkNumber = [&echoDir](const string& call) {
                    amp::EchoLinkDirectory::Station s;
                    return echoDir.findByCall(call, s) ? s.id : 0u;
                };
            }
        }
    }

    // USRP (ASL3's chan_usrp): a DVSwitch Analog_Bridge or other USRP partner as a
    // call into a node, AMP_NODE<n>_USRP_RXPORT (where it sends to us) and 
    // AMP_NODE<n>_USRP_TXPORT (where we send to it), or AMP_NODE<n>_USRP as 
    // rpt.conf's rxchannel has it: host:txport:rxport
    vector<unique_ptr<amp::LineUsrp>> usrpLines;
    for (auto& n : nodes) {
        const NodeEnv& env = n->env;
        amp::LineUsrp::Config c;
        c.node = n->number;
        c.host = env.str("USRP_HOST", "127.0.0.1", false);
        c.txPort = env.getInt("USRP_TXPORT", 0, false);
        c.rxPort = env.getInt("USRP_RXPORT", 0, false);
        const string one = env.str("USRP", "", false);
        if (!one.empty()) {
            // (USRP/ in front, as in rpt.conf, is fine)
            string v = one;
            if (v.size() > 5 && (v.compare(0, 5, "USRP/") == 0 || v.compare(0, 5, "usrp/") == 0))
                v = v.substr(5);
            const size_t a = v.find(':'), b = a == string::npos ? a : v.find(':', a + 1);
            if (a == string::npos) {
                log.error("Node %s: USRP=%s isn't host:txport:rxport: no USRP", n->number.c_str(), one.c_str());
                continue;
            }
            c.host = v.substr(0, a).empty() ? "127.0.0.1" : v.substr(0, a);
            c.txPort = atoi(v.substr(a + 1, b == string::npos ? string::npos : b - a - 1).c_str());
            // (no rxport: the same as the txport, as chan_usrp)
            c.rxPort = b == string::npos ? c.txPort : atoi(v.substr(b + 1).c_str());
        }
        if (c.txPort == 0 && c.rxPort == 0)
            continue;
        if (c.txPort <= 0 || c.txPort > 65535 || c.rxPort <= 0 || c.rxPort > 65535) {
            log.error("Node %s: USRP needs both ports (USRP_RXPORT, USRP_TXPORT): no USRP", n->number.c_str());
            continue;
        }
        c.bindAddr = env.str("USRP_BIND", "", false);
        c.name = env.str("USRP_NAME", "usrp", false).substr(0, 15);
        c.dtmf = env.str("USRP_DTMF", "ON", false) != "OFF";
        c.metadata = env.str("USRP_METADATA", "ON", false) != "OFF";
        const unsigned lineId = LINE_ID_USRP_N + n->index;
        auto line = make_unique<amp::LineUsrp>(log, clock, lineId, router, n->lineId);
        if (line->open(c) != 0) {
            log.error("Node %s: USRP not started", n->number.c_str());
            continue;
        }
        router.addRoute(line.get(), lineId);
        amp::LineUsrp* u = line.get();
        n->commands->addExtension("usrp",
            "usrp                            USRP: its ports, whether it is keyed, who is talking\n",
            [u](const vector<string>&, bool) { return u->status(); });
        n->usrp = true;
        usrpLines.push_back(std::move(line));
    }

    // Private nodes (rpt.conf's [nodes]): called at their URI, let in from their host
    amp::PrivateNodes privateNodes(log);
    {
        const char* f = getenv("AMP_PRIVATE_NODES_FILE");
        string err;
        if (!privateNodes.load(f && f[0] ? f : "/var/lib/amp-hub/private-nodes.json", err))
            log.error("Private nodes not loaded: %s", err.c_str());
        else if (!privateNodes.all().empty())
            log.info("%u private node(s)", (unsigned)privateNodes.all().size());
        privateNodes.start();
        for (auto& n : nodes)
            n->commands->addExtension("private",
                "private [show]                  Private nodes: number, URI, address\n"
                "private put <node> <uri>        Add one (ex: radio@192.0.2.5:4569/1999,NONE)\n"
                "private del <node>              Remove one\n",
                [&privateNodes](const vector<string>& w, bool canChange) { 
                    return privateNodes.command(w, canChange); });
    }

    control.startFromEnv("/run/amp-hub/control.sock");

    // The Asterisk Manager Interface (for allmon3), when there are users for it.
    // One login covers every node here (allmon3's multinodes).
    std::unique_ptr<amp::AmiServer> ami;
    if (getenv("AMP_AMI_USERS_FILE") != 0 && getenv("AMP_AMI_USERS_FILE")[0] != 0) {
        ami = std::make_unique<amp::AmiServer>(log, directory);
        const std::string bind = getenv("AMP_AMI_BIND") != 0 && getenv("AMP_AMI_BIND")[0] != 0 ?
            getenv("AMP_AMI_BIND") : "127.0.0.1:5038";
        std::string err;
        if (!ami->loadUsers(getenv("AMP_AMI_USERS_FILE"), err) || !ami->start(bind, err)) {
            log.error("AMI not started: %s", err.c_str());
            ami.reset();
        } else
            log.info("AMI on %s", bind.c_str());
    }

    // The central management server (amp-central), if there is one. Each node
    // has its own connection (and token), and so its own card on the page.
    if (getenv("AMP_CENTRAL_URL") != 0 && getenv("AMP_CENTRAL_URL")[0] != 0) {
        auto genv = [](const char* n) { return std::string(getenv(n) ? getenv(n) : ""); };
        for (auto& np : nodes) {
            HubNode& n = *np;
            const string token = n.env.str("CENTRAL_TOKEN", "", false);
            if (token.empty()) {
                log.info("Node %s: no AMP_NODE%u_CENTRAL_TOKEN, not connected to amp-central", 
                    n.number.c_str(), n.index);
                continue;
            }
            n.central = std::make_unique<amp::CentralLink>(log, *n.commands, n.stats, n.number,
                std::string("Ampersand amp-hub ") + VERSION);
            n.central->setLists(&n.lists);
            if (n.archive) {
                amp::NodeArchive* a = n.archive.get();
                n.central->setFileReader([a](const string& name, uint64_t off, size_t len,
                    string& data, uint64_t& size, string& err) {
                    return a->read(name, off, len, data, size, err); });
                n.central->addStatus("archive", [a]() { return a->statusJson(); });
            }
            // What is kept in files and can be changed while the hub runs
            n.central->addStatus("denoise", [&n]() { 
                nlohmann::json j = nlohmann::json::array();
                for (const auto& d : n.denoise.all())
                    j.push_back(d.first);
                return j.dump(); 
            });
            n.central->addStatus("emphasis", [&n]() { 
                nlohmann::json j = nlohmann::json::object();
                for (const auto& e : n.emphasis.all())
                    j[e.first] = e.second == 1 ? "deemph" : "preemph";
                return j.dump(); 
            });
            n.central->addStatus("trims", [&n]() { return nlohmann::json(n.trims.all()).dump(); });
            // (not the targets: they can have secrets in them)
            n.central->addStatus("links", [&n]() { 
                nlohmann::json j = nlohmann::json::array();
                for (const auto& l : n.links.all())
                    j.push_back({ { "node", l.node }, { "mode", string(1, l.mode) }, { "trunk", l.trunk } });
                return j.dump(); 
            });
#ifdef AMP_ICECAST
            if (n.streaming)
                n.central->addStatus("positions", [&n]() { 
                    nlohmann::json j = nlohmann::json::object();
                    for (const auto& p : n.streams->mixer().getPositions())
                        j[p.first] = (int)lrintf(p.second * 100.0f);
                    return j.dump(); 
                });
#endif
            // What is on, and which of the optional commands it has
            n.central->addHello("settings", centralSettings(n.env));
            {
                nlohmann::json f = nlohmann::json::array({ "private" });
                if (echoLine)
                    f.push_back("echolink");
                if (n.usrp)
                    f.push_back("usrp");
                n.central->addHello("features", f.dump());
            }
            std::string err;
            if (!n.central->start(genv("AMP_CENTRAL_URL"), token, genv("AMP_CENTRAL_CA_FILE"),
                genv("AMP_CENTRAL_WRITE") != "OFF", err)) {
                log.error("Node %s: central link not started: %s", n.number.c_str(), err.c_str());
                n.central.reset();
            }
        }
    }

    // A link between two of this hub's nodes (ex: EchoLink's node and the conference)
    // isn't a connection of its own: the stations on the other node are counted
    for (auto& n : nodes) {
        vector<string> others;
        for (const auto& o : nodes)
            if (o.get() != n.get())
                others.push_back(o->number);
        n->bridge->setOwnNodes(others, [&nodes](const string& num) {
            for (const auto& o : nodes)
                if (o->number == num)
                    return o->bridge->stations();
            return 0u;
        });
    }

    // Setup the IAX line: one port for every node, the called number picks the node
    // A node's back door numbers (AMP_NODE<n>_BACKDOOR_NODES): calls to them are in
    // the node's conference but only hear of each other (no telemetry)
    vector<pair<string, string>> backdoors;
    for (const auto& n : nodes)
        for (const string& b : splitList(n->env.str("BACKDOOR_NODES", "", false))) {
            bool clash = false;
            for (const auto& o : nodes)
                clash |= o->number == b;
            for (const auto& o : backdoors)
                clash |= o.first == b;
            if (clash)
                log.error("Back door number %s is a node or another back door already: not used", b.c_str());
            else {
                backdoors.push_back({ b, n->number });
                log.info("Node %s: back door number %s", n->number.c_str(), b.c_str());
            }
        }
    string numberList;
    for (const auto& n : nodes)
        numberList += (numberList.empty() ? "" : ",") + n->number;
    for (const auto& b : backdoors)
        numberList += "," + b.first;
    amp::NumberAuthorizerStd destVal(numberList.c_str());
    amp::NumberAuthorizerStd sourceVal(getenv("AMP_IAX_ALLOWLIST"));
    // IMPORTANT: The directed POKE feature is turned on here!
    LineIAX2 iax2Channel1(log, traceLog, clock, LINE_ID_IAX, router, &destVal, &sourceVal, 
        // No local registry or local (private) authenticator
        0, 0, 
        LINE_ID_BRIDGE, PUBLIC_USER, iax2CallSpace, MAX_CALLS);
    router.addRoute(&iax2Channel1, LINE_ID_IAX);
    // Tell the links about the nodes that come and go, as app_rpt does
    {
        const char* t = getenv("AMP_LINK_TELEMETRY");
        iax2Channel1.setLinkTelemetry(t && strcmp(t, "ON") == 0);
    }
    for (const auto& n : nodes)
        iax2Channel1.setNodeLine(n->number, n->lineId);
    for (const auto& b : backdoors)
        for (const auto& n : nodes)
            if (n->number == b.second) {
                iax2Channel1.setNodeLine(b.first, n->lineId);
                iax2Channel1.setBackdoor(b.first, b.second);
            }
    // A node of its own authentication mode (AMP_NODE<n>_AUTHMODE): ex: one that takes
    // unregistered nodes while the others don't
    for (const auto& n : nodes) {
        const string m = n->env.str("AUTHMODE", "", false);
        if (m == "OPEN" || m == "REQUIRED") {
            iax2Channel1.setNodeAuthMode(n->number, m == "OPEN" ? 1 : 2);
            log.info("Node %s: authentication %s", n->number.c_str(), m.c_str());
        } else if (!m.empty())
            log.error("Node %s: AUTHMODE is OPEN or REQUIRED", n->number.c_str());
    }
    iax2Channel1.setPrivateNodes(&privateNodes);
    // Local IAX users: clients that log in with their own name and secret, from
    // a file of their own (AMP_IAX_USERS, OFF for none), read again when it changes
    const char* usersEnv = getenv("AMP_IAX_USERS");
    const string usersPath = (usersEnv && *usersEnv) ? usersEnv : "/etc/amp-hub-users.conf";
    amp::LocalUsersFile localUsers(log, usersPath, { "radio", "allstar-public", 
        (getenv("AMP_TRUNK_USER") && *getenv("AMP_TRUNK_USER")) ? getenv("AMP_TRUNK_USER") : "amptrunk" });
    if (usersPath != "OFF") {
        localUsers.check();
        iax2Channel1.setLocalUsers(&localUsers);
    }
    // Each node's allow/deny lists decide who may connect to it
    iax2Channel1.setAdmission([&nodes, &backdoors](const string& calledNode, bool app, const string& who, string& why) {
        // (a back door number is its node's)
        string localNode = calledNode;
        for (const auto& b : backdoors)
            if (b.first == calledNode)
                localNode = b.second;
        // (this hub's own nodes, linked to each other: ex: EchoLink's node, whose
        // lists are for EchoLink stations)
        if (!app)
            for (const auto& n : nodes)
                if (n->number == who)
                    return true;
        for (const auto& n : nodes)
            if (n->number == localNode)
                return n->lists.admits(app, who, why);
        return true;
    });
    {
        // Shared channels: trunks between hubs. A hub with a trunk link (in the links
        // file) is a spoke; a hub with AMP_TRUNK_SPOKES is the core they dial.
        // (These are for the whole server.)
        auto envs = [](const char* n, const char* d) { 
            return std::string(getenv(n) && getenv(n)[0] ? getenv(n) : d); };
        const vector<string> spokes = splitList(envs("AMP_TRUNK_SPOKES", ""));
        bool isSpoke = false;
        for (const auto& n : nodes)
            for (const auto& l : n->links.all())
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

    // The CODECs offered, in order (AMP_CODEC_PRIORITY, ex: "slin48,opus,slin16"; see
    // setCodecPriority()). Without it: 48K linear first, so that hubs link to each 
    // other with it (AMP_CODEC_SLIN48=OFF leaves it out), then Opus and G.722 if 
    // AMP_CODEC_OPUS / AMP_CODEC_G722 are ON, then 16K linear, 8K linear, mu-law and
    // G.726. A node without 48K linear (ASL3, an Ampersand server) gets the next one
    // that both sides have.
    {
        auto envIs = [](const char* name, const char* value) {
            return getenv(name) != 0 && strcmp(getenv(name), value) == 0;
        };
        std::string priority = getenv("AMP_CODEC_PRIORITY") ? getenv("AMP_CODEC_PRIORITY") : "";
        if (priority.empty()) {
            if (!envIs("AMP_CODEC_SLIN48", "OFF"))
                priority += "slin48,";
            if (envIs("AMP_CODEC_OPUS", "ON"))
                priority += "opus,";
            priority += "slin16,";
            if (envIs("AMP_CODEC_G722", "ON"))
                priority += "g722,";
            priority += "slin8,ulaw,g726";
        }
        std::vector<uint64_t> codecs;
        std::string err;
        if (!parseCodecPriority(priority, codecs, err)) {
            log.error("AMP_CODEC_PRIORITY: %s; using slin48,slin16,slin8,ulaw,g726", err.c_str());
            parseCodecPriority("slin48,slin16,slin8,ulaw,g726", codecs, err);
        }
        setCodecPriority(codecs);
        log.info("CODECs offered, in order: %s", codecPriorityString().c_str());
    }

    // AllStarLink App Authentication (ASL002) so that apps (RepeaterPhone, 
    // DVSwitch Mobile, etc.) can connect using the "allstar-public" user.
    std::unique_ptr<AppAuthValidatorCurl> appAuthValidator;
    if (getenv("AMP_IAX_APPAUTH") != 0 && strcmp(getenv("AMP_IAX_APPAUTH"), "ON") == 0) {
        appAuthValidator = std::make_unique<AppAuthValidatorCurl>(log, 
            getenv("AMP_APPAUTH_URL"));
        iax2Channel1.setAppAuthValidator(appAuthValidator.get());
        log.info("App authentication enabled");
    } else {
        for (const auto& n : nodes)
            if (!n->appGreeting.empty())
                log.info("Node %s: the app greeting is only used when AMP_IAX_APPAUTH=ON", n->number.c_str());
    }

    // Determine the address family, defaulting to IPv4
    short iaxAddrFamily = getenv("AMP_IAX_PROTO") != 0 && 
        strcmp(getenv("AMP_IAX_PROTO"), "IPV6") == 0 ? AF_INET6 : AF_INET;
    // Open up the IAX2 network connection
    // More calls than the default: room in the socket for a hiccup of about
    // 200 ms of everyone's audio (the kernel doubles these, for its bookkeeping)
    if (MAX_CALLS > DEFAULT_MAX_CALLS)
        iax2Channel1.setSocketBuffers(std::max(1024u * 1024u, MAX_CALLS * 8192u),
            std::max(512u * 1024u, MAX_CALLS * 4096u));
    iax2Channel1.open(iaxAddrFamily, atoi(getenv("AMP_IAX_PORT")));
    // (No pokes out to keep a firewall hole open: a hub is reachable. Pokes from
    // others are still answered.)
    iax2Channel1.setDirectedPokeEnabled(true);
    iax2Channel1.setPokeNodeNumber(nodes[0]->number.c_str());
    
    // Setup the voter line (it feeds the first node)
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


#ifdef AMP_ICECAST
    // A stereo positions file changed by hand is read again
    TimerTask positionsTimer(log, clock, 2, [&nodes]() {
        for (auto& n : nodes)
            if (n->streams) {
                n->streams->reloadPositionsIfChanged();
                // (the archive's stereo places follow the stream's)
                if (n->archive)
                    n->archive->setPositions(n->streams->mixer().getPositions());
            }
    });
#endif

    // The private nodes file, changed by hand, is read again
    TimerTask privateTimer(log, clock, 2, [&log, &privateNodes]() {
        string err;
        if (privateNodes.reloadIfChanged(err))
            log.info("Private nodes read again (%u)", (unsigned)privateNodes.all().size());
        else if (!err.empty())
            log.error("Private nodes file not used, the table stays as it was: %s", err.c_str());
    });

    // Main loop        
    vector<Runnable2*> tasks2 = { &iax2Channel1, &voter19, &privateTimer };
#ifdef AMP_ICECAST
    tasks2.push_back(&positionsTimer);
#endif
    if (echoLine)
        tasks2.push_back(echoLine.get());
    for (auto& u : usrpLines)
        tasks2.push_back(u.get());
    for (auto& n : nodes)
        tasks2.push_back(n->bridge.get());
    tasks2.push_back(&router);
    // How busy the main loop (all of the calls' audio) is, every 10 s: for load tests
    if (getenv("AMP_LOOP_STATS") && string(getenv("AMP_LOOP_STATS")) == "ON") {
        EventLoop::setStatsLog(true);
        log.info("The main loop's timing is logged every 10 s (AMP_LOOP_STATS)");
    }
    EventLoop::run(log, clock, 0, 0, tasks2.data(), tasks2.size(), nullptr, true);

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
