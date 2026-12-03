#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "CanePlayer.h"
#include "CaneWidget.generated.h"

UCLASS(meta=(DisplayName="Cane Animation"))
class CANERUNTIME_API UCaneWidget : public UWidget
{
    GENERATED_BODY()
public:
    // Optional native UI materials, indexed by blend mode. Empty entries use the default compositor.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") TArray<TObjectPtr<class UMaterialInterface>> Materials;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cane") TObjectPtr<UCaneAsset> Asset;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") FString Animation;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool Loop = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool Playing = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool Preview = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") FVector2D DesiredSize = FVector2D(300, 400);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") FLinearColor ColorAndOpacity = FLinearColor::White;
    // Enable only when rendering to a linear, non-floating-point custom target. Normal windows use sRGB.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane|Rendering") bool LinearTarget = false;
    UFUNCTION(BlueprintCallable, Category="Cane") void SetAsset(UCaneAsset* NewAsset);
    UFUNCTION(BlueprintPure, Category="Cane") UCanePlayer* GetPlayer();
    UFUNCTION(BlueprintPure, Category="Cane") FCaneAffine GetContentTransform(FVector2D Size) const;
    virtual void SynchronizeProperties() override;
    virtual void ReleaseSlateResources(bool ReleaseChildren) override;
    void TickAnimation(float Delta);
    class UMaterialInstanceDynamic* DrawMaterial(int32 SlotIndex, int32 Page, int32 Mode, const cane::Draw& Draw, FLinearColor Host);
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
private:
    UPROPERTY(Transient) TObjectPtr<UCanePlayer> Player;
    UPROPERTY(Transient) TArray<TObjectPtr<class UMaterialInstanceDynamic>> RenderMaterials;
    TSharedPtr<class SCaneWidget> Slate;
    FBox2D SetupBounds = FBox2D(FVector2D(0, 0), FVector2D(1, 1));
    UFUNCTION() void FrameChanged();
    UFUNCTION() void AssetChanged();
};
