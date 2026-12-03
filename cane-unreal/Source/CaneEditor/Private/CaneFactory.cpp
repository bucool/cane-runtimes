#include "CaneFactory.h"
#include "CaneMaterials.h"
#include "CaneAsset.h"
#include "EditorFramework/AssetImportData.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "Math/Float16Color.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

UCaneFactory::UCaneFactory()
{
    SupportedClass = UCaneAsset::StaticClass();
    bEditorImport = true;
    Formats.Add(TEXT("cane;Cane animation"));
    Formats.Add(TEXT("json;Cane animation JSON"));
}

bool UCaneFactory::FactoryCanImport(const FString& Filename)
{
    const FString Ext = FPaths::GetExtension(Filename);
    if (Ext.Equals(TEXT("cane"), ESearchCase::IgnoreCase))
        return !FPaths::GetCleanFilename(Filename).Equals(TEXT("project.cane"), ESearchCase::IgnoreCase);
    if (!Ext.Equals(TEXT("json"), ESearchCase::IgnoreCase)) return false;
    // JSON is shared by many importers. Only claim documents this Core accepts.
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *Filename)) return false;
    FString Error;
    return NewObject<UCaneAsset>()->SetSource(Bytes, Error);
}

bool UCaneFactory::Import(UCaneAsset& Asset, const FString& Filename, FString& Error)
{
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *Filename)) { Error = TEXT("Cannot read animation file."); return false; }
    auto* Candidate = NewObject<UCaneAsset>();
    if (!Candidate->SetSource(Bytes, Error)) return false;
    const auto& Pages = Candidate->GetData()->textures;
    TArray<FImage> Images;
    for (const auto& Page : Pages)
    {
        const FString Path = FPaths::Combine(FPaths::GetPath(Filename), UTF8_TO_TCHAR(Page.path.c_str()));
        FImage Image;
        if (!FImageUtils::LoadImage(*Path, Image)) { Error = FString::Printf(TEXT("Cannot read texture: %s"), *Path); return false; }
        // Keep storage values until alpha association is removed. ImageCore must not decode PMA sRGB first.
        Image.GammaSpace = EGammaSpace::Linear;
        FImage Floats;
        Image.CopyTo(Floats, ERawImageFormat::RGBA32F, EGammaSpace::Linear);
        auto Pixels = Floats.AsRGBA32F();
        const bool PMA = Page.alpha_mode == cane::AlphaMode::premultiplied;
        if (Page.color_space == cane::ColorSpace::srgb) for (auto& Pixel : Pixels)
        {
            const float Association = PMA ? Pixel.A : 1;
            auto Transfer = [Association](float Value)
            {
                Value = Association > 0 ? Value / Association : 0;
                return (Value <= .04045f ? Value / 12.92f : FMath::Pow((Value + .055f) / 1.055f, 2.4f)) * Association;
            };
            Pixel.R = Transfer(Pixel.R); Pixel.G = Transfer(Pixel.G); Pixel.B = Transfer(Pixel.B);
        }
        FImage Half;
        Floats.CopyTo(Half, ERawImageFormat::RGBA16F, EGammaSpace::Linear);
        Images.Add(MoveTemp(Half));
    }
    // Commit only after every source page decoded, so failed reimports preserve the current asset.
    if (!Asset.SetSource(Bytes, Error)) return false;
    Asset.Textures.SetNum(Pages.size());
    for (int32 I = 0; I < Images.Num(); ++I)
    {
        const auto& Page = Pages[I];
        const auto& Image = Images[I];
        const FName Name(*FString::Printf(TEXT("Page_%d"), I));
        UTexture2D* Texture = FindObject<UTexture2D>(&Asset, *Name.ToString());
        if (!Texture) Texture = NewObject<UTexture2D>(&Asset, Name, RF_Public | RF_Transactional);
        Texture->Source.Init(Image.SizeX, Image.SizeY, 1, 1, TSF_RGBA16F, Image.RawData.GetData());
        Texture->SRGB = false;
        Texture->CompressionSettings = TC_HDR;
        Texture->NeverStream = true;
        Texture->Filter = Page.mag_filter == cane::Filter::nearest ? TF_Nearest : TF_Bilinear;
        Texture->MipGenSettings = Page.mipmap_filter ? TMGS_SimpleAverage : TMGS_NoMipmaps;
        auto Address = [](cane::Wrap Wrap) { return Wrap == cane::Wrap::repeat ? TA_Wrap : Wrap == cane::Wrap::mirror ? TA_Mirror : TA_Clamp; };
        Texture->AddressX = Address(Page.wrap_u); Texture->AddressY = Address(Page.wrap_v);
        Texture->UpdateResource();
        Asset.Textures[I] = Texture;
    }
    if (!Asset.AssetImportData) Asset.AssetImportData = NewObject<UAssetImportData>(&Asset, TEXT("ImportData"));
    Asset.AssetImportData->Update(Filename);
    EnsureCaneMaterials(Asset);
    Asset.Changed.Broadcast(false);
    Asset.MarkPackageDirty();
    return true;
}

UObject* UCaneFactory::FactoryCreateFile(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags,
    const FString& Filename, const TCHAR* Parms, FFeedbackContext* Warn, bool& Cancelled)
{
    Cancelled = false;
    auto* Asset = NewObject<UCaneAsset>(Parent, Name, Flags);
    FString Error;
    if (Import(*Asset, Filename, Error)) return Asset;
    UE_LOG(LogTemp, Error, TEXT("Cane import: %s"), *Error);
    return nullptr;
}

bool UCaneFactory::CanReimport(UObject* Object, TArray<FString>& Filenames)
{
    const auto* Asset = Cast<UCaneAsset>(Object);
    if (!Asset || !Asset->AssetImportData) return false;
    Asset->AssetImportData->ExtractFilenames(Filenames);
    return true;
}
void UCaneFactory::SetReimportPaths(UObject* Object, const TArray<FString>& Paths)
{
    if (auto* Asset = Cast<UCaneAsset>(Object)) if (Asset->AssetImportData && Paths.Num() == 1) Asset->AssetImportData->UpdateFilenameOnly(Paths[0]);
}
EReimportResult::Type UCaneFactory::Reimport(UObject* Object)
{
    auto* Asset = Cast<UCaneAsset>(Object);
    if (!Asset || !Asset->AssetImportData) return EReimportResult::Failed;
    FString Error;
    if (Import(*Asset, Asset->AssetImportData->GetFirstFilename(), Error)) return EReimportResult::Succeeded;
    UE_LOG(LogTemp, Error, TEXT("Cane reimport: %s"), *Error);
    return EReimportResult::Failed;
}
