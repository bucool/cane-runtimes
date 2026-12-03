#pragma once

#include "CoreMinimal.h"
#include "CaneAsset.h"
#include "CaneTrackEntry.h"
#include <cane/skeleton.hpp>
#include "CanePlayer.generated.h"

// Player coordinates use Core's Y-up plane and degrees. Scene rendering maps XY to Unreal XZ.
UCLASS(BlueprintType)
class CANERUNTIME_API UCanePlayer : public UObject
{
    GENERATED_BODY()
public:
    UCanePlayer();
    virtual ~UCanePlayer() override;
    UPROPERTY(BlueprintAssignable, Category="Cane") FCanePlayerSignal BeforeWorld;
    UPROPERTY(BlueprintAssignable, Category="Cane") FCanePlayerSignal FrameUpdated;
    UPROPERTY(BlueprintAssignable, Category="Cane") FCanePlayerSignal AssetChanged;
    UPROPERTY(BlueprintAssignable, Category="Cane") FCaneAnimationEvent AnimationEvent;
    UFUNCTION(BlueprintCallable, Category="Cane") void SetAsset(UCaneAsset* Asset);
    UFUNCTION(BlueprintPure, Category="Cane") UCaneAsset* GetAsset() const { return Asset; }
    UFUNCTION(BlueprintPure, Category="Cane") bool IsLoaded() const { return bool(Skeleton); }
    UFUNCTION(BlueprintCallable, Category="Cane") void Advance(double Delta, ECanePhysicsMode Physics = ECanePhysicsMode::Automatic);
    UFUNCTION(BlueprintCallable, Category="Cane") void Refresh();
    UFUNCTION(BlueprintCallable, Category="Cane") UCaneTrackEntry* SetAnimation(int32 Track, const FString& Animation, bool Loop = true, double Mix = 0);
    UFUNCTION(BlueprintCallable, Category="Cane") UCaneTrackEntry* AddAnimation(int32 Track, const FString& Animation, bool Loop = false, double Delay = -1, double Mix = 0);
    UFUNCTION(BlueprintCallable, Category="Cane") UCaneTrackEntry* GetCurrent(int32 Track);
    UFUNCTION(BlueprintCallable, Category="Cane") TArray<UCaneTrackEntry*> GetQueued(int32 Track);
    UFUNCTION(BlueprintCallable, Category="Cane") bool RemoveQueued(int32 Track, int32 Index);
    UFUNCTION(BlueprintCallable, Category="Cane") void ClearTrack(int32 Track);
    UFUNCTION(BlueprintCallable, Category="Cane") void ClearTracks();
    UFUNCTION(BlueprintCallable, Category="Cane") void SetSpeed(double Speed);
    UFUNCTION(BlueprintPure, Category="Cane") double GetSpeed() const;
    UFUNCTION(BlueprintCallable, Category="Cane") void SetupPose();
    UFUNCTION(BlueprintPure, Category="Cane") int32 FindBone(const FString& Name) const;
    UFUNCTION(BlueprintPure, Category="Cane") int32 FindSlot(const FString& Name) const;
    UFUNCTION(BlueprintPure, Category="Cane") int32 FindConstraint(const FString& Name) const;
    UFUNCTION(BlueprintPure, Category="Cane") int32 FindAttachment(const FString& Name) const;
    UFUNCTION(BlueprintPure, Category="Cane") int32 FindAttachmentKey(int32 Slot, const FString& Name) const;
    UFUNCTION(BlueprintPure, Category="Cane") TArray<double> GetPose() const;
    UFUNCTION(BlueprintCallable, Category="Cane") bool SetPose(const TArray<double>& Pose);
    UFUNCTION(BlueprintPure, Category="Cane") TArray<double> GetBonePose(int32 Bone) const;
    UFUNCTION(BlueprintCallable, Category="Cane") bool SetBonePose(int32 Bone, const TArray<double>& Pose);
    UFUNCTION(BlueprintPure, Category="Cane") FCaneAffine GetBoneTransform(int32 Bone) const;
    UFUNCTION(BlueprintPure, Category="Cane") TArray<double> GetConstraintPose(int32 Constraint) const;
    UFUNCTION(BlueprintCallable, Category="Cane") bool SetConstraintPose(int32 Constraint, const TArray<double>& Pose);
    UFUNCTION(BlueprintCallable, Category="Cane") bool SetSkins(const TArray<FCaneSkin>& Skins);
    UFUNCTION(BlueprintCallable, Category="Cane") bool SetAttachment(int32 Slot, int32 Attachment);
    UFUNCTION(BlueprintCallable, Category="Cane") bool SetSlotColor(int32 Slot, FLinearColor Color);
    UFUNCTION(BlueprintCallable, Category="Cane") bool SetSlotDark(int32 Slot, FLinearColor Color);
    UFUNCTION(BlueprintPure, Category="Cane") FLinearColor GetSlotColor(int32 Slot) const;
    UFUNCTION(BlueprintCallable, Category="Cane") bool SetDeform(int32 Slot, const TArray<double>& Deform);
    UFUNCTION(BlueprintCallable, Category="Cane") bool SetSequence(int32 Slot, int32 Frame);
    UFUNCTION(BlueprintCallable, Category="Cane") bool SetDrawOrder(const TArray<int32>& Order);
    UFUNCTION(BlueprintPure, Category="Cane") TArray<int32> GetDrawOrder() const;
    UFUNCTION(BlueprintCallable, Category="Cane") void SetTint(FLinearColor Tint);
    UFUNCTION(BlueprintPure, Category="Cane") FLinearColor GetTint() const;
    UFUNCTION(BlueprintCallable, Category="Cane") void SetPlacement(FVector2D Position, FVector2D Scale);
    UFUNCTION(BlueprintCallable, Category="Cane") void SetWind(FVector2D Wind);
    UFUNCTION(BlueprintCallable, Category="Cane") void SetGravity(FVector2D Gravity);
    UFUNCTION(BlueprintCallable, Category="Cane") void ResetPhysics(int32 Constraint = -1);
    UFUNCTION(BlueprintCallable, Category="Cane") void TranslatePhysics(FVector2D Offset);
    UFUNCTION(BlueprintCallable, Category="Cane") void RotatePhysics(FVector2D Origin, double Degrees);
    UFUNCTION(BlueprintPure, Category="Cane") FBox2D GetBounds(int32 Slot = -1) const;
    UFUNCTION(BlueprintPure, Category="Cane") bool ContainsPoint(int32 Slot, FVector2D Point) const;
    UFUNCTION(BlueprintPure, Category="Cane") bool IntersectSegment(int32 Slot, FVector2D Start, FVector2D End, double& Time, FVector2D& Position, FVector2D& Normal) const;
    UFUNCTION(BlueprintPure, Category="Cane") TArray<FVector2D> GetAttachmentVertices(int32 Slot, int32 Attachment) const;
    UFUNCTION(BlueprintPure, Category="Cane") bool GetPoint(int32 Slot, FVector2D& Position, double& Degrees) const;
    UFUNCTION(BlueprintPure, Category="Cane") bool SamplePath(int32 Constraint, double Distance, FVector2D& Position, double& Radians) const;
    UFUNCTION(BlueprintPure, Category="Cane") bool GetSliderSample(int32 Constraint, double& Time, double& Source, bool& HasSource) const;
    UFUNCTION(BlueprintCallable, Category="Cane") TArray<double> GetMatchedTransformOffsets(int32 Constraint);
    cane::Skeleton* GetSkeleton() const { return Skeleton.get(); }
    cane::AnimationState& GetState() const { return *State; }
    const std::shared_ptr<const cane::RuntimeAsset>& GetData() const { return Data; }
private:
    UPROPERTY(Transient) TObjectPtr<UCaneAsset> Asset;
    UPROPERTY(Transient) TMap<uint64, TObjectPtr<UCaneTrackEntry>> Handles;
    std::shared_ptr<const cane::RuntimeAsset> Data;
    std::unique_ptr<cane::Skeleton> Skeleton;
    std::unique_ptr<cane::AnimationState> State;
    std::vector<cane::RuntimeEvent> Events;
    uint64 Generation = 0;
    bool Advancing = false;
    UCaneTrackEntry* Wrap(const std::shared_ptr<cane::TrackEntry>& Entry);
    std::shared_ptr<const cane::Animation> FindAnimation(const FString& Name) const;
    bool ValidBone(int32 Bone) const;
    bool ValidSlot(int32 Slot) const;
    int32 ConstraintSize(int32 Constraint) const;
    void ResourceChanged(bool DataChanged);
};
