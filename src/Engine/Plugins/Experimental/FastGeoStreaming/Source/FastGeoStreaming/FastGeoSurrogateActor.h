#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoSurrogateComponentDescriptor.h"
#include "Engine/Source/Runtime/Engine/GameFramework/Actor.h"

#include "FastGeoSurrogateActor.generated.h"

namespace ue5parse::runtime {

UCLASS()
class AFastGeoSurrogateActor : public AActor {
    GENERATED_BODY()
public:
    UPROPERTY()
    TArray<FFastGeoSurrogateComponentDescriptor> SurrogateComponentDescriptors;
};

}
