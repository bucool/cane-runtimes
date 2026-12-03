#include "CanePlayer.h"
#include "CaneColor.h"

namespace
{
template<class T> TArray<T> Copy(const T* Values, size_t Count)
{
    TArray<T> Out;
    if (Count) Out.Append(Values, int32(Count));
    return Out;
}
}

UCanePlayer::UCanePlayer() : State(std::make_unique<cane::AnimationState>()) {}
UCanePlayer::~UCanePlayer() = default;

void UCanePlayer::SetAsset(UCaneAsset* InAsset)
{
    ++Generation;
    if (Asset) Asset->Changed.RemoveAll(this);
    Asset = InAsset;
    if (Asset) Asset->Changed.AddUObject(this, &UCanePlayer::ResourceChanged);
    Data = Asset ? Asset->GetData() : nullptr;
    Skeleton = Data ? std::make_unique<cane::Skeleton>(Data->data) : nullptr;
    State = std::make_unique<cane::AnimationState>();
    Handles.Reset();
    if (Skeleton) { Skeleton->update_world(); Skeleton->update_geometry(); }
    AssetChanged.Broadcast();
    FrameUpdated.Broadcast();
}

void UCanePlayer::ResourceChanged(bool DataChanged)
{
    if (DataChanged) SetAsset(Asset);
    else FrameUpdated.Broadcast();
}

UCaneTrackEntry* UCanePlayer::Wrap(const std::shared_ptr<cane::TrackEntry>& Entry)
{
    if (!Entry) return nullptr;
    auto& Handle = Handles.FindOrAdd(reinterpret_cast<uint64>(Entry.get()));
    if (!Handle) { Handle = NewObject<UCaneTrackEntry>(this); Handle->Entry = Entry; }
    return Handle;
}

std::shared_ptr<const cane::Animation> UCanePlayer::FindAnimation(const FString& Name) const
{
    if (!Data || Name.IsEmpty()) return {};
    const auto Found = Data->data->animation_names.find(TCHAR_TO_UTF8(*Name));
    return Found == Data->data->animation_names.end() ? nullptr : Data->data->animations[Found->second];
}
UCaneTrackEntry* UCanePlayer::SetAnimation(int32 Track, const FString& Name, bool Loop, double Mix)
{
    const auto Animation = FindAnimation(Name);
    return Track < 0 || !Skeleton || (!Name.IsEmpty() && !Animation) ? nullptr : Wrap(State->set(Track, Animation, Loop, Mix));
}
UCaneTrackEntry* UCanePlayer::AddAnimation(int32 Track, const FString& Name, bool Loop, double Delay, double Mix)
{
    const auto Animation = FindAnimation(Name);
    return Track < 0 || !Skeleton || (!Name.IsEmpty() && !Animation) ? nullptr : Wrap(State->add(Track, Animation, Loop, Delay, Mix));
}
UCaneTrackEntry* UCanePlayer::GetCurrent(int32 Track) { return Track < 0 ? nullptr : Wrap(State->current(Track)); }
TArray<UCaneTrackEntry*> UCanePlayer::GetQueued(int32 Track)
{
    TArray<UCaneTrackEntry*> Out;
    if (Track >= 0) for (const auto& Item : State->queued(Track)) Out.Add(Wrap(Item.entry));
    return Out;
}
bool UCanePlayer::RemoveQueued(int32 Track, int32 Index) { return Track >= 0 && Index >= 0 && State->remove_queued(Track, Index); }
void UCanePlayer::ClearTrack(int32 Track) { if (Track >= 0) State->clear(Track); }
void UCanePlayer::ClearTracks() { for (size_t I = 0; I < State->track_count(); ++I) State->clear(I); }
void UCanePlayer::SetSpeed(double Speed) { State->speed = Speed; }
double UCanePlayer::GetSpeed() const { return State->speed; }
void UCanePlayer::SetupPose() { if (Skeleton) { Skeleton->setup_pose(); Refresh(); } }

