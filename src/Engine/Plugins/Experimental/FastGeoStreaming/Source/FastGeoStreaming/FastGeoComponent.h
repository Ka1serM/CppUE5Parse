#pragma once

#include "Engine/Source/Runtime/Engine/Components/SceneComponent.h"
#include "Engine/Source/Runtime/Engine/Engine/EngineTypes.h"

namespace ue5parse::runtime {

class FFastGeoComponent {
public:
    virtual ~FFastGeoComponent() = default;

    virtual void Serialize(FArchive& Ar);
    friend FArchive& operator<<(FArchive& Ar, FFastGeoComponent& Component) {
        Component.Serialize(Ar);
        return Ar;
    }

    int32 ComponentIndex = INDEX_NONE;
    FTransform LocalTransform;
    FTransform WorldTransform;
    TEnumAsByte<EDetailMode> DetailMode = DM_Low;
};

}
