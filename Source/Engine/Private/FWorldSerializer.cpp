/**
 * @file FWorldSerializer.cpp
 * @brief 월드 액터와 컴포넌트의 직렬화 및 객체 참조 복원에 대한 구현입니다.
 * @ingroup Engine
 */

#include "Core/Types.h"
#include "Engine/FWorldSerializer.h"
#include "CoreUObject/Reflection/FReflectionRegistry.h"
#include "Core/Archive.h"
#include "Engine/Component/UActorComponent.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/Component/UCameraComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AActor.h"
#include "Engine/AStaticMeshActor.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include "Engine/UWorldSettings.h"
#include "Engine/FWorldContext.h"
#include "CoreUObject/UObject.h"
#include "Core/GuidHash.h"
#include "CoreUObject/Reflection/UClass.h"

#include <utility>

namespace Engine {

    /**
     * @brief 이 구현 파일에서만 사용하는 내부 상태와 보조 함수입니다.
     */
    namespace {
        using FAttachmentList = Core::TArray<std::pair<Engine::USceneComponent*, Core::FGuid>>;

        void SerializeAttachment(Core::FArchive& Archive, Engine::USceneComponent* Component, FAttachmentList& Attachments) {
            if (Component == nullptr || (Archive.IsLoading() && !Archive.HasField("AttachParent"))) {
                return;
            }

            const Engine::USceneComponent* Parent{Component->GetAttachParent()};
            Core::FString Reference{Parent != nullptr && !Parent->GetOwner()->IsPendingDestroy() ? Parent->GetGuid().ToString() : Core::FString{}};

            Archive.Serialize("AttachParent", Reference);

            if (Archive.IsLoading() && !Archive.HasError() && !Reference.empty()) {
                Core::FGuid Guid{};

                if (Core::FGuid::Parse(Reference, Guid)) {
                    Attachments.emplace_back(Component, Guid);
                } else {
                    Archive.SetError("Invalid attachment parent GUID");
                }
            }
        }

        void RestoreAttachments(Core::FArchive& Archive, const CoreUObject::FObjectGuidMap& Objects, const FAttachmentList& Attachments) {
            for (const auto& [Component, Guid] : Attachments) {
                Core::FGuid ParentGuid{Guid};
                Archive.RemapWeakObjectReference(ParentGuid);
                const auto Position{Objects.find(ParentGuid)};

                if (Archive.IsDuplicating() && Position == Objects.end()) {
                    continue;
                }

                auto* Parent{Position != Objects.end() ? CoreUObject::Cast<Engine::USceneComponent>(Position->second) : nullptr};

                if (Parent == nullptr || !Component->SetAttachParent(Parent)) {
                    Archive.SetError("Invalid attachment parent reference");

                    return;
                }
            }
        }

        /**
         * @brief 장면의 모든 객체를 만든 뒤 객체 참조 프로퍼티에 핸들을 연결합니다.
         * @param[in] Objects 이 장면에서 읽은 객체의 대응표입니다.
         */
        void BindObjectReferences(const CoreUObject::FObjectGuidMap& Objects) {
            for (const auto& Entry : Objects) {
                Entry.second->GetClass()->BindClassObjectReferences(Entry.second, Objects);
            }
        }

        /**
         * @brief 월드의 활성 카메라와 입력 대상 참조를 저장하거나 검증하여 복원합니다.
         * @param[in,out] Archive 모드에 따라 값을 읽거나 쓸 아카이브입니다.
         * @param[in] World 참조를 저장하거나 복원할 월드입니다.
         * @param[in,out] Objects GUID별 객체 대응표이며 참조 복원에 사용합니다.
         */
        void SerializeWorldReferences(Core::FArchive& Archive, Engine::UWorld* World, Core::TMap<Core::FGuid, CoreUObject::UObject*, Core::FGuidHash>* Objects) {
            constexpr const char* Names[]{"ActiveCamera", "InputTarget"};

            for (Index_t Index{}; Index < 2 && !Archive.HasError(); ++Index) {
                const char* Name{Names[Index]};

                if (Archive.IsLoading() && !Archive.HasField(Name)) {
                    continue;
                }

                CoreUObject::UObject* Object{Index == 0 ? static_cast<CoreUObject::UObject*>(World->GetActiveCamera()) : World->GetInputTarget()};
                Core::FString Reference{Object != nullptr ? Object->GetGuid().ToString() : Core::FString{}};

                Archive.Serialize(Name, Reference);

                if (!Archive.IsLoading() || Archive.HasError()) {
                    continue;
                }

                Object = nullptr;

                if (!Reference.empty()) {
                    Core::FGuid Guid{};
                    const bool Parsed{Core::FGuid::Parse(Reference, Guid) && Archive.RemapObjectReference(Guid)};
                    const auto Position{Objects->find(Guid)};

                    if (!Parsed || Position == Objects->end() || !World->ContainsObject(Position->second) || (Index == 0 ? CoreUObject::Cast<Engine::UCameraComponent>(Position->second) == nullptr : CoreUObject::Cast<Engine::AActor>(Position->second) == nullptr)) {
                        Archive.SetError(Core::FString{"Invalid world reference: "} + Name);

                        return;
                    }

                    Object = Position->second;
                }

                if (!(Index == 0 ? World->SetActiveCamera(CoreUObject::Cast<Engine::UCameraComponent>(Object)) : World->SetInputTarget(CoreUObject::Cast<Engine::AActor>(Object)))) {
                    Archive.SetError(Core::FString{"Cannot restore world reference: "} + Name);
                }
            }
        }

