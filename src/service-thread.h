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
#pragma once

#include <string>
#include <vector>

#include "kc1fsz-tools/Log.h"
#include "kc1fsz-tools/copyableatomic.h"
#include "kc1fsz-tools/threadsafequeue2.h"

#include "Message.h"
#include "StatsCounters.h"

/** A node that is registered with AllStarLink and reported to its stats server. */
struct ServiceNode {
    std::string number;
    std::string password;
    // Where its stats are posted (empty: they aren't)
    std::string statUrl;
    // The line (Bridge) of the node: link reports from it are this node's
    unsigned lineId = 0;
    kc1fsz::amp::StatsCounters* counters = nullptr;
};

/**
 * @param nodes The nodes (registered on the same IAX port). Must outlive the thread.
 * @param reqQueue The queue that is used to pass requests/notifications
 * into the service thread.
 */
void service_thread(kc1fsz::Log* l, const char* version, const std::vector<ServiceNode>* nodes,
    copyableatomic<std::string>* pokeAddr,
    kc1fsz::threadsafequeue2<kc1fsz::MessageCarrier>* reqQueue);
