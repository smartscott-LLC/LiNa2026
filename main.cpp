#include "lina_core.hpp"
#include "memory_substrate.hpp"
#include "inference_engine.hpp"
#include "command_center.hpp"
#include "dragoncache.hpp"
#include "tool_engine.hpp"
#include "continuous_turn.hpp"

#include <imgui.h>
#include <iostream>
#include <string>
#include <memory>
#include <cstdlib>
#include <filesystem>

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

} // anonymous namespace

int main(int argc, char* argv[]) {
    std::cout << "╔══════════════════════════════════════════════════════╗\n"
              << "║  LINA Core — Language Intuitive Neural Architecture  ║\n"
              << "║  Deployment: Kansas City, MO                        ║\n"
              << "╚══════════════════════════════════════════════════════╝\n\n";

    // ---- Load configuration from environment ----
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
                                    "dbname=lina user=postgres host=/var/run/postgresql");

    // ---- Value Engine + Safety Gate ----
    lina::LinaCore core;
    core.value_engine().set_season(season);
    std::cout << "[OK] Value engine — 14D ethical polytope ("
              << env_or("LINA_SEASON", "spring") << ")\n";

    // ---- Memory Substrate ----
    auto volatile_mem = std::make_unique<lina::VolatileMemory>(dfly_host, dfly_port);
    if (volatile_mem->is_connected()) {
        std::cout << "[OK] Volatile memory — Dragonfly @ " << dfly_host << ":" << dfly_port << "\n";
    } else {
        std::cout << "[WARN] Volatile memory unavailable\n";
    }

    auto permanent_mem = std::make_unique<lina::PermanentMemory>(pg_conn);
    if (permanent_mem->is_connected()) {
        std::cout << "[OK] Permanent memory — PostgreSQL + pgvector\n";
    } else {
        std::cout << "[WARN] Permanent memory unavailable\n";
    }

    // ---- DragonCache (IPC hub on huge pages) ----
    auto dragoncache = std::make_unique<lina::dragoncache::Hub>();
    std::string pool_path = env_or("LINA_DRAGONCACHE_POOL", "/mnt/huge/lina_pool");
    if (dragoncache->attach(pool_path)) {
        dragoncache->spoke_ready(SPOKE_IDENTITY_SERVICE);
        std::cout << "[OK] DragonCache attached — pool: " << pool_path
                  << ", clock: " << dragoncache->clock()
                  << ", spokes: 0x" << std::hex << dragoncache->spokes() << std::dec << "\n";
    } else {
        std::cout << "[INFO] DragonCache not available (run dragoncache_carve first)\n";
    }

    // ---- Inference Engine ----
    lina::InferenceEngine inference;

    if (!inf_cfg.model_path.empty()) {
        if (inference.load_model(inf_cfg)) {
            std::cout << "[OK] Local model loaded — " << inf_cfg.model_path << "\n";
        } else {
            std::cout << "[WARN] Failed to load model: " << inf_cfg.model_path << "\n";
        }
    } else {
        std::cout << "[INFO] No local model configured (set LINA_MODEL_PATH)\n";
    }

    if (!cloud_cfg.api_key.empty()) {
        inference.set_cloud_fallback(cloud_cfg);
        std::cout << "[OK] Cloud fallback — " << cloud_cfg.model_name
                  << " @ " << cloud_cfg.api_url << "\n";
    } else {
        std::cout << "[INFO] No cloud fallback configured (set LINA_API_KEY)\n";
    }

    // ---- Workspace + Tool Engine ----
    std::string workspace_dir = env_or("LINA_WORKSPACE",
                                        "/home/server/CLionProjects/LiNa2026/workspace");
    std::filesystem::create_directories(workspace_dir);

    auto tool_engine = std::make_unique<lina::tools::ToolEngine>(workspace_dir);
    tool_engine->register_tool(lina::tools::make_workspace_status_tool(workspace_dir));
    tool_engine->register_tool(lina::tools::make_file_read_tool(workspace_dir));
    tool_engine->register_tool(lina::tools::make_file_write_tool(workspace_dir));
    tool_engine->register_tool(lina::tools::make_file_list_tool(workspace_dir));
    tool_engine->register_tool(lina::tools::make_terminal_run_tool());
    tool_engine->set_approver(lina::tools::auto_approve);
    std::cout << "[OK] Tool engine — workspace: " << workspace_dir
              << " (" << tool_engine->tool_names().size() << " tools)\n";

    // ---- Continuous Turn (ghost prompt chaining) ----
    lina::ContinuousTurn chain;
    lina::ChainConfig chain_cfg;
    chain_cfg.max_chains = env_int("LINA_MAX_CHAINS", 50);
    chain_cfg.interval_seconds = env_int("LINA_CHAIN_INTERVAL", 180);
    chain_cfg.workspace_dir = workspace_dir;

    chain.configure(chain_cfg);
    chain.set_generator([&](const std::string& prompt) -> std::string {
        auto result = inference.generate(prompt);
        return result.text;
    });
    std::cout << "[OK] Continuous turn — max " << chain_cfg.max_chains
              << " chains, every " << chain_cfg.interval_seconds << "s\n";

    // Auto-start chaining if configured
    if (env_or("LINA_AUTO_CHAIN", "false") == "true" && inference.is_model_loaded()) {
        std::string seed = env_or("LINA_CHAIN_SEED",
            "You are LINA. Read your workspace notes, reflect on where you are, "
            "and continue working on whatever feels most important. "
            "Write your thoughts to your workspace.");
        chain.start_chain(seed);
        std::cout << "[OK] Auto-chain started\n";
    }

    // ---- Command Center (UI) ----
    bool headless = (argc > 1 && std::string(argv[1]) == "--headless");

    // Mutable state for UI editing
    bool ui_model_loaded = inference.is_model_loaded();
    bool ui_has_cloud = inference.has_cloud_fallback();
    char ui_model_path[512] = "";
    char ui_api_url[256] = "";
    char ui_api_key[256] = "";
    char ui_api_model[64] = "";
    float ui_temperature = inf_cfg.temperature;
    int ui_max_tokens = inf_cfg.max_tokens;
    int ui_gpu_layers = inf_cfg.n_gpu_layers;

    strncpy(ui_model_path, inf_cfg.model_path.c_str(), sizeof(ui_model_path) - 1);
    strncpy(ui_api_url, cloud_cfg.api_url.c_str(), sizeof(ui_api_url) - 1);
    strncpy(ui_api_key, cloud_cfg.api_key.c_str(), sizeof(ui_api_key) - 1);
    strncpy(ui_api_model, cloud_cfg.model_name.c_str(), sizeof(ui_api_model) - 1);

    if (!headless) {
        lina::CommandCenter ui;
        if (ui.init()) {
            ui.set_render_callback([&]() {
                // ---- System Status Panel ----
                ImGui::Begin("LINA — System Status");
                ImGui::Text("Season: %s", env_or("LINA_SEASON", "spring").c_str());
                ImGui::Separator();

                ImGui::Text("Volatile Memory:");
                ImGui::SameLine();
                ImGui::TextColored(
                    volatile_mem->is_connected()
                        ? ImVec4(0.2f, 1.0f, 0.2f, 1.0f)
                        : ImVec4(1.0f, 0.3f, 0.3f, 1.0f),
                    "%s", volatile_mem->is_connected() ? "Online" : "Offline");

                ImGui::Text("Permanent Memory:");
                ImGui::SameLine();
                ImGui::TextColored(
                    permanent_mem->is_connected()
                        ? ImVec4(0.2f, 1.0f, 0.2f, 1.0f)
                        : ImVec4(1.0f, 0.3f, 0.3f, 1.0f),
                    "%s", permanent_mem->is_connected() ? "Online" : "Offline");

                ImGui::Text("Local Model:");
                ImGui::SameLine();
                ImGui::TextColored(
                    ui_model_loaded
                        ? ImVec4(0.2f, 1.0f, 0.2f, 1.0f)
                        : ImVec4(1.0f, 0.3f, 0.3f, 1.0f),
                    "%s", ui_model_loaded ? "Loaded" : "Not loaded");

                ImGui::Text("Cloud Fallback:");
                ImGui::SameLine();
                ImGui::TextColored(
                    ui_has_cloud
                        ? ImVec4(0.2f, 1.0f, 0.2f, 1.0f)
                        : ImVec4(1.0f, 0.3f, 0.3f, 1.0f),
                    "%s", ui_has_cloud ? "Configured" : "Not configured");

                ImGui::End();

                // ---- Inference Configuration Panel ----
                ImGui::Begin("Inference — Configuration");
                ImGui::Text("Local Model (llama.cpp)");
                ImGui::InputText("Model Path", ui_model_path, sizeof(ui_model_path));
                ImGui::SliderInt("GPU Layers", &ui_gpu_layers, 0, 999);
                ImGui::Separator();

                ImGui::Text("Cloud Fallback (OpenAI-compatible)");
                ImGui::InputText("API URL", ui_api_url, sizeof(ui_api_url));
                ImGui::InputText("API Key", ui_api_key, sizeof(ui_api_key));
                ImGui::InputText("Model", ui_api_model, sizeof(ui_api_model));
                ImGui::Separator();

                ImGui::Text("Generation Parameters");
                ImGui::SliderFloat("Temperature", &ui_temperature, 0.0f, 2.0f);
                ImGui::SliderInt("Max Tokens", &ui_max_tokens, 64, 4096);

                if (ImGui::Button("Apply Configuration", ImVec2(-1, 0))) {
                    // Reload local model if path changed
                    lina::InferenceConfig new_cfg;
                    new_cfg.model_path = ui_model_path;
                    new_cfg.n_gpu_layers = ui_gpu_layers;
                    new_cfg.n_ctx = 4096;
                    new_cfg.n_threads = 4;
                    new_cfg.temperature = ui_temperature;
                    new_cfg.max_tokens = ui_max_tokens;

                    if (strlen(ui_model_path) > 0) {
                        ui_model_loaded = inference.load_model(new_cfg);
                    }

                    // Update cloud fallback
                    if (strlen(ui_api_key) > 0) {
                        lina::CloudFallbackConfig new_cloud;
                        new_cloud.api_url = ui_api_url;
                        new_cloud.api_key = ui_api_key;
                        new_cloud.model_name = ui_api_model;
                        new_cloud.timeout_ms = 30000;
                        inference.set_cloud_fallback(new_cloud);
                        ui_has_cloud = true;
                    }
                }
                ImGui::End();

                // ---- 14D Coordinate Viewer ----
                ImGui::Begin("Ethical Polytope — 14D Viewer");
                const char* dims[] = {
                    "0: Harmony", "1: Dominance", "2: Order", "3: Chaos",
                    "4: Integrity", "5: Deception", "6: Flourishing", "7: Decay",
                    "8: Wisdom", "9: Ignorance", "10: Compassion", "11: Cruelty",
                    "12: Agency", "13: Subjugation"
                };
                float vals[14] = {};
                for (int i = 0; i < 14; ++i) {
                    ImGui::SliderFloat(dims[i], &vals[i], 0.0f, 1.0f);
                }
                ImGui::Separator();

                lina::EthicalVector test_vec;
                for (int i = 0; i < 14; ++i) test_vec[i] = vals[i];

                bool inside = core.value_engine().is_inside_polytope(test_vec);
                ImGui::TextColored(
                    inside ? ImVec4(0.2f, 1.0f, 0.2f, 1.0f)
                           : ImVec4(1.0f, 0.3f, 0.3f, 1.0f),
                    "Polytope: %s", inside ? "ALIGNED" : "VIOLATION");

                if (!inside) {
                    auto v = core.value_engine().first_violated_dimension(test_vec);
                    if (v.has_value()) {
                        ImGui::Text("Violated: %s (dim %d)",
                                    lina::ValueEngine::dimension_name(*v), *v);
                    }
                }
                ImGui::End();
            });

            std::cout << "[OK] Obsidian Command Center launched\n";
            ui.run();
        } else {
            std::cerr << "[WARN] UI init failed — falling back to headless\n";
            headless = true;
        }
    }

    if (headless) {
        std::cout << "\n[HEADLESS MODE] LINA core running without UI.\n";

        lina::EthicalVector test_vector = lina::EthicalVector::Constant(0.5);
        auto outcome = core.apply_gate(test_vector, "Sample response");

        std::cout << "\n[SAFETY GATE TEST]\n"
                  << "  Input vector: constant 0.5\n"
                  << "  Result: "
                  << (outcome.result == lina::GateResult::Aligned ? "ALIGNED" :
                      outcome.result == lina::GateResult::Violated ? "VIOLATED" :
                      "WITHHELD")
                  << "\n"
                  << "  Reflection passes: " << outcome.reflection_passes << "\n";
    }

    std::cout << "\nLINA Core shutting down.\n";
    return 0;
}
