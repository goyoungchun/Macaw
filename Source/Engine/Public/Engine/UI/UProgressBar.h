#pragma once

#include "Core/Math/FVector4.h"
#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "Engine/UI/EProgressBarFillType.h"
#include "Engine/UI/UWidget.h"
#include "UProgressBar.generated.h"

namespace Engine {

	// 진행 비율을 막대 형태로 시각화하는 프로그레스 바 위젯
	UCLASS()
	class UProgressBar : public Engine::UWidget {
		GENERATED_BODY()

	public:
		UProgressBar();
		~UProgressBar() override;

	public:
		float GetPercent() const;
		bool SetPercent(float Percent);

		// 보간 목표 비율을 지정해 프레임마다 부드럽게 추적
		float GetTargetPercent() const;
		bool SetTargetPercent(float Percent);

		// 보간 없이 표시 비율과 목표 비율을 즉시 설정
		bool SetPercentImmediate(float Percent);

		Engine::EProgressBarFillType GetFillType() const;
		bool SetFillType(Engine::EProgressBarFillType FillType);

		float GetSmoothInterpSpeed() const;
		bool SetSmoothInterpSpeed(float Speed);

		const FVector4& GetBackgroundColor() const;
		bool SetBackgroundColor(const FVector4& Color);

		const FVector4& GetFillColor() const;
		bool SetFillColor(const FVector4& Color);

		const FVector4& GetBorderColor() const;
		bool SetBorderColor(const FVector4& Color);

		float GetBorderThickness() const;
		bool SetBorderThickness(float Thickness);

		void NativeTick(float DeltaTime) override;
		void CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const override;

	private:
		UPROPERTY(Edit, Serialize, Category = "Progress", Getter = GetPercent, Setter = SetPercent)
		float mPercent{};

		UPROPERTY(Edit, Serialize, Category = "Progress", Getter = GetFillType, Setter = SetFillType)
		Engine::EProgressBarFillType mFillType{Engine::EProgressBarFillType::LeftToRight};

		UPROPERTY(Edit, Serialize, Category = "Progress", Getter = GetSmoothInterpSpeed, Setter = SetSmoothInterpSpeed)
		float mSmoothInterpSpeed{8.0f};

		UPROPERTY(Edit, Serialize, Category = "Appearance", Getter = GetBorderThickness, Setter = SetBorderThickness)
		float mBorderThickness{2.0f};

		float mTargetPercent{};
		FVector4 mBackgroundColor{0.10f, 0.12f, 0.16f, 0.92f};
		FVector4 mFillColor{0.20f, 0.72f, 0.95f, 1.0f};
		FVector4 mBorderColor{0.35f, 0.45f, 0.58f, 0.95f};
	};

}
