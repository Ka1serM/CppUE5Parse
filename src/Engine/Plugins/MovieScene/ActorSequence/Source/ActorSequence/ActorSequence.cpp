#include "Engine/Plugins/MovieScene/ActorSequence/Source/ActorSequence/ActorSequence.h"

#include "Engine/Source/Runtime/MovieScene/MovieScene.h"

namespace ue5parse::runtime {

UActorSequence::UActorSequence(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {
    bParentContextsAreSignificant = true;
    MovieScene = ObjectInitializer.CreateDefaultSubobject<UMovieScene>(FName("MovieScene"));
    MovieScene->SetFlags(RF_Transactional);
}

}
