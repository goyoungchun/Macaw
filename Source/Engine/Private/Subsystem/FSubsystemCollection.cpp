#include "Engine/Subsystem/FSubsystemCollection.h"
#include "Engine/Subsystem/UGameInstanceSubsystem.h"
#include "Engine/Subsystem/UWorldSubsystem.h"
#include "Core/Base/ErrorHandler.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/FReflectionRegistry.h"

#include <algorithm>

namespace Engine {

    FSubsystemCollection::~FSubsystemCollection() {
        Deinitialize();
    }

    void FSubsystemCollection::Initialize(CoreUObject::UObject& Owner, const CoreUObject::UClass* BaseClass) {
        if (mInitialized || mDeinitializing) {
            return;
        }

        mInitialized = true;

        for (const CoreUObject::UClass* Class : CoreUObject::FReflectionRegistry::GetDerivedClasses(BaseClass)) {
            if (!Class->CanCreate()) {
                continue;
            }

            auto Object{Class->CreateInstance()};
            auto* Subsystem{CoreUObject::Cast<Engine::USubsystem>(Object.get())};

            if (Subsystem == nullptr || !Subsystem->SetOuter(&Owner)) {
                Core::ErrorHandler::Fatal("Subsystem", "Subsystem creation failed: " + Class->GetName());
            }

            mSubsystems.push_back(std::unique_ptr<Engine::USubsystem>{static_cast<Engine::USubsystem*>(Object.release())});
        }

        for (const auto& Subsystem : mSubsystems) {
            Subsystem->Initialize();
        }
    }

    void FSubsystemCollection::Deinitialize() {
        if (!mInitialized || mDeinitializing) {
            return;
        }

        mDeinitializing = true;

        while (!mSubsystems.empty()) {
            mSubsystems.back()->Deinitialize();
            mSubsystems.pop_back();
        }

        mDeinitializing = false;
        mInitialized = false;
    }

	void FSubsystemCollection::NotifyWorldBeginPlay() {
		for (const auto& Subsystem : mSubsystems) {
			if (Engine::UWorldSubsystem* WorldSubsystem{CoreUObject::Cast<Engine::UWorldSubsystem>(Subsystem.get())}) {
				WorldSubsystem->OnWorldBeginPlay();
			}
		}
	}

	void FSubsystemCollection::NotifyWorldChanged(Engine::UWorld* PreviousWorld, Engine::UWorld* NextWorld) {
		for (const auto& Subsystem : mSubsystems) {
			if (Engine::UGameInstanceSubsystem* GameInstanceSubsystem{CoreUObject::Cast<Engine::UGameInstanceSubsystem>(Subsystem.get())}) {
				GameInstanceSubsystem->OnWorldChanged(PreviousWorld, NextWorld);
			}
		}
	}

	void FSubsystemCollection::TickGameInstanceSubsystems(float DeltaTime) {
		for (const auto& Subsystem : mSubsystems) {
			if (Engine::UGameInstanceSubsystem* GameInstanceSubsystem{CoreUObject::Cast<Engine::UGameInstanceSubsystem>(Subsystem.get())}) {
				GameInstanceSubsystem->Tick(DeltaTime);
			}
		}
	}

	void FSubsystemCollection::TickWorldSubsystems(float DeltaTime) {
		for (const auto& Subsystem : mSubsystems) {
			if (Engine::UWorldSubsystem* WorldSubsystem{CoreUObject::Cast<Engine::UWorldSubsystem>(Subsystem.get())}) {
				WorldSubsystem->Tick(DeltaTime);
			}
		}
	}

    Engine::USubsystem* FSubsystemCollection::Find(const CoreUObject::UClass* Class) const {
        const auto Found{std::ranges::find_if(mSubsystems, [Class](const auto& Subsystem) {
            return Subsystem->GetClass() == Class;
        })};

        return Found != mSubsystems.end() ? Found->get() : nullptr;
    }

}
