#include "core/result_cache.h"

#include <algorithm>
#include <cstring>

namespace rmfx {
namespace {

std::uint64_t mix(std::uint64_t value) {
    value ^= value >> 32;
    value *= 0xd6e8feb86659fd93ULL;
    return value ^ (value >> 32);
}

void addToHash(std::uint64_t (&hash)[2], const Picture& picture) {
    const auto take = [&](std::uint64_t word) {
        hash[0] = mix(hash[0] ^ word);
        hash[1] = (hash[1] + word) * 0x9e3779b97f4a7c15ULL;
        hash[1] ^= hash[1] >> 29;
    };
    std::size_t i = 0;
    for (; i + 8 <= picture.size(); i += 8) {
        std::uint64_t word;
        std::memcpy(&word, picture.data() + i, 8);
        take(word);
    }
    std::uint64_t rest = 0;
    if (i < picture.size()) std::memcpy(&rest, picture.data() + i, picture.size() - i);
    take(rest);
    take(picture.size());
}

}  // namespace

bool ResultKey::operator==(const ResultKey& other) const {
    return pictures[0] == other.pictures[0] && pictures[1] == other.pictures[1] && width == other.width &&
           height == other.height && timestep == other.timestep && model == other.model;
}

ResultKey makeResultKey(const Picture& before, const Picture& after, int width, int height, float timestep,
                        const std::wstring& model) {
    ResultKey key = {{1, 2}, width, height, timestep, model};
    addToHash(key.pictures, before);
    addToHash(key.pictures, after);
    return key;
}

std::shared_ptr<const Picture> ResultCache::find(const ResultKey& key) {
    const auto it = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& e) { return e.key == key; });
    if (it == entries_.end()) return nullptr;
    entries_.splice(entries_.begin(), entries_, it);
    return entries_.front().picture;
}

void ResultCache::add(const ResultKey& key, std::shared_ptr<const Picture> picture) {
    if (!picture || picture->size() > maxBytes_ || find(key)) return;
    bytes_ += picture->size();
    entries_.push_front({key, std::move(picture)});
    while (bytes_ > maxBytes_) {
        bytes_ -= entries_.back().picture->size();
        entries_.pop_back();
    }
}

}  // namespace rmfx
