#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "CaneMount.generated.h"

UCLASS(ClassGroup=(Cane), meta=(BlueprintSpawnableComponent))
class CANERUNTIME_API UCaneMount : public USceneComponent
{
    GENERATED_BODY()
public:
    UCaneMount();
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cane") TObjectPtr<class UCaneComponent> Source;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") FString Target;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool UseSlot = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool FollowVisibility = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") FTransform Offset;
    UPROPERTY(BlueprintReadOnly, Category="Cane") FLinearColor SlotColor = FLinearColor::White;
    UFUNCTION(BlueprintCallable, Category="Cane") void SetSource(UCaneComponent* Component);
    UFUNCTION(BlueprintCallable, Category="Cane") void UpdateMount();
    virtual void OnRegister() override;
    virtual void OnUnregister() override;
    virtual void TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
};

UCLASS(ClassGroup=(Cane), meta=(BlueprintSpawnableComponent))
class CANERUNTIME_API UCaneBoneDriver : public USceneComponent
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cane") TObjectPtr<class UCaneComponent> Source;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") FString Bone;
    UFUNCTION(BlueprintCallable, Category="Cane") void SetSource(UCaneComponent* Component);
    virtual void OnRegister() override;
    virtual void OnUnregister() override;
private:
    UFUNCTION() void BeforeWorld();
};
