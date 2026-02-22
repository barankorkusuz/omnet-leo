#include "WebSocketBroadcaster.h"
#include <sstream>
#include <iomanip>
#include <fcntl.h>
#include <iostream>
#include <thread>
#include <cstring>

Define_Module(WebSocketBroadcaster);

void WebSocketBroadcaster::initialize() {
    port = par("port").intValue();
    commandPort = par("commandPort").intValue();
    broadcastInterval = par("broadcastInterval").doubleValue();

    serverSocket = -1;
    clientSocket = -1;
    commandSocket = -1;

    speedFactor = 1.0;
    paused = true;  // Start paused, wait for user to click play
    lastRealTime = std::chrono::steady_clock::now();
    lastSimTime = 0;

    setupServer();
    setupCommandServer();

    broadcastTimer = new cMessage("broadcastTimer");
    scheduleAt(simTime() + broadcastInterval, broadcastTimer);

    std::cout << "[Broadcaster] Initialized on port " << port << ", command port " << commandPort << std::endl;
}

void WebSocketBroadcaster::setupServer() {
    serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket < 0) return;

    int opt = 1;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    int flags = fcntl(serverSocket, F_GETFL, 0);
    fcntl(serverSocket, F_SETFL, flags | O_NONBLOCK);

    struct sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(port);

    if (bind(serverSocket, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
        close(serverSocket);
        serverSocket = -1;
        return;
    }

    listen(serverSocket, 1);
}

