#!/bin/bash
# uno_arena_restart.sh - build and (re)start the UNO Arena backend on VM-B
# Usage:
#   ./uno_arena_restart.sh                          build + restart (port 8080, any origin)
#   ORIGIN=http://<vm-a-ip> ./uno_arena_restart.sh  only Tier 1 may call the API
#   ./uno_arena_restart.sh check                    run the integrity checker, then start
#   ./uno_arena_restart.sh stop                     stop the server
cd "$(dirname "$0")" || exit 1
PORT=${PORT:-8080}
ORIGIN=${ORIGIN:-"*"}

stop_server() {
    if pgrep -x uno_server > /dev/null; then
        pkill -x uno_server
        sleep 1
        echo "Server stopped."
    fi
}

if [ "$1" == "stop" ]; then
    stop_server
    exit 0
fi

echo "Building..."
g++ -std=c++17 -O2 -Wall -pthread uno_arena_server.cpp -o uno_server || { echo "Build FAILED, old server keeps running."; exit 1; }

stop_server

if [ "$1" == "check" ]; then
    ./uno_server --check
fi

nohup ./uno_server "$PORT" "$ORIGIN" >> server.log 2>&1 &
sleep 1
if pgrep -x uno_server > /dev/null; then
    echo "UNO Arena is running on port $PORT (origin: $ORIGIN). Log: server.log"
else
    echo "Server did not start. Last lines of server.log:"
    tail -n 5 server.log
    exit 1
fi
