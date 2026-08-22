#!/bin/bash
# ============================================================================
# LINA Core — Unified Startup Script
# Brings up: DragonCache carve, Dragonfly, PostgreSQL, LINA Core
# ============================================================================

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# Prefer the optimized release build; fall back to debug if only that exists.
if [ -f "$SCRIPT_DIR/cmake-build-release/lina_core" ]; then
    BUILD_DIR="$SCRIPT_DIR/cmake-build-release"
elif [ -f "$SCRIPT_DIR/cmake-build-debug/lina_core" ]; then
    BUILD_DIR="$SCRIPT_DIR/cmake-build-debug"
else
    BUILD_DIR="$SCRIPT_DIR/cmake-build-release"
fi
LINA_BIN="$BUILD_DIR/lina_core"
CARVE_BIN="$BUILD_DIR/dragoncache_carve"

echo "╔══════════════════════════════════════════════════════╗"
echo "║  LINA Core — Unified Startup                        ║"
echo "║  Deployment: Kansas City, MO                        ║"
echo "╚══════════════════════════════════════════════════════╝"
echo ""

# ---- Check binary ----
if [ ! -f "$LINA_BIN" ]; then
    echo "[ERROR] lina_core binary not found at $LINA_BIN"
    echo "        Run: cd $BUILD_DIR && cmake --build ."
    exit 1
fi

# ---- DragonCache Carve (huge pages + pinned models) ----
echo "[1/4] DragonCache — carving huge pages..."
if [ -f "$CARVE_BIN" ]; then
    if [ -f "/mnt/huge/lina_pool" ]; then
        echo "      ✓ Pool already carved"
    else
        echo "      Running carve (needs root)..."
        sudo "$CARVE_BIN" 2>&1 | sed 's/^/      /'
    fi
else
    echo "      ⚠ dragoncache_carve not built — skipping huge page carve"
    echo "        Build it with: cd $BUILD_DIR && cmake --build . --target dragoncache_carve"
fi

# ---- Start Dragonfly (volatile cache) ----
echo "[2/4] Checking Dragonfly (volatile memory)..."
if nc -z 127.0.0.1 6379 2>/dev/null; then
    echo "      ✓ Dragonfly already running on port 6379"
else
    echo "      Starting Dragonfly..."
    dragonfly --bind 127.0.0.1 --port 6379 --logtostderr > /tmp/dragonfly.log 2>&1 &
    DRAGONFLY_PID=$!
    sleep 2
    if nc -z 127.0.0.1 6379 2>/dev/null; then
        echo "      ✓ Dragonfly started (PID: $DRAGONFLY_PID)"
    else
        echo "      ✗ Failed to start Dragonfly"
        exit 1
    fi
fi

# ---- Check PostgreSQL ----
echo "[3/4] Checking PostgreSQL (permanent memory)..."
if pg_isready -q 2>/dev/null; then
    echo "      ✓ PostgreSQL is running"
    
    # Create lina database if it doesn't exist
    if ! psql -U postgres -lqt 2>/dev/null | cut -d \| | grep -qw lina; then
        echo "      Creating 'lina' database..."
        psql -U postgres -c "CREATE DATABASE lina;" 2>/dev/null || \
        sudo -u postgres psql -c "CREATE DATABASE lina;" 2>/dev/null || \
        echo "      ⚠ Could not create database — run manually: sudo -u postgres psql -c 'CREATE DATABASE lina;'"
    else
        echo "      ✓ Database 'lina' exists"
    fi
else
    echo "      ✗ PostgreSQL is not running"
    echo "        Start it with: sudo systemctl start postgresql"
    exit 1
fi

# ---- Load environment config ----
echo "[4/4] Loading configuration..."
if [ -f "$SCRIPT_DIR/.env" ]; then
    echo "      ✓ Loading .env file"
    set -a
    source "$SCRIPT_DIR/.env"
    set +a
else
    echo "      ⚠ No .env file found — using defaults"
    echo "        Copy .env.example to .env and configure your model/API settings"
fi

# ---- Launch LINA Core ----
echo ""
echo "═══════════════════════════════════════════════════════"
echo "Launching LINA Core..."
echo "═══════════════════════════════════════════════════════"
echo ""

# Pass --headless if no display or if explicitly requested
if [ -z "$DISPLAY" ] || [ "$1" = "--headless" ]; then
    exec "$LINA_BIN" --headless
else
    exec "$LINA_BIN"
fi
