#include "CaneWidget.h"
#include "CaneColor.h"
#include "CaneSlateDraw.h"
#include "Widgets/SLeafWidget.h"
#include "Rendering/DrawElementTypes.h"
#include "Rendering/SlateRenderer.h"
#include "Framework/Application/SlateApplication.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "RenderDeferredCleanup.h"

struct FCaneSlateDraws : FDeferredCleanupInterface
{
    TArray<TSharedPtr<ICustomSlateElement, ESPMode::ThreadSafe>> Items;
};

class SCaneWidget : public SLeafWidget
{
public:
    virtual ~SCaneWidget() override { if (Draws) BeginCleanup(Draws); }
    SLATE_BEGIN_ARGS(SCaneWidget) {} SLATE_END_ARGS()
    void Construct(const FArguments& Args, UCaneWidget* InOwner) { Owner = InOwner; SetCanTick(true); }
    virtual FVector2D ComputeDesiredSize(float) const override { return Owner.IsValid() ? Owner->DesiredSize : FVector2D::ZeroVector; }
    virtual void Tick(const FGeometry& Geometry, double Time, float Delta) override
    {
        if (Owner.IsValid()) Owner->TickAnimation(Delta);
    }
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool ParentEnabled) const override
    {
        if (Draws) BeginCleanup(Draws);
        Draws = new FCaneSlateDraws;
        if (!Owner.IsValid()) return Layer;
        const auto* Skeleton = Owner->GetPlayer()->GetSkeleton();
        if (!Skeleton) return Layer;
        const FCaneAffine Placement = Owner->GetContentTransform(Geometry.GetLocalSize());
        const FLinearColor Host = Owner->ColorAndOpacity * Style.GetColorAndOpacityTint();
        const bool Enabled = ShouldBeEnabled(ParentEnabled);
        FLinearColor DefaultHost = Host;
        if (!Enabled) DefaultHost.A *= .45f;
        if (Owner->Materials.IsEmpty())
        {
            Draws->Items.Add(MakeCaneSlateDraw(*Owner.Get(), Geometry, Elements.GetClippingState(), DefaultHost));
            FSlateDrawElement::MakeCustom(Elements, Layer, Draws->Items.Last());
            return Layer;
        }
        const auto Effect = Enabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;
        FSlateBrush Brush;
        Brush.DrawAs = ESlateBrushDrawType::Image;
        for (const auto* Draw : Skeleton->frame.draws)
        {
            const int32 Mode = int32(Draw->blend);
            auto* Material = Owner->DrawMaterial(Draw->slot, Draw->texture, Mode, *Draw, Host);
            if (!Material)
            {
                Draws->Items.Add(MakeCaneSlateDraw(*Owner.Get(), Geometry, Elements.GetClippingState(), DefaultHost, Draw));
                FSlateDrawElement::MakeCustom(Elements, Layer++, Draws->Items.Last());
                continue;
            }
            // Custom Slate meshes use 16-bit indices on some platforms. Split at triangle boundaries.
            for (size_t First = 0; First < Draw->index_count;)
            {
                const size_t Count = FMath::Min<size_t>(Draw->index_count - First, 65535);
                Vertices.Reset(); Indices.Reset();
                for (size_t I = 0; I < Count; ++I)
                {
                    const size_t Index = Draw->indices[First + I];
                    const FVector2D Position = Placement.TransformPoint(FVector2D(Draw->vertices[Index * 2], Draw->vertices[Index * 2 + 1]));
                    const FVector2f UV(Draw->uvs[Index * 2], Draw->uvs[Index * 2 + 1]);
                    Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
                        FVector2f(Position), FVector4f(UV.X, UV.Y, 1, 1), UV, FColor::White));
                    Indices.Add(SlateIndex(I));
                }
                Brush.SetResourceObject(Material);
                auto Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(Brush);
                FSlateDrawElement::MakeCustomVerts(Elements, Layer++, Handle, Vertices, Indices, nullptr, 0, 0, Effect);
                First += Count;
            }
        }
        return Layer;
    }
private:
    TWeakObjectPtr<UCaneWidget> Owner;
    mutable TArray<FSlateVertex> Vertices;
    mutable TArray<SlateIndex> Indices;
    mutable FCaneSlateDraws* Draws = nullptr;
};

