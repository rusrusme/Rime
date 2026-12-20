//
// Copyright (c) 2026 rusrusme 
// All rights reserved.
//

#pragma once

#include <cstdint>
#include <functional>
#include <string_view>

namespace engine {
    class UUID {
    public:
        UUID();
        constexpr UUID(const uint64_t uuid) : uuid_(uuid) {}

        [[nodiscard]] static constexpr UUID from_string(const std::string_view str) noexcept {
            if (str.empty()) return {0};
            uint64_t hash = 14695981039346656037ULL;
            for (const unsigned char c : str) {
                hash ^= c;
                hash *= 1099511628211ULL;
            }
            return {hash == 0 ? 1ULL : hash};
        }

        constexpr operator uint64_t() const noexcept { return uuid_; }

    private:
        uint64_t uuid_;
    };
}

namespace std {
    template<>
    struct hash<engine::UUID> {
        std::size_t operator()(const engine::UUID& uuid) const noexcept {
            return std::hash<uint64_t>{}(uuid);
        }
    };
}
