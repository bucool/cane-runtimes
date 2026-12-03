#include "CaneMount.h"
#include "CaneComponent.h"
#include "CaneColor.h"
#include "GameFramework/Actor.h"

UCaneMount::UCaneMount()
{
    PrimaryComponentTick.bCanEverTick = true;
    bTickInEditor = true;
}
void UCaneMount::SetSource(UCaneComponent* Component)
{
    if (Source)
    {
        Source->GetPlayer()->FrameUpdated.RemoveDynamic(this, &UCaneMount::UpdateMount);
        RemoveTickPrerequisiteComponent(Source);
    }
    Source = Component;
    if (Source && IsRegistered())
    {
        AddTickPrerequisiteComponent(Source);
        Source->GetPlayer()->FrameUpdated.AddUniqueDynamic(this, &UCaneMount::UpdateMount);
        UpdateMount();
    }
}
void UCaneMount::OnRegister()
{
    Super::OnRegister();
    SetSource(Source ? Source.Get() : GetOwner()->FindComponentByClass<UCaneComponent>());
}
void UCaneMount::OnUnregister()
{
    if (Source) Source->GetPlayer()->FrameUpdated.RemoveDynamic(this, &UCaneMount::UpdateMount);
    Super::OnUnregister();
}
void UCaneMount::TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(Delta, TickType, TickFunction);
    UpdateMount();
}
void UCaneMount::UpdateMount()
{
    if (!Source) return;
    auto* Player = Source->GetPlayer();
    const auto* Skeleton = Player->GetSkeleton();
    if (!Skeleton) { if (FollowVisibility) SetVisibility(false, true); return; }
    const int32 Slot = UseSlot ? Player->FindSlot(Target) : -1;
    const int32 Bone = UseSlot ? (Slot >= 0 ? Skeleton->data->appearance.slots[Slot].bone : -1) : Player->FindBone(Target);
    if (Bone < 0) { if (FollowVisibility) SetVisibility(false, true); return; }
    const auto Pose = Player->GetBoneTransform(Bone);
    float Depth = 0;
    bool Visible = Skeleton->active_bones[Bone] != 0;
    SlotColor = FLinearColor::White;
    if (Slot >= 0)
    {
        Visible = Visible && Skeleton->frame.slots[Slot].attachment >= 0 && Skeleton->frame.active[Slot] != 0;
        const auto Tint = Skeleton->slot_color(Slot);
        SlotColor = FromCoreColor(Tint);
        const auto& Order = Skeleton->frame.applied_order();
        auto Found = std::find(Order.begin(), Order.end(), Slot);
        Depth = (float(Found - Order.begin()) + .5f) * Source->DepthStep;
    }
    FMatrix Matrix(FPlane(Pose.X.X, 0, Pose.X.Y, 0), FPlane(0, 1, 0, 0), FPlane(Pose.Y.X, 0, Pose.Y.Y, 0), FPlane(Pose.Origin.X, Depth, Pose.Origin.Y, 1));
    SetWorldTransform(Offset * FTransform(Matrix * Source->GetComponentTransform().ToMatrixWithScale()));
    if (FollowVisibility) SetVisibility(Visible && Source->ShouldRender() && SlotColor.A > 0, true);
}

void UCaneBoneDriver::SetSource(UCaneComponent* Component)
{
    if (Source) Source->GetPlayer()->BeforeWorld.RemoveDynamic(this, &UCaneBoneDriver::BeforeWorld);
    Source = Component;
    if (Source && IsRegistered()) Source->GetPlayer()->BeforeWorld.AddUniqueDynamic(this, &UCaneBoneDriver::BeforeWorld);
}
void UCaneBoneDriver::OnRegister()
{
    Super::OnRegister();
    SetSource(Source ? Source.Get() : GetOwner()->FindComponentByClass<UCaneComponent>());
}
void UCaneBoneDriver::OnUnregister()
{
    if (Source) Source->GetPlayer()->BeforeWorld.RemoveDynamic(this, &UCaneBoneDriver::BeforeWorld);
    Super::OnUnregister();
}
void UCaneBoneDriver::BeforeWorld() { if (Source) Source->SetBoneWorldPosition(Bone, GetComponentLocation()); }