void UCanePlayer::Advance(double Delta, ECanePhysicsMode Physics)
{
    if (!Skeleton || Advancing) return;
    TGuardValue<bool> Guard(Advancing, true);
    const auto Evaluated = Generation;
    State->update(Delta);
    State->apply(*Skeleton);
    BeforeWorld.Broadcast();
    if (Evaluated != Generation) return;
    if (Physics == ECanePhysicsMode::Automatic) Skeleton->update_world(Delta);
    else Skeleton->update_world(Delta, static_cast<cane::PhysicsMode>(int(Physics) - 1));
    Skeleton->update_geometry();
    Events.clear();
    Events.swap(State->events);
    FrameUpdated.Broadcast();
    if (Evaluated != Generation) { Events.clear(); return; }
    for (const auto& Item : Events)
    {
        FCaneEvent Event;
        Event.Type = static_cast<ECaneEventType>(Item.type); Event.Track = Item.track; Event.Entry = Wrap(Item.entry);
        if (const auto* Key = Item.key)
        {
            Event.Name = UTF8_TO_TCHAR(Key->name.c_str()); Event.Time = Key->time; Event.Integer = Key->integer;
            Event.Number = Key->number; Event.Text = UTF8_TO_TCHAR(Key->text.c_str()); Event.Audio = UTF8_TO_TCHAR(Key->audio.c_str());
            Event.Volume = Key->volume; Event.Balance = Key->balance;
        }
        AnimationEvent.Broadcast(Event);
        if (Evaluated != Generation) break;
        Event.Entry->AnimationEvent.Broadcast(Event);
        if (Evaluated != Generation) break;
        if (Item.type == cane::EventType::dispose) Handles.Remove(reinterpret_cast<uint64>(Item.entry.get()));
    }
    Events.clear();
}
void UCanePlayer::Refresh()
{
    if (!Skeleton || Advancing) return;
    TGuardValue<bool> Guard(Advancing, true);
    Skeleton->update_world(0, cane::PhysicsMode::pose);
    Skeleton->update_geometry();
    FrameUpdated.Broadcast();
}