        /**
         * @brief 객체의 클래스 이름과 식별 프로퍼티를 직렬화합니다.
         * @param[in,out] Archive 모드에 따라 값을 읽거나 쓸 아카이브입니다.
         * @param[in,out] Object 대상 객체입니다.
         * @param[in,out] Objects 장면 내부 참조를 복원할 비소유 대응표입니다.
         */
        void SerializeHeader(Core::FArchive& Archive, CoreUObject::UObject* Object, Core::TMap<Core::FGuid, CoreUObject::UObject*, Core::FGuidHash>* Objects) {
            Core::FString ClassName{Object->GetClass()->GetName()};

            Archive.Serialize("Class", ClassName);

            if (ClassName != Object->GetClass()->GetName()) {
                Archive.SetError("Unexpected object class: " + ClassName);

                return;
            }

            Object->Serialize(Archive);

            if (!Archive.HasError() && !Objects->emplace(Object->GetGuid(), Object).second) {
                Archive.SetError("Duplicate object identity in scene");
            }
        }

        /**
         * @brief 저장된 클래스가 예상 타입을 상속하는지 검사하고 객체를 생성·등록합니다.
         * @param[in,out] Archive 모드에 따라 값을 읽거나 쓸 아카이브입니다.
         * @param[in,out] Objects 이 장면에서 읽거나 저장한 객체의 비소유 대응표입니다.
         * @param[in] Expected 생성할 객체가 상속해야 하는 기반 클래스입니다.
         * @return 생성한 객체의 단독 소유권이며, 실패하면 nullptr입니다.
         */
        std::unique_ptr<CoreUObject::UObject> CreateSerializedObject(Core::FArchive& Archive, Core::TMap<Core::FGuid, CoreUObject::UObject*, Core::FGuidHash>* Objects, const CoreUObject::UClass* Expected) {
            Core::FString ClassName{};

            Archive.Serialize("Class", ClassName);

            if (ClassName == "ABillboardTextActor") {
                ClassName = "AActor";
            }

            const CoreUObject::UClass* Class{CoreUObject::FReflectionRegistry::FindClass(ClassName)};

            if (Archive.HasError() || Class == nullptr || !Class->IsChildOf(Expected) || !Class->CanCreate()) {
                Archive.SetError("Unsupported class: " + ClassName);

                return nullptr;
            }

            auto Object{Class->CreateInstance()};

            if (Object == nullptr || Object->GetClass() != Class) {
                Archive.SetError("Object creation failed: " + ClassName);

                return nullptr;
            }

            Object->Serialize(Archive);

            if (!Archive.HasError() && !Objects->emplace(Object->GetGuid(), Object.get()).second) {
                Archive.SetError("Duplicate object identity in scene");
            }

            return Object;
        }

