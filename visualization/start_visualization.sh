#!/bin/bash

# LEO Satellite 3D Visualization Launcher
# Starts WebSocket bridge, HTTP server, and opens browser

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"

# Colors
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
CYAN='\033[0;36m'
NC='\033[0m'

echo -e "${CYAN}"
echo "╔══════════════════════════════════════════════════════════╗"
echo "║     🛰️  LEO Satellite 3D Visualization                   ║"
echo "╚══════════════════════════════════════════════════════════╝"
echo -e "${NC}"

# Check Python websockets
echo -e "${YELLOW}Checking dependencies...${NC}"
pip3 install websockets --quiet 2>/dev/null

# Start WebSocket bridge in background
echo -e "${GREEN}Starting WebSocket bridge...${NC}"
python3 "$SCRIPT_DIR/websocket_bridge.py" &
BRIDGE_PID=$!

# Start simple HTTP server for CesiumJS
echo -e "${GREEN}Starting HTTP server on port 8080...${NC}"
cd "$SCRIPT_DIR"
python3 -m http.server 8080 &
HTTP_PID=$!

sleep 2

# Open browser
echo -e "${GREEN}Opening browser...${NC}"
open "http://localhost:8080" 2>/dev/null || xdg-open "http://localhost:8080" 2>/dev/null

echo ""
echo -e "${CYAN}╔══════════════════════════════════════════════════════════╗${NC}"
echo -e "${CYAN}║${NC}  Visualization is running!                               ${CYAN}║${NC}"
echo -e "${CYAN}║${NC}                                                          ${CYAN}║${NC}"
echo -e "${CYAN}║${NC}  1. Select scenario from dropdown                        ${CYAN}║${NC}"
echo -e "${CYAN}║${NC}  2. Click 'Start Simulation'                             ${CYAN}║${NC}"
echo -e "${CYAN}║${NC}  3. Use Play/Pause and speed controls                    ${CYAN}║${NC}"
echo -e "${CYAN}║${NC}                                                          ${CYAN}║${NC}"
echo -e "${CYAN}║${NC}  Press Ctrl+C to stop                                    ${CYAN}║${NC}"
echo -e "${CYAN}╚══════════════════════════════════════════════════════════╝${NC}"
echo ""

# Trap Ctrl+C and cleanup
cleanup() {
    echo ""
    echo -e "${YELLOW}Shutting down...${NC}"
    kill $BRIDGE_PID 2>/dev/null
    kill $HTTP_PID 2>/dev/null
    exit 0
}

trap cleanup SIGINT SIGTERM

# Wait
wait
