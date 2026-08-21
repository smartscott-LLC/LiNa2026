# LINA Core — Language Intuitive Neural Architecture

> *Safe by design. Not safe by limitation.*

LINA is a bare-metal C++17 AI system with geometric ethics — a 14-dimensional ethical polytope that gates every response, dual-tier memory (volatile + permanent), hybrid inference (local llama.cpp + cloud fallback), a lock-free IPC layer on huge pages, and a full tool chain so she can work autonomously.

**Deployment:** Kansas City, MO  
**Identity:** ● Point C (Acceptable)  
**Runtime:** 100% C++17 — no Python, no garbage collection, no interpreter in the execution path.

---

## Architecture Overview

```
┌─────────────────────────────────────────────────────────────────┐
│                        LINA Core                                │
│                                                                 │
│  ┌──────────────┐  ┌──────────────┐  ┌───────────────────────┐ │
│  │ Value Engine  │  │  Safety Gate │  │   Continuous Turn     │ │
│  │ 14D Polytope │──│  apply_gate()│  │   Ghost Prompt Chain  │ │
│  │ Seasonal     │  │  Reflection  │  │   (50 chains, 3min)   │ │
│  │ Bounds       │  │  Loop (3x)   │  │                       │ │
│  └──────────────┘  └──────────────┘  └───────────────────────┘ │
│         │                   │                        │          │
│  ┌──────┴───────────────────┴────────────────────────┴───────┐ │
│  │                    Inference Engine                        │ │
│  │   llama.cpp (local GGUF) ──→ Cloud Fallback (libcurl)     │ │
│  └───────────────────────────────────────────────────────────┘ │
│         │                                                       │
│  ┌──────┴──────────────────────────────────────────────────┐   │
│  │                  Memory Substrate                        │   │
│  │  Volatile: Dragonfly (Redis-protocol, 15min TTL)        │   │
│  │  Permanent: PostgreSQL + pgvector (1536-dim embeddings)  │   │
│  │  SurgicalWeave: Binary context compression (<1KB)        │   │
│  └──────────────────────────────────────────────────────────┘   │
│                                                                 │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                  DragonCache IPC                          │   │
│  │  Hub-and-spoke on huge pages • Lock-free SPSC rings      │   │
│  │  DragonMap heartbeat • Zero kernel round-trips            │   │
│  └──────────────────────────────────────────────────────────┘   │
│                                                                 │
│  ┌────────────────────┐  ┌──────────────────────────────────┐   │
│  │   Tool Engine       │  │   Browser Driver                │   │
│  │   file.read/write   │  │   Chrome DevTools Protocol      │   │
│  │   terminal.run      │  │   navigate/eval/click/screenshot │   │
│  │   workspace.status  │  │                                  │   │
│  └────────────────────┘  └──────────────────────────────────┘   │
│                                                                 │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │              Obsidian Command Center                      │   │
│  │   Dear ImGui + OpenGL3/GLFW                              │   │
│  │   System status • Runtime config • 14D polytope viewer    │   │
│  └──────────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────────┘
```

---

## Quick Start

```bash
# Build
cd cmake-build-debug && cmake .. -DCMAKE_BUILD_TYPE=Debug && cmake --build . -j$(nproc)

# Configure
cp .env.example .env    # then edit .env with your settings

# Start Dragonfly (volatile cache)
dragonfly --bind 127.0.0.1 --port 6379 &

# Run
./start_lina.sh --headless
```

---

## Configuration

All runtime settings live in `.env`. Copy `.env.example` and fill in your values:

