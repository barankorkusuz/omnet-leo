#ifndef __TRAFFIC_TRACKER_H
#define __TRAFFIC_TRACKER_H

#include <map>
#include <string>
#include <mutex>

/**
 * Global traffic tracker for link visualization
 * Tracks bytes sent between nodes in the last broadcast interval
 */
class TrafficTracker {
public:
    struct LinkTraffic {
        int fromId;
        int toId;
        long bytes;
    };

    static TrafficTracker& getInstance() {
        static TrafficTracker instance;
        return instance;
    }

    // Record traffic from one node to another
    void recordTraffic(int fromId, int toId, long bytes) {
        std::lock_guard<std::mutex> lock(mtx);
        std::string key = std::to_string(fromId) + "-" + std::to_string(toId);
        trafficMap[key].fromId = fromId;
        trafficMap[key].toId = toId;
        trafficMap[key].bytes += bytes;
    }

    // Get all traffic and reset counters
    std::map<std::string, LinkTraffic> getAndResetTraffic() {
        std::lock_guard<std::mutex> lock(mtx);
        auto copy = trafficMap;
        trafficMap.clear();
        return copy;
    }

private:
    TrafficTracker() {}
    std::map<std::string, LinkTraffic> trafficMap;
    std::mutex mtx;
};

#endif
