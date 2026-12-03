#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "CaneTypes.h"
#include <cane/load.hpp>
#include "CaneAsset.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FCaneAssetChanged, bool);

UCLASS(BlueprintType)
class CANERUNTIME_API UCaneAsset : public UDataAsset
{
    GENERATED_BODY()
public:
    FCaneAssetChanged Changed;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cane") TArray<uint8> Source;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cane") TArray<TObjectPtr<class UTexture2D>> Textures;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cane") TArray<TObjectPtr<class UMaterialInterface>> SceneMaterials;
#if WITH_EDITORONLY_DATA
    UPROPERTY(VisibleAnywhere, Instanced, Category="Import") TObjectPtr<class UAssetImportData> AssetImportData;
#endif
    UFUNCTION(BlueprintCallable, Category="Cane") bool SetSource(const TArray<uint8>& Bytes, FString& Error);
    UFUNCTION(BlueprintCallable, Category="Cane") void SetTexture(int32 Page, UTexture2D* Texture);
    UFUNCTION(BlueprintCallable, Category="Cane") int32 AddTexture(UTexture2D* Texture, const FCaneTextureSettings& Settings);
    UFUNCTION(BlueprintCallable, Category="Cane") void SetTextureSettings(int32 Page, const FCaneTextureSettings& Settings);
    UFUNCTION(BlueprintPure, Category="Cane") FCaneTextureSettings GetTextureSettings(int32 Page) const;
    FLinearColor GetNativeSampling(int32 Page) const;
    UFUNCTION(BlueprintPure, Category="Cane") TArray<FString> GetAnimationNames() const;
    UFUNCTION(BlueprintPure, Category="Cane") TArray<FString> GetSkinNames() const;
    const std::shared_ptr<const cane::RuntimeAsset>& GetData() const { return Data; }
    virtual void PostLoad() override;
private:
    UPROPERTY() TMap<int32, FCaneTextureSettings> TextureSettings;
    std::shared_ptr<const cane::RuntimeAsset> Data;
};
