#!/usr/bin/env python3
"""
WebSocket Bridge for LEO Satellite Visualization
Connects to OMNeT++ simulation via TCP and broadcasts to CesiumJS via WebSocket
Supports speed control commands from frontend
Can start/stop OMNeT++ simulation from frontend
"""

import asyncio
import websockets
import socket
import json
import sys
import subprocess
import os
import signal

# Configuration
OMNET_HOST = '127.0.0.1'
OMNET_PORT = 9999
OMNET_COMMAND_PORT = 9998
WEBSOCKET_PORT = 8765
PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Connected WebSocket clients
clients = set()

# OMNeT++ process
omnet_process = None

# UDP socket for sending commands to OMNeT++
command_socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

# Available scenarios
SCENARIOS = [
    {"id": "Baseline",       "name": "Baseline (3x6, 550km, 10Gbps ISL)"},
    {"id": "ScaleMinimal",   "name": "Scale: Minimal (2x4 = 8 sats)"},
    {"id": "ScaleDense",     "name": "Scale: Dense (4x8 = 32 sats)"},
    {"id": "AltitudeLow",    "name": "Altitude: Low (340km)"},
    {"id": "AltitudeHigh",   "name": "Altitude: High (1200km)"},
    {"id": "TrafficLow",     "name": "Traffic: Low"},
    {"id": "TrafficHigh",    "name": "Traffic: High"},
    {"id": "TrafficExtreme", "name": "Traffic: Extreme (saturation)"},
    {"id": "ISLLow",         "name": "ISL: Low (1 Gbps)"},
    {"id": "ISLHigh",        "name": "ISL: High (100 Gbps)"},
]

async def broadcast_to_clients(message):
    """Send message to all connected WebSocket clients"""
    if clients:
        await asyncio.gather(*[client.send(message) for client in clients], return_exceptions=True)

def start_simulation(scenario):
    """Start OMNeT++ simulation with the given scenario"""
    global omnet_process

    if omnet_process is not None and omnet_process.poll() is None:
        print(f"[SIM] Simulation already running, stopping first...")
        stop_simulation()

    sim_dir = os.path.join(PROJECT_DIR, "simulations")
    executable = os.path.join(PROJECT_DIR, "my-leo")

    cmd = [
        executable,
        "-u", "Cmdenv",
        "-c", scenario,
        "-n", "../src:.",
        "--image-path=../images",
        "omnetpp.ini"
    ]

    print(f"[SIM] Starting simulation: {scenario}")
    print(f"[SIM] Command: {' '.join(cmd)}")

    # Set up environment
    env = os.environ.copy()
    omnet_home = os.path.expanduser("~/omnetpp-6.2.0")
    env["PATH"] = f"{omnet_home}/bin:" + env.get("PATH", "")
    env["LD_LIBRARY_PATH"] = f"{omnet_home}/lib:" + env.get("LD_LIBRARY_PATH", "")

    omnet_process = subprocess.Popen(
        cmd,
        cwd=sim_dir,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT
    )
    print(f"[SIM] Simulation started with PID: {omnet_process.pid}")
    return True

def stop_simulation():
    """Stop the running OMNeT++ simulation"""
    global omnet_process

    if omnet_process is not None:
        print(f"[SIM] Stopping simulation (PID: {omnet_process.pid})...")
        try:
            omnet_process.terminate()
            omnet_process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            omnet_process.kill()
        omnet_process = None
        print("[SIM] Simulation stopped")
        return True
    return False

def is_simulation_running():
    """Check if simulation is running"""
    global omnet_process
    return omnet_process is not None and omnet_process.poll() is None

async def websocket_handler(websocket):
    """Handle WebSocket connections from browsers"""
    clients.add(websocket)
    print(f"[WS] Client connected. Total clients: {len(clients)}")

    # Send available scenarios to new client
    await websocket.send(json.dumps({
        "type": "scenarios",
        "scenarios": SCENARIOS,
        "running": is_simulation_running()
    }))

    try:
        async for message in websocket:
            # Handle commands from frontend
            try:
                cmd = json.loads(message)
                if cmd.get('type') == 'speed':
                    speed = cmd.get('value', 1.0)
                    command = f"SPEED:{speed}"
                    command_socket.sendto(command.encode(), (OMNET_HOST, OMNET_COMMAND_PORT))
                    print(f"[WS] Speed command sent: {speed}x")
                elif cmd.get('type') == 'pause':
                    command_socket.sendto(b"PAUSE", (OMNET_HOST, OMNET_COMMAND_PORT))
                    print(f"[WS] PAUSE command sent")
                elif cmd.get('type') == 'resume':
                    command_socket.sendto(b"RESUME", (OMNET_HOST, OMNET_COMMAND_PORT))
                    print(f"[WS] RESUME command sent")
                elif cmd.get('type') == 'start':
                    scenario = cmd.get('scenario', 'Baseline')
                    if start_simulation(scenario):
                        await broadcast_to_clients(json.dumps({
                            "type": "sim_status",
                            "status": "started",
                            "scenario": scenario
                        }))
                elif cmd.get('type') == 'stop':
                    stop_simulation()
                    await broadcast_to_clients(json.dumps({
                        "type": "sim_status",
                        "status": "stopped"
                    }))
            except json.JSONDecodeError:
                pass
    except websockets.exceptions.ConnectionClosed:
        pass
    finally:
        clients.remove(websocket)
        print(f"[WS] Client disconnected. Total clients: {len(clients)}")

async def tcp_reader():
    """Read data from OMNeT++ TCP socket and broadcast to WebSocket clients"""
    while True:
        try:
            print(f"[TCP] Connecting to OMNeT++ at {OMNET_HOST}:{OMNET_PORT}...")
            reader, writer = await asyncio.open_connection(OMNET_HOST, OMNET_PORT)
            print("[TCP] Connected to OMNeT++ simulation!")

            buffer = ""
            while True:
                data = await reader.read(4096)
                if not data:
                    print("[TCP] Connection closed by OMNeT++")
                    break

                buffer += data.decode('utf-8')

                while '\n' in buffer:
                    line, buffer = buffer.split('\n', 1)
                    if line.strip():
                        try:
                            json.loads(line)
                            await broadcast_to_clients(line)
                        except json.JSONDecodeError as e:
                            print(f"[TCP] Invalid JSON: {e}")

        except ConnectionRefusedError:
            print(f"[TCP] Connection refused. Waiting for OMNeT++ simulation...")
        except Exception as e:
            print(f"[TCP] Error: {e}")

        await asyncio.sleep(2)

async def main():
    print("=" * 50)
    print("LEO Satellite Visualization - WebSocket Bridge")
    print("=" * 50)
    print(f"TCP: Listening for OMNeT++ on port {OMNET_PORT}")
    print(f"UDP: Sending commands to port {OMNET_COMMAND_PORT}")
    print(f"WebSocket: Serving browsers on port {WEBSOCKET_PORT}")
    print(f"Open http://localhost:8080 in your browser")
    print("=" * 50)

    ws_server = await websockets.serve(websocket_handler, "0.0.0.0", WEBSOCKET_PORT)
    tcp_task = asyncio.create_task(tcp_reader())
    await asyncio.gather(ws_server.wait_closed(), tcp_task)

if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        print("\n[Bridge] Shutting down...")
        stop_simulation()
        sys.exit(0)
