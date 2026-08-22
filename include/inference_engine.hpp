#pragma once

#include <string>
#include <vector>
#include <optional>
#include <memory>
#include <functional>
#include <mutex>

struct llama_context;
struct llama_model;
struct llama_sampler;

namespace lina {

struct InferenceConfig {
    std::string model_path;
    int n_gpu_layers = 0;
    int n_ctx = 4096;
    int n_threads = 4;
    float temperature = 0.7f;
    int max_tokens = 512;
};

struct CloudFallbackConfig {
    std::string api_url;
    std::string api_key;
    std::string model_name;
    int timeout_ms = 30000;
};

struct InferenceResult {
    std::string text;
    bool from_cloud;
    double latency_ms;
    int tokens_generated;
};

struct ApiMessage {
    std::string role;    // "system", "user", "assistant"
    std::string content;
};

class InferenceEngine {
public:
    InferenceEngine();
    ~InferenceEngine();

    bool load_model(const InferenceConfig& config);
    void set_cloud_fallback(const CloudFallbackConfig& config);
    // Runtime reconfiguration (Command Center): swap cloud endpoint/key/model
    // and generation params live, without tearing down the engine.
    void update_cloud_config(const CloudFallbackConfig& config) {
        std::lock_guard<std::mutex> lock(mutex_);
        cloud_config_ = config;
    }
    void set_generation_params(float temperature, int max_tokens) {
        std::lock_guard<std::mutex> lock(mutex_);
        config_.temperature = temperature;
        config_.max_tokens = max_tokens;
    }

    InferenceResult generate(const std::string& prompt);
    InferenceResult generate_chat(const std::vector<ApiMessage>& messages);

    bool is_model_loaded() const;
    bool has_cloud_fallback() const;

private:
    std::string generate_local(const std::string& prompt);
    std::string generate_cloud(const std::string& prompt);
    std::string generate_chat_cloud(const std::vector<ApiMessage>& messages);

    llama_model* model_ = nullptr;
    llama_context* ctx_ = nullptr;
    llama_sampler* sampler_ = nullptr;
    bool loaded_ = false;
    InferenceConfig config_;
    std::optional<CloudFallbackConfig> cloud_config_;
    std::mutex mutex_;
};

} // namespace lina
