#pragma once

#include "CoreMinimal.h"
#include "Components/MeshComponent.h"
#include "CanePlayer.h"
#include "CaneComponent.generated.h"

struct FCaneMeshData;
struct FCaneFramePool;

UCLASS(ClassGroup=(Cane), meta=(BlueprintSpawnableComponent))
class CANERUNTIME_API UCaneComponent : public UMeshComponent
{
    GENERATED_BODY()
public:
    UCaneComponent();
    virtual ~UCaneComponent() override;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cane") TObjectPtr<UCaneAsset> Asset;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") FString Animation;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool Loop = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool Playing = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool Preview = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") float DepthStep = .001f;
    UFUNCTION(BlueprintCallable, Category="Cane") void SetAsset(UCaneAsset* NewAsset);
    UFUNCTION(BlueprintPure, Category="Cane") UCanePlayer* GetPlayer();
    UFUNCTION(BlueprintPure, Category="Cane") FTransform GetBoneWorldTransform(const FString& Bone) const;
    UFUNCTION(BlueprintCallable, Category="Cane") bool SetBoneWorldPosition(const FString& Bone, FVector Position);
    virtual void OnRegister() override;
    virtual void OnUnregister() override;
    virtual void TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
    virtual FBoxSphereBounds CalcBounds(const FTransform& Transform) const override;
    virtual int32 GetNumMaterials() const override;
    virtual void GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool Debug = false) const override;
#if WITH_EDITOR
    virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
private:
    UPROPERTY(Transient) TObjectPtr<UCanePlayer> Player;
    UPROPERTY(Transient) TArray<TObjectPtr<class UMaterialInstanceDynamic>> RenderMaterials;
    TSharedPtr<FCaneFramePool, ESPMode::ThreadSafe> Pool;
    FBox LocalBounds = FBox(FVector(-1), FVector(1));
    UFUNCTION() void FrameChanged();
    void SyncMaterials();
    TUniquePtr<FCaneMeshData> BuildFrame();
};
