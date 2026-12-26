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
#include <sched.h>
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/syscall.h> 

#include <execinfo.h>
#include <signal.h>
#include <pthread.h>

// Needed for DNS lookup
#include <netinet/in.h>
#include <arpa/nameser.h>
#include <resolv.h>
#include <arpa/inet.h>

#include <iostream>
#include <cmath> 
#include <memory>
#include <queue>

#include "kc1fsz-tools/Log.h"
#include "kc1fsz-tools/linux/StdClock.h"
#include "kc1fsz-tools/MicroDNS.h"
#include "kc1fsz-tools/NetUtils.h"

#include "RegisterTask.h"
#include "StatsTask.h"
#include "EventLoop.h"
#include "ThreadUtil.h"
#include "TimerTask.h"

#include "service-thread.h"

using namespace std;
using namespace kc1fsz;

void service_thread(Log* l, const char* version, const std::vector<ServiceNode>* nodes,
    threadsafequeue2<MessageCarrier>* reqQueue) {

    amp::setThreadName("SVC");

    Log& log = *l;
    log.info("Start service_thread");
    StdClock clock;

    // Sleep waiting to change real-time status
    sleep(10);
    
    // All of this stuff lowers the priority of the service thread
    amp::lowerThreadPriority();

    // Each node is registered, and reported to the stats server, on its own
    std::vector<std::unique_ptr<RegisterTask>> registerTasks;
    std::vector<std::unique_ptr<StatsTask>> statsTasks;
    for (const auto& n : *nodes) {
        auto reg = std::make_unique<RegisterTask>(log, clock);
        if (getenv("AMP_ASL_REG_URL") != 0)
            reg->configure(getenv("AMP_ASL_REG_URL"), n.number.c_str(), n.password.c_str(), 
                atoi(getenv("AMP_IAX_PORT")));
        registerTasks.push_back(std::move(reg));
        // (the stats say which program it is too: "amp-hub-2026.12.28")
        auto stats = std::make_unique<StatsTask>(log, clock, 
            (std::string("amp-hub-") + version).c_str());
        if (!n.statUrl.empty())
            stats->configure(n.statUrl.c_str(), n.number.c_str());
        stats->setCounters(n.counters);
        // How often the full report goes out (ASL: 60 by default, 30 at the least)
        if (getenv("AMP_ASL_STAT_INTERVAL_SEC") != 0 && atoi(getenv("AMP_ASL_STAT_INTERVAL_SEC")) >= 5)
            stats->setIntervalMs(atoi(getenv("AMP_ASL_STAT_INTERVAL_SEC")) * 1000);
        statsTasks.push_back(std::move(stats));
    }

    // This timer task checks for messages on the request queue 
    // and distributes them appropriately.
    TimerTask timer2(log, clock, 5, 
        [&log, reqQueue, &statsTasks, nodes]() {
            MessageCarrier msg;
            if (reqQueue->try_pop(msg, 10)) {
                // The node list for stats reporting, from the node's Bridge
                if (msg.isSignal(Message::SignalType::LINK_REPORT)) {
                    for (size_t i = 0; i < nodes->size(); i++)
                        if ((*nodes)[i].lineId == msg.getSourceBusId())
                            statsTasks[i]->setNodeList((const char*)msg.body());
                }
            }
        }
    );

    // Main loop        
    std::vector<Runnable2*> tasks2 = { &timer2 };
    for (auto& t : registerTasks)
        tasks2.push_back(t.get());
    for (auto& t : statsTasks)
        tasks2.push_back(t.get());
    EventLoop::run(log, clock, 0, 0, tasks2.data(), tasks2.size());
}
