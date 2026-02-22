#ifndef __WEBSOCKET_BROADCASTER_H
#define __WEBSOCKET_BROADCASTER_H

#include <omnetpp.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <vector>
#include <string>
#include <chrono>
#include "utils/PositionUtils.h"
#include "utils/TrafficTracker.h"

using namespace omnetpp;

/**
 * WebSocketBroadcaster - Broadcasts satellite positions via TCP
 * Supports speed control commands from frontend
 */
class WebSocketBroadcaster : public cSimpleModule {
private:
    int serverSocket;
    int clientSocket;
    int commandSocket;  // For receiving speed commands
    int port;
    int commandPort;
    cMessage *broadcastTimer;
    double broadcastInterval;

    // Speed control
    double speedFactor;  // 1.0 = realtime, 2.0 = 2x, etc.
    bool paused;         // Pause simulation
    std::chrono::steady_clock::time_point lastRealTime;
    simtime_t lastSimTime;

    void setupServer();
    void setupCommandServer();
    void acceptClient();
    void checkCommands();
    void broadcastPositions();
    std::string buildJSON();

protected:
    virtual void initialize() override;
    virtual void handleMessage(cMessage *msg) override;
    virtual void finish() override;
};

#endif
