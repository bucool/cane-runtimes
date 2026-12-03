#pragma once

#include "CoreMinimal.h"
#include "CaneTypes.generated.h"

UENUM(BlueprintType)
enum class ECanePhysicsMode : uint8 { Automatic, None, Reset, Update, Pose };

UENUM(BlueprintType)
enum class ECaneEventType : uint8 { Start, Interrupt, End, Dispose, Complete, Event };

UENUM(BlueprintType)
enum class ECaneFilter : uint8 { Nearest, Linear };
UENUM(BlueprintType)
enum class ECaneMipFilter : uint8 { None, Nearest, Linear };
UENUM(BlueprintType)
enum class ECaneWrap : uint8 { Clamp, Repeat, Mirror };

USTRUCT(BlueprintType)
struct CANERUNTIME_API FCaneTextureSettings
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool Premultiplied = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") ECaneFilter MinFilter = ECaneFilter::Linear;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") ECaneFilter MagFilter = ECaneFilter::Linear;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") ECaneMipFilter MipFilter = ECaneMipFilter::None;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") ECaneWrap WrapU = ECaneWrap::Clamp;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") ECaneWrap WrapV = ECaneWrap::Clamp;
    FLinearColor Sampling() const { return FLinearColor(int(MinFilter), int(MagFilter), int(MipFilter) - 1, int(WrapU) + 3 * int(WrapV)); }
};

USTRUCT(BlueprintType)
struct CANERUNTIME_API FCaneAffine
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") FVector2D X = FVector2D(1, 0);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") FVector2D Y = FVector2D(0, 1);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") FVector2D Origin = FVector2D::ZeroVector;
    FVector2D TransformPoint(FVector2D Point) const { return Origin + X * Point.X + Y * Point.Y; }
};

USTRUCT(BlueprintType)
struct CANERUNTIME_API FCaneEvent
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Cane") ECaneEventType Type = ECaneEventType::Event;
    UPROPERTY(BlueprintReadOnly, Category="Cane") int32 Track = 0;
    UPROPERTY(BlueprintReadOnly, Category="Cane") TObjectPtr<class UCaneTrackEntry> Entry;
    UPROPERTY(BlueprintReadOnly, Category="Cane") FString Name;
    UPROPERTY(BlueprintReadOnly, Category="Cane") double Time = 0;
    UPROPERTY(BlueprintReadOnly, Category="Cane") int32 Integer = 0;
    UPROPERTY(BlueprintReadOnly, Category="Cane") double Number = 0;
    UPROPERTY(BlueprintReadOnly, Category="Cane") FString Text;
    UPROPERTY(BlueprintReadOnly, Category="Cane") FString Audio;
    UPROPERTY(BlueprintReadOnly, Category="Cane") double Volume = 1;
    UPROPERTY(BlueprintReadOnly, Category="Cane") double Balance = 0;
};

USTRUCT(BlueprintType)
struct CANERUNTIME_API FCaneSkin
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") FString Name;
    // Attachment-key index to attachment index; -1 hides the key.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") TMap<int32, int32> Bindings;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") TArray<int32> Bones;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") TArray<int32> Constraints;
};

USTRUCT(BlueprintType)
struct CANERUNTIME_API FCaneCurveKey
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double Time = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double Value = 0;
    // 0 linear, 1 stepped, 2 normalized Bezier, 3 value Bezier.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane", meta=(ClampMin="0", ClampMax="3")) int32 Curve = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") FVector4 Controls = FVector4(0, 0, 1, 1);
};

USTRUCT(BlueprintType)
struct CANERUNTIME_API FCaneTrackSettings
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double Speed = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double Alpha = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double Start = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double End = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double MixTime = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double MixDuration = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double Delay = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double TrackEnd = TNumericLimits<double>::Max();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double EventThreshold = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double AttachmentThreshold = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double AlphaAttachmentThreshold = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") double DrawOrderThreshold = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool Loop = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool Reverse = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool Additive = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cane") bool ShortestRotation = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FCaneAnimationEvent, const FCaneEvent&, Event);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FCanePlayerSignal);
