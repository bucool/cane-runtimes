#include "CaneSceneProxy.h"
#include "CaneComponent.h"
#include "MaterialDomain.h"
#include "MeshBatch.h"
#include "SceneManagement.h"
#include "PrimitiveUniformShaderParametersBuilder.h"

FCaneSceneProxy::FCaneSceneProxy(const UCaneComponent& Component, TUniquePtr<FCaneMeshData> Data, TSharedPtr<FCaneFramePool, ESPMode::ThreadSafe> InPool)
    : FPrimitiveSceneProxy(&Component), Frame(MoveTemp(Data)), Pool(MoveTemp(InPool)), Factory(GetScene().GetFeatureLevel(), "Cane") {}

FCaneSceneProxy::~FCaneSceneProxy()
{
    Factory.ReleaseResource();
    Vertices.PositionVertexBuffer.ReleaseResource();
    Vertices.StaticMeshVertexBuffer.ReleaseResource();
    Vertices.ColorVertexBuffer.ReleaseResource();
    Indices.ReleaseResource();
}
SIZE_T FCaneSceneProxy::GetTypeHash() const { static int Unique; return reinterpret_cast<SIZE_T>(&Unique); }
uint32 FCaneSceneProxy::GetMemoryFootprint() const
{
    return sizeof(*this) + Frame->Vertices.GetAllocatedSize() + Frame->Indices.GetAllocatedSize() + Frame->Batches.GetAllocatedSize();
}
void FCaneSceneProxy::CreateRenderThreadResources(FRHICommandListBase& RHICmdList) { Upload(RHICmdList, nullptr); }
void FCaneSceneProxy::Update(FRHICommandListBase& RHICmdList, TUniquePtr<FCaneMeshData> Next)
{
    Swap(Frame, Next);
    Upload(RHICmdList, Next.Get());
    Pool->Free.Enqueue(MoveTemp(Next));
}

void FCaneSceneProxy::Upload(FRHICommandListBase& RHICmdList, const FCaneMeshData* Previous)
{
    const int32 Count = Frame->Vertices.Num();
    if (!Count || !Frame->Indices.Num()) return;
    const bool Grow = Count > VertexCapacity;
    if (Grow)
    {
        Factory.ReleaseResource();
        Vertices.PositionVertexBuffer.ReleaseResource();
        Vertices.StaticMeshVertexBuffer.ReleaseResource();
        Vertices.ColorVertexBuffer.ReleaseResource();
        VertexCapacity = FMath::RoundUpToPowerOfTwo(Count);
        TArray<FDynamicMeshVertex> Initial = Frame->Vertices;
        Initial.SetNum(VertexCapacity);
        Vertices.StaticMeshVertexBuffer.SetUseFullPrecisionUVs(true);
        Vertices.InitFromDynamicVertex(RHICmdList, &Factory, Initial, 5);
    }
    bool UVChanged = Grow || !Previous || Previous->Vertices.Num() != Count;
    for (int32 I = 0; I < Count; ++I)
    {
        const auto& Value = Frame->Vertices[I];
        Vertices.PositionVertexBuffer.VertexPosition(I) = Value.Position;
        if (!UVChanged && FMemory::Memcmp(Value.TextureCoordinate, Previous->Vertices[I].TextureCoordinate, sizeof(FVector2f) * 5)) UVChanged = true;
    }
    auto& Positions = Vertices.PositionVertexBuffer;
    void* PositionData = RHICmdList.LockBuffer(Positions.VertexBufferRHI, 0, Count * Positions.GetStride(), RLM_WriteOnly);
    FMemory::Memcpy(PositionData, Positions.GetVertexData(), Count * Positions.GetStride());
    RHICmdList.UnlockBuffer(Positions.VertexBufferRHI);
    if (UVChanged)
    {
        auto& UV = Vertices.StaticMeshVertexBuffer;
        for (int32 I = 0; I < Count; ++I) for (int32 J = 0; J < 5; ++J) UV.SetVertexUV(I, J, Frame->Vertices[I].TextureCoordinate[J]);
        void* Data = RHICmdList.LockBuffer(UV.TexCoordVertexBuffer.VertexBufferRHI, 0, UV.GetTexCoordSize(), RLM_WriteOnly);
        FMemory::Memcpy(Data, UV.GetTexCoordData(), UV.GetTexCoordSize());
        RHICmdList.UnlockBuffer(UV.TexCoordVertexBuffer.VertexBufferRHI);
    }
    if (Frame->Indices.Num() > IndexCapacity)
    {
        Indices.ReleaseResource();
        IndexCapacity = FMath::RoundUpToPowerOfTwo(Frame->Indices.Num());
        Indices.Indices = Frame->Indices;
        Indices.Indices.SetNumZeroed(IndexCapacity);
        Indices.InitResource(RHICmdList);
    }
    else if (!Previous || Frame->Indices != Previous->Indices)
    {
        const uint32 Bytes = Frame->Indices.Num() * sizeof(uint32);
        void* Data = RHICmdList.LockBuffer(Indices.IndexBufferRHI, 0, Bytes, RLM_WriteOnly);
        FMemory::Memcpy(Data, Frame->Indices.GetData(), Bytes);
        RHICmdList.UnlockBuffer(Indices.IndexBufferRHI);
    }
}

