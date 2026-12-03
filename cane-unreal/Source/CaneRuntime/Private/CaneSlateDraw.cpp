#include "CaneSlateDraw.h"
#include "CaneColor.h"
#include "CaneWidget.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "GlobalShader.h"
#include "ShaderParameterStruct.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "PipelineStateCache.h"
#include "RHIStaticStates.h"
#include "RenderUtils.h"
#include "CommonRenderResources.h"

namespace
{
struct FVertex { FVector2f Position, UV; };
class FDeclaration : public FRenderResource
{
public:
    FVertexDeclarationRHIRef RHI;
    virtual void InitRHI(FRHICommandListBase&) override
    {
        FVertexDeclarationElementList Elements;
        Elements.Add(FVertexElement(0, 0, VET_Float2, 0, sizeof(FVertex)));
        Elements.Add(FVertexElement(0, sizeof(FVector2f), VET_Float2, 1, sizeof(FVertex)));
        RHI = RHICreateVertexDeclaration(Elements);
    }
    virtual void ReleaseRHI() override { RHI.SafeRelease(); }
};
TGlobalResource<FDeclaration> Declaration;

class FCaneSlateVS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FCaneSlateVS);
    SHADER_USE_PARAMETER_STRUCT(FCaneSlateVS, FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
        SHADER_PARAMETER(FMatrix44f, Projection)
        SHADER_PARAMETER(FVector2f, Offset)
    END_SHADER_PARAMETER_STRUCT()
};
class FCaneSlatePS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FCaneSlatePS);
    SHADER_USE_PARAMETER_STRUCT(FCaneSlatePS, FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
        SHADER_PARAMETER_TEXTURE(Texture2D, Page)
        SHADER_PARAMETER_SAMPLER(SamplerState, PageSampler)
        SHADER_PARAMETER(FVector4f, Light)
        SHADER_PARAMETER(FVector4f, Dark)
        SHADER_PARAMETER(FVector4f, Host)
        SHADER_PARAMETER(float, PMA)
        SHADER_PARAMETER(FVector4f, Sampling)
    END_SHADER_PARAMETER_STRUCT()
};
IMPLEMENT_GLOBAL_SHADER(FCaneSlateVS, "/Plugin/Cane/Private/CaneSlate.usf", "MainVS", SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FCaneSlatePS, "/Plugin/Cane/Private/CaneSlate.usf", "MainPS", SF_Pixel);

class FCaneTargetVS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FCaneTargetVS);
    SHADER_USE_PARAMETER_STRUCT(FCaneTargetVS, FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters, ) END_SHADER_PARAMETER_STRUCT()
};
class FCaneTargetPS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FCaneTargetPS);
    SHADER_USE_PARAMETER_STRUCT(FCaneTargetPS, FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D, TargetInput)
        SHADER_PARAMETER(float, Encode)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()
};
IMPLEMENT_GLOBAL_SHADER(FCaneTargetVS, "/Plugin/Cane/Private/CaneSlate.usf", "TargetVS", SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FCaneTargetPS, "/Plugin/Cane/Private/CaneSlate.usf", "TargetPS", SF_Pixel);

void Transfer(FRDGBuilder& Graph, FRDGTextureRef Source, FRDGTextureRef Target, FIntRect Rect, bool Encode)
{
    auto* Params = Graph.AllocParameters<FCaneTargetPS::FParameters>();
    Params->TargetInput = Source; Params->Encode = Encode ? 1 : 0;
    Params->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ELoad);
    Graph.AddPass(RDG_EVENT_NAME("Cane.UI.Transfer"), Params, ERDGPassFlags::Raster,
        [Params, Target, Rect](FRHICommandList& Cmd)
    {
        TShaderMapRef<FCaneTargetVS> VS(GetGlobalShaderMap(GMaxRHIFeatureLevel));
        TShaderMapRef<FCaneTargetPS> PS(GetGlobalShaderMap(GMaxRHIFeatureLevel));
        FGraphicsPipelineStateInitializer State;
        Cmd.ApplyCachedRenderTargets(State);
        State.BoundShaderState.VertexDeclarationRHI = GEmptyVertexDeclaration.VertexDeclarationRHI;
        State.BoundShaderState.VertexShaderRHI = VS.GetVertexShader();
        State.BoundShaderState.PixelShaderRHI = PS.GetPixelShader();
        State.PrimitiveType = PT_TriangleList;
        State.BlendState = TStaticBlendState<>::GetRHI();
        State.RasterizerState = TStaticRasterizerState<FM_Solid, CM_None>::GetRHI();
        State.DepthStencilState = TStaticDepthStencilState<false, CF_Always>::GetRHI();
        SetGraphicsPipelineState(Cmd, State, 0);
        Cmd.SetViewport(0, 0, 0, Target->Desc.Extent.X, Target->Desc.Extent.Y, 1);
        Cmd.SetScissorRect(true, Rect.Min.X, Rect.Min.Y, Rect.Max.X, Rect.Max.Y);
        SetShaderParameters(Cmd, PS, PS.GetPixelShader(), *Params);
        Cmd.DrawPrimitive(0, 1, 1);
        Cmd.SetScissorRect(false, 0, 0, 0, 0);
    });
}

