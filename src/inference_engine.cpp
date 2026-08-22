#include "inference_engine.hpp"

#include <llama.h>
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <chrono>
#include <stdexcept>
#include <vector>
#include <cstring>

namespace lina {

InferenceEngine::InferenceEngine() {
    llama_backend_init();
}

InferenceEngine::~InferenceEngine() {
    if (sampler_) {
        llama_sampler_free(sampler_);
        sampler_ = nullptr;
    }
    if (ctx_) {
        llama_free(ctx_);
        ctx_ = nullptr;
    }
    if (model_) {
        llama_model_free(model_);
        model_ = nullptr;
    }
    llama_backend_free();
}

bool InferenceEngine::load_model(const InferenceConfig& config) {
    config_ = config;

    llama_model_params model_params = llama_model_default_params();
    model_params.n_gpu_layers = config.n_gpu_layers;

    model_ = llama_model_load_from_file(config.model_path.c_str(), model_params);
    if (!model_) {
        loaded_ = false;
        return false;
    }

    llama_context_params ctx_params = llama_context_default_params();
    ctx_params.n_ctx = config.n_ctx;
    ctx_params.n_threads = config.n_threads;

    ctx_ = llama_init_from_model(model_, ctx_params);
    if (!ctx_) {
        llama_model_free(model_);
        model_ = nullptr;
        loaded_ = false;
        return false;
    }

    // Build sampler chain
    auto sampler_params = llama_sampler_chain_default_params();
    sampler_ = llama_sampler_chain_init(sampler_params);

    if (config.temperature > 0.0f) {
        llama_sampler_chain_add(sampler_, llama_sampler_init_temp(config.temperature));
        llama_sampler_chain_add(sampler_, llama_sampler_init_dist(42));
    } else {
        llama_sampler_chain_add(sampler_, llama_sampler_init_greedy());
    }

    loaded_ = true;
    return true;
}

void InferenceEngine::set_cloud_fallback(const CloudFallbackConfig& config) {
    cloud_config_ = config;
}

InferenceResult InferenceEngine::generate(const std::string& prompt) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto start = std::chrono::high_resolution_clock::now();

    if (loaded_) {
        try {
            auto text = generate_local(prompt);
            auto end = std::chrono::high_resolution_clock::now();
            double ms = std::chrono::duration<double, std::milli>(end - start).count();
            return {text, false, ms, 0};
        } catch (const std::exception&) {
            // Fall through to cloud
        }
    }

    if (cloud_config_.has_value()) {
        try {
            auto text = generate_cloud(prompt);
            auto end = std::chrono::high_resolution_clock::now();
            double ms = std::chrono::duration<double, std::milli>(end - start).count();
            return {text, true, ms, 0};
        } catch (const std::exception&) {
            return {"[INFERENCE ERROR: All backends failed]", true, 0, 0};
        }
    }

    return {"[INFERENCE ERROR: No model loaded and no cloud fallback configured]",
            false, 0, 0};
}

bool InferenceEngine::is_model_loaded() const {
    return loaded_;
}

bool InferenceEngine::has_cloud_fallback() const {
    return cloud_config_.has_value();
}

std::string InferenceEngine::generate_local(const std::string& prompt) {
    if (!ctx_ || !model_) {
        throw std::runtime_error("Model not loaded");
    }

    const auto* vocab = llama_model_get_vocab(model_);
    const bool add_bos = true;

    // Tokenize the prompt
    std::vector<llama_token> tokens(static_cast<size_t>(config_.max_tokens + 8));
    int n_prompt = llama_tokenize(vocab, prompt.c_str(),
                                  static_cast<int32_t>(prompt.size()),
                                  tokens.data(), static_cast<int32_t>(tokens.size()),
                                  add_bos, true);
    if (n_prompt < 0) {
        tokens.resize(static_cast<size_t>(-n_prompt));
        n_prompt = llama_tokenize(vocab, prompt.c_str(),
                                  static_cast<int32_t>(prompt.size()),
                                  tokens.data(), static_cast<int32_t>(tokens.size()),
                                  add_bos, true);
    }
    tokens.resize(static_cast<size_t>(n_prompt));

    // Evaluate prompt via batch
    llama_batch batch = llama_batch_get_one(tokens.data(),
                                             static_cast<int32_t>(tokens.size()));
    if (llama_decode(ctx_, batch) != 0) {
        throw std::runtime_error("Failed to decode prompt");
    }

    // Reset sampler
    llama_sampler_reset(sampler_);

    // Auto-regressive generation
    std::string result;
    int tokens_generated = 0;

    for (int i = 0; i < config_.max_tokens; ++i) {
        llama_token new_token_id = llama_sampler_sample(sampler_, ctx_, -1);

        // Check for end of generation
        if (llama_vocab_is_eog(vocab, new_token_id)) break;

        // Decode the token piece
        char buf[256];
        int n = llama_token_to_piece(vocab, new_token_id,
                                     buf, sizeof(buf), 0, true);
        if (n > 0) {
            result.append(buf, static_cast<size_t>(n));
        }
        ++tokens_generated;

        // Decode next token
        batch = llama_batch_get_one(&new_token_id, 1);
        if (llama_decode(ctx_, batch) != 0) break;
    }

    return result;
}