void FCaneSceneProxy::GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& Family,
    uint32 Visibility, FMeshElementCollector& Collector) const
{
    if (Frame->Vertices.IsEmpty()) return;
    auto& Uniform = Collector.AllocateOneFrameResource<FDynamicPrimitiveUniformBuffer>();
    FPrimitiveUniformShaderParametersBuilder Builder;
    BuildUniformShaderParameters(Builder);
    Uniform.Set(Collector.GetRHICommandList(), Builder);
    for (int32 View = 0; View < Views.Num(); ++View) if (Visibility & (1u << View))
    {
        for (int32 I = 0; I < Frame->Batches.Num(); ++I)
        {
            const auto& Batch = Frame->Batches[I];
            auto& Mesh = Collector.AllocateMesh();
            Mesh.VertexFactory = &Factory;
            Mesh.MaterialRenderProxy = Batch.Material;
            Mesh.ReverseCulling = IsLocalToWorldDeterminantNegative();
            Mesh.Type = PT_TriangleList;
            Mesh.DepthPriorityGroup = SDPG_World;
            Mesh.MeshIdInPrimitive = I;
            Mesh.bCanApplyViewModeOverrides = false;
            auto& Element = Mesh.Elements[0];
            Element.IndexBuffer = &Indices;
            Element.FirstIndex = Batch.FirstIndex;
            Element.NumPrimitives = Batch.IndexCount / 3;
            Element.MinVertexIndex = 0;
            Element.MaxVertexIndex = Frame->Vertices.Num() - 1;
            Element.PrimitiveUniformBufferResource = &Uniform.UniformBuffer;
            Collector.AddMesh(View, Mesh);
        }
    }
}
FPrimitiveViewRelevance FCaneSceneProxy::GetViewRelevance(const FSceneView* View) const
{
    FPrimitiveViewRelevance Out;
    Out.bDrawRelevance = IsShown(View);
    Out.bDynamicRelevance = true;
    Out.bRenderInMainPass = ShouldRenderInMainPass();
    Out.bShadowRelevance = IsShadowCast(View);
    Out.bRenderCustomDepth = ShouldRenderCustomDepth();
    Out.bUsesLightingChannels = GetLightingChannelMask() != GetDefaultLightingChannelMask();
    Frame->Relevance.SetPrimitiveViewRelevance(Out);
    // Masked base passes can rely on the depth written by Unreal's velocity pass.
    Out.bVelocityRelevance = DrawsVelocity() && Out.bOpaque && Out.bRenderInMainPass;
    return Out;
}
