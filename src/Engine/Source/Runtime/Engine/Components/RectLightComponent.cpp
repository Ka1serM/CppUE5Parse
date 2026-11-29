#include "Engine/Source/Runtime/Engine/Components/RectLightComponent.h"

#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/RenderCore/RenderUtils.h"

namespace ue5parse::runtime {

void URectLightComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (IntensityUnits == ELightUnits::EV
        && !Ar.CustomVerAtLeast(FFortniteMainBranchObjectVersion::GUID, FFortniteMainBranchObjectVersion::RectLightFixedEVUnitConversion, EGame::GAME_UE5_6))
        bLightRequiresBrokenEVMath = true;
}

float URectLightComponent::ComputeLightBrightness() const {
    constexpr float Pi = 3.1415926535897932f;
    float LightBrightness = Super::ComputeLightBrightness();
    if (IntensityUnits == ELightUnits::Candelas)
        LightBrightness *= (100.f * 100.f);
    else if (IntensityUnits == ELightUnits::Nits)
        LightBrightness *= SourceWidth * SourceHeight;
    else if (IntensityUnits == ELightUnits::Lumens)
        LightBrightness *= (100.f * 100.f / Pi);
    else if (IntensityUnits == ELightUnits::EV && bLightRequiresBrokenEVMath)
        LightBrightness *= EV100ToLuminance(LightBrightness) * (100.f * 100.f);
    else if (IntensityUnits == ELightUnits::EV)
        LightBrightness = EV100ToLuminance(LightBrightness) * (100.f * 100.f);
    else
        LightBrightness *= 16;
    return LightBrightness;
}

}
