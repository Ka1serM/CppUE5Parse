#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace ue5parse {

enum class NewStateFieldKind : std::uint8_t { None, Skip, String, Text, Property };

struct NewStateField {
    NewStateFieldKind kind = NewStateFieldKind::None;
    std::uint32_t size = 0;
    const char* property = nullptr;
};

enum class NewStateObjects : std::uint8_t { Instances, DefaultObjects, Both };

struct NewStateLayout {
    std::string_view className;
    std::array<NewStateField, 5> fields;
    NewStateObjects objects = NewStateObjects::Instances;

    bool appliesTo(bool isDefaultObject) const { return objects == NewStateObjects::Both || (objects == NewStateObjects::DefaultObjects) == isDefaultObject; }
};

const NewStateLayout* findNewStateLayout(std::string_view className);

}