        /**
         * @brief 액터의 컴포넌트 목록과 장면 내부 참조를 직렬화합니다.
         * @param[in,out] Archive 모드에 따라 값을 읽거나 쓸 아카이브입니다.
         * @param[in,out] Actor 컴포넌트를 저장하거나 불러온 컴포넌트를 추가할 액터입니다.
         * @param[in,out] Objects 이 장면에서 읽거나 저장한 객체의 비소유 대응표입니다.
         */
        void SerializeComponents(Core::FArchive& Archive, Engine::AActor* Actor, Core::TMap<Core::FGuid, CoreUObject::UObject*, Core::FGuidHash>* Objects, FAttachmentList& Attachments) {
            Uint32 Count{static_cast<Uint32>(Actor->GetComponents().size())};

            if (!Archive.BeginArray("Components", Count)) {
                return;
            }

            for (Index_t Index{}; Index < Count && !Archive.HasError(); ++Index) {
                if (!Archive.BeginObject(std::to_string(Index))) {
                    break;
                }

                if (Archive.IsLoading()) {
                    auto Object{CreateSerializedObject(Archive, Objects, Engine::UActorComponent::StaticClass())};

                    if (Object != nullptr && !Archive.HasError()) {
                        SerializeAttachment(Archive, CoreUObject::Cast<Engine::USceneComponent>(Object.get()), Attachments);
                        std::unique_ptr<Engine::UActorComponent> Component{static_cast<Engine::UActorComponent*>(Object.release())};

                        if (!Actor->AddComponent(std::move(Component))) {
                            Archive.SetError("Component ownership is invalid");
                        }
                    }
                } else {
                    Engine::UActorComponent* Component{Actor->GetComponents()[Index].get()};

                    SerializeHeader(Archive, Component, Objects);
                    SerializeAttachment(Archive, CoreUObject::Cast<Engine::USceneComponent>(Component), Attachments);
                }

                Archive.EndObject();
            }

            Archive.EndArray();

            if (!Archive.IsLoading() || Archive.HasField("RootComponent")) {
                Core::FString Root{Actor->GetRootComponent() != nullptr ? Actor->GetRootComponent()->GetGuid().ToString() : Core::FString{}};

                Archive.Serialize("RootComponent", Root);

                if (Archive.IsLoading() && !Archive.HasError()) {
                    Engine::USceneComponent* Component{};

                    if (!Root.empty()) {
                        Core::FGuid Guid{};

                        const bool Parsed{Core::FGuid::Parse(Root, Guid) && Archive.RemapObjectReference(Guid)};
                        const auto Position{Objects->find(Guid)};

                        if (!Parsed || Position == Objects->end() || (Component = CoreUObject::Cast<Engine::USceneComponent>(Position->second)) == nullptr || Component->GetOwner() != Actor) {
                            Archive.SetError("Invalid root component reference");

                            return;
                        }
                    }

                    if (!Actor->SetRootComponent(Component)) {
                        Archive.SetError("Invalid root component ownership");
                    }
                }
            }
        }

        /**
         * @brief 액터 배열과 컴포넌트를 직렬화하고 로드한 객체의 소유권을 모읍니다.
         * @param[in,out] Archive 모드에 따라 값을 읽거나 쓸 아카이브입니다.
         * @param[in] Sources 저장할 원본 액터의 비소유 주소 목록입니다.
         * @param[in,out] Actors 직렬화하거나 수집할 액터 목록입니다.
         * @param[in,out] Objects 저장하거나 불러온 객체를 GUID별로 기록할 대응표입니다.
         */
        void SerializeActors(Core::FArchive& Archive, const Core::TArray<Engine::AActor*>& Sources, Core::TArray<std::unique_ptr<Engine::AActor>>& Actors, Core::TMap<Core::FGuid, CoreUObject::UObject*, Core::FGuidHash>* Objects) {
            Uint32 Count{static_cast<Uint32>(Sources.size())};

            if (!Archive.BeginArray("Actors", Count)) {
                return;
            }

            FAttachmentList Attachments{};

            for (Index_t Index{}; Index < Count && !Archive.HasError(); ++Index) {
                if (!Archive.BeginObject(std::to_string(Index))) {
                    break;
                }

                if (Archive.IsLoading()) {
                    auto Object{CreateSerializedObject(Archive, Objects, Engine::AActor::StaticClass())};

                    if (Object != nullptr && !Archive.HasError()) {
                        std::unique_ptr<Engine::AActor> Actor{static_cast<Engine::AActor*>(Object.release())};

                        SerializeComponents(Archive, Actor.get(), Objects, Attachments);
                        Actors.push_back(std::move(Actor));
                    }
                } else {
                    Engine::AActor* Actor{Sources[Index]};

                    SerializeHeader(Archive, Actor, Objects);
                    SerializeComponents(Archive, Actor, Objects, Attachments);
                }

                Archive.EndObject();
            }

            Archive.EndArray();

            if (Archive.IsLoading() && !Archive.HasError()) {
                RestoreAttachments(Archive, *Objects, Attachments);
            }
        }
    }