BEGIN_SHADER_PARAMETER_STRUCT(FPass, )
    RDG_BUFFER_ACCESS(Vertices, ERHIAccess::VertexOrIndexBuffer)
    RDG_BUFFER_ACCESS(Indices, ERHIAccess::VertexOrIndexBuffer)
    RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

struct FBatch
{
    FTextureRHIRef Texture;
    FSamplerStateInitializerRHI Sampler;
    FVector4f Light, Dark, Sampling;
    float PMA = 0;
    int32 Mode = 0;
    uint32 First = 0, Count = 0;
};
FRHIBlendState* Blend(int32 Mode)
{
    switch (Mode)
    {
        case 1: return TStaticBlendState<CW_RGBA, BO_Add, BF_One, BF_One, BO_Add, BF_One, BF_One>::GetRHI();
        case 2: return TStaticBlendState<CW_RGBA, BO_Add, BF_DestColor, BF_InverseSourceAlpha, BO_Add, BF_One, BF_InverseSourceAlpha>::GetRHI();
        case 3: return TStaticBlendState<CW_RGBA, BO_Add, BF_One, BF_InverseSourceColor, BO_Add, BF_One, BF_InverseSourceAlpha>::GetRHI();
        default: return TStaticBlendState<CW_RGBA, BO_Add, BF_One, BF_InverseSourceAlpha, BO_Add, BF_One, BF_InverseSourceAlpha>::GetRHI();
    }
}
class FDraw final : public ICustomSlateElement, public TSharedFromThis<FDraw, ESPMode::ThreadSafe>
{
public:
    TArray<FVertex> Vertices;
    TArray<uint32> Indices;
    TArray<FBatch> Batches;
    FVector4f Host;
    bool LinearTarget = false;
    virtual void Draw_RenderThread(FRDGBuilder& Graph, const FDrawPassInputs& Inputs) override
    {
        if (Indices.IsEmpty()) return;
        FRDGTextureRef Target = Inputs.OutputTexture;
        const bool SRGB = !LinearTarget && !Inputs.bOutputIsHDRDisplay &&
            (Target->Desc.Format == PF_B8G8R8A8 || Target->Desc.Format == PF_R8G8B8A8 || Target->Desc.Format == PF_A2B10G10R10) &&
            !EnumHasAnyFlags(Target->Desc.Flags, TexCreate_SRGB);
        FIntRect Rect(0, 0, Target->Desc.Extent.X, Target->Desc.Extent.Y);
        if (SRGB)
        {
            FVector2f Min(FLT_MAX), Max(-FLT_MAX);
            for (const auto& V : Vertices) { Min = Min.ComponentMin(V.Position); Max = Max.ComponentMax(V.Position); }
            Rect.Clip(FIntRect(FMath::FloorToInt(Min.X + Inputs.ElementsOffset.X), FMath::FloorToInt(Min.Y + Inputs.ElementsOffset.Y),
                FMath::CeilToInt(Max.X + Inputs.ElementsOffset.X), FMath::CeilToInt(Max.Y + Inputs.ElementsOffset.Y)));
            if (Rect.IsEmpty()) return;
            auto Desc = FRDGTextureDesc::Create2D(Target->Desc.Extent, PF_FloatRGBA, FClearValueBinding::None, TexCreate_RenderTargetable | TexCreate_ShaderResource);
            Target = Graph.CreateTexture(Desc, TEXT("Cane.UI.Linear"));
            Transfer(Graph, Inputs.OutputTexture, Target, Rect, false);
        }
        auto VertexDesc = FRDGBufferDesc::CreateBufferDesc(sizeof(FVertex), Vertices.Num()); VertexDesc.Usage |= BUF_VertexBuffer;
        auto IndexDesc = FRDGBufferDesc::CreateBufferDesc(sizeof(uint32), Indices.Num()); IndexDesc.Usage |= BUF_IndexBuffer;
        auto* Pass = Graph.AllocParameters<FPass>();
        Pass->Vertices = Graph.CreateBuffer(VertexDesc, TEXT("Cane.UI.Vertices"));
        Pass->Indices = Graph.CreateBuffer(IndexDesc, TEXT("Cane.UI.Indices"));
        Graph.QueueBufferUpload(Pass->Vertices, Vertices.GetData(), Vertices.Num() * sizeof(FVertex));
        Graph.QueueBufferUpload(Pass->Indices, Indices.GetData(), Indices.Num() * sizeof(uint32));
        Pass->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ELoad);
        Graph.AddPass(RDG_EVENT_NAME("Cane.UI"), Pass, ERDGPassFlags::Raster,
            [Self = AsShared(), Pass, Inputs](FRHICommandList& Cmd)
        {
            TShaderMapRef<FCaneSlateVS> VS(GetGlobalShaderMap(GMaxRHIFeatureLevel));
            TShaderMapRef<FCaneSlatePS> PS(GetGlobalShaderMap(GMaxRHIFeatureLevel));
            FGraphicsPipelineStateInitializer State;
            Cmd.ApplyCachedRenderTargets(State);
            State.BoundShaderState.VertexDeclarationRHI = Declaration.RHI;
            State.BoundShaderState.VertexShaderRHI = VS.GetVertexShader();
            State.BoundShaderState.PixelShaderRHI = PS.GetPixelShader();
            State.PrimitiveType = PT_TriangleList;
            State.RasterizerState = TStaticRasterizerState<FM_Solid, CM_None>::GetRHI();
            State.DepthStencilState = TStaticDepthStencilState<false, CF_Always>::GetRHI();
            const auto Size = Inputs.OutputTexture->Desc.Extent;
            Cmd.SetViewport(0, 0, 0, Size.X, Size.Y, 1);
            Cmd.SetScissorRect(false, 0, 0, 0, 0);
            FCaneSlateVS::FParameters VertexParameters;
            VertexParameters.Projection = Inputs.ElementsMatrix; VertexParameters.Offset = Inputs.ElementsOffset;
            for (const auto& Batch : Self->Batches)
            {
                State.BlendState = Blend(Batch.Mode);
                SetGraphicsPipelineState(Cmd, State, 0);
                Cmd.SetStreamSource(0, Pass->Vertices->GetRHI(), 0);
                SetShaderParameters(Cmd, VS, VS.GetVertexShader(), VertexParameters);
                FCaneSlatePS::FParameters PixelParameters;
                PixelParameters.Page = Batch.Texture; PixelParameters.PageSampler = RHICreateSamplerState(Batch.Sampler);
                PixelParameters.Light = Batch.Light; PixelParameters.Dark = Batch.Dark;
                PixelParameters.Host = Self->Host; PixelParameters.PMA = Batch.PMA; PixelParameters.Sampling = Batch.Sampling;
                SetShaderParameters(Cmd, PS, PS.GetPixelShader(), PixelParameters);
                Cmd.DrawIndexedPrimitive(Pass->Indices->GetRHI(), 0, 0, Self->Vertices.Num(), Batch.First, Batch.Count / 3, 1);
            }
        });
        if (SRGB) Transfer(Graph, Target, Inputs.OutputTexture, Rect, true);
    }
};
}

