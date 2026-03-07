// --- Channels ---
channel SatelliteToGroundLink extends ned.DatarateChannel {
    parameters:
        double distance @unit("km") = default(500km);
        double baseLatency @unit("ms") = default(2ms);
        delay = (distance / 299792.458km) * 1s + baseLatency;
        datarate = default(10Gbps);
}

channel InterSatelliteLink extends ned.DatarateChannel {
    parameters:
        double distance @unit("km") = default(1000km);
        double baseLatency @unit("ms") = default(5ms);
        delay @mutable = (distance / 299792.458km) * 1s + baseLatency;  // Updated dynamically
        datarate = default(10Gbps);
}

// --- WebSocket Broadcaster for CesiumJS ---
simple WebSocketBroadcaster {
    parameters:
        @display("p=50,50;i=misc/cloud");
        int port = default(9999);
        int commandPort = default(9998);  // UDP port for speed commands
        double broadcastInterval @unit("s") = default(0.1s);
}

// --- Modules ---
simple Satellite{
    parameters:
        @display("i=device/satellite");
        int satelliteId;
        double altitude @unit("km") = default(500km);
        double inclination @unit("deg") = default(53deg);
        double raan @unit("deg") = default(0deg);
        double argPerigee @unit("deg") = default(0deg);
        double initialAngle @unit("deg") = default(0deg);
        double eccentricity = default(0);
        
        double islDatarate @unit("bps") = default(10Gbps);
        double maxISLRange @unit("km") = default(5000km);
        int maxQueueSize = default(1000);
        double positionUpdateInterval @unit("s") = default(1s);
        double processingDelay @unit("s") = default(0.0005s);
    gates:
        inout radioIn[];
        inout radioOut[];
}

simple GroundStation
{
    parameters:
        @display("i=device/antennatower");
        string locationName = default("Unknown");
        int address = default(0); // Unique Network Address
        double latitude @unit("deg");
        double longitude @unit("deg");
        double altitude @unit("km") = default(0km);
        double maxRange @unit("km") = default(2500km);
        int maxQueueSize = default(1000);
        double handoverInterval @unit("s") = default(1s);
        double processingDelay @unit("s") = default(0.0005s);
        double channelDatarate @unit("bps") = default(4Gbps);
        int hubAddress = default(99);
        int destinationRangeStart = default(101);
        int destinationRangeEnd = default(110);

        // Traffic Generation: How often do we send a message?
        volatile double sendInterval @unit("s") = default(uniform(1s, 10s));
        int packetSize @unit("B") = default(1024B);

    gates:
        inout groundLink[];
}

network LEONetwork {
    parameters:
        @display("bgb=1000,500;bgi=earth,s");
        int numPlanes = default(3);
        int satsPerPlane = default(6);
        int numGroundStations = default(11);
        // Total Sats = 18 (for Turkey 24/7 coverage)

    submodules:
        // WebSocket broadcaster for CesiumJS visualization
        broadcaster: WebSocketBroadcaster {
            port = 9999;
            broadcastInterval = 0.1s;
        }

        // Satellites (configured via omnetpp.ini)
        sat[numPlanes * satsPerPlane]: Satellite;

        // Ground Stations (configured via omnetpp.ini)
        gs[numGroundStations]: GroundStation;

    // All connections are DYNAMIC
    // ISL: Created at runtime by Satellite::setupISLConnections()
    // GS:  Created at runtime by GroundStation::performHandover()
}