    /**
     * @brief 월드의 액터·컴포넌트와 활성 카메라·입력 대상 참조를 직렬화합니다.
     */
    void Engine::FWorldSerializer::Serialize(Core::FArchive& Archive, const Engine::FWorldContext* Context) {
        Engine::UWorld* World{Context != nullptr ? Context->GetWorld() : nullptr};

        if (World == nullptr || (World->IsDispatching() && !Archive.IsDuplicating()) || World->GetPersistentLevel() == nullptr) {
            Archive.SetError("Cannot serialize an invalid world or a world during dispatch");

            return;
        }

        Engine::UWorld::FDispatchScope Scope{World};
        Core::TMap<Core::FGuid, CoreUObject::UObject*, Core::FGuidHash> Objects{};
        Uint32 Version{1};

        Archive.Serialize("Version", Version);

        if (Version != 1) {
            Archive.SetError("Unsupported scene version");

            return;
        }

        if (!Archive.BeginObject("World")) {
            return;
        }

        SerializeHeader(Archive, World, &Objects);

        Engine::ULevel* Level{World->GetPersistentLevel()};

        if (Archive.BeginObject("PersistentLevel")) {
            SerializeHeader(Archive, Level, &Objects);

            Core::TArray<Engine::AActor*> Sources{};
            Core::TArray<std::unique_ptr<Engine::AActor>> Actors{};

            if (!Archive.IsLoading()) {
                for (const auto& Actor : Level->GetActors()) {
                    if (!Actor->IsPendingDestroy()) {
                        Sources.push_back(Actor.get());
                    }
                }
            } else if (!Level->GetActors().empty()) {
                Archive.SetError("Cannot load a scene into a populated level");
            }

            SerializeActors(Archive, Sources, Actors, &Objects);

            if (Archive.IsLoading() && !Archive.HasError()) {
                BindObjectReferences(Objects);

                for (auto& Actor : Actors) {
                    if (!Level->AddActor(std::move(Actor))) {
                        Archive.SetError("Actor ownership is invalid");

                        break;
                    }
                }
            }

            Archive.EndObject();
        }

        SerializeWorldReferences(Archive, World, &Objects);

		if (Engine::UWorldSettings* Settings{World->GetWorldSettings()}) {
			if (!Archive.IsLoading() || Archive.HasField("WorldSettings")) {
				if (Archive.BeginObject("WorldSettings")) {
					Settings->GetClass()->SerializeClassProperties(Settings, Archive, CoreUObject::UObject::StaticClass()->FindClassProperty("Id"));
					Archive.EndObject();
				}
			}
		}

        Archive.EndObject();
    }

	void Engine::FWorldSerializer::SerializeFilteredWorld(Core::FArchive& Archive, const Engine::FWorldContext* Context, const Core::TArray<Engine::AActor*>& Actors) {
		Engine::UWorld* World{Context != nullptr ? Context->GetWorld() : nullptr};

		if (Archive.IsLoading() || World == nullptr || World->GetPersistentLevel() == nullptr) {
			Archive.SetError("Cannot save filtered world in loading mode or with invalid world");

			return;
		}

		Core::TMap<Core::FGuid, CoreUObject::UObject*, Core::FGuidHash> Objects{};
		Uint32 Version{1u};

		Archive.Serialize("Version", Version);

		if (!Archive.BeginObject("World")) {
			return;
		}

		SerializeHeader(Archive, World, &Objects);

		Engine::ULevel* Level{World->GetPersistentLevel()};

		if (Archive.BeginObject("PersistentLevel")) {
			SerializeHeader(Archive, Level, &Objects);

			Core::TArray<std::unique_ptr<Engine::AActor>> UnusedLoaded{};
			SerializeActors(Archive, Actors, UnusedLoaded, &Objects);

			Archive.EndObject();
		}

		SerializeWorldReferences(Archive, World, &Objects);

		if (Engine::UWorldSettings* Settings{World->GetWorldSettings()}) {
			if (Archive.BeginObject("WorldSettings")) {
				Settings->GetClass()->SerializeClassProperties(Settings, Archive, CoreUObject::UObject::StaticClass()->FindClassProperty("Id"));
				Archive.EndObject();
			}
		}

		Archive.EndObject();
	}

