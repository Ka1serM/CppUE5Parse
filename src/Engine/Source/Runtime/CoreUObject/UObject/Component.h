#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"

namespace ue5parse::runtime {

//! UE3 Core.Component: the base of every UE3 component, whose export has the template of the component before its tagged properties.
class UComponent : public UObject {
    DECLARE_CLASS(UComponent, UObject, CASTCLASS_None)
    using Super::Super;
};

}
