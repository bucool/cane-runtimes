#pragma once

#include "CoreMinimal.h"
#include "CaneTypes.h"
#include <cane/state.hpp>
#include "CaneTrackEntry.generated.h"

UCLASS(BlueprintType)
class CANERUNTIME_API UCaneTrackEntry : public UObject
{
    GENERATED_BODY()
public:
    std::shared_ptr<cane::TrackEntry> Entry;
    UPROPERTY(BlueprintAssignable, Category="Cane") FCaneAnimationEvent AnimationEvent;
    UFUNCTION(BlueprintPure, Category="Cane") FString GetAnimation() const;
    UFUNCTION(BlueprintPure, Category="Cane") double GetTime() const;
    UFUNCTION(BlueprintPure, Category="Cane") double GetSampleTime() const;
    UFUNCTION(BlueprintPure, Category="Cane") FCaneTrackSettings GetSettings() const;
    UFUNCTION(BlueprintCallable, Category="Cane") void SetSettings(const FCaneTrackSettings& Settings);
    UFUNCTION(BlueprintCallable, Category="Cane") void Seek(double Time, bool EmitEvents = false);
    UFUNCTION(BlueprintCallable, Category="Cane") void SetMixCurve(const TArray<FCaneCurveKey>& Keys);
    UFUNCTION(BlueprintCallable, Category="Cane") void ResetRotationDirections();
};
