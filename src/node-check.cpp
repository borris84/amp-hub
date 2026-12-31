/**
 * Copyright (C) 2026, Ampersand project contributors
 * Copyright (C) 2026, Patrick Perdue, N2DYI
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
#include <cstdlib>
#include <cstring>
#include <set>

#include "node-check.h"

using namespace std;
using kc1fsz::amp::NodeCheck;
using Level = NodeCheck::Level;

static const char* DEFAULT_FILE = "/etc/amp-hub.env";

NodeCheck::Setup nodeCheckSetup(const string& given, const char* version, unsigned maxNodes) {

    NodeCheck::Setup s;
    s.program = "amp-hub";
    s.version = version;
    const string file = given.empty() ? DEFAULT_FILE : given;
    s.config.title = "Settings (" + file + ")";
    map<string, string> env;
    if (!NodeCheck::readEnvFile(file, env, s.config)) {
        s.stop = true;
        return s;
    }
    auto get = [&env](const string& name, const string& def = "") {
        const auto it = env.find(name);
        return it == env.end() || it->second.empty() ? def : it->second; };

    // The nodes, as the hub takes them
    set<string> seen;
    for (unsigned i = 0; i < maxNodes; i++) {
        const string p = "AMP_NODE" + to_string(i) + "_";
        const string number = get(p + "NUMBER");
        if (number.empty()) {
            if (i == 0) {
                s.config.add("config.no_nodes", Level::ERROR, "AMP_NODE0_NUMBER is missing, so the hub doesn't start");
                s.stop = true;
            }
            else if (!get(p + "PASSWORD").empty())
                s.config.add("config.missing_configuration", Level::ERROR, p + "PASSWORD is there, but " + p + 
                    "NUMBER isn't, so there is no such node");
            continue;
        }
        if (!seen.insert(number).second) {
            s.config.add("config.duplicate_registrations", Level::ERROR, "Node " + number + " is there twice (" + p + 
                "NUMBER), so the hub doesn't start");
            s.stop = true;
            continue;
        }
        const string stat = get(p + "ASL_STAT_URL", get("AMP_ASL_STAT_URL"));
        s.nodes.push_back({ number, get(p + "PASSWORD"), !stat.empty() && strcasecmp(stat.c_str(), "OFF") != 0 });
    }
    for (const auto& [k, v] : env)
        if (k.starts_with("AMP_NODE") && k.size() > 9 && isdigit((unsigned char)k[8]) && 
            (isdigit((unsigned char)k[9]) || (unsigned)(k[8] - '0') >= maxNodes) && k.ends_with("_NUMBER"))
            s.config.add("config.too_many_nodes", Level::ERROR, k + " isn't used: the nodes are AMP_NODE0_ to AMP_NODE" + 
                to_string(maxNodes - 1) + "_");
    if (!s.stop)
        NodeCheck::checkNodes(s);

    const string port = get("AMP_IAX_PORT");
    if (port.empty()) {
        s.config.add("config.iax_port", Level::ERROR, "AMP_IAX_PORT is missing", "It is usually 4569.");
        s.stop = true;
    }
    s.iaxPort = (unsigned)atoi(port.c_str());
    s.regUrl = get("AMP_ASL_REG_URL");
    s.dnsRoot = get("AMP_ASL_DNS_ROOT", s.dnsRoot);
    s.controlSocket = get("AMP_CONTROL_SOCKET", "/run/amp-hub/control.sock");

    // (AMP_IAX_AUTHMODE has two older names for REQUIRED)
    const string mode = get("AMP_IAX_AUTHMODE");
    if (mode == "OPEN")
        s.config.add("config.authmode", Level::WARNING, "AMP_IAX_AUTHMODE is OPEN: anybody can connect with anybody's node number", 
            "Use REQUIRED, and AMP_NODE<n>_AUTHMODE=OPEN for a node that has to take unregistered ones.");
    else if (!mode.empty() && mode != "REQUIRED" && mode != "SOURCE_IP" && mode != "CHALLENGE_ED25519")
        s.config.add("config.authmode", Level::ERROR, "AMP_IAX_AUTHMODE has to be REQUIRED or OPEN");
    const string proto = get("AMP_IAX_PROTO");
    if (!proto.empty() && proto != "IPV4" && proto != "IPV6")
        s.config.add("config.iax_proto", Level::ERROR, "AMP_IAX_PROTO has to be IPV4 or IPV6");
    NodeCheck::checkJsonFiles(env, s.config);
    return s;
}