UCanePlayer* UCaneWidget::GetPlayer()
{
    if (!Player)
    {
        Player = NewObject<UCanePlayer>(this);
        Player->FrameUpdated.AddDynamic(this, &UCaneWidget::FrameChanged);
        Player->AssetChanged.AddDynamic(this, &UCaneWidget::AssetChanged);
        Player->SetAsset(Asset);
        SetupBounds = Player->GetBounds();
        if (!Animation.IsEmpty()) Player->SetAnimation(0, Animation, Loop);
    }
    return Player;
}
void UCaneWidget::SetAsset(UCaneAsset* NewAsset)
{
    Asset = NewAsset; RenderMaterials.Reset();
    if (Player)
    {
        Player->SetAsset(Asset);
        SetupBounds = Player->GetBounds();
        if (!Animation.IsEmpty()) Player->SetAnimation(0, Animation, Loop);
    }
    else GetPlayer();
    FrameChanged();
}
TSharedRef<SWidget> UCaneWidget::RebuildWidget()
{
    GetPlayer();
    Slate = SNew(SCaneWidget, this);
    return Slate.ToSharedRef();
}
void UCaneWidget::ReleaseSlateResources(bool ReleaseChildren)
{
    Super::ReleaseSlateResources(ReleaseChildren);
    Slate.Reset(); RenderMaterials.Reset();
}
void UCaneWidget::SynchronizeProperties()
{
    Super::SynchronizeProperties();
    if (!Player || Player->GetAsset() != Asset) SetAsset(Asset);
    else if (IsDesignTime())
    {
        Player->SetAnimation(0, Animation, Loop);
        Player->Advance(0);
    }
    FrameChanged();
}
void UCaneWidget::TickAnimation(float Delta)
{
    if (Playing && (!IsDesignTime() || Preview)) GetPlayer()->Advance(Delta);
}
void UCaneWidget::FrameChanged()
{
    if (Slate) Slate->Invalidate(EInvalidateWidgetReason::Paint);
}
void UCaneWidget::AssetChanged()
{
    Asset = Player->GetAsset();
    RenderMaterials.Reset();
    SetupBounds = Player->GetBounds();
}
FCaneAffine UCaneWidget::GetContentTransform(FVector2D Size) const
{
    FCaneAffine Out;
    const FVector2D Extent = SetupBounds.bIsValid ? SetupBounds.GetSize() : FVector2D(1, 1);
    const double Scale = FMath::Min(Size.X / FMath::Max(Extent.X, 1.0), Size.Y / FMath::Max(Extent.Y, 1.0));
    const FVector2D Center = SetupBounds.bIsValid ? SetupBounds.GetCenter() : FVector2D::ZeroVector;
    Out.X = FVector2D(Scale, 0); Out.Y = FVector2D(0, -Scale);
    Out.Origin = FVector2D(Size.X * .5 - Center.X * Scale, Size.Y * .5 + Center.Y * Scale);
    return Out;
}
UMaterialInstanceDynamic* UCaneWidget::DrawMaterial(int32 SlotIndex, int32 Page, int32 Mode, const cane::Draw& Draw, FLinearColor Host)
{
    if (!Asset || !Asset->Textures.IsValidIndex(Page) || !Materials.IsValidIndex(Mode) || !Materials[Mode]) return nullptr;
    const int32 Index = SlotIndex * 4 + Mode;
    if (RenderMaterials.Num() <= Index) RenderMaterials.SetNum(Index + 1);
    auto& Material = RenderMaterials[Index];
    if (!Material || Material->Parent != Materials[Mode]) Material = UMaterialInstanceDynamic::Create(Materials[Mode], this);
    Material->SetTextureParameterValue(TEXT("Page"), Asset->Textures[Page]);
    const auto Light = FromCoreColor(Draw.light), Dark = FromCoreColor(Draw.dark);
    Material->SetVectorParameterValue(TEXT("LightRG"), FLinearColor(Light.R, Light.G, 0, 0));
    Material->SetVectorParameterValue(TEXT("LightBA"), FLinearColor(Light.B, Light.A, 0, 0));
    Material->SetVectorParameterValue(TEXT("DarkRG"), FLinearColor(Dark.R, Dark.G, 0, 0));
    Material->SetVectorParameterValue(TEXT("DarkBA"), FLinearColor(Dark.B, Dark.A, 0, 0));
    Material->SetVectorParameterValue(TEXT("HostRGB"), Host);
    Material->SetScalarParameterValue(TEXT("HostAlpha"), Host.A);
    const auto Settings = Asset->GetTextureSettings(Page);
    Material->SetScalarParameterValue(TEXT("PMA"), Settings.Premultiplied ? 1 : 0);
    Material->SetVectorParameterValue(TEXT("Sampling"), Asset->GetNativeSampling(Page));
    return Material;
}