static size_t curl_write_cb(void* contents, size_t size, size_t nmemb,
                             void* userp) {
    auto* str = static_cast<std::string*>(userp);
    str->append(static_cast<char*>(contents), size * nmemb);
    return size * nmemb;
}

std::string InferenceEngine::generate_cloud(const std::string& prompt) {
    if (!cloud_config_.has_value()) {
        throw std::runtime_error("No cloud fallback configured");
    }

    const auto& cfg = *cloud_config_;

    nlohmann::json payload = {
        {"model", cfg.model_name},
        {"messages", {
            {"role", "user"},
            {"content", prompt}
        }},
        {"max_tokens", config_.max_tokens},
        {"temperature", config_.temperature}
    };

    std::string body = payload.dump();
    std::string response;

    CURL* curl = curl_easy_init();
    if (!curl) throw std::runtime_error("curl init failed");

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    std::string auth = "Authorization: Bearer " + cfg.api_key;
    headers = curl_slist_append(headers, auth.c_str());

    curl_easy_setopt(curl, CURLOPT_URL, cfg.api_url.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(cfg.timeout_ms));

    CURLcode res = curl_easy_perform(curl);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        throw std::runtime_error("Cloud request failed: " +
                                 std::string(curl_easy_strerror(res)));
    }

    try {
        auto json = nlohmann::json::parse(response);
        return json["choices"][0]["message"]["content"].get<std::string>();
    } catch (const std::exception&) {
        throw std::runtime_error("Failed to parse cloud response");
    }
}

InferenceResult InferenceEngine::generate_chat(
    const std::vector<ApiMessage>& messages) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto start = std::chrono::high_resolution_clock::now();

    // Cloud-only path for now (local model offline)
    if (cloud_config_.has_value()) {
        try {
            auto text = generate_chat_cloud(messages);
            auto end = std::chrono::high_resolution_clock::now();
            double ms = std::chrono::duration<double, std::milli>(end - start).count();
            return {text, true, ms, 0};
        } catch (const std::exception& e) {
            return {std::string("[INFERENCE ERROR: ") + e.what() + "]", true, 0, 0};
        }
    }

    return {"[INFERENCE ERROR: No cloud fallback configured]", false, 0, 0};
}

std::string InferenceEngine::generate_chat_cloud(
    const std::vector<ApiMessage>& messages) {
    if (!cloud_config_.has_value()) {
        throw std::runtime_error("No cloud fallback configured");
    }

    const auto& cfg = *cloud_config_;

    nlohmann::json msgs = nlohmann::json::array();
    for (const auto& m : messages) {
        msgs.push_back({{"role", m.role}, {"content", m.content}});
    }

    nlohmann::json payload = {
        {"model", cfg.model_name},
        {"messages", msgs},
        {"max_tokens", config_.max_tokens},
        {"temperature", config_.temperature}
    };

    std::string body = payload.dump();
    std::string response;

    CURL* curl = curl_easy_init();
    if (!curl) throw std::runtime_error("curl init failed");

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    std::string auth = "Authorization: Bearer " + cfg.api_key;
    headers = curl_slist_append(headers, auth.c_str());

    curl_easy_setopt(curl, CURLOPT_URL, cfg.api_url.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(cfg.timeout_ms));

    CURLcode res = curl_easy_perform(curl);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        throw std::runtime_error("Cloud request failed: " +
                                 std::string(curl_easy_strerror(res)));
    }

    try {
        auto json = nlohmann::json::parse(response);
        return json["choices"][0]["message"]["content"].get<std::string>();
    } catch (const std::exception&) {
        throw std::runtime_error("Failed to parse cloud response");
    }
}

} // namespace lina