    /**
     * @brief 액터 목록과 소유 컴포넌트 및 객체 식별자를 아카이브에 저장합니다.
     */
    void Engine::FWorldSerializer::SaveActors(Core::FArchive& Archive, const Core::TArray<Engine::AActor*>& Actors) {
        if (Archive.IsLoading()) {
            Archive.SetError("Actor writer is not saving");

            return;
        }

        Core::TMap<Core::FGuid, CoreUObject::UObject*, Core::FGuidHash> Objects{};
        Core::TArray<std::unique_ptr<Engine::AActor>> Loaded{};

        SerializeActors(Archive, Actors, Loaded, &Objects);
    }

    /**
     * @brief 아카이브에서 액터와 컴포넌트를 생성하고 내부 객체 참조를 복원합니다.
     */
    Core::TArray<std::unique_ptr<Engine::AActor>> Engine::FWorldSerializer::LoadActors(Core::FArchive& Archive) {
        if (!Archive.IsLoading()) {
            Archive.SetError("Actor reader is not loading");

            return {};
        }

        Core::TMap<Core::FGuid, CoreUObject::UObject*, Core::FGuidHash> Objects{};
        Core::TArray<std::unique_ptr<Engine::AActor>> Actors{};
        const Core::TArray<Engine::AActor*> Sources{};

        SerializeActors(Archive, Sources, Actors, &Objects);

        if (!Archive.HasError()) {
            BindObjectReferences(Objects);
        }

        return Actors;
    }

	FWorldIncrementalLoadState::FWorldIncrementalLoadState() = default;

	FWorldIncrementalLoadState::~FWorldIncrementalLoadState() = default;

	FWorldIncrementalLoadState::FWorldIncrementalLoadState(Engine::FWorldIncrementalLoadState&&) noexcept = default;

	Engine::FWorldIncrementalLoadState& FWorldIncrementalLoadState::operator=(Engine::FWorldIncrementalLoadState&&) noexcept = default;

	bool Engine::FWorldSerializer::BeginIncrementalLoad(Core::FArchive& Archive, const Engine::FWorldContext* Context, Engine::FWorldIncrementalLoadState& State) {
		State = {};

		Engine::UWorld* World{Context != nullptr ? Context->GetWorld() : nullptr};

		if (!Archive.IsLoading() || World == nullptr || World->GetPersistentLevel() == nullptr) {
			Archive.SetError("Cannot start incremental load for an invalid world");

			return false;
		}

		Uint32 Version{1u};
		Archive.Serialize("Version", Version);

		if (Archive.HasError() || Version != 1u) {
			if (!Archive.HasError()) {
				Archive.SetError("Unsupported scene version");
			}

			return false;
		}

		if (!Archive.BeginObject("World")) {
			return false;
		}

		State.mWorldObjectOpen = true;
		SerializeHeader(Archive, World, &State.mObjects);

		if (Archive.HasError()) {
			return false;
		}

		Engine::ULevel* Level{World->GetPersistentLevel()};

		if (!Level->GetActors().empty()) {
			Archive.SetError("Cannot load a scene into a populated level");

			return false;
		}

		if (Archive.BeginObject("PersistentLevel")) {
			State.mLevelObjectOpen = true;
			SerializeHeader(Archive, Level, &State.mObjects);

			if (Archive.HasError()) {
				return false;
			}

			if (Archive.BeginArray("Actors", State.mTotalActors)) {
				State.mActorsArrayOpen = true;
				State.mPendingActors.reserve(State.mTotalActors);
			}
		}

		return !Archive.HasError();
	}

	bool Engine::FWorldSerializer::BeginActorsIncrementalLoad(Core::FArchive& Archive, Engine::FWorldIncrementalLoadState& State) {
		State = {};

		if (!Archive.IsLoading()) {
			Archive.SetError("Actor reader is not loading");

			return false;
		}

		if (Archive.BeginArray("Actors", State.mTotalActors)) {
			State.mActorsArrayOpen = true;
			State.mPendingActors.reserve(State.mTotalActors);
		}

		return !Archive.HasError();
	}

	bool Engine::FWorldSerializer::StepDeserializeActor(Core::FArchive& Archive, Engine::FWorldIncrementalLoadState& State, Core::FString& OutActorLabel) {
		OutActorLabel.clear();

		if (!State.mActorsArrayOpen || State.mDeserializedActors >= State.mTotalActors || Archive.HasError()) {
			return false;
		}

		const Uint32 Index{State.mDeserializedActors};

		if (!Archive.BeginObject(std::to_string(Index))) {
			return false;
		}

		std::unique_ptr<CoreUObject::UObject> Object{CreateSerializedObject(Archive, &State.mObjects, Engine::AActor::StaticClass())};

		if (Object != nullptr && !Archive.HasError()) {
			std::unique_ptr<Engine::AActor> Actor{static_cast<Engine::AActor*>(Object.release())};
			OutActorLabel = !Actor->GetName().empty() ? Actor->GetName() : Actor->GetClass()->GetName();
			SerializeComponents(Archive, Actor.get(), &State.mObjects, State.mAttachments);
			State.mPendingActors.push_back(std::move(Actor));
		}

		Archive.EndObject();
		++State.mDeserializedActors;

		return !Archive.HasError();
	}

