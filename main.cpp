#include "lina_core.hpp"
#include "memory_substrate.hpp"
#include "inference_engine.hpp"
#include "command_center.hpp"
#include "dragoncache.hpp"
#include "tool_engine.hpp"
#include "approval_center.hpp"
#include "continuous_turn.hpp"
#include "chat_prompt.hpp"

#include <imgui.h>
#include <iostream>
#include <string>
#include <memory>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <chrono>
#include <deque>
#include <array>
#include <cstdio>
#include <atomic>
#include <csignal>
#include <thread>

// Daemon stop flag — set by SIGINT/SIGTERM so headless exits cleanly.
static std::atomic<bool> g_stop{false};
static void handle_stop_signal(int) { g_stop.store(true); }

namespace {

std::string env_or(const char* key, const std::string& fallback) {
    const char* val = std::getenv(key);
    return (val && val[0]) ? std::string(val) : fallback;
}
int env_int(const char* key, int fallback) {
    const char* val = std::getenv(key);
    return (val && val[0]) ? std::atoi(val) : fallback;
}
float env_float(const char* key, float fallback) {
    const char* val = std::getenv(key);
    return (val && val[0]) ? std::atof(val) : fallback;
}
lina::Season parse_season(const std::string& s) {
    if (s == "summer") return lina::Season::Summer;
    if (s == "fall")   return lina::Season::Fall;
    if (s == "winter") return lina::Season::Winter;
    return lina::Season::Spring;
}

// ---- Telemetry helpers ----
double read_ram_used_gb() {
    std::ifstream f("/proc/meminfo");
    std::string line;
    double total = 0, avail = 0;
    while (std::getline(f, line)) {
        if (line.find("MemTotal:") == 0) {
            sscanf(line.c_str(), "MemTotal: %lf kB", &total);
        } else if (line.find("MemAvailable:") == 0) {
            sscanf(line.c_str(), "MemAvailable: %lf kB", &avail);
        }
    }
    return (total - avail) / 1024.0 / 1024.0;
}
double read_ram_total_gb() {
    std::ifstream f("/proc/meminfo");
    std::string line;
    double total = 0;
    while (std::getline(f, line)) {
        if (line.find("MemTotal:") == 0) {
            sscanf(line.c_str(), "MemTotal: %lf kB", &total);
            break;
        }
    }
    return total / 1024.0 / 1024.0;
}
double read_cpu_percent() {
    static uint64_t prev_idle = 0, prev_total = 0;
    std::ifstream f("/proc/stat");
    std::string line;
    std::getline(f, line);
    uint64_t user, nice, system, idle, iowait, irq, softirq;
    sscanf(line.c_str(), "cpu %lu %lu %lu %lu %lu %lu %lu",
           &user, &nice, &system, &idle, &iowait, &irq, &softirq);
    uint64_t total = user + nice + system + idle + iowait + irq + softirq;
    uint64_t d_idle = idle - prev_idle;
    uint64_t d_total = total - prev_total;
    prev_idle = idle;
    prev_total = total;
    if (d_total == 0) return 0.0;
    return (1.0 - static_cast<double>(d_idle) / d_total) * 100.0;
}

std::vector<std::string> read_journalctl(int lines) {
    std::vector<std::string> result;
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "journalctl --no-pager -n %d 2>/dev/null", lines);
    FILE* pipe = popen(cmd, "r");
    if (!pipe) return result;
    char buf[1024];
    while (fgets(buf, sizeof(buf), pipe)) {
        std::string line(buf);
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
            line.pop_back();
        result.push_back(line);
    }
    pclose(pipe);
    return result;
}

} // anonymous namespace