bool UCanePlayer::ValidBone(int32 Bone) const { return Skeleton && Bone >= 0 && size_t(Bone) < Data->data->parents.size(); }
bool UCanePlayer::ValidSlot(int32 Slot) const { return Skeleton && Slot >= 0 && size_t(Slot) < Skeleton->frame.slots.size(); }
int32 UCanePlayer::ConstraintSize(int32 Constraint) const
{
    if (!Skeleton || Constraint < 0 || size_t(Constraint) >= Data->data->constraints.size()) return 0;
    const auto& Offsets = Data->data->constraint_offsets;
    return (size_t(Constraint + 1) < Offsets.size() ? Offsets[Constraint + 1] : Data->data->slot_offset) - Offsets[Constraint];
}
int32 UCanePlayer::FindBone(const FString& Name) const
{
    if (!Data) return -1;
    const auto Found = Data->data->bone_names.find(TCHAR_TO_UTF8(*Name));
    return Found == Data->data->bone_names.end() ? -1 : Found->second;
}
int32 UCanePlayer::FindSlot(const FString& Name) const
{
    if (Data) for (size_t I = 0; I < Data->data->appearance.slots.size(); ++I)
        if (Name.Equals(UTF8_TO_TCHAR(Data->data->appearance.slots[I].name.c_str()), ESearchCase::CaseSensitive)) return int32(I);
    return -1;
}
int32 UCanePlayer::FindConstraint(const FString& Name) const
{
    if (Data) for (size_t I = 0; I < Data->constraint_ids.size(); ++I)
        if (Name.Equals(UTF8_TO_TCHAR(Data->constraint_ids[I].c_str()), ESearchCase::CaseSensitive)) return int32(I);
    return -1;
}
int32 UCanePlayer::FindAttachment(const FString& Name) const
{
    if (Skeleton) for (size_t I = 0; I < Skeleton->frame.attachments.size(); ++I)
        if (Name.Equals(UTF8_TO_TCHAR(Skeleton->frame.attachments[I]->name.c_str()), ESearchCase::CaseSensitive)) return int32(I);
    return -1;
}
int32 UCanePlayer::FindAttachmentKey(int32 Slot, const FString& Name) const
{
    if (Data) for (size_t I = 0; I < Data->data->appearance.keys.size(); ++I)
        if (Data->data->appearance.keys[I].slot == Slot && Name.Equals(UTF8_TO_TCHAR(Data->data->appearance.keys[I].name.c_str()), ESearchCase::CaseSensitive)) return int32(I);
    return -1;
}
TArray<double> UCanePlayer::GetPose() const { return Skeleton ? Copy(Skeleton->pose.data(), Skeleton->pose.size()) : TArray<double>(); }
bool UCanePlayer::SetPose(const TArray<double>& Pose)
{
    if (!Skeleton || size_t(Pose.Num()) != Skeleton->pose.size()) return false;
    std::copy_n(Pose.GetData(), Pose.Num(), Skeleton->pose.data()); return true;
}
TArray<double> UCanePlayer::GetBonePose(int32 Bone) const { return ValidBone(Bone) ? Copy(Skeleton->pose.data() + Bone * 8, 8) : TArray<double>(); }
bool UCanePlayer::SetBonePose(int32 Bone, const TArray<double>& Pose)
{
    if (!ValidBone(Bone) || Pose.Num() != 8) return false;
    std::copy_n(Pose.GetData(), 8, Skeleton->pose.data() + Bone * 8); return true;
}
FCaneAffine UCanePlayer::GetBoneTransform(int32 Bone) const
{
    FCaneAffine Out;
    if (ValidBone(Bone))
    {
        const auto* M = Skeleton->world.data() + Bone * 6;
        Out.X = FVector2D(M[0], M[1]); Out.Y = FVector2D(M[2], M[3]); Out.Origin = FVector2D(M[4], M[5]);
    }
    return Out;
}
TArray<double> UCanePlayer::GetConstraintPose(int32 Constraint) const
{
    const int32 Count = ConstraintSize(Constraint);
    return Count ? Copy(Skeleton->pose.data() + Data->data->constraint_offsets[Constraint], Count) : TArray<double>();
}
bool UCanePlayer::SetConstraintPose(int32 Constraint, const TArray<double>& Pose)
{
    const int32 Count = ConstraintSize(Constraint);
    if (!Count || Pose.Num() != Count) return false;
    std::copy_n(Pose.GetData(), Count, Skeleton->pose.data() + Data->data->constraint_offsets[Constraint]); return true;
}
bool UCanePlayer::SetSkins(const TArray<FCaneSkin>& Skins)
{
    if (!Skeleton) return false;
    std::vector<cane::Skin> Values;
    for (const auto& Item : Skins)
    {
        cane::Skin Skin;
        if (!Item.Name.IsEmpty())
        {
            auto It = std::find_if(Data->data->appearance.skins.begin(), Data->data->appearance.skins.end(),
                [&](const auto& S) { return Item.Name.Equals(UTF8_TO_TCHAR(S.name.c_str()), ESearchCase::CaseSensitive); });
            if (It == Data->data->appearance.skins.end()) return false;
            Skin = *It;
        }
        for (const auto& Binding : Item.Bindings)
        {
            if (Binding.Key < 0 || size_t(Binding.Key) >= Data->data->appearance.keys.size() || Binding.Value < -1 ||
                (Binding.Value >= 0 && size_t(Binding.Value) >= Skeleton->frame.attachments.size())) return false;
            Skin.bindings.emplace_back(Binding.Key, Binding.Value);
        }
        for (int32 Bone : Item.Bones) { if (!ValidBone(Bone)) return false; Skin.bones.push_back(Bone); }
        for (int32 Constraint : Item.Constraints) { if (!ConstraintSize(Constraint)) return false; Skin.constraints.push_back(Constraint); }
        Values.push_back(std::move(Skin));
    }
    Skeleton->set_skins(std::move(Values)); return true;
}
bool UCanePlayer::SetAttachment(int32 Slot, int32 Attachment)
{
    if (!ValidSlot(Slot) || Attachment < -2 || (Attachment >= 0 && size_t(Attachment) >= Skeleton->frame.attachments.size())) return false;
    Skeleton->frame.set_attachment(Slot, Attachment); return true;
}
bool UCanePlayer::SetSlotColor(int32 Slot, FLinearColor Value)
{
    if (!ValidSlot(Slot)) return false;
    auto* P = Skeleton->pose.data() + Data->data->slot_offset + Slot * 8 + 1;
    const auto Color = ToCoreColor(Value); std::copy(Color.begin(), Color.end(), P); return true;
}
bool UCanePlayer::SetSlotDark(int32 Slot, FLinearColor Value)
{
    if (!ValidSlot(Slot)) return false;
    auto* P = Skeleton->pose.data() + Data->data->slot_offset + Slot * 8 + 5;
    const auto Color = ToCoreColor(Value); std::copy_n(Color.begin(), 3, P); return true;
}
FLinearColor UCanePlayer::GetSlotColor(int32 Slot) const
{
    if (!ValidSlot(Slot)) return FLinearColor::White;
    const auto* P = Skeleton->pose.data() + Data->data->slot_offset + Slot * 8 + 1;
    return FromCoreColor({P[0], P[1], P[2], P[3]});
}
bool UCanePlayer::SetDeform(int32 Slot, const TArray<double>& Deform)
{
    if (!ValidSlot(Slot)) return false;
    auto* Out = Skeleton->frame.deform(Slot);
    if (!Out || Out->size() != size_t(Deform.Num())) return false;
    std::copy_n(Deform.GetData(), Deform.Num(), Out->data()); return true;
}
bool UCanePlayer::SetSequence(int32 Slot, int32 Frame)
{
    if (!ValidSlot(Slot)) return false;
    Skeleton->frame.pose_slot(Slot).sequence_index = Frame; return true;
}
bool UCanePlayer::SetDrawOrder(const TArray<int32>& Order)
{
    if (!Skeleton || size_t(Order.Num()) != Skeleton->frame.order.size()) return false;
    TBitArray<> Seen(false, Order.Num());
    for (int32 Slot : Order) { if (!ValidSlot(Slot) || Seen[Slot]) return false; Seen[Slot] = true; }
    std::copy_n(Order.GetData(), Order.Num(), Skeleton->frame.order.data()); return true;
}
TArray<int32> UCanePlayer::GetDrawOrder() const
{
    if (!Skeleton) return {};
    const auto& Order = Skeleton->frame.applied_order(); return Copy(Order.data(), Order.size());
}
void UCanePlayer::SetTint(FLinearColor Tint) { if (Skeleton) Skeleton->tint = ToCoreColor(Tint); }
FLinearColor UCanePlayer::GetTint() const { return Skeleton ? FromCoreColor(Skeleton->tint) : FLinearColor::White; }
void UCanePlayer::SetPlacement(FVector2D Position, FVector2D Scale)
{
    if (Skeleton) { Skeleton->x = Position.X; Skeleton->y = Position.Y; Skeleton->scale_x = Scale.X; Skeleton->scale_y = Scale.Y; }
}
void UCanePlayer::SetWind(FVector2D Wind) { if (Skeleton) Skeleton->wind = {Wind.X, Wind.Y}; }
void UCanePlayer::SetGravity(FVector2D Gravity) { if (Skeleton) Skeleton->gravity = {Gravity.X, Gravity.Y}; }
void UCanePlayer::ResetPhysics(int32 Constraint)
{
    if (!Skeleton) return;
    for (size_t I = 0; I < Data->data->constraints.size(); ++I)
        if (Constraint < 0 || Constraint == int32(I)) if (auto* Physics = Skeleton->physics(int(I))) Physics->reset();
}
void UCanePlayer::TranslatePhysics(FVector2D Offset)
{
    if (Skeleton) for (size_t I = 0; I < Data->data->constraints.size(); ++I)
        if (auto* Physics = Skeleton->physics(int(I))) Physics->translate(Offset.X, Offset.Y);
}
void UCanePlayer::RotatePhysics(FVector2D Origin, double Degrees)
{
    if (Skeleton) for (size_t I = 0; I < Data->data->constraints.size(); ++I)
        if (auto* Physics = Skeleton->physics(int(I))) Physics->rotate(Origin.X, Origin.Y, Degrees);
}
FBox2D UCanePlayer::GetBounds(int32 Slot) const
{
    FBox2D Out(ForceInit);
    if (!Skeleton) return Out;
    if (Slot >= 0)
    {
        if (ValidSlot(Slot)) if (auto Bounds = Skeleton->frame.bounds(Slot))
            { Out += FVector2D((*Bounds)[0], (*Bounds)[1]); Out += FVector2D((*Bounds)[2], (*Bounds)[3]); }
    }
    else for (const auto* Draw : Skeleton->frame.draws) for (size_t I = 0; I < Draw->vertex_count; ++I)
        Out += FVector2D(Draw->vertices[I * 2], Draw->vertices[I * 2 + 1]);
    return Out;
}
bool UCanePlayer::ContainsPoint(int32 Slot, FVector2D Point) const { return ValidSlot(Slot) && Skeleton->frame.contains_point(Slot, Point.X, Point.Y); }
bool UCanePlayer::IntersectSegment(int32 Slot, FVector2D Start, FVector2D End, double& Time, FVector2D& Position, FVector2D& Normal) const
{
    Time = 0; Position = Normal = FVector2D::ZeroVector;
    if (ValidSlot(Slot)) if (auto Hit = Skeleton->frame.intersect_segment(Slot, Start.X, Start.Y, End.X, End.Y))
    { Time = Hit->time; Position = FVector2D(Hit->x, Hit->y); Normal = FVector2D(Hit->normal_x, Hit->normal_y); return true; }
    return false;
}
TArray<FVector2D> UCanePlayer::GetAttachmentVertices(int32 Slot, int32 Attachment) const
{
    TArray<FVector2D> Out;
    if (!ValidSlot(Slot) || Attachment < 0 || size_t(Attachment) >= Skeleton->frame.attachments.size()) return Out;
    const auto& Evaluated = Skeleton->frame.slots[Slot];
    std::vector<float> Alternate;
    if (Evaluated.attachment != Attachment) Skeleton->attachment_vertices(Slot, Attachment, nullptr, Alternate);
    const auto& Vertices = Evaluated.attachment == Attachment ? Evaluated.vertices : Alternate;
    Out.Reserve(int32(Vertices.size() / 2));
    for (size_t I = 0; I < Vertices.size(); I += 2) Out.Emplace(Vertices[I], Vertices[I + 1]);
    return Out;
}
bool UCanePlayer::GetPoint(int32 Slot, FVector2D& Position, double& Degrees) const
{
    Position = FVector2D::ZeroVector; Degrees = 0;
    if (ValidSlot(Slot)) if (auto Point = Skeleton->point(Slot))
        { Position = FVector2D((*Point)[0], (*Point)[1]); Degrees = (*Point)[2]; return true; }
    return false;
}
bool UCanePlayer::SamplePath(int32 Constraint, double Distance, FVector2D& Position, double& Radians) const
{
    Position = FVector2D::ZeroVector; Radians = 0;
    std::array<double, 3> Sample;
    if (ConstraintSize(Constraint) && Skeleton->path_sample_at(Constraint, Distance, Sample))
        { Position = FVector2D(Sample[0], Sample[1]); Radians = Sample[2]; return true; }
    return false;
}
bool UCanePlayer::GetSliderSample(int32 Constraint, double& Time, double& Source, bool& HasSource) const
{
    Time = Source = 0; HasSource = false;
    if (ConstraintSize(Constraint)) if (auto Sample = Skeleton->slider_sample(Constraint))
        { Time = Sample->time; HasSource = Sample->source.has_value(); Source = Sample->source.value_or(0); return true; }
    return false;
}
TArray<double> UCanePlayer::GetMatchedTransformOffsets(int32 Constraint)
{
    if (ConstraintSize(Constraint)) if (auto Offsets = Skeleton->matched_transform_offsets(Constraint)) return Copy(Offsets->data(), Offsets->size());
    return {};
}
