#include "CaneMaterials.h"
#include "CaneAsset.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Engine/Texture2D.h"
#include "MaterialDomain.h"
#include "Math/Float16Color.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/SavePackage.h"
#include "Misc/PackageName.h"

namespace
{
template<class T> T* Expression(UMaterial& Material)
{
    auto* Value = NewObject<T>(&Material);
    Value->Material = &Material;
    Material.GetExpressionCollection().AddExpression(Value);
    return Value;
}

UMaterial* MaterialFor(int32 Mode)
{
    const FString Name = FString::Printf(TEXT("M_Cane_Scene_%d"), Mode);
    const FString Path = TEXT("/Game/Cane/Materials/") + Name;
    if (FPackageName::DoesPackageExist(Path))
        if (auto* Existing = LoadObject<UMaterial>(nullptr, *(Path + TEXT(".") + Name))) return Existing;
    auto* Package = CreatePackage(*Path);
    auto* Material = NewObject<UMaterial>(Package, *Name, RF_Public | RF_Standalone);
    Material->MaterialDomain = MD_Surface;
    Material->BlendMode = Mode >= 2 ? BLEND_Modulate : Mode == 1 ? BLEND_Additive : BLEND_AlphaComposite;
    Material->SetShadingModel(MSM_Unlit);
    Material->TwoSided = true;
    Material->TranslucencyPass = MTP_BeforeDOF;
    auto* White = NewObject<UTexture2D>(Material, TEXT("White"), RF_Public);
    FFloat16Color Pixel(FLinearColor::White);
    White->Source.Init(1, 1, 1, 1, TSF_RGBA16F, reinterpret_cast<const uint8*>(&Pixel));
    White->SRGB = false; White->CompressionSettings = TC_HDR; White->NeverStream = true; White->MipGenSettings = TMGS_NoMipmaps;
    White->UpdateResource();

    auto* Shader = Expression<UMaterialExpressionCustom>(*Material);
    Shader->Description = TEXT("Cane linear composition");
    Shader->OutputType = CMOT_Float4;
    Shader->Inputs.Reset();
    auto Input = [&](const TCHAR* Name, UMaterialExpression* Value)
    {
        FCustomInput Entry; Entry.InputName = Name; Entry.Input.Connect(0, Value); Shader->Inputs.Add(Entry);
    };
    auto* Texture = Expression<UMaterialExpressionTextureObjectParameter>(*Material);
    Texture->ParameterName = TEXT("Page"); Texture->Texture = White; Texture->SamplerType = SAMPLERTYPE_LinearColor;
    Input(TEXT("Page"), Texture);
    auto* UV = Expression<UMaterialExpressionTextureCoordinate>(*Material);
    Input(TEXT("UV"), UV);
    const TCHAR* Names[] = {TEXT("LightRG"), TEXT("LightBA"), TEXT("DarkRG"), TEXT("DarkBA")};
    for (int32 I = 0; I < 4; ++I)
    {
        auto* Value = Expression<UMaterialExpressionTextureCoordinate>(*Material);
        Value->CoordinateIndex = I + 1; Input(Names[I], Value);
    }
    auto* PMA = Expression<UMaterialExpressionScalarParameter>(*Material);
    PMA->ParameterName = TEXT("PMA"); PMA->DefaultValue = 0; Input(TEXT("PMA"), PMA);
    auto* Sampling = Expression<UMaterialExpressionVectorParameter>(*Material);
    Sampling->ParameterName = TEXT("Sampling"); Sampling->DefaultValue = FLinearColor(1, 1, -1, 0);
    FCustomInput SamplerInput; SamplerInput.InputName = TEXT("Sampling"); SamplerInput.Input.Connect(5, Sampling); Shader->Inputs.Add(SamplerInput);
    Shader->IncludeFilePaths.Add(TEXT("/Plugin/Cane/Private/CaneSampling.ush"));
    auto* HostRGB = Expression<UMaterialExpressionVectorParameter>(*Material);
    HostRGB->ParameterName = TEXT("HostRGB"); HostRGB->DefaultValue = FLinearColor::White; Input(TEXT("HostRGB"), HostRGB);
    auto* HostAlpha = Expression<UMaterialExpressionScalarParameter>(*Material);
    HostAlpha->ParameterName = TEXT("HostAlpha"); HostAlpha->DefaultValue = 1; Input(TEXT("HostAlpha"), HostAlpha);
    Shader->Code = TEXT(R"(
float4 pixel = CaneSample(Page, PageSampler, UV, Sampling);
float4 light = float4(LightRG.xy, LightBA.xy);
float4 dark = float4(DarkRG.xy, DarkBA.xy);
float3 tex = PMA > 0.5 ? (pixel.a > 0.0 ? pixel.rgb / pixel.a : 0.0) : pixel.rgb;
float3 rgb = (tex * light.rgb + (1.0 - tex) * dark.rgb * dark.a) * HostRGB.rgb;
float alpha = pixel.a * light.a * HostAlpha;
)");
    Shader->Code += Mode == 2 ? TEXT("return float4(lerp(1.0, rgb, alpha), alpha);") :
        Mode == 3 ? TEXT("return float4(1.0 - rgb * alpha, 0.0);") :
        Mode == 1 ? TEXT("return float4(rgb, alpha);") : TEXT("return float4(rgb * alpha, alpha);");
    auto* Data = Material->GetEditorOnlyData();
    Data->EmissiveColor.Connect(0, Shader); Data->EmissiveColor.SetMask(1, 1, 1, 1, 0);
    Data->Opacity.Connect(0, Shader); Data->Opacity.SetMask(1, 0, 0, 0, 1);
    Material->PostEditChange();
    Material->ForceRecompileForRendering(EMaterialShaderPrecompileMode::Background);
    FAssetRegistryModule::AssetCreated(Material);
    FSavePackageArgs Save;
    Save.TopLevelFlags = RF_Public | RF_Standalone;
    UPackage::SavePackage(Package, Material, *FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension()), Save);
    return Material;
}
}

void EnsureCaneMaterials(UCaneAsset& Asset)
{
    Asset.SceneMaterials.SetNum(4);
    for (int32 I = 0; I < 4; ++I)
    {
        if (!Asset.SceneMaterials[I]) Asset.SceneMaterials[I] = MaterialFor(I);
    }
}
