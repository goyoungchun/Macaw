#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AActor.h"
#include "Engine/Component/UArrowComponent.h"
#include "APlayerStart.generated.h"

namespace Engine {

	class UCapsuleComponent;

	// 레벨 시작과 전환 시 플레이어가 배치될 위치와 방향을 표시하는 액터
	UCLASS()
	class APlayerStart final : public Engine::AActor {
		GENERATED_BODY()

	public:
		APlayerStart();
		~APlayerStart() override;

	public:
		bool InitializeDefaultComponents() override;

		const Core::FString& GetPlayerStartTag() const;
		bool SetPlayerStartTag(const Core::FString& Tag);

		Engine::UCapsuleComponent* GetCapsuleComponent() const;
		Engine::UArrowComponent* GetArrowComponent() const;

	private:
		UPROPERTY(Edit, Serialize, Category = "PlayerStart", Getter = GetPlayerStartTag, Setter = SetPlayerStartTag)
		Core::FString mPlayerStartTag{};

		UPROPERTY(ReadOnly, Serialize, Category = "Components")
		CoreUObject::TObjectRef<Engine::UArrowComponent> mArrowComponent{};
	};

}