TSharedPtr<ICustomSlateElement, ESPMode::ThreadSafe> MakeCaneSlateDraw(UCaneWidget& Widget,
    const FGeometry& Geometry, const TOptional<FSlateClippingState>& Clip, FLinearColor Host, const cane::Draw* OnlyDraw)
{
    auto Out = MakeShared<FDraw, ESPMode::ThreadSafe>();
    Out->Host = FVector4f(Host.R, Host.G, Host.B, Host.A);
    Out->LinearTarget = Widget.LinearTarget;
    const auto* Skeleton = Widget.GetPlayer()->GetSkeleton();
    if (!Skeleton || !Widget.Asset) return Out;
    const auto Placement = Widget.GetContentTransform(Geometry.GetLocalSize());
    TArray<FSlateClippingZone> Zones;
    if (Clip) { if (Clip->ScissorRect) Zones.Add(*Clip->ScissorRect); else Zones = Clip->StencilQuads; }
    cane::Clipper Clipper;
    cane::MeshBuffer Mesh, Clipped;
    for (const auto* Draw : Skeleton->frame.draws)
    {
        if (OnlyDraw && Draw != OnlyDraw) continue;
        if (!Widget.Asset->Textures.IsValidIndex(Draw->texture)) continue;
        const auto* Texture = Widget.Asset->Textures[Draw->texture].Get();
        if (!Texture || !Texture->GetResource() || !Texture->GetResource()->TextureRHI) continue;
        Mesh.clear(); Mesh.vertices.reserve(Draw->vertex_count * 2);
        for (size_t I = 0; I < Draw->vertex_count; ++I)
        {
            const FVector2D Local = Placement.TransformPoint(FVector2D(Draw->vertices[I * 2], Draw->vertices[I * 2 + 1]));
            const auto Position = TransformPoint(Geometry.GetAccumulatedRenderTransform(), FVector2f(Local));
            Mesh.vertices.push_back(Position.X); Mesh.vertices.push_back(Position.Y);
        }
        Mesh.uvs.assign(Draw->uvs, Draw->uvs + Draw->vertex_count * 2);
        Mesh.indices.assign(Draw->indices, Draw->indices + Draw->index_count);
        for (const auto& Zone : Zones)
        {
            const float Boundary[] = {Zone.TopLeft.X, Zone.TopLeft.Y, Zone.TopRight.X, Zone.TopRight.Y,
                Zone.BottomRight.X, Zone.BottomRight.Y, Zone.BottomLeft.X, Zone.BottomLeft.Y};
            Clipper.start(Boundary, 4, -1, true);
            Clipper.clip(Mesh.vertices.data(), Mesh.uvs.data(), Mesh.indices.data(), Mesh.indices.size(), Clipped);
            std::swap(Mesh, Clipped);
        }
        const uint32 Base = Out->Vertices.Num();
        FBatch Batch;
        Batch.Texture = Texture->GetResource()->TextureRHI;
        const auto Light = FromCoreColor(Draw->light), Dark = FromCoreColor(Draw->dark);
        Batch.Light = FVector4f(Light.R, Light.G, Light.B, Light.A);
        Batch.Dark = FVector4f(Dark.R, Dark.G, Dark.B, Dark.A);
        Batch.First = Out->Indices.Num(); Batch.Count = Mesh.indices.size(); Batch.Mode = int32(Draw->blend);
        const auto Settings = Widget.Asset->GetTextureSettings(Draw->texture);
        const auto Sampling = Settings.Sampling();
        Batch.PMA = Settings.Premultiplied ? 1 : 0;
        Batch.Sampling = FVector4f(Sampling.R, Sampling.G, Sampling.B, Sampling.A);
        auto Address = [](ECaneWrap Wrap) { return Wrap == ECaneWrap::Repeat ? AM_Wrap : Wrap == ECaneWrap::Mirror ? AM_Mirror : AM_Clamp; };
        Batch.Sampler = FSamplerStateInitializerRHI(Settings.MagFilter == ECaneFilter::Nearest ? SF_Point : SF_Bilinear,
            Address(Settings.WrapU), Address(Settings.WrapV), AM_Clamp);
        for (size_t I = 0; I < Mesh.vertices.size(); I += 2) Out->Vertices.Add({ FVector2f(Mesh.vertices[I], Mesh.vertices[I + 1]), FVector2f(Mesh.uvs[I], Mesh.uvs[I + 1]) });
        for (auto Index : Mesh.indices) Out->Indices.Add(Base + Index);
        if (Batch.Count) Out->Batches.Add(MoveTemp(Batch));
    }
    return Out;
}
