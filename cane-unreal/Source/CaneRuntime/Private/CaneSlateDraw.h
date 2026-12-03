#pragma once
#include "CoreMinimal.h"
#include "Layout/Geometry.h"
#include "Layout/Clipping.h"
#include "Rendering/RenderingCommon.h"
namespace cane { struct Draw; }

TSharedPtr<ICustomSlateElement, ESPMode::ThreadSafe> MakeCaneSlateDraw(class UCaneWidget& Widget,
    const FGeometry& Geometry, const TOptional<FSlateClippingState>& Clip, FLinearColor Host, const cane::Draw* OnlyDraw = nullptr);
