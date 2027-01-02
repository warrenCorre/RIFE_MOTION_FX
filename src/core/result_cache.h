// Keeps the latest RIFE frames in memory, for a host that asks for the same frame several times in a row.
#pragma once

#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <string>
#include <vector>

namespace rmfx {

using Picture = std::vector<unsigned char>;

// Made from the pictures themselves, not from a time. So a change to the clip, its grade or the preview size can never
// bring back a wrong frame.
struct ResultKey {
    std::uint64_t pictures[2];  // 128-bit hash of both source pictures
    int width, height;
    float timestep;
    std::wstring model;

    bool operator==(const ResultKey& other) const;
};

ResultKey makeResultKey(const Picture& before, const Picture& after, int width, int height, float timestep,
                        const std::wstring& model);

// Not safe for several threads at once.
class ResultCache {
public:
    explicit ResultCache(std::size_t maxBytes) : maxBytes_(maxBytes) {}

    std::shared_ptr<const Picture> find(const ResultKey& key);  // null when not there
    // Drops the pictures that were not used for the longest time. Ignores a picture larger than the whole budget.
    void add(const ResultKey& key, std::shared_ptr<const Picture> picture);

private:
    struct Entry {
        ResultKey key;
        std::shared_ptr<const Picture> picture;
    };
    std::list<Entry> entries_;  // most recently used first
    std::size_t maxBytes_;
    std::size_t bytes_ = 0;
};

}  // namespace rmfx
