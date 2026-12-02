#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "Engine/Component/UShapeComponent.h"
#include "UArrowComponent.generated.h"

namespace Engine {

	// 에디터 뷰포트에서 액터의 전방 방향을 화살표 선분으로 표시하는 컴포넌트
	UCLASS()
	class UArrowComponent : public Engine::UShapeComponent {
		GENERATED_BODY()

	public:
		UArrowComponent();
		~UArrowComponent() override;

	public:
		FBox CalcLocalBounds() const override;

		float GetArrowLength() const;
		bool SetArrowLength(float Length);

		float GetArrowSize() const;
		bool SetArrowSize(float Size);

		float GetArrowHeadSize() const;
		bool SetArrowHeadSize(float HeadSize);

	protected:
		void DrawShape(Engine::FPrimitiveDrawInterface& DrawInterface, const FVector& Color, float Opacity) const override;
		void UpdateBodySetup(PhysicsRuntime::FKAggregateGeom& Geometry) const override;

	private:
		UPROPERTY(Edit, Serialize, Category = "Arrow", Getter = GetArrowLength, Setter = SetArrowLength)
		float mArrowLength{1.0f};

		UPROPERTY(Edit, Serialize, Category = "Arrow", Getter = GetArrowSize, Setter = SetArrowSize)
		float mArrowSize{1.0f};

		UPROPERTY(Edit, Serialize, Category = "Arrow", Getter = GetArrowHeadSize, Setter = SetArrowHeadSize)
		float mArrowHeadSize{0.25f};
	};

}