void WebSocketBroadcaster::setupCommandServer() {
    commandSocket = socket(AF_INET, SOCK_DGRAM, 0);  // UDP for commands
    if (commandSocket < 0) return;

    int flags = fcntl(commandSocket, F_GETFL, 0);
    fcntl(commandSocket, F_SETFL, flags | O_NONBLOCK);

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(commandPort);

    if (bind(commandSocket, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(commandSocket);
        commandSocket = -1;
    }
}

void WebSocketBroadcaster::acceptClient() {
    if (serverSocket < 0) return;

    struct sockaddr_in clientAddr;
    socklen_t clientLen = sizeof(clientAddr);

    int newClient = accept(serverSocket, (struct sockaddr*)&clientAddr, &clientLen);
    if (newClient >= 0) {
        if (clientSocket >= 0) close(clientSocket);
        clientSocket = newClient;

        int flags = fcntl(clientSocket, F_GETFL, 0);
        fcntl(clientSocket, F_SETFL, flags | O_NONBLOCK);

        std::cout << "[Broadcaster] Client connected" << std::endl;
    }
}

void WebSocketBroadcaster::checkCommands() {
    if (commandSocket < 0) return;

    char buffer[256];
    struct sockaddr_in senderAddr;
    socklen_t senderLen = sizeof(senderAddr);

    ssize_t received = recvfrom(commandSocket, buffer, sizeof(buffer) - 1, 0,
                                 (struct sockaddr*)&senderAddr, &senderLen);

    if (received > 0) {
        buffer[received] = '\0';

        // Parse command: "SPEED:2.0", "PAUSE", "RESUME"
        if (strncmp(buffer, "SPEED:", 6) == 0) {
            double newSpeed = atof(buffer + 6);
            if (newSpeed >= 0.1 && newSpeed <= 100.0) {
                speedFactor = newSpeed;
                std::cout << "[Broadcaster] Speed changed to " << speedFactor << "x" << std::endl;
            }
        } else if (strncmp(buffer, "PAUSE", 5) == 0) {
            paused = true;
            std::cout << "[Broadcaster] Simulation PAUSED" << std::endl;
        } else if (strncmp(buffer, "RESUME", 6) == 0) {
            paused = false;
            lastRealTime = std::chrono::steady_clock::now();
            std::cout << "[Broadcaster] Simulation RESUMED" << std::endl;
        }
    }
}

std::string WebSocketBroadcaster::buildJSON() {
    std::ostringstream json;
    json << std::fixed << std::setprecision(6);

    json << "{";
    json << "\"time\":" << simTime().dbl() << ",";
    json << "\"speed\":" << speedFactor << ",";
    json << "\"satellites\":[";

    cModule *network = getParentModule();
    bool first = true;

    int numSats = network->par("numPlanes").intValue() * network->par("satsPerPlane").intValue();
    for (int i = 0; i < numSats; i++) {
        cModule *sat = network->getSubmodule("sat", i);
        if (sat) {
            if (!first) json << ",";
            first = false;

            // Send orbital parameters for client-side calculation
            double altitude = sat->par("altitude").doubleValue();
            double inclination = sat->par("inclination").doubleValue();
            double raan = sat->par("raan").doubleValue();
            double initialAngle = sat->par("initialAngle").doubleValue();
            double eccentricity = sat->par("eccentricity").doubleValue();
            double argPerigee = sat->par("argPerigee").doubleValue();

            json << "{";
            json << "\"id\":" << sat->par("satelliteId").intValue() << ",";
            json << "\"alt\":" << altitude << ",";
            json << "\"inc\":" << inclination << ",";
            json << "\"raan\":" << raan << ",";
            json << "\"initAngle\":" << initialAngle << ",";
            json << "\"ecc\":" << eccentricity << ",";
            json << "\"argPer\":" << argPerigee << "}";
        }
    }

    json << "],\"groundStations\":[";

    first = true;
    std::vector<std::string> gsNames = {"istanbul", "sivas", "kastamonu", "ordu",
                                         "giresun", "tokat", "erzurum", "malatya",
                                         "samsun", "trabzon", "sinop"};

    for (const auto& name : gsNames) {
        cModule *gs = network->getSubmodule(name.c_str());
        if (gs) {
            if (!first) json << ",";
            first = false;

            json << "{";
            json << "\"name\":\"" << gs->par("locationName").stringValue() << "\",";
            json << "\"address\":" << gs->par("address").intValue() << ",";
            json << "\"lat\":" << gs->par("latitude").doubleValue() << ",";
            json << "\"lon\":" << gs->par("longitude").doubleValue() << ",";
            json << "\"alt\":" << gs->par("altitude").doubleValue() * 1000 << "}";
        }
    }

    // Add link traffic data
    json << "],\"links\":[";
    auto trafficData = TrafficTracker::getInstance().getAndResetTraffic();
    first = true;
    for (const auto& pair : trafficData) {
        if (!first) json << ",";
        first = false;
        json << "{\"from\":" << pair.second.fromId
             << ",\"to\":" << pair.second.toId
             << ",\"bytes\":" << pair.second.bytes << "}";
    }

    json << "]}";
    return json.str();
}

void WebSocketBroadcaster::broadcastPositions() {
    acceptClient();
    checkCommands();

    // Always send position data (even when paused) so UI shows satellites/stations
    if (clientSocket >= 0) {
        std::string json = buildJSON();
        json += "\n";
        ssize_t sent = write(clientSocket, json.c_str(), json.length());
        if (sent < 0) {
            std::cout << "[Broadcaster] Client disconnected" << std::endl;
            close(clientSocket);
            clientSocket = -1;
        }
    }

    // Handle pause - sleep while paused, keep checking for resume
    while (paused) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        checkCommands();
        acceptClient();

        // Keep sending position data while paused so UI stays updated
        if (clientSocket >= 0) {
            std::string json = buildJSON();
            json += "\n";
            ssize_t sent = write(clientSocket, json.c_str(), json.length());
            if (sent < 0) {
                close(clientSocket);
                clientSocket = -1;
            }
        }
    }

    // Calculate how long to wait based on speed factor
    auto now = std::chrono::steady_clock::now();
    simtime_t currentSimTime = simTime();

    if (lastSimTime > 0) {
        double simElapsed = (currentSimTime - lastSimTime).dbl();
        double realElapsedMs = std::chrono::duration<double, std::milli>(now - lastRealTime).count();
        double targetRealMs = (simElapsed * 1000.0) / speedFactor;

        if (targetRealMs > realElapsedMs) {
            int sleepMs = (int)(targetRealMs - realElapsedMs);
            if (sleepMs > 0 && sleepMs < 5000) {
                std::this_thread::sleep_for(std::chrono::milliseconds(sleepMs));
            }
        }
    }

    lastRealTime = std::chrono::steady_clock::now();
    lastSimTime = currentSimTime;

    if (clientSocket >= 0) {
        std::string json = buildJSON();
        json += "\n";

        ssize_t sent = write(clientSocket, json.c_str(), json.length());
        if (sent < 0) {
            std::cout << "[Broadcaster] Client disconnected" << std::endl;
            close(clientSocket);
            clientSocket = -1;
        }
    }
}

void WebSocketBroadcaster::handleMessage(cMessage *msg) {
    if (msg == broadcastTimer) {
        broadcastPositions();
        scheduleAt(simTime() + broadcastInterval, broadcastTimer);
    }
}

void WebSocketBroadcaster::finish() {
    cancelAndDelete(broadcastTimer);
    if (clientSocket >= 0) close(clientSocket);
    if (serverSocket >= 0) close(serverSocket);
    if (commandSocket >= 0) close(commandSocket);
}
