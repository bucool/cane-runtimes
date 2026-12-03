#include "CaneAsset.h"
#include "Engine/Texture2D.h"

bool UCaneAsset::SetSource(const TArray<uint8>& Bytes, FString& Error)
{
    try
    {
        const bool Binary = Bytes.Num() >= 8 && FMemory::Memcmp(Bytes.GetData(), "CANE2IDX", 8) == 0;
        auto Loaded = std::make_shared<cane::RuntimeAsset>(Binary ? cane::load(Bytes.GetData(), Bytes.Num())
            : cane::load(std::string_view(reinterpret_cast<const char*>(Bytes.GetData()), Bytes.Num())));
        Source = Bytes;
        Data = std::move(Loaded);
        Error.Reset();
        Changed.Broadcast(true);
        return true;
    }
    catch (const std::exception& Exception)
    {
        Error = UTF8_TO_TCHAR(Exception.what());
        return false;
    }
}

void UCaneAsset::PostLoad()
{
    Super::PostLoad();
    if (Source.IsEmpty()) return;
    FString Error;
    if (!SetSource(Source, Error)) UE_LOG(LogTemp, Error, TEXT("Cane asset %s: %s"), *GetPathName(), *Error);
}

void UCaneAsset::SetTexture(int32 Page, UTexture2D* Texture)
{
    if (Page < 0) return;
    if (Page >= Textures.Num()) Textures.SetNum(Page + 1);
    Textures[Page] = Texture;
    Changed.Broadcast(false);
}

int32 UCaneAsset::AddTexture(UTexture2D* Texture, const FCaneTextureSettings& Settings)
{
    const int32 Page = Textures.Add(Texture);
    SetTextureSettings(Page, Settings);
    return Page;
}
void UCaneAsset::SetTextureSettings(int32 Page, const FCaneTextureSettings& Settings)
{
    if (Page < 0) return;
    TextureSettings.Add(Page, Settings);
    Changed.Broadcast(false);
}
FCaneTextureSettings UCaneAsset::GetTextureSettings(int32 Page) const
{
    if (const auto* Override = TextureSettings.Find(Page)) return *Override;
    FCaneTextureSettings Out;
    if (Data && Page >= 0 && size_t(Page) < Data->textures.size())
    {
        const auto& Value = Data->textures[Page];
        Out.Premultiplied = Value.alpha_mode == cane::AlphaMode::premultiplied;
        Out.MinFilter = ECaneFilter(Value.min_filter); Out.MagFilter = ECaneFilter(Value.mag_filter);
        Out.MipFilter = Value.mipmap_filter ? ECaneMipFilter(int(*Value.mipmap_filter) + 1) : ECaneMipFilter::None;
        Out.WrapU = ECaneWrap(Value.wrap_u); Out.WrapV = ECaneWrap(Value.wrap_v);
    }
    return Out;
}
FLinearColor UCaneAsset::GetNativeSampling(int32 Page) const
{
    const auto Settings = GetTextureSettings(Page);
    auto Out = Settings.Sampling();
    if (Textures.IsValidIndex(Page) && Textures[Page])
    {
        const auto* Texture = Textures[Page].Get();
        auto Address = [](ECaneWrap Wrap) { return Wrap == ECaneWrap::Repeat ? TA_Wrap : Wrap == ECaneWrap::Mirror ? TA_Mirror : TA_Clamp; };
        if (Texture->Filter != (Settings.MagFilter == ECaneFilter::Nearest ? TF_Nearest : TF_Bilinear) ||
            Texture->AddressX != Address(Settings.WrapU) || Texture->AddressY != Address(Settings.WrapV)) Out.A += 9;
    }
    return Out;
}

TArray<FString> UCaneAsset::GetAnimationNames() const
{
    TArray<FString> Names;
    if (Data) for (const auto& Item : Data->data->animations) Names.Add(UTF8_TO_TCHAR(Item->name.c_str()));
    return Names;
}

TArray<FString> UCaneAsset::GetSkinNames() const
{
    TArray<FString> Names;
    if (Data) for (const auto& Item : Data->data->appearance.skins) Names.Add(UTF8_TO_TCHAR(Item.name.c_str()));
    return Names;
}