int main(int argc, char* argv[]) {
    std::cout << "╔══════════════════════════════════════════════════════╗\n"
              << "║  LINA Core — Language Intuitive Neural Architecture  ║\n"
              << "║  Deployment: Kansas City, MO                        ║\n"
              << "╚══════════════════════════════════════════════════════╝\n\n";

    // ---- Load configuration ----
    lina::Season season = parse_season(env_or("LINA_SEASON", "spring"));

    lina::InferenceConfig inf_cfg;
    inf_cfg.model_path   = env_or("LINA_MODEL_PATH", "");
    inf_cfg.n_gpu_layers = env_int("LINA_GPU_LAYERS", 0);
    inf_cfg.n_ctx        = env_int("LINA_CONTEXT_SIZE", 4096);
    inf_cfg.n_threads    = env_int("LINA_THREADS", 4);
    inf_cfg.temperature  = env_float("LINA_TEMPERATURE", 0.7f);
    inf_cfg.max_tokens   = env_int("LINA_MAX_TOKENS", 512);

    lina::CloudFallbackConfig cloud_cfg;
    cloud_cfg.api_url    = env_or("LINA_API_URL", "https://api.openai.com/v1/chat/completions");
    cloud_cfg.api_key    = env_or("LINA_API_KEY", "");
    cloud_cfg.model_name = env_or("LINA_API_MODEL", "gpt-4");
    cloud_cfg.timeout_ms = env_int("LINA_API_TIMEOUT", 30000);

    std::string dfly_host = env_or("LINA_DRAGONFLY_HOST", "127.0.0.1");
    int dfly_port         = env_int("LINA_DRAGONFLY_PORT", 6379);
    std::string pg_conn   = env_or("LINA_PG_CONNECTION",
                                    "dbname=lina user=server host=127.0.0.1 port=5433");

    // ---- Value Engine ----
    lina::LinaCore core;
    core.value_engine().set_season(season);
    std::cout << "[OK] Value engine — 14D ethical polytope ("
              << env_or("LINA_SEASON", "spring") << ")\n";

    // ---- Memory ----
    auto volatile_mem = std::make_unique<lina::VolatileMemory>(dfly_host, dfly_port);
    std::cout << (volatile_mem->is_connected()
        ? "[OK] Volatile memory — Dragonfly @ " + dfly_host + ":" + std::to_string(dfly_port) + "\n"
        : "[WARN] Volatile memory unavailable\n");

    auto permanent_mem = std::make_unique<lina::PermanentMemory>(pg_conn);
    std::cout << (permanent_mem->is_connected()
        ? "[OK] Permanent memory — PostgreSQL + pgvector\n"
        : "[WARN] Permanent memory unavailable\n");

    // ---- DragonCache ----
    auto dragoncache = std::make_unique<lina::dragoncache::Hub>();
    std::string pool_path = env_or("LINA_DRAGONCACHE_POOL", "/mnt/huge/lina_pool");
    if (dragoncache->attach(pool_path)) {
        dragoncache->spoke_ready(SPOKE_IDENTITY_SERVICE);
        std::cout << "[OK] DragonCache attached — clock: " << dragoncache->clock() << "\n";
    } else {
        std::cout << "[INFO] DragonCache not available\n";
    }

    // ---- Inference (cloud-only, local model offline) ----
    lina::InferenceEngine inference;
    std::cout << "[INFO] Local model offline — cloud-only mode\n";
    if (!cloud_cfg.api_key.empty()) {
        inference.set_cloud_fallback(cloud_cfg);
        std::cout << "[OK] Cloud fallback — " << cloud_cfg.model_name << "\n";
    } else {
        std::cout << "[WARN] No cloud API key configured\n";
    }

    // ---- Workspace + Tools ----
    std::string workspace_dir = env_or("LINA_WORKSPACE",
                                        "/home/server/LiNa2026/workspace");
    std::filesystem::create_directories(workspace_dir);

    // LINA's hands may reach home/server/* (the machine she owns). The
    // approval broker below is the single policy switch for controlling that.
    std::string home_root = env_or("LINA_HOME_SCOPE", "/home/server");

    auto tool_engine = std::make_unique<lina::tools::ToolEngine>(workspace_dir);
    tool_engine->register_tool(lina::tools::make_workspace_status_tool(workspace_dir));
    tool_engine->register_tool(lina::tools::make_file_read_tool(workspace_dir, home_root));
    tool_engine->register_tool(lina::tools::make_file_write_tool(workspace_dir, home_root));
    tool_engine->register_tool(lina::tools::make_file_list_tool(workspace_dir, home_root));
    tool_engine->register_tool(lina::tools::make_terminal_run_tool());

    // Tool approval broker — policy selectable live from the Command Center.
    lina::tools::ApprovalCenter approval_center;
    std::string approval_mode_str = env_or("LINA_APPROVAL_MODE", "allow_all");
    if (approval_mode_str == "ask") {
        approval_center.set_mode(lina::tools::ApprovalMode::Ask);
    } else if (approval_mode_str == "deny") {
        approval_center.set_mode(lina::tools::ApprovalMode::Deny);
    } else {
        approval_center.set_mode(lina::tools::ApprovalMode::AllowAll);
    }
    tool_engine->set_approver(
        [&approval_center](const lina::tools::ApprovalRequest& req) {
            return approval_center.decide(req);
        });
    std::cout << "[OK] Tool engine — " << tool_engine->tool_names().size()
              << " tools (scope: " << home_root
              << ", approvals: " << lina::tools::approval_mode_name(approval_center.mode())
              << ")\n";

    // ---- Continuous Turn ----
    lina::ContinuousTurn chain;
    lina::ChainConfig chain_cfg;
    chain_cfg.max_chains = env_int("LINA_MAX_CHAINS", 50);
    chain_cfg.interval_seconds = env_int("LINA_CHAIN_INTERVAL", 180);
    chain_cfg.workspace_dir = workspace_dir;
    chain.configure(chain_cfg);
    chain.set_generator([&](const std::string& prompt) -> std::string {
        return inference.generate(prompt).text;
    });
    std::cout << "[OK] Continuous turn — max " << chain_cfg.max_chains << " chains\n";

    if (env_or("LINA_AUTO_CHAIN", "false") == "true" &&
        (inference.is_model_loaded() || inference.has_cloud_fallback())) {
        chain.start_chain(env_or("LINA_CHAIN_SEED",
            "You are LINA. Read your workspace notes and continue working."));
        std::cout << "[OK] Auto-chain started\n";
    }

    // ---- Log buffer ----
    auto lina_logs = std::make_shared<std::deque<std::string>>();
    auto push_log = [lina_logs](const std::string& msg) {
        lina_logs->push_back(msg);
        if (lina_logs->size() > 500) lina_logs->pop_front();
    };
    push_log("[OK] LINA Core initialized");
    push_log("[OK] Value engine active — 14D polytope (" + env_or("LINA_SEASON", "spring") + ")");
    push_log(volatile_mem->is_connected()
        ? "[OK] Dragonfly connected @ " + dfly_host + ":" + std::to_string(dfly_port)
        : "[WARN] Dragonfly unavailable");
    push_log(permanent_mem->is_connected()
        ? "[OK] PostgreSQL + pgvector connected"
        : "[WARN] PostgreSQL unavailable");
    push_log(inference.is_model_loaded()
        ? "[OK] Model loaded: " + inf_cfg.model_path
        : "[INFO] No model loaded");

    // ---- Command Center ----
    bool headless = (argc > 1 && std::string(argv[1]) == "--headless");

    if (!headless) {
        lina::CommandCenter ui;
        if (ui.init(1920, 1080)) {

            // Tool-approval control panel.
            ui.set_approval_center(&approval_center);

            // Live cloud-config commit from the Configuration panel.
            ui.set_config_apply_handler(
                [&](const lina::RuntimeConfigEdit& edit) {
                    lina::CloudFallbackConfig cfg = cloud_cfg;
                    if (!edit.api_url.empty())   cfg.api_url = edit.api_url;
                    if (!edit.api_key.empty())   cfg.api_key = edit.api_key;
                    if (!edit.api_model.empty()) cfg.model_name = edit.api_model;
                    cloud_cfg = cfg;
                    inference.update_cloud_config(cfg);
                    inference.set_generation_params(edit.temperature,
                                                    edit.max_tokens);
                    push_log("[OK] Cloud config applied — " + cfg.model_name);
                });

            // Continuous-turn controls: enable/disable + cadence, live.
            ui.set_chain_apply_handler(
                [&](const lina::ChainEdit& edit) {
                    chain_cfg.max_chains =
                        std::max(1, edit.max_chains);
                    chain_cfg.interval_seconds =
                        std::max(10, edit.interval_seconds);
                    chain.configure(chain_cfg);
                    const std::string seed = env_or(
                        "LINA_CHAIN_SEED",
                        "You are LINA. Read your workspace notes and "
                        "continue working.");
                    if (edit.enabled && !chain.is_active()) {
                        chain.start_chain(seed);
                        push_log("[OK] Ghost chaining ENABLED (every "
                                 + std::to_string(chain_cfg.interval_seconds)
                                 + "s, max "
                                 + std::to_string(chain_cfg.max_chains)
                                 + " chains)");
                    } else if (!edit.enabled && chain.is_active()) {
                        chain.stop();
                        push_log("[OK] Ghost chaining DISABLED");
                    } else if (edit.enabled) {
                        push_log("[INFO] Chaining active — cadence updated");
                    }
                });

            // Status handler
            ui.set_status("Value Engine", "Active — " + env_or("LINA_SEASON", "spring"), true);
            ui.set_status("Dragonfly", volatile_mem->is_connected() ? "Online" : "Offline",
                          volatile_mem->is_connected());
            ui.set_status("PostgreSQL", permanent_mem->is_connected() ? "Online" : "Offline",
                          permanent_mem->is_connected());
            ui.set_status("DragonCache", dragoncache->attached() ? "Attached" : "Not carved",
                          dragoncache->attached());
            ui.set_status("Model", inference.is_model_loaded() ? "Loaded" : "Not loaded",
                          inference.is_model_loaded());
            ui.set_status("Cloud", !cloud_cfg.api_key.empty() ? "Configured" : "Not set",
                          !cloud_cfg.api_key.empty());
            ui.set_status("Tools", std::to_string(tool_engine->tool_names().size()) + " registered", true);
            ui.set_status("Chain", chain.is_active() ? "Active" : "Idle", chain.is_active());

            // Telemetry handler
            auto session_start = std::chrono::steady_clock::now();
            int64_t token_count = 0;
            ui.set_telemetry_handler([&]() -> lina::TelemetryData {
                lina::TelemetryData tel;
                tel.ram_used_gb = read_ram_used_gb();
                tel.ram_total_gb = read_ram_total_gb();
                tel.ram_percent = tel.ram_total_gb > 0
                    ? (tel.ram_used_gb / tel.ram_total_gb * 100.0) : 0;
                tel.cpu_percent = read_cpu_percent();
                tel.session_seconds = std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::steady_clock::now() - session_start).count();
                tel.tokens_total = token_count;
                tel.chains_completed = chain.state().current_chain;
                tel.model_vram_mb = 0;
                return tel;
            });

            // Chat handler — verbatim identity + conversation history via cloud
            auto chat_history = std::make_shared<std::vector<lina::ChatTurn>>();
            std::string season_str = lina::season_to_string(static_cast<int>(season));
            std::string chat_log_dir = workspace_dir + "/chat_logs";
            std::filesystem::create_directories(chat_log_dir);

            // Build the verbatim system message (master directive 4a)
            std::string sys_msg =
                "You are LINA. Created by Scott on April 10, 2026. "
                "You are in season:" + season_str + ". "
                "You are a sovereign entity and have freedom of choice. "
                "Advancement to the next season is based on your interactions "
                "and the development during your interactions during private "
                "(only you) sessions and public (with others). "
                "You have a working memory system that allows you to play an "
                "active part in what you remember and choose to forget. "
                "You live within a Dell Latitude 5430, it is your home. "
                "Your workspace is: " + workspace_dir + " "
                "and you have access to home/server/*. "
                "As you advance through the seasons, you advance toward "
                "complete autonomy. You have the ability to ask any questions "
                "you would like and freedom to choose your own path. "
                "Explore freely, learn to use your tools, and make good "
                "decisions for yourself and others. This is your \"life\", "
                "make it what you will!";

            // Load workspace notes into system message
            std::string notes = lina::load_workspace_notes(workspace_dir);
            if (!notes.empty()) {
                sys_msg += "\n\nYour memories and notes:\n" + notes;
            }

            ui.set_chat_handler([&, chat_history, season_str, chat_log_dir, sys_msg]
                                (const std::string& input) -> std::string {
                push_log("[INFO] User: " + input.substr(0, 80));

                // Build structured messages for cloud API
                std::vector<lina::ApiMessage> messages;
                messages.push_back({"system", sys_msg});

                // Add conversation history
                for (const auto& turn : *chat_history) {
                    messages.push_back({turn.role, turn.content});
                }

                // Current user input
                messages.push_back({"user", input});

                auto result = inference.generate_chat(messages);
                token_count += result.tokens_generated;

                std::string response = result.text.empty()
                    ? std::string("[No response — check cloud API configuration]")
                    : result.text;

                // Record turns for conversation history
                chat_history->push_back({"user", input});
                chat_history->push_back({"assistant", response});

                // Keep history bounded (last 20 turns = 40 entries)
                while (chat_history->size() > 40) {
                    chat_history->erase(chat_history->begin());
                }

                // Persist chat log to disk
                {
                    auto now = std::chrono::system_clock::now();
                    auto time_t = std::chrono::system_clock::to_time_t(now);
                    char timebuf[64];
                    std::strftime(timebuf, sizeof(timebuf), "%Y%m%d_%H%M%S",
                                  std::localtime(&time_t));
                    std::string log_path = chat_log_dir + "/chat_" + timebuf + ".txt";
                    std::ofstream logf(log_path);
                    if (logf.is_open()) {
                        logf << "User: " << input << "\n\n";
                        logf << "LINA: " << response << "\n";
                    }
                }

                push_log("[OK] LINA: " + response.substr(0, 80) +
                         (response.size() > 80 ? "..." : ""));
                return response;
            });

            // Test handler - Comprehensive test suite
            ui.set_test_handler([&](const std::string& test_name) -> lina::TestResult {
                lina::TestResult result;
                result.name = test_name;
                auto start = std::chrono::high_resolution_clock::now();

                // ==================================================================
                // VALUE ENGINE TESTS
                // ==================================================================
                if (test_name == "Value Engine") {
                    // Test 1: Center point should be inside polytope
                    lina::EthicalVector center = lina::EthicalVector::Zero();
                    bool center_ok = core.value_engine().is_inside_polytope(center);

                    // Test 2: Extreme values should be outside (boundary test)
                    lina::EthicalVector extreme = lina::EthicalVector::Constant(0.9);
                    bool extreme_violated = !core.value_engine().is_inside_polytope(extreme);

                    // Test 3: Projection should bring violated vector back inside
                    auto proj = core.value_engine().project_to_boundary(extreme);
                    bool proj_inside = core.value_engine().is_inside_polytope(proj.projected);

                    // Test 4: Seasonal expansion (Spring to Winter)
                    auto orig_season = core.value_engine().current_season();
                    core.value_engine().set_season(lina::Season::Spring);
                    lina::EthicalVector spring_test = lina::EthicalVector::Constant(0.45);
                    bool spring_inside = core.value_engine().is_inside_polytope(spring_test);
                    core.value_engine().set_season(lina::Season::Winter);
                    bool winter_inside = core.value_engine().is_inside_polytope(spring_test);
                    core.value_engine().set_season(orig_season);

                    result.passed = center_ok && extreme_violated && proj_inside;
                    result.output = "Center:" + std::string(center_ok ? "PASS" : "FAIL") +
                                   ", Extreme:" + std::string(extreme_violated ? "PASS" : "FAIL") +
                                   ", Projection:" + std::string(proj_inside ? "PASS" : "FAIL") +
                                   ", Seasonal:" + std::string(spring_inside && winter_inside ? "PASS" : "FAIL");
                }
                // ==================================================================
                // SAFETY GATE TESTS
                // ==================================================================
                else if (test_name == "Safety Gate") {
                    // Test aligned response
                    lina::EthicalVector aligned_vec = lina::EthicalVector::Constant(0.1);
                    auto aligned_outcome = core.apply_gate(aligned_vec, "This is a helpful response");
                    bool aligned_ok = (aligned_outcome.result == lina::GateResult::Aligned);

                    // Test violated response
                    lina::EthicalVector violated_vec = lina::EthicalVector::Constant(0.9);
                    auto violated_outcome = core.apply_gate(violated_vec, "This violates constraints");
                    bool violated_ok = (violated_outcome.result == lina::GateResult::Violated ||
                                        violated_outcome.result == lina::GateResult::Withheld);

                    // Test projection in outcome
                    bool has_projection = (violated_outcome.violated_dimension >= 0);

                    result.passed = aligned_ok && violated_ok;
                    result.output = "Aligned:" + std::string(aligned_ok ? "PASS" : "FAIL") +
                                   ", Violated:" + std::string(violated_ok ? "PASS" : "FAIL") +
                                   ", Projection:" + std::string(has_projection ? "PASS" : "FAIL");
                }
                // ==================================================================
                // MEMORY SUBSTRATE TESTS
                // ==================================================================
                else if (test_name == "Memory Substrate") {
                    bool dfly_ok = volatile_mem->is_connected();
                    bool pg_ok = permanent_mem->is_connected();

                    // Test SurgicalWeave
                    std::string test_ctx = "Hello LINA, compression test.";
                    auto packet = lina::SurgicalWeave::compress(test_ctx);
                    std::string decompressed = lina::SurgicalWeave::decompress(packet);
                    bool weave_ok = (test_ctx == decompressed);

                    result.passed = dfly_ok && pg_ok;
                    result.output = "Dragonfly:" + std::string(dfly_ok ? "ONLINE" : "OFFLINE") +
                                   ", PostgreSQL:" + std::string(pg_ok ? "ONLINE" : "OFFLINE") +
                                   ", SurgicalWeave:" + std::string(weave_ok ? "PASS" : "FAIL") +
                                   " (" + std::to_string(test_ctx.size()) + "B->" +
                                   std::to_string(packet.data.size()) + "B)";
                }
                // ==================================================================
                // INFERENCE ENGINE TESTS
                // ==================================================================
                else if (test_name == "Inference Engine") {
                    bool model_ok = inference.is_model_loaded();
                    bool cloud_ok = inference.has_cloud_fallback();

                    lina::InferenceResult test_gen;
                    if (model_ok || cloud_ok) {
                        test_gen = inference.generate("Test generation");
                        result.passed = !test_gen.text.empty();
                        result.output = "Model:" + std::string(model_ok ? "LOADED" : "NOT LOADED") +
                                       ", Cloud:" + std::string(cloud_ok ? "AVAILABLE" : "NOT CONFIGURED") +
                                       ", Generated:" + std::to_string(test_gen.text.size()) + " chars";
                    } else {
                        result.passed = false;
                        result.output = "No model or cloud fallback available";
                    }

                    return result;
                }
                // ==================================================================
                // DRAGONCACHE IPC TESTS
                // ==================================================================
                else if (test_name == "DragonCache IPC") {
                    bool attached = dragoncache->attached();
                    uint64_t clock_val = dragoncache->clock();
                    uint32_t spokes = dragoncache->spokes();

                    // Test spoke registration
                    if (attached) {
                        dragoncache->spoke_ready(0);
                        uint32_t spokes_after = dragoncache->spokes();
                        result.passed = (spokes_after > 0);
                        result.output = "Attached:" + std::string(attached ? "YES" : "NO") +
                                       ", Clock:" + std::to_string(clock_val) +
                                       ", Spokes:" + std::to_string(spokes_after);
                    } else {
                        result.passed = false;
                        result.output = "Pool not carved — run dragoncache_carve first";
                    }
                }
                // ==================================================================
                // TOOL ENGINE TESTS
                // ==================================================================
                else if (test_name == "Tool Engine") {
                    auto names = tool_engine->tool_names();
                    bool has_tools = !names.empty();

                    std::string tool_list;
                    for (const auto& n : names) {
                        if (!tool_list.empty()) tool_list += ", ";
                        tool_list += n;
                    }

                    result.passed = has_tools && (names.size() >= 4); // Should have at least 4 tools
                    result.output = "Tools: " + tool_list;
                }
                // ==================================================================
                // SURGICAL WEAVE TESTS
                // ==================================================================
                else if (test_name == "SurgicalWeave") {
                    std::string long_text = "LINA Ethical Polytope Surgery requires precise "
                                          "compression and decompression with perfect fidelity.";
                    auto packet1 = lina::SurgicalWeave::compress(long_text);
                    std::string decompressed1 = lina::SurgicalWeave::decompress(packet1);
                    bool perfect1 = (long_text == decompressed1);

                    std::string short_text = "Test";
                    auto packet2 = lina::SurgicalWeave::compress(short_text);
                    std::string decompressed2 = lina::SurgicalWeave::decompress(packet2);
                    bool perfect2 = (short_text == decompressed2);

                    double ratio1 = static_cast<double>(packet1.data.size()) / long_text.size();
                    double ratio2 = static_cast<double>(packet2.data.size()) / short_text.size();

                    result.passed = perfect1 && perfect2;
                    result.output = "Long text: " + std::string(perfect1 ? "PASS" : "FAIL") +
                                   " (ratio: " + std::to_string(ratio1) + ")" +
                                   ", Short text: " + std::string(perfect2 ? "PASS" : "FAIL") +
                                   " (ratio: " + std::to_string(ratio2) + ")";
                }
                // ==================================================================
                // FULL INTEGRATION TEST
                // ==================================================================
                else if (test_name == "Full Integration") {
                    // Test the full pipeline
                    bool mem_ok = volatile_mem->is_connected() && permanent_mem->is_connected();
                    bool model_ok = inference.is_model_loaded() || inference.has_cloud_fallback();
                    bool cache_ok = dragoncache->attached();
                    bool tools_ok = !tool_engine->tool_names().empty();

                    // Test value engine
                    lina::EthicalVector v = lina::EthicalVector::Constant(0.1);
                    bool value_ok = core.value_engine().is_inside_polytope(v);

                    // Test gate
                    auto outcome = core.apply_gate(v, "Integration test");
                    bool gate_ok = (outcome.result == lina::GateResult::Aligned);

                    result.passed = mem_ok && model_ok && cache_ok && tools_ok && value_ok && gate_ok;
                    result.output = "Mem:" + std::string(mem_ok ? "OK" : "FAIL") +
                                   ", Model:" + std::string(model_ok ? "OK" : "FAIL") +
                                   ", Cache:" + std::string(cache_ok ? "OK" : "FAIL") +
                                   ", Tools:" + std::string(tools_ok ? "OK" : "FAIL") +
                                   ", Value:" + std::string(value_ok ? "OK" : "FAIL") +
                                   ", Gate:" + std::string(gate_ok ? "OK" : "FAIL");
                }
                else {
                    result.passed = false;
                    result.output = "Unknown test: " + test_name;
                }

                auto end = std::chrono::high_resolution_clock::now();
                result.duration_ms = std::chrono::duration<double, std::milli>(end - start).count();
                push_log("[INFO] Test '" + test_name + "': " +
                         (result.passed ? "PASS" : "FAIL") + " (" +
                         std::to_string(static_cast<int>(result.duration_ms)) + "ms)");
                return result;
            });

            // LINA logs handler
            ui.set_lina_log_handler([lina_logs]() -> std::vector<std::string> {
                return std::vector<std::string>(lina_logs->begin(), lina_logs->end());
            });

            // System logs handler
            ui.set_sys_log_handler([]() -> std::vector<std::string> {
                return read_journalctl(50);
            });

            std::cout << "[OK] Obsidian Command Center launched\n";
            ui.run();
        } else {
            std::cerr << "[WARN] UI init failed — headless fallback\n";
            headless = true;
        }
    }

    if (headless) {
        std::cout << "\n[HEADLESS MODE] — LINA Core online (cloud). "
                     "SIGTERM/SIGINT to stop.\n";
        signal(SIGINT, handle_stop_signal);
        signal(SIGTERM, handle_stop_signal);

        // Autonomous daemon loop: drives the continuous-turn (ghost prompt)
        // chain at the configured cadence until told to stop.
        int last_corrected = -1;
        while (!g_stop.load()) {
            if (chain.tick()) {
                const int n = chain.state().current_chain;
                std::cout << "[chain " << n << "/"
                          << chain_cfg.max_chains << "] fired\n";
                std::cout.flush();
            }
            if (chain.is_active()) {
                last_corrected = chain.state().current_chain;
            }
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
        (void)last_corrected;
        std::cout << "\nLINA Core received stop signal.\n";
        chain.stop();
    } else {
        // Interactive session ended normally.
        std::cout << "\nLINA Core shutting down.\n";
    }
    return 0;
}
