#include "CaneTrackEntry.h"

FString UCaneTrackEntry::GetAnimation() const { return Entry && Entry->animation ? FString(UTF8_TO_TCHAR(Entry->animation->name.c_str())) : FString(); }
double UCaneTrackEntry::GetTime() const { return Entry ? Entry->time : 0; }
double UCaneTrackEntry::GetSampleTime() const { return Entry ? Entry->sample_time() : 0; }
void UCaneTrackEntry::Seek(double Time, bool EmitEvents) { if (Entry) Entry->seek(Time, EmitEvents); }
void UCaneTrackEntry::ResetRotationDirections() { if (Entry) Entry->reset_rotation_directions(); }

FCaneTrackSettings UCaneTrackEntry::GetSettings() const
{
    FCaneTrackSettings Out;
    if (!Entry) return Out;
    Out.Speed = Entry->speed; Out.Alpha = Entry->alpha; Out.Start = Entry->start; Out.End = Entry->end;
    Out.MixTime = Entry->mix_time; Out.MixDuration = Entry->mix_duration; Out.Delay = Entry->delay; Out.TrackEnd = Entry->track_end;
    Out.EventThreshold = Entry->event_threshold; Out.AttachmentThreshold = Entry->attachment_threshold;
    Out.AlphaAttachmentThreshold = Entry->alpha_attachment_threshold; Out.DrawOrderThreshold = Entry->draw_order_threshold;
    Out.Loop = Entry->loop; Out.Reverse = Entry->reverse; Out.Additive = Entry->additive; Out.ShortestRotation = Entry->shortest_rotation;
    return Out;
}

void UCaneTrackEntry::SetSettings(const FCaneTrackSettings& In)
{
    if (!Entry) return;
    Entry->speed = In.Speed; Entry->alpha = In.Alpha; Entry->start = In.Start; Entry->end = In.End;
    Entry->mix_time = In.MixTime; Entry->mix_duration = In.MixDuration; Entry->delay = In.Delay; Entry->track_end = In.TrackEnd;
    Entry->event_threshold = In.EventThreshold; Entry->attachment_threshold = In.AttachmentThreshold;
    Entry->alpha_attachment_threshold = In.AlphaAttachmentThreshold; Entry->draw_order_threshold = In.DrawOrderThreshold;
    Entry->loop = In.Loop; Entry->reverse = In.Reverse; Entry->additive = In.Additive; Entry->shortest_rotation = In.ShortestRotation;
}

void UCaneTrackEntry::SetMixCurve(const TArray<FCaneCurveKey>& Keys)
{
    if (!Entry) return;
    if (Keys.IsEmpty()) { Entry->mix_curve.reset(); return; }
    std::vector<cane::Key> Values;
    Values.reserve(Keys.Num());
    for (const auto& Key : Keys)
        Values.push_back({Key.Time, Key.Value, static_cast<cane::CurveKind>(FMath::Clamp(Key.Curve, 0, 3)),
            {Key.Controls.X, Key.Controls.Y, Key.Controls.Z, Key.Controls.W}});
    Entry->mix_curve = std::make_shared<cane::Timeline>(0, Values);
}
