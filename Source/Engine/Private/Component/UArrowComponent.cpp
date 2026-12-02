#include "Engine/Component/UArrowComponent.h"
#include "Core/Math/FBox.h"
#include "Engine/FPrimitiveDrawInterface.h"
#include "PhysicsRuntime/CollisionTypes.h"

#include <algorithm>
#include <cmath>

namespace Engine {

	UArrowComponent::UArrowComponent() {
		SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
		SetGenerateOverlapEvents(false);
		SetHiddenInGame(true);
		SetDrawOnlyIfSelected(false);
		SetShapeColor({0.25f, 0.85f, 1.0f, 1.0f});
	}

	UArrowComponent::~UArrowComponent() = default;

	FBox UArrowComponent::CalcLocalBounds() const {
		const float Length{std::max(0.05f, mArrowLength * mArrowSize)};
		const float HeadRadius{std::max(0.05f, mArrowHeadSize * mArrowSize * 0.6f)};

		return FBox{FVector{-HeadRadius, -HeadRadius, -HeadRadius}, FVector{Length, HeadRadius, HeadRadius}};
	}

	float UArrowComponent::GetArrowLength() const {
		return mArrowLength;
	}

	bool UArrowComponent::SetArrowLength(float Length) {
		if (!std::isfinite(Length) || Length <= 0.0f) {
			return false;
		}

		mArrowLength = Length;

		return true;
	}

	float UArrowComponent::GetArrowSize() const {
		return mArrowSize;
	}

	bool UArrowComponent::SetArrowSize(float Size) {
		if (!std::isfinite(Size) || Size <= 0.0f) {
			return false;
		}

		mArrowSize = Size;

		return true;
	}

	float UArrowComponent::GetArrowHeadSize() const {
		return mArrowHeadSize;
	}

	bool UArrowComponent::SetArrowHeadSize(float HeadSize) {
		if (!std::isfinite(HeadSize) || HeadSize <= 0.0f) {
			return false;
		}

		mArrowHeadSize = HeadSize;

		return true;
	}

	void UArrowComponent::DrawShape(Engine::FPrimitiveDrawInterface& DrawInterface, const FVector& Color, float Opacity) const {
		const FTransform& Transform{GetTransform()};
		const FVector Center{Transform.mLocation};
		const FQuat& Rotation{Transform.mRotation};
		const float ScaleFactor{std::max(0.05f, std::fabs(Transform.mScale.x)) * mArrowSize};
		const float Length{mArrowLength * ScaleFactor};
		const float HeadLength{std::min(Length * 0.45f, mArrowHeadSize * ScaleFactor)};
		const float HeadWidth{HeadLength * 0.65f};

		const FVector Forward{Rotation.ForwardVector()};
		const FVector Right{Rotation.RightVector()};
		const FVector Up{Rotation.UpVector()};

		const FVector Tip{Center + Forward * Length};
		const FVector HeadBase{Tip - Forward * HeadLength};
		const FVector WingLeft{HeadBase - Right * HeadWidth};
		const FVector WingRight{HeadBase + Right * HeadWidth};
		const FVector WingUp{HeadBase + Up * HeadWidth};
		const FVector WingDown{HeadBase - Up * HeadWidth};

		DrawInterface.DrawLine(Center, Tip, Color, true, 2.0f, Opacity);
		DrawInterface.DrawLine(Tip, WingLeft, Color, true, 2.0f, Opacity);
		DrawInterface.DrawLine(Tip, WingRight, Color, true, 2.0f, Opacity);
		DrawInterface.DrawLine(Tip, WingUp, Color, true, 2.0f, Opacity);
		DrawInterface.DrawLine(Tip, WingDown, Color, true, 2.0f, Opacity);
		DrawInterface.DrawLine(WingLeft, WingRight, Color, true, 1.5f, Opacity);
		DrawInterface.DrawLine(WingUp, WingDown, Color, true, 1.5f, Opacity);
	}

	void UArrowComponent::UpdateBodySetup(PhysicsRuntime::FKAggregateGeom& Geometry) const {
		(void)Geometry;
	}

}
