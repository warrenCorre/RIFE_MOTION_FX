#include "check.h"
#include "core/result_cache.h"

using rmfx::makeResultKey;
using rmfx::Picture;
using rmfx::ResultCache;

namespace {

std::shared_ptr<const Picture> picture(size_t size) { return std::make_shared<Picture>(size); }

void everyPartOfTheKeyCounts() {
    const Picture a(30, 1), b(30, 2);
    const auto key = makeResultKey(a, b, 5, 2, 0.5f, L"m");
    CHECK(key == makeResultKey(a, b, 5, 2, 0.5f, L"m"));
    CHECK(!(key == makeResultKey(b, a, 5, 2, 0.5f, L"m")));
    CHECK(!(key == makeResultKey(a, b, 2, 5, 0.5f, L"m")));
    CHECK(!(key == makeResultKey(a, b, 5, 2, 0.25f, L"m")));
    CHECK(!(key == makeResultKey(a, b, 5, 2, 0.5f, L"n")));
    for (size_t i = 0; i < a.size(); ++i) {  // also the last bytes, which do not fill a word
        Picture changed = a;
        changed[i] ^= 1;
        CHECK(!(key == makeResultKey(changed, b, 5, 2, 0.5f, L"m")));
        changed = b;
        changed[i] ^= 1;
        CHECK(!(key == makeResultKey(a, changed, 5, 2, 0.5f, L"m")));
    }
}

void keepsTheLatestWithinTheBudget() {
    const Picture a(3), b(3);
    const auto key = [&](float timestep) { return makeResultKey(a, b, 1, 1, timestep, L""); };
    ResultCache cache(300);
    const auto first = picture(100);
    cache.add(key(0.1f), first);
    cache.add(key(0.2f), picture(100));
    cache.add(key(0.3f), picture(100));
    CHECK(cache.find(key(0.1f)) == first);  // now the most recently used
    cache.add(key(0.4f), picture(100));
    CHECK(!cache.find(key(0.2f)) && cache.find(key(0.1f)) && cache.find(key(0.3f)) && cache.find(key(0.4f)));
    cache.add(key(0.5f), picture(250));
    CHECK(cache.find(key(0.5f)) && !cache.find(key(0.1f)) && !cache.find(key(0.4f)));
    cache.add(key(0.6f), picture(301));
    CHECK(!cache.find(key(0.6f)) && cache.find(key(0.5f)));
    cache.add(key(0.5f), picture(250));  // adding the same again must not count twice
    cache.add(key(0.7f), picture(50));
    CHECK(cache.find(key(0.5f)) && cache.find(key(0.7f)));
}

}  // namespace

int main() {
    everyPartOfTheKeyCounts();
    keepsTheLatestWithinTheBudget();
    std::printf("result cache: %d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}
