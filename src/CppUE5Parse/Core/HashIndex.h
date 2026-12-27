#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace ue5parse {

class HashIndex {
public:
    HashIndex() : HashIndex(0) {}
    explicit HashIndex(std::size_t count) : slots(count + count / 3 + 1) {}

    template <class HasKey>
    std::uint32_t& findOrAdd(std::uint64_t hash, std::uint32_t value, HasKey hasKey) {
        Slot& slot = slots[findSlot(hash, hasKey)];
        if (slot.value == empty)
            slot = {getTag(hash), value};
        return slot.value;
    }

    template <class HasKey>
    std::optional<std::uint32_t> find(std::uint64_t hash, HasKey hasKey) const {
        const Slot& slot = slots[findSlot(hash, hasKey)];
        return slot.value == empty ? std::nullopt : std::optional(slot.value);
    }

private:
    static constexpr std::uint32_t empty = ~0u;

    struct Slot {
        std::uint32_t tag = 0;
        std::uint32_t value = empty;
    };

    static std::uint32_t getTag(std::uint64_t hash) { return static_cast<std::uint32_t>(hash); }

    template <class HasKey>
    std::size_t findSlot(std::uint64_t hash, HasKey& hasKey) const {
        std::size_t at = static_cast<std::size_t>(((hash >> 32) * slots.size()) >> 32);
        while (slots[at].value != empty && (slots[at].tag != getTag(hash) || !hasKey(slots[at].value)))
            at = at + 1 == slots.size() ? 0 : at + 1;
        return at;
    }

    std::vector<Slot> slots;
};

}
