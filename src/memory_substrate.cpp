#include "memory_substrate.hpp"

#include <sw/redis++/redis++.h>
#include <pqxx/pqxx>
#include <sstream>
#include <cstring>
#include <zlib.h>

namespace lina {

// ============================================================================
// VolatileMemory — Dragonfly (Redis-protocol) via redis-plus-plus
// ============================================================================

VolatileMemory::VolatileMemory(const std::string& host, int port) {
    try {
        auto conn = "tcp://" + host + ":" + std::to_string(port);
        redis_ = std::make_unique<sw::redis::Redis>(conn);
        redis_->ping();
    } catch (const std::exception&) {
        redis_.reset();
    }
}

VolatileMemory::~VolatileMemory() = default;

bool VolatileMemory::store_context(const std::string& key,
                                    const std::string& value) {
    if (!redis_) return false;
    try {
        redis_->set(key, value);
        redis_->expire(key, std::chrono::seconds(VOLATILE_TTL_SECONDS));
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

std::optional<std::string> VolatileMemory::load_context(const std::string& key) {
    if (!redis_) return std::nullopt;
    try {
        auto val = redis_->get(key);
        if (val) return *val;
        return std::nullopt;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

bool VolatileMemory::evict(const std::string& key) {
    if (!redis_) return false;
    try {
        return redis_->del(key) > 0;
    } catch (const std::exception&) {
        return false;
    }
}

bool VolatileMemory::is_connected() const {
    return redis_ != nullptr;
}

// ============================================================================
// PermanentMemory — PostgreSQL + pgvector
// ============================================================================

PermanentMemory::PermanentMemory(const std::string& connection_string)
    : conn_string_(connection_string) {
    try {
        pqxx::connection c(conn_string_);
        pqxx::work w(c);
        w.exec("CREATE EXTENSION IF NOT EXISTS vector");
        w.exec(
            "CREATE TABLE IF NOT EXISTS semantic_memory ("
            "  id BIGSERIAL PRIMARY KEY,"
            "  content TEXT NOT NULL,"
            "  embedding vector(" + std::to_string(EMBEDDING_DIM) + "),"
            "  created_at TIMESTAMPTZ DEFAULT NOW()"
            ")");
        // HNSW index works on empty tables (IVFFlat needs 100+ rows)
        w.exec(
            "CREATE INDEX IF NOT EXISTS idx_embedding "
            "ON semantic_memory USING hnsw (embedding vector_cosine_ops)");
        w.commit();
        connected_ = true;
    } catch (const std::exception& e) {
        fprintf(stderr, "[PermanentMemory] init error: %s\n", e.what());
        connected_ = false;
    }
}

PermanentMemory::~PermanentMemory() = default;

bool PermanentMemory::store_embedding(const std::string& content,
                                       const std::vector<float>& embedding) {
    if (!connected_ || embedding.size() != EMBEDDING_DIM) return false;
    try {
        pqxx::connection c(conn_string_);
        pqxx::work w(c);

        std::ostringstream emb_str;
        emb_str << "[";
        for (size_t i = 0; i < embedding.size(); ++i) {
            if (i > 0) emb_str << ",";
            emb_str << embedding[i];
        }
        emb_str << "]";

        w.exec_params(
            "INSERT INTO semantic_memory (content, embedding) VALUES ($1, $2)",
            content, emb_str.str());
        w.commit();
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

std::vector<SemanticMemory> PermanentMemory::search_similar(
    const std::vector<float>& query_embedding, int top_k) {
    std::vector<SemanticMemory> results;
    if (!connected_ || query_embedding.size() != EMBEDDING_DIM) return results;

    try {
        pqxx::connection c(conn_string_);
        pqxx::work w(c);

        std::ostringstream emb_str;
        emb_str << "[";
        for (size_t i = 0; i < query_embedding.size(); ++i) {
            if (i > 0) emb_str << ",";
            emb_str << query_embedding[i];
        }
        emb_str << "]";

        auto r = w.exec_params(
            "SELECT id, content, 1 - (embedding <=> $1) AS similarity "
            "FROM semantic_memory ORDER BY embedding <=> $1 LIMIT $2",
            emb_str.str(), top_k);

        for (auto const& row : r) {
            SemanticMemory mem;
            mem.id = row[0].as<int64_t>();
            mem.content = row[1].as<std::string>();
            mem.similarity = row[2].as<double>();
            results.push_back(std::move(mem));
        }
    } catch (const std::exception&) {
        // Return whatever we have
    }
    return results;
}

bool PermanentMemory::is_connected() const {
    return connected_;
}

// ============================================================================
// SurgicalWeave — Binary context compression (< 1KB packets)
// ============================================================================

ContextPacket SurgicalWeave::compress(const std::string& context) {
    ContextPacket packet;
    packet.data.resize(compressBound(static_cast<uLong>(context.size())));

    uLongf dest_len = static_cast<uLongf>(packet.data.size());
    int rc = compress2(packet.data.data(), &dest_len,
                       reinterpret_cast<const Bytef*>(context.data()),
                       static_cast<uLong>(context.size()),
                       Z_BEST_COMPRESSION);

    if (rc != Z_OK) {
        packet.data.clear();
        packet.semantic_fidelity = 0.0;
        return packet;
    }
    packet.data.resize(dest_len);
    packet.semantic_fidelity = 1.0;
    return packet;
}

std::string SurgicalWeave::decompress(const ContextPacket& packet) {
    if (packet.data.empty()) return {};

    // Decompress with growing buffer
    uLongf src_len = static_cast<uLongf>(packet.data.size());
    uLongf dest_len = src_len * 4;

    for (int attempt = 0; attempt < 8; ++attempt) {
        std::vector<uint8_t> buf(dest_len);
        int rc = uncompress(buf.data(), &dest_len,
                            packet.data.data(), src_len);
        if (rc == Z_OK) {
            return std::string(reinterpret_cast<char*>(buf.data()), dest_len);
        }
        if (rc == Z_BUF_ERROR) {
            dest_len *= 2;
            continue;
        }
        break;
    }
    return {};
}

double SurgicalWeave::estimate_fidelity(const std::string& original,
                                         const std::string& decompressed) {
    if (original.empty()) return 1.0;
    if (decompressed.empty()) return 0.0;
    if (original == decompressed) return 1.0;

    // Character-level similarity ratio
    size_t matches = 0;
    size_t len = std::min(original.size(), decompressed.size());
    for (size_t i = 0; i < len; ++i) {
        if (original[i] == decompressed[i]) ++matches;
    }
    return static_cast<double>(matches) / std::max(original.size(), decompressed.size());
}

} // namespace lina
