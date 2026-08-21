#pragma once

#include <string>
#include <vector>
#include <optional>
#include <cstdint>
#include <memory>

namespace sw { namespace redis { class Redis; } }

namespace lina {

constexpr int EMBEDDING_DIM = 1536;
constexpr int VOLATILE_TTL_SECONDS = 900;
constexpr int CONTEXT_PACKET_MAX_BYTES = 1024;

struct SemanticMemory {
    int64_t id;
    std::string content;
    std::vector<float> embedding;
    double similarity;
};

struct ContextPacket {
    std::vector<uint8_t> data;
    double semantic_fidelity;
};

class VolatileMemory {
public:
    VolatileMemory(const std::string& host, int port);
    ~VolatileMemory();

    bool store_context(const std::string& key, const std::string& value);
    std::optional<std::string> load_context(const std::string& key);
    bool evict(const std::string& key);

    bool is_connected() const;

private:
    std::unique_ptr<sw::redis::Redis> redis_;
};

class PermanentMemory {
public:
    PermanentMemory(const std::string& connection_string);
    ~PermanentMemory();

    bool store_embedding(const std::string& content,
                         const std::vector<float>& embedding);

    std::vector<SemanticMemory> search_similar(
        const std::vector<float>& query_embedding, int top_k = 5);

    bool is_connected() const;

private:
    std::string conn_string_;
    bool connected_ = false;
};

class SurgicalWeave {
public:
    static ContextPacket compress(const std::string& context);
    static std::string decompress(const ContextPacket& packet);
    static double estimate_fidelity(const std::string& original,
                                    const std::string& decompressed);
};

} // namespace lina