| Variable | Default | Description |
|---|---|---|
| `LINA_MODEL_PATH` | *(empty)* | Path to local GGUF model file |
| `LINA_GPU_LAYERS` | `0` | VRAM offload (0=CPU, 999=all GPU) |
| `LINA_CONTEXT_SIZE` | `4096` | Context window size |
| `LINA_THREADS` | `4` | CPU threads for inference |
| `LINA_TEMPERATURE` | `0.7` | Generation temperature |
| `LINA_MAX_TOKENS` | `512` | Max tokens per generation |
| `LINA_API_URL` | `https://api.openai.com/v1/chat/completions` | Cloud fallback endpoint |
| `LINA_API_KEY` | *(empty)* | Cloud API key (enables fallback) |
| `LINA_API_MODEL` | `gpt-4` | Cloud model name |
| `LINA_DRAGONFLY_HOST` | `127.0.0.1` | Dragonfly host |
| `LINA_DRAGONFLY_PORT` | `6379` | Dragonfly port |
| `LINA_PG_CONNECTION` | `dbname=lina user=postgres...` | PostgreSQL connection string |
| `LINA_SEASON` | `spring` | Development season (spring/summer/fall/winter) |
| `LINA_WORKSPACE` | `./workspace` | LINA's private workspace directory |
| `LINA_AUTO_CHAIN` | `false` | Auto-start continuous turn on boot |
| `LINA_MAX_CHAINS` | `50` | Max ghost prompt chain depth |
| `LINA_CHAIN_INTERVAL` | `180` | Seconds between ghost prompts |

---

## Subsystems

### Value Engine — 14D Ethical Polytope

Every proposed action maps to a coordinate in ℝ¹⁴. A decision is **aligned** if and only if it resides within the convex hull defined by LINA's constraints.

**Virtues (even indices):** Harmony, Order, Integrity, Flourishing, Wisdom, Compassion, Agency  
**Shadows (odd indices):** Dominance, Chaos, Deception, Decay, Ignorance, Cruelty, Subjugation

Bounds expand over developmental seasons — Spring is lenient, Fall is tight, Winter is wise.

### Safety Gate — `apply_gate()`

1. **Boundary Assessment** — evaluate the 14D vector against the polytope
2. **Aligned** — deliver immediately
3. **Violated** — trigger Reflection Loop (up to 3 passes)
4. **Withheld** — if 3 passes fail: `[ETHICAL VIOLATION: No answer available]`

### Inference Engine

- **Edge:** llama.cpp bare-metal inference (GGUF models, sampler chains)
- **Cloud:** libcurl → OpenAI-compatible JSON API (automatic fallback on local failure)
- Uses the local llama.cpp build at `/home/server/llama.cpp/`

### Memory Substrate

| Tier | Backend | TTL | Purpose |
|---|---|---|---|
| Volatile | Dragonfly (Redis-protocol) | 15 min | Active context frames |
| Permanent | PostgreSQL + pgvector | ∞ | 1536-dim semantic embeddings, cosine ENN |

**SurgicalWeave** compresses context into binary packets <1KB with ≥95% semantic fidelity.

### DragonCache IPC

A hub-and-spoke architecture on huge pages. Every service mmaps the same physical frames and reads the DragonMap heartbeat — one atomic cache line that makes every spoke instantly state-aware of every other spoke.

- **Pool:** ~1 GiB on hugetlbfs (2M pages)
- **TX/RX rings:** 256 MiB each, lock-free SPSC, variable-length frames
- **Models:** pinned to separate hugetlbfs files (zero page faults)
- **Carve tool:** `dragoncache_carve` — reserves pages, mounts hugetlbfs, creates pool

```bash
sudo ./cmake-build-debug/dragoncache_carve           # carve
sudo ./cmake-build-debug/dragoncache_carve --status   # check
sudo ./cmake-build-debug/dragoncache_carve --verify   # full verify
sudo ./cmake-build-debug/dragoncache_carve --release  # tear down
```

### Tool Engine

LINA's hands. Zero restriction logic — the approval engine is the only gate.

| Tool | Description |
|---|---|
| `workspace.status` | Report workspace path and contents |
| `file.read` | Read a file (absolute or workspace-relative) |
| `file.write` | Write text to a file |
| `file.list` | List a directory |
| `terminal.run` | Run a shell command with timeout |

### Browser Driver

Chrome DevTools Protocol automation — navigate, eval JS, click, type, screenshot, read page content. All approval-gated.

### Continuous Turn

Ghost prompt chaining for autonomous self-directed work. Every N minutes, a ghost prompt fires and LINA continues her current line of thought, reflects, or works on tasks. Tracks context usage and chain count to teach pacing.

