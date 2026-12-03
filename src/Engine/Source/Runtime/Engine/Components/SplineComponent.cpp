#include "Engine/Source/Runtime/Engine/Components/SplineComponent.h"

namespace ue5parse::runtime {

void USplineComponent::Serialize(FArchive& Ar) {
    //! Star Wars Galactic Racer writes one byte before the properties of a spline component.
    if (Ar.GetGame() == EGame::GAME_StarWarsGalacticRacer)
        Ar.SkipBytes(1);
    Super::Serialize(Ar);
}

}
