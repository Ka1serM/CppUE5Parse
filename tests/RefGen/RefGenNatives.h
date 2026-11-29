#pragma once

#include "CppUE5Parse/Core/Versions.h"

namespace test::refgen {

//! Registers the native classes, structs, and enums of the RefGen project, which the test cooks use and the engine does not have.
void registerNatives(ue5parse::EGame game);

}