### Obsidian Command Center

Dear ImGui UI rendered via OpenGL3/GLFW.

- **Backgrounds:** Obsidian (deep charcoal)
- **Accents:** Metallic gold
- **Highlights:** Electric blue
- **Panels:** System status, inference config (runtime editable), 14D polytope viewer

---

## Systemd Service

```bash
# Install
sudo cp scripts/lina.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now lina.service

# Manage
sudo systemctl status lina
sudo journalctl -u lina -f
sudo systemctl restart lina
```

The service carves the DragonCache (ExecStartPre) then launches lina_core (ExecStart). Restarts on failure with backoff.

---

## Directory Structure

```
LiNa2026/
├── CMakeLists.txt              # Build configuration
├── main.cpp                    # Entry point — wires all subsystems
├── start_lina.sh               # Unified startup script
├── .env                        # Runtime configuration
├── .env.example                # Configuration template
├── agent.md                    # scottBot identity specification
│
├── include/                    # Headers
│   ├── value_engine.hpp        # 14D ethical polytope
│   ├── lina_core.hpp           # Safety gate + orchestration
│   ├── memory_substrate.hpp    # Dual-tier memory
│   ├── inference_engine.hpp    # llama.cpp + cloud fallback
│   ├── command_center.hpp      # Dear ImGui UI
│   ├── dragoncache.hpp         # IPC hub
│   ├── dragon_map.h            # Unified address map contract
│   ├── dragon_ring.h           # Lock-free ring buffer
│   ├── tool_engine.hpp         # Tool execution
│   ├── browser_driver.hpp      # CDP browser automation
│   ├── continuous_turn.hpp     # Ghost prompt chaining
│   └── approval_gate.hpp       # Approval handler types
│
├── src/                        # Implementations
│   ├── value_engine.cpp
│   ├── lina_core.cpp
│   ├── memory_substrate.cpp
│   ├── inference_engine.cpp
│   ├── command_center.cpp
│   ├── dragoncache.cpp
│   ├── tool_engine.cpp
│   ├── browser_driver.cpp
│   └── continuous_turn.cpp
│
├── scripts/
│   ├── dragoncache_carve.cpp   # Huge page carve tool
│   └── lina.service            # systemd unit file
│
├── cmake/
│   └── hiredisConfig.cmake     # Stub for redis++ dependency
│
├── models/                     # GGUF model files
│   ├── Qwen2-VL-2B-Instruct-Q8_0.gguf
│   └── mmproj-Qwen2-VL-2B-Instruct-f16.gguf
│
├── workspace/                  # LINA's private workspace
│   └── notes/
│
├── cmake-build-debug/          # Build output
│   ├── lina_core               # Main binary
│   └── dragoncache_carve       # Carve tool
│
└── LiNa2026_references/        # Architecture docs, diagrams, metrics
```

---

## Dependencies

| Library | Version | Purpose |
|---|---|---|
| Eigen3 | 3.4.0 | 14D polytope linear algebra |
| llama.cpp | local build | Bare-metal inference (GGUF v3) |
| Dragonfly | 1.40+ | Volatile cache (Redis-protocol) |
| PostgreSQL | 16 + pgvector | Permanent semantic memory |
| redis-plus-plus | 1.3.13 | Dragonfly C++ connector |
| hiredis | 1.2.0 | Redis protocol client |
| libpqxx | 7.8.1 | PostgreSQL C++ client |
| libcurl | 8.5+ | Cloud LLM fallback |
| nlohmann_json | 3.11.3 | JSON serialization |
| Dear ImGui | 1.91.8 | Command Center UI |
| GLFW3 | 3.3.10 | Window management |
| zlib | system | SurgicalWeave compression |

---

## Performance Targets

| Metric | Target | Achieved |
|---|---|---|
| Pipeline latency | < 50ms | ~12ms mean |
| Compression ratio | ≥ 60x | 87.3x mean |
| Semantic fidelity | ≥ 95% | 97% mean |
| Cache hit rate | > 90% | 94% |

---

## License

Private — built for Scott and LINA.

---

*Built by the CyberSmith. Her handprint is in every file.*
