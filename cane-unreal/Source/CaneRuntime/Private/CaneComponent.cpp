#include "CaneComponent.h"
#include "CaneColor.h"
#include "CaneSceneProxy.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "SceneInterface.h"

UCaneComponent::UCaneComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    bTickInEditor = true;
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CastShadow = false;
    Pool = MakeShared<FCaneFramePool, ESPMode::ThreadSafe>();
}
UCaneComponent::~UCaneComponent() = default;
UCanePlayer* UCaneComponent::GetPlayer()
{
    if (!Player)
    {
        Player = NewObject<UCanePlayer>(this);
        Player->FrameUpdated.AddDynamic(this, &UCaneComponent::FrameChanged);
        Player->SetAsset(Asset);
        if (!Animation.IsEmpty()) Player->SetAnimation(0, Animation, Loop);
    }
    return Player;
}
void UCaneComponent::SetAsset(UCaneAsset* NewAsset)
{
    Asset = NewAsset;
    RenderMaterials.Reset();
    if (Player)
    {
        Player->SetAsset(Asset);
        if (!Animation.IsEmpty()) Player->SetAnimation(0, Animation, Loop);
    }
    else GetPlayer();
    MarkRenderStateDirty();
}
void UCaneComponent::OnRegister() { Super::OnRegister(); GetPlayer(); FrameChanged(); }
void UCaneComponent::OnUnregister() { Super::OnUnregister(); }
void UCaneComponent::TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(Delta, TickType, TickFunction);
    if (Playing && (GetWorld()->IsGameWorld() || Preview)) GetPlayer()->Advance(Delta);
}
#if WITH_EDITOR
void UCaneComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
    Super::PostEditChangeProperty(Event);
    SetAsset(Asset);
}
#endif
int32 UCaneComponent::GetNumMaterials() const { return 4; }
void UCaneComponent::GetUsedMaterials(TArray<UMaterialInterface*>& Out, bool Debug) const
{
    for (const auto& Material : RenderMaterials) if (Material) Out.Add(Material);
    if (Asset) for (const auto& Material : Asset->SceneMaterials) if (Material) Out.Add(Material);
    Super::GetUsedMaterials(Out, Debug);
}
void UCaneComponent::SyncMaterials()
{
    if (!Asset || !Asset->GetData()) { RenderMaterials.Reset(); return; }
    RenderMaterials.SetNum(Asset->Textures.Num() * 4);
    for (int32 Page = 0; Page < Asset->Textures.Num(); ++Page) for (int32 Mode = 0; Mode < 4; ++Mode)
    {
        UMaterialInterface* Parent = GetMaterial(Mode);
        if (!Parent && Asset->SceneMaterials.IsValidIndex(Mode)) Parent = Asset->SceneMaterials[Mode];
        auto& Material = RenderMaterials[Page * 4 + Mode];
        if (!Parent || !Asset->Textures[Page]) { Material = nullptr; continue; }
        if (!Material || Material->Parent != Parent) Material = UMaterialInstanceDynamic::Create(Parent, this);
        Material->SetTextureParameterValue(TEXT("Page"), Asset->Textures[Page]);
        const auto Settings = Asset->GetTextureSettings(Page);
        Material->SetScalarParameterValue(TEXT("PMA"), Settings.Premultiplied ? 1 : 0);
        Material->SetVectorParameterValue(TEXT("Sampling"), Asset->GetNativeSampling(Page));
    }
}
TUniquePtr<FCaneMeshData> UCaneComponent::BuildFrame()
{
    TUniquePtr<FCaneMeshData> Out;
    if (!Pool->Free.Dequeue(Out)) Out = MakeUnique<FCaneMeshData>();
    Out->Vertices.Reset(); Out->Indices.Reset(); Out->Batches.Reset(); Out->Relevance = FMaterialRelevance();
    SyncMaterials();
    LocalBounds.Init();
    const auto* Skeleton = GetPlayer()->GetSkeleton();
    if (!Skeleton) return Out;
    size_t Order = 0;
    const auto& Slots = Skeleton->frame.applied_order();
    for (const auto* Draw : Skeleton->frame.draws)
    {
        while (Order < Slots.size() && Slots[Order] != Draw->slot) ++Order;
        const int32 MaterialIndex = Draw->texture * 4 + int32(Draw->blend);
        if (!RenderMaterials.IsValidIndex(MaterialIndex) || !RenderMaterials[MaterialIndex]) continue;
        auto* Material = RenderMaterials[MaterialIndex].Get();
        Out->Relevance |= Material->GetRelevance_Concurrent(GetWorld()->Scene->GetShaderPlatform());
        const uint32 Base = Out->Vertices.Num();
        const uint32 First = Out->Indices.Num();
        const auto Light = FromCoreColor(Draw->light), Dark = FromCoreColor(Draw->dark);
        for (size_t I = 0; I < Draw->vertex_count; ++I)
        {
            FDynamicMeshVertex Vertex;
            Vertex.Position = FVector3f(Draw->vertices[I * 2], float(Order) * DepthStep, Draw->vertices[I * 2 + 1]);
            Vertex.SetTangents(FVector3f(1, 0, 0), FVector3f(0, 0, -1), FVector3f(0, 1, 0));
            Vertex.Color = FColor::White;
            Vertex.TextureCoordinate[0] = FVector2f(Draw->uvs[I * 2], Draw->uvs[I * 2 + 1]);
            Vertex.TextureCoordinate[1] = FVector2f(Light.R, Light.G);
            Vertex.TextureCoordinate[2] = FVector2f(Light.B, Light.A);
            Vertex.TextureCoordinate[3] = FVector2f(Dark.R, Dark.G);
            Vertex.TextureCoordinate[4] = FVector2f(Dark.B, Dark.A);
            Out->Vertices.Add(Vertex);
            LocalBounds += FVector(Vertex.Position);
        }
        for (size_t I = 0; I < Draw->index_count; ++I) Out->Indices.Add(Base + Draw->indices[I]);
        const auto* Proxy = Material->GetRenderProxy();
        if (Draw->blend != cane::BlendMode::screen)
        {
            if (!Out->Batches.IsEmpty() && Out->Batches.Last().Material == Proxy)
                Out->Batches.Last().IndexCount += Draw->index_count;
            else Out->Batches.Add({Material->GetRenderProxy(), First, uint32(Draw->index_count)});
        }
        else if (RenderMaterials.IsValidIndex(Draw->texture * 4 + 1) && RenderMaterials[Draw->texture * 4 + 1])
        {
            // Each screen triangle attenuates the destination then adds its source, retaining overlap order.
            auto* Add = RenderMaterials[Draw->texture * 4 + 1]->GetRenderProxy();
            for (uint32 I = 0; I < Draw->index_count; I += 3)
            {
                Out->Batches.Add({Material->GetRenderProxy(), First + I, 3});
                Out->Batches.Add({Add, First + I, 3});
            }
        }
        ++Order;
    }
    if (!LocalBounds.IsValid) LocalBounds = FBox(FVector(-1), FVector(1));
    return Out;
}
void UCaneComponent::FrameChanged()
{
    if (Player && Player->GetAsset() != Asset) { Asset = Player->GetAsset(); RenderMaterials.Reset(); }
    if (!IsRegistered()) return;
    auto Frame = BuildFrame();
    UpdateBounds();
    MarkRenderTransformDirty();
    if (SceneProxy)
    {
        auto* Proxy = static_cast<FCaneSceneProxy*>(SceneProxy);
        ENQUEUE_RENDER_COMMAND(CaneFrame)([Proxy, Frame = MoveTemp(Frame)](FRHICommandListImmediate& RHICmdList) mutable
            { Proxy->Update(RHICmdList, MoveTemp(Frame)); });
    }
    else Pool->Free.Enqueue(MoveTemp(Frame));
}
FPrimitiveSceneProxy* UCaneComponent::CreateSceneProxy() { return new FCaneSceneProxy(*this, BuildFrame(), Pool); }
FBoxSphereBounds UCaneComponent::CalcBounds(const FTransform& Transform) const { return FBoxSphereBounds(LocalBounds).TransformBy(Transform); }
FTransform UCaneComponent::GetBoneWorldTransform(const FString& Bone) const
{
    if (!Player) return GetComponentTransform();
    const auto M = Player->GetBoneTransform(Player->FindBone(Bone));
    FMatrix Matrix(FPlane(M.X.X, 0, M.X.Y, 0), FPlane(0, 1, 0, 0), FPlane(M.Y.X, 0, M.Y.Y, 0), FPlane(M.Origin.X, 0, M.Origin.Y, 1));
    return FTransform(Matrix * GetComponentTransform().ToMatrixWithScale());
}
bool UCaneComponent::SetBoneWorldPosition(const FString& Bone, FVector Position)
{
    if (!Player) return false;
    const int32 Index = Player->FindBone(Bone);
    if (Index < 0) return false;
    auto* Skeleton = Player->GetSkeleton();
    // A driver runs after local animation edits, so the previous frame's parent matrix is stale.
    Skeleton->update_world(0, cane::PhysicsMode::pose);
    const FVector Local = GetComponentTransform().InverseTransformPosition(Position);
    const int Parent = Skeleton->data->parents[Index];
    auto Value = Parent < 0 ? std::optional<cane::Point>(cane::Point{Local.X, Local.Z}) : Skeleton->world_to_local(Parent, Local.X, Local.Z);
    if (!Value) return false;
    if (Parent < 0)
    {
        if (Skeleton->scale_x == 0 || Skeleton->scale_y == 0) return false;
        (*Value)[0] = ((*Value)[0] - Skeleton->x) / Skeleton->scale_x;
        (*Value)[1] = ((*Value)[1] - Skeleton->y) / Skeleton->scale_y;
    }
    Skeleton->pose[Index * 8] = (*Value)[0]; Skeleton->pose[Index * 8 + 1] = (*Value)[1];
    return true;
}