	bool Engine::FWorldSerializer::FinalizeDeserializedActors(Core::FArchive& Archive, Engine::FWorldIncrementalLoadState& State) {
		return FinalizeActorsWithWorldContext(Archive, nullptr, State);
	}

	bool Engine::FWorldSerializer::FinalizeActorsWithWorldContext(Core::FArchive& Archive, const Engine::UWorld* World, Engine::FWorldIncrementalLoadState& State) {
		if (State.mActorsArrayOpen) {
			Archive.EndArray();
			State.mActorsArrayOpen = false;
		}

		if (Archive.HasError()) {
			return false;
		}

		if (!State.mReferencesBound) {
			CoreUObject::FObjectGuidMap Combined{State.mObjects};

			if (World != nullptr) {
				World->CollectWorldGuidMap(Combined);
			}

			RestoreAttachments(Archive, Combined, State.mAttachments);

			if (Archive.HasError()) {
				return false;
			}

			// 셀 내부 객체에만 참조 바인딩을 수행하되 대상 검색은 월드 전체 맵을 사용
			for (const auto& Entry : State.mObjects) {
				Entry.second->GetClass()->BindClassObjectReferences(Entry.second, Combined);
			}

			State.mReferencesBound = true;
		}

		return !Archive.HasError();
	}

	bool Engine::FWorldSerializer::StepRegisterActor(Core::FArchive& Archive, const Engine::FWorldContext* Context, Engine::FWorldIncrementalLoadState& State, Core::FString& OutActorLabel) {
		Engine::UWorld* World{Context != nullptr ? Context->GetWorld() : nullptr};
		Engine::ULevel* Level{World != nullptr ? World->GetPersistentLevel() : nullptr};

		return StepRegisterActorToLevel(Archive, Level, State, OutActorLabel);
	}

	bool Engine::FWorldSerializer::StepRegisterActorToLevel(Core::FArchive& Archive, Engine::ULevel* TargetLevel, Engine::FWorldIncrementalLoadState& State, Core::FString& OutActorLabel) {
		OutActorLabel.clear();

		if (TargetLevel == nullptr || State.mRegisteredActors >= State.mPendingActors.size() || Archive.HasError()) {
			return false;
		}

		std::unique_ptr<Engine::AActor>& Pending{State.mPendingActors[State.mRegisteredActors]};

		if (Pending != nullptr) {
			OutActorLabel = !Pending->GetName().empty() ? Pending->GetName() : Pending->GetClass()->GetName();

			if (!TargetLevel->AddActor(std::move(Pending))) {
				Archive.SetError("Actor ownership is invalid");

				return false;
			}
		}

		++State.mRegisteredActors;

		return !Archive.HasError();
	}

	bool Engine::FWorldSerializer::EndIncrementalLoad(Core::FArchive& Archive, const Engine::FWorldContext* Context, Engine::FWorldIncrementalLoadState& State) {
		Engine::UWorld* World{Context != nullptr ? Context->GetWorld() : nullptr};

		if (State.mActorsArrayOpen) {
			Archive.EndArray();
			State.mActorsArrayOpen = false;
		}

		if (State.mLevelObjectOpen) {
			Archive.EndObject();
			State.mLevelObjectOpen = false;
		}

		if (!Archive.HasError() && World != nullptr) {
			SerializeWorldReferences(Archive, World, &State.mObjects);

			if (Engine::UWorldSettings* Settings{World->GetWorldSettings()}) {
				if (!Archive.IsLoading() || Archive.HasField("WorldSettings")) {
					if (Archive.BeginObject("WorldSettings")) {
						Settings->GetClass()->SerializeClassProperties(Settings, Archive, CoreUObject::UObject::StaticClass()->FindClassProperty("Id"));
						Archive.EndObject();
					}
				}
			}
		}

		if (State.mWorldObjectOpen) {
			Archive.EndObject();
			State.mWorldObjectOpen = false;
		}

		return !Archive.HasError();
	}

}
