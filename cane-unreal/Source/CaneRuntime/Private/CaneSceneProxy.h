#pragma once

#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "DynamicMeshBuilder.h"
#include "PrimitiveSceneProxy.h"
#include "StaticMeshResources.h"

struct FCaneMeshBatch
{
    FMaterialRenderProxy* Material = nullptr;
    uint32 FirstIndex = 0, IndexCount = 0;
};
struct FCaneMeshData
{
    TArray<FDynamicMeshVertex> Vertices;
    TArray<uint32> Indices;
    TArray<FCaneMeshBatch> Batches;
    FMaterialRelevance Relevance;
};
struct FCaneFramePool
{
    TQueue<TUniquePtr<FCaneMeshData>, EQueueMode::Mpsc> Free;
};

class FCaneSceneProxy final : public FPrimitiveSceneProxy
{
public:
    FCaneSceneProxy(const class UCaneComponent& Component, TUniquePtr<FCaneMeshData> Data, TSharedPtr<FCaneFramePool, ESPMode::ThreadSafe> Pool);
    virtual ~FCaneSceneProxy() override;
    virtual void CreateRenderThreadResources(FRHICommandListBase& RHICmdList) override;
    void Update(FRHICommandListBase& RHICmdList, TUniquePtr<FCaneMeshData> Next);
    virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& Family, uint32 Visibility, FMeshElementCollector& Collector) const override;
    virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override;
    virtual uint32 GetMemoryFootprint() const override;
    virtual SIZE_T GetTypeHash() const override;
private:
    TUniquePtr<FCaneMeshData> Frame;
    TSharedPtr<FCaneFramePool, ESPMode::ThreadSafe> Pool;
    FStaticMeshVertexBuffers Vertices;
    FDynamicMeshIndexBuffer32 Indices;
    FLocalVertexFactory Factory;
    int32 VertexCapacity = 0, IndexCapacity = 0;
    void Upload(FRHICommandListBase& RHICmdList, const FCaneMeshData* Previous);
};
