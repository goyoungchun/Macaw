#include "Editor/Widget/FWorldSettingsWidget.h"
#include "Asset/FAssetFile.h"
#include "Core/FilePath.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/FReflectionRegistry.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Editor/FEditorAssetCatalog.h"
#include "Editor/FAssetThumbnailCache.h"
#include "Editor/FEditorContext.h"
#include "EditorStyle.h"
#include "Engine/AGameMode.h"
#include "Engine/AHUD.h"
#include "Engine/APawn.h"
#include "Engine/APlayerController.h"
#include "Engine/ELevelTransitionMode.h"
#include "Engine/FProject.h"
#include "Engine/UGameInstance.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include "Engine/Engine.h"
#include "Engine/UWorldSettings.h"
#include "WorldPartition/FWorldPartitionBuilder.h"
#include "Engine/WorldPartition/FWorldPartitionManifest.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <string_view>

namespace Editor {

	namespace {
		bool MatchesFilter(std::string_view Filter, std::string_view Candidate) {
			if (Filter.empty()) {
				return true;
			}

			Core::FString LowerFilter{};
			LowerFilter.reserve(Filter.size());

			for (const char Ch : Filter) {
				LowerFilter.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(Ch))));
			}

			Core::FString LowerCandidate{};
			LowerCandidate.reserve(Candidate.size());

			for (const char Ch : Candidate) {
				LowerCandidate.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(Ch))));
			}

			return LowerCandidate.find(LowerFilter) != Core::FString::npos;
		}

		Core::TArray<Core::FString> CollectDerivedClassNames(const CoreUObject::UClass* BaseClass) {
			Core::TArray<Core::FString> Names{};

			if (BaseClass == nullptr) {
				return Names;
			}

			// 생성 가능한 기반 클래스 자신도 선택지 목록에 포함
			if (BaseClass->CanCreate()) {
				Names.push_back(BaseClass->GetName());
			}

			const Core::TArray<const CoreUObject::UClass*> Derived{CoreUObject::FReflectionRegistry::GetDerivedClasses(BaseClass)};

			for (const CoreUObject::UClass* Class : Derived) {
				if (Class != nullptr && Class->CanCreate()) {
					Names.push_back(Class->GetName());
				}
			}

			std::sort(Names.begin(), Names.end());

			return Names;
		}

		bool DrawClassCombo(const char* Label, const char* ComboId, const Core::FString& CurrentValue, const Core::TArray<Core::FString>& Options, Core::FString& OutSelected) {
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(Label);
			ImGui::TableSetColumnIndex(1);
			ImGui::SetNextItemWidth(-1.0f);

			const char* Preview{CurrentValue.empty() ? "None" : CurrentValue.c_str()};
			bool Changed{};

			if (ImGui::BeginCombo(ComboId, Preview)) {
				const bool NoneSelected{CurrentValue.empty()};

				if (ImGui::Selectable("None", NoneSelected)) {
					if (!CurrentValue.empty()) {
						OutSelected.clear();
						Changed = true;
					}
				}

				if (NoneSelected) {
					ImGui::SetItemDefaultFocus();
				}

				for (const Core::FString& Option : Options) {
					const bool Selected{CurrentValue == Option};

					if (ImGui::Selectable(Option.c_str(), Selected)) {
						if (CurrentValue != Option) {
							OutSelected = Option;
							Changed = true;
						}
					}

					if (Selected) {
						ImGui::SetItemDefaultFocus();
					}
				}

				ImGui::EndCombo();
			}

			return Changed;
		}

		const char* TransitionModeLabel(Engine::ELevelTransitionMode Mode) {
			switch (Mode) {
				case Engine::ELevelTransitionMode::LoadingScreen:
					return "LoadingScreen";
				case Engine::ELevelTransitionMode::Direct:
				default:
					return "Direct";
			}
		}

		const char* WorldTypeLabel(Engine::EWorldType Type) {
			switch (Type) {
				case Engine::EWorldType::Game:
					return "Game";
				case Engine::EWorldType::PIE:
					return "PIE";
				case Engine::EWorldType::EditorPreview:
					return "EditorPreview";
				case Engine::EWorldType::Editor:
				default:
					return "Editor";
			}
		}
	}

	FWorldSettingsWidget::FWorldSettingsWidget(Editor::FEditorContext* Context)
		: Editor::FEditorContextWidget{Context, "WorldSettings"} {
		mFilterBuffer[0] = '\0';
	}

	FWorldSettingsWidget::~FWorldSettingsWidget() = default;

	void FWorldSettingsWidget::SetAssetCatalog(const Editor::FEditorAssetCatalog* AssetCatalog) {
		mAssetCatalog = AssetCatalog;
	}

	void FWorldSettingsWidget::SetAssetServices(Editor::FEditorAssetCatalog* AssetCatalog, Editor::FAssetThumbnailCache* Thumbnails) {
		mAssetCatalog = AssetCatalog;
		mMutableAssetCatalog = AssetCatalog;
		mThumbnails = Thumbnails;
	}

	void FWorldSettingsWidget::DrawContent(float DeltaTime) {
		(void)DeltaTime;

		Editor::FEditorContext* Context{GetEditorContext()};
		Engine::UWorld* World{Context != nullptr ? Context->GetWorld() : nullptr};
		Engine::UWorldSettings* Settings{World != nullptr ? World->GetWorldSettings() : nullptr};

		if (Context == nullptr || World == nullptr || Settings == nullptr) {
			ImGui::TextDisabled("No active world");

			return;
		}

		const bool Editable{Context->CanEditWorld()};

		// 상단 검색 필터 및 기본값 복원 버튼 영역
		const float ButtonWidth{64.0f};
		const float Spacing{ImGui::GetStyle().ItemSpacing.x};
		ImGui::SetNextItemWidth(std::max(60.0f, ImGui::GetContentRegionAvail().x - ButtonWidth - Spacing));
		ImGui::InputTextWithHint("##WorldSettingsFilter", "Search World Settings...", mFilterBuffer.data(), mFilterBuffer.size());
		ImGui::SameLine();

		ImGui::BeginDisabled(!Editable);

		if (EditorStyle::Button("Reset", ImVec2{ButtonWidth, 0.0f})) {
			const Uint64 Token{Context->BeginSceneEdit()};
			Settings->ResetToDefaults();
			Context->EndSceneEdit(Token);
		}

		ImGui::EndDisabled();
		ImGui::Separator();

		const std::string_view Filter{mFilterBuffer.data()};

		// 레벨에 이미 배치된 게임 모드 액터 존재 여부 확인
		const Engine::AGameMode* PlacedGameMode{};

		if (const Engine::ULevel* Level{World->GetPersistentLevel()}) {
			for (const auto& Actor : Level->GetActors()) {
				if (!Actor->IsPendingDestroy()) {
					if (const Engine::AGameMode* Mode{CoreUObject::Cast<Engine::AGameMode>(Actor.get())}) {
						PlacedGameMode = Mode;
						break;
					}
				}
			}
		}

		ImGui::BeginDisabled(!Editable);

		const ImGuiTableFlags TableFlags{ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_PadOuterX};

		// 게임 모드 섹션
		if (MatchesFilter(Filter, "Game Mode Override Default Pawn Player Controller HUD GameInstance")) {
			if (ImGui::CollapsingHeader("Game Mode", ImGuiTreeNodeFlags_DefaultOpen)) {
				if (PlacedGameMode != nullptr) {
					ImGui::TextColored(ImVec4{0.95f, 0.78f, 0.30f, 1.0f}, "Level actor '%s' is placed and overrides World Settings.", PlacedGameMode->GetName().c_str());
				} else if (Settings->GetGameModeOverride().empty()) {
					// 씬별 재정의가 비어 있을 때 프로젝트 기본 게임 모드 표시
					const Engine::FProject* Project{Context->GetProject()};

					if (Project != nullptr && !Project->GetDefaultGameMode().empty()) {
						ImGui::TextDisabled("Project Default GameMode: %s", Project->GetDefaultGameMode().c_str());
					}
				}

				if (ImGui::BeginTable("##WorldSettingsGameMode", 2, TableFlags)) {
					ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 0.45f);
					ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.55f);

					if (MatchesFilter(Filter, "GameMode Override")) {
						const Core::TArray<Core::FString> GameModeClasses{CollectDerivedClassNames(Engine::AGameMode::StaticClass())};
						Core::FString NextGameMode{};

						if (DrawClassCombo("GameMode Override", "##GameModeOverride", Settings->GetGameModeOverride(), GameModeClasses, NextGameMode)) {
							const Uint64 Token{Context->BeginSceneEdit()};
							Settings->SetGameModeOverride(NextGameMode);

							// 선택한 게임 모드 클래스의 기본 폰, 컨트롤러, HUD 값을 자동으로 동기화
							if (!NextGameMode.empty()) {
								const CoreUObject::UClass* ModeClass{CoreUObject::FReflectionRegistry::FindClass(NextGameMode)};

								if (ModeClass != nullptr && ModeClass->CanCreate() && ModeClass->IsChildOf(Engine::AGameMode::StaticClass())) {
									std::unique_ptr<CoreUObject::UObject> DefaultObj{ModeClass->CreateInstance()};

									if (const Engine::AGameMode* DefaultMode{CoreUObject::Cast<Engine::AGameMode>(DefaultObj.get())}) {
										Settings->SetDefaultPawnClass(DefaultMode->GetDefaultPawnClassName());
										Settings->SetPlayerControllerClass(DefaultMode->GetPlayerControllerClassName());
										Settings->SetHUDClass(DefaultMode->GetHUDClassName());
										Settings->SetRespectGameInstancePawnSelection(DefaultMode->ShouldRespectGameInstancePawnSelection());
									}
								}
							}

							Context->EndSceneEdit(Token);
						}
					}

					const bool HasGameModeOverride{!Settings->GetGameModeOverride().empty()};
					ImGui::BeginDisabled(!HasGameModeOverride);

					if (MatchesFilter(Filter, "Default Pawn Class")) {
						const Core::TArray<Core::FString> PawnClasses{CollectDerivedClassNames(Engine::APawn::StaticClass())};
						Core::FString NextPawn{};

						if (DrawClassCombo("Default Pawn Class", "##DefaultPawnClass", Settings->GetDefaultPawnClass(), PawnClasses, NextPawn)) {
							const Uint64 Token{Context->BeginSceneEdit()};
							Settings->SetDefaultPawnClass(NextPawn);
							Context->EndSceneEdit(Token);
						}
					}

					if (MatchesFilter(Filter, "Player Controller Class")) {
						const Core::TArray<Core::FString> ControllerClasses{CollectDerivedClassNames(Engine::APlayerController::StaticClass())};
						Core::FString NextController{};

						if (DrawClassCombo("Player Controller Class", "##PlayerControllerClass", Settings->GetPlayerControllerClass(), ControllerClasses, NextController)) {
							const Uint64 Token{Context->BeginSceneEdit()};
							Settings->SetPlayerControllerClass(NextController);
							Context->EndSceneEdit(Token);
						}
					}

					if (MatchesFilter(Filter, "HUD Class")) {
						const Core::TArray<Core::FString> HudClasses{CollectDerivedClassNames(Engine::AHUD::StaticClass())};
						Core::FString NextHud{};

						if (DrawClassCombo("HUD Class", "##HUDClass", Settings->GetHUDClass(), HudClasses, NextHud)) {
							const Uint64 Token{Context->BeginSceneEdit()};
							Settings->SetHUDClass(NextHud);
							Context->EndSceneEdit(Token);
						}
					}

					if (MatchesFilter(Filter, "Respect GameInstance Pawn Selection")) {
						ImGui::TableNextRow();
						ImGui::TableSetColumnIndex(0);
						ImGui::AlignTextToFramePadding();
						ImGui::TextUnformatted("Use GameInstance Pawn");
						ImGui::TableSetColumnIndex(1);

						bool RespectSelection{Settings->ShouldRespectGameInstancePawnSelection()};

						if (ImGui::Checkbox("##RespectGameInstancePawn", &RespectSelection)) {
							const Uint64 Token{Context->BeginSceneEdit()};
							Settings->SetRespectGameInstancePawnSelection(RespectSelection);
							Context->EndSceneEdit(Token);
						}
					}

					ImGui::EndDisabled();
					ImGui::EndTable();
				}
			}
		}

		// 월드 및 물리 섹션
		if (MatchesFilter(Filter, "World Physics Gravity KillZ Bounds")) {
			if (ImGui::CollapsingHeader("World & Physics", ImGuiTreeNodeFlags_DefaultOpen)) {
				if (ImGui::BeginTable("##WorldSettingsPhysics", 2, TableFlags)) {
					ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 0.45f);
					ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.55f);

					if (MatchesFilter(Filter, "Override World Gravity")) {
						ImGui::TableNextRow();
						ImGui::TableSetColumnIndex(0);
						ImGui::AlignTextToFramePadding();
						ImGui::TextUnformatted("Override World Gravity");
						ImGui::TableSetColumnIndex(1);

						bool OverrideGravity{Settings->IsOverrideWorldGravity()};

						if (ImGui::Checkbox("##OverrideWorldGravity", &OverrideGravity)) {
							const Uint64 Token{Context->BeginSceneEdit()};
							Settings->SetOverrideWorldGravity(OverrideGravity);
							Context->EndSceneEdit(Token);
						}
					}

					if (MatchesFilter(Filter, "Global Gravity Z")) {
						ImGui::TableNextRow();
						ImGui::TableSetColumnIndex(0);
						ImGui::AlignTextToFramePadding();
						ImGui::TextUnformatted("Global Gravity Z");
						ImGui::TableSetColumnIndex(1);
						ImGui::SetNextItemWidth(-1.0f);

						ImGui::BeginDisabled(!Settings->IsOverrideWorldGravity());
						float GravityZ{Settings->GetGlobalGravityZ()};

						if (ImGui::DragFloat("##GlobalGravityZ", &GravityZ, 0.1f, -100.0f, 100.0f, "%.2f m/s^2")) {
							const Uint64 Token{Context->BeginSceneEdit()};
							Settings->SetGlobalGravityZ(GravityZ);
							Context->EndSceneEdit(Token);
						}

						ImGui::EndDisabled();
					}

					if (MatchesFilter(Filter, "Enable World Bounds Checks")) {
						ImGui::TableNextRow();
						ImGui::TableSetColumnIndex(0);
						ImGui::AlignTextToFramePadding();
						ImGui::TextUnformatted("World Bounds Checks");
						ImGui::TableSetColumnIndex(1);

						bool BoundsChecks{Settings->IsWorldBoundsChecksEnabled()};

						if (ImGui::Checkbox("##WorldBoundsChecks", &BoundsChecks)) {
							const Uint64 Token{Context->BeginSceneEdit()};
							Settings->SetWorldBoundsChecksEnabled(BoundsChecks);
							Context->EndSceneEdit(Token);
						}
					}

					if (MatchesFilter(Filter, "Kill Z")) {
						ImGui::TableNextRow();
						ImGui::TableSetColumnIndex(0);
						ImGui::AlignTextToFramePadding();
						ImGui::TextUnformatted("Kill Z");
						ImGui::TableSetColumnIndex(1);
						ImGui::SetNextItemWidth(-1.0f);

						ImGui::BeginDisabled(!Settings->IsWorldBoundsChecksEnabled());
						float KillZ{Settings->GetKillZ()};

						if (ImGui::DragFloat("##KillZ", &KillZ, 1.0f, -100000.0f, 100000.0f, "%.1f m")) {
							const Uint64 Token{Context->BeginSceneEdit()};
							Settings->SetKillZ(KillZ);
							Context->EndSceneEdit(Token);
						}

						ImGui::EndDisabled();
					}

					ImGui::EndTable();
				}
			}
		}

		// 시간 배속 섹션
		if (MatchesFilter(Filter, "Time Dilation Speed")) {
			if (ImGui::CollapsingHeader("Time", ImGuiTreeNodeFlags_DefaultOpen)) {
				if (ImGui::BeginTable("##WorldSettingsTime", 2, TableFlags)) {
					ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 0.45f);
					ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.55f);

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted("Time Dilation");
					ImGui::TableSetColumnIndex(1);
					ImGui::SetNextItemWidth(-1.0f);

					float TimeDilation{Settings->GetTimeDilation()};

					if (ImGui::DragFloat("##TimeDilation", &TimeDilation, 0.05f, 0.01f, 20.0f, "%.2fx")) {
						const Uint64 Token{Context->BeginSceneEdit()};
						Settings->SetTimeDilation(TimeDilation);
						Context->EndSceneEdit(Token);
					}

					ImGui::EndTable();
				}
			}
		}

		// 레벨 전환 기본 설정 섹션
		if (MatchesFilter(Filter, "Level Transition Mode Target Map Loading UI Widget")) {
			if (ImGui::CollapsingHeader("Level Transition", ImGuiTreeNodeFlags_DefaultOpen)) {
				if (ImGui::BeginTable("##WorldSettingsTransition", 2, TableFlags)) {
					ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 0.45f);
					ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.55f);

					if (MatchesFilter(Filter, "Default Transition Mode")) {
						ImGui::TableNextRow();
						ImGui::TableSetColumnIndex(0);
						ImGui::AlignTextToFramePadding();
						ImGui::TextUnformatted("Default Transition Mode");
						ImGui::TableSetColumnIndex(1);
						ImGui::SetNextItemWidth(-1.0f);

						const Engine::ELevelTransitionMode CurrentMode{Settings->GetDefaultTransitionMode()};
						const Core::TStaticArray<Engine::ELevelTransitionMode, 2> Modes{
							Engine::ELevelTransitionMode::Direct,
							Engine::ELevelTransitionMode::LoadingScreen
						};

						if (ImGui::BeginCombo("##DefaultTransitionMode", TransitionModeLabel(CurrentMode))) {
							for (const Engine::ELevelTransitionMode Candidate : Modes) {
								const bool Selected{CurrentMode == Candidate};

								if (ImGui::Selectable(TransitionModeLabel(Candidate), Selected)) {
									if (CurrentMode != Candidate) {
										const Uint64 Token{Context->BeginSceneEdit()};
										Settings->SetDefaultTransitionMode(Candidate);
										Context->EndSceneEdit(Token);
									}
								}

								if (Selected) {
									ImGui::SetItemDefaultFocus();
								}
							}

							ImGui::EndCombo();
						}
					}

					const Engine::ELevelTransitionMode ActiveTransitionMode{Settings->GetDefaultTransitionMode()};
					Core::TArray<Core::FString> ScenePaths{};

					if (mAssetCatalog != nullptr) {
						for (const Editor::FEditorAssetEntry& Entry : mAssetCatalog->GetEntries()) {
							if (Entry.GetType().has_value() && Entry.GetType().value() == Asset::EAssetType::Scene) {
								ScenePaths.push_back(Core::FilePath::ToGenericUtf8(Entry.GetPath()));
							}
						}
					}

					if (MatchesFilter(Filter, "Default Target Map Destination")) {
						Core::FString NextTargetMap{};

						if (DrawClassCombo("Default Target Map", "##DefaultTargetMap", Settings->GetDefaultTargetMap(), ScenePaths, NextTargetMap)) {
							const Uint64 Token{Context->BeginSceneEdit()};
							Settings->SetDefaultTargetMap(NextTargetMap);
							Context->EndSceneEdit(Token);
						}
					}

					if (ActiveTransitionMode == Engine::ELevelTransitionMode::LoadingScreen && MatchesFilter(Filter, "Default Loading UI Widget")) {
						ImGui::TableNextRow();
						ImGui::TableSetColumnIndex(0);
						ImGui::AlignTextToFramePadding();
						ImGui::TextUnformatted("Default Loading UI");
						ImGui::TableSetColumnIndex(1);
						ImGui::SetNextItemWidth(-1.0f);

						Core::FString NextWidget{Settings->GetDefaultLoadingWidget()};

						if (mMutableAssetCatalog != nullptr && mThumbnails != nullptr) {
							if (mLoadingWidgetPicker.Draw(*mMutableAssetCatalog, *mThumbnails, "##DefaultLoadingWidget", NextWidget, Asset::EAssetType::Widget, {}, "Default Loading Screen", "", false)) {
								const Uint64 Token{Context->BeginSceneEdit()};
								Settings->SetDefaultLoadingWidget(NextWidget);
								Context->EndSceneEdit(Token);
							}
						} else {
							Core::TArray<Core::FString> WidgetPaths{};

							if (mAssetCatalog != nullptr) {
								for (const Editor::FEditorAssetEntry& Entry : mAssetCatalog->GetEntries()) {
									if (Entry.GetType().has_value() && Entry.GetType().value() == Asset::EAssetType::Widget) {
										WidgetPaths.push_back(Core::FilePath::ToGenericUtf8(Entry.GetPath()));
									}
								}
							}

							Core::FString SelectedWidget{};

							if (DrawClassCombo("Default Loading UI", "##DefaultLoadingWidgetFallback", Settings->GetDefaultLoadingWidget(), WidgetPaths, SelectedWidget)) {
								const Uint64 Token{Context->BeginSceneEdit()};
								Settings->SetDefaultLoadingWidget(SelectedWidget);
								Context->EndSceneEdit(Token);
							}
						}
					}

					ImGui::EndTable();
				}
			}
		}

		// 월드 파티션 격자 및 스트리밍 설정과 수동 빌드 제어
		if (MatchesFilter(Filter, "World Partition Enabled Grid Origin Cell Size Activation Loading Unloading Budget Jobs Build")) {
			if (ImGui::CollapsingHeader("World Partition", ImGuiTreeNodeFlags_DefaultOpen)) {
				if (ImGui::BeginTable("##WorldSettingsPartition", 2, TableFlags)) {
					ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 0.45f);
					ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.55f);

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted("Enabled");
					ImGui::TableSetColumnIndex(1);
					bool Enabled{Settings->IsWorldPartitionEnabled()};

					if (ImGui::Checkbox("##WPEnabled", &Enabled)) {
						const Uint64 Token{Context->BeginSceneEdit()};
						Settings->SetWorldPartitionEnabled(Enabled);
						Context->EndSceneEdit(Token);
					}

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted("Grid Origin");
					ImGui::TableSetColumnIndex(1);
					ImGui::SetNextItemWidth(-1.0f);
					FVector Origin{Settings->GetWorldPartitionGridOrigin()};
					float OriginValues[3]{Origin.x, Origin.y, Origin.z};

					if (ImGui::DragFloat3("##WPOrigin", OriginValues, 1.0f)) {
						const Uint64 Token{Context->BeginSceneEdit()};
						Settings->SetWorldPartitionGridOrigin({OriginValues[0], OriginValues[1], OriginValues[2]});
						Context->EndSceneEdit(Token);
					}

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted("Cell Size (m)");
					ImGui::TableSetColumnIndex(1);
					ImGui::SetNextItemWidth(-1.0f);
					float CellSize{Settings->GetWorldPartitionCellSize()};

					if (ImGui::DragFloat("##WPCellSize", &CellSize, 1.0f, 4.0f, 16384.0f, "%.1f")) {
						const Uint64 Token{Context->BeginSceneEdit()};
						Settings->SetWorldPartitionCellSize(CellSize);
						Context->EndSceneEdit(Token);
					}

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted("Activation Range (m)");
					ImGui::TableSetColumnIndex(1);
					ImGui::SetNextItemWidth(-1.0f);
					float ActivationRange{Settings->GetWorldPartitionActivationRange()};

					if (ImGui::DragFloat("##WPActivationRange", &ActivationRange, 1.0f, 4.0f, 100000.0f, "%.1f")) {
						const Uint64 Token{Context->BeginSceneEdit()};
						Settings->SetWorldPartitionActivationRange(ActivationRange);
						Context->EndSceneEdit(Token);
					}

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted("Loading Range (m)");
					ImGui::TableSetColumnIndex(1);
					ImGui::SetNextItemWidth(-1.0f);
					float LoadRange{Settings->GetWorldPartitionLoadRange()};

					if (ImGui::DragFloat("##WPLoadRange", &LoadRange, 1.0f, 4.0f, 120000.0f, "%.1f")) {
						const Uint64 Token{Context->BeginSceneEdit()};
						Settings->SetWorldPartitionLoadRange(LoadRange);
						Context->EndSceneEdit(Token);
					}

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted("Unloading Range (m)");
					ImGui::TableSetColumnIndex(1);
					ImGui::SetNextItemWidth(-1.0f);
					float UnloadRange{Settings->GetWorldPartitionUnloadRange()};

					if (ImGui::DragFloat("##WPUnloadRange", &UnloadRange, 1.0f, 5.0f, 150000.0f, "%.1f")) {
						const Uint64 Token{Context->BeginSceneEdit()};
						Settings->SetWorldPartitionUnloadRange(UnloadRange);
						Context->EndSceneEdit(Token);
					}

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted("Streaming Budget (ms)");
					ImGui::TableSetColumnIndex(1);
					ImGui::SetNextItemWidth(-1.0f);
					float BudgetMs{Settings->GetWorldPartitionStreamingBudgetMs()};

					if (ImGui::DragFloat("##WPBudgetMs", &BudgetMs, 0.25f, 0.25f, 33.0f, "%.2f")) {
						const Uint64 Token{Context->BeginSceneEdit()};
						Settings->SetWorldPartitionStreamingBudgetMs(BudgetMs);
						Context->EndSceneEdit(Token);
					}

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted("Max Concurrent Load Jobs");
					ImGui::TableSetColumnIndex(1);
					ImGui::SetNextItemWidth(-1.0f);
					Int32 MaxJobs{Settings->GetWorldPartitionMaxConcurrentLoadJobs()};

					if (ImGui::DragInt("##WPMaxJobs", &MaxJobs, 1.0f, 1, 16)) {
						const Uint64 Token{Context->BeginSceneEdit()};
						Settings->SetWorldPartitionMaxConcurrentLoadJobs(MaxJobs);
						Context->EndSceneEdit(Token);
					}

					const auto& Build{Context->GetWorldPartitionCache().GetBuildSnapshot(*Context)};
					const Engine::FWorldPartitionManifest& Manifest{Build.mManifest};
					const Engine::EWorldPartitionBuildStatus Status{Build.mStatus};
					const char* StatusText{"Disabled"};

					if (Status == Engine::EWorldPartitionBuildStatus::NotBuilt) {
						StatusText = "Not Built";
					} else if (Status == Engine::EWorldPartitionBuildStatus::Dirty) {
						StatusText = "Dirty";
					} else if (Status == Engine::EWorldPartitionBuildStatus::Ready) {
						StatusText = "Ready";
					} else if (Status == Engine::EWorldPartitionBuildStatus::Failed) {
						StatusText = "Failed";
					}

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::TextDisabled("Build Status");
					ImGui::TableSetColumnIndex(1);
					ImGui::TextUnformatted(StatusText);

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::TextDisabled("Last Build");
					ImGui::TableSetColumnIndex(1);
					ImGui::TextUnformatted(Manifest.mBuildId.empty() ? "None" : Manifest.mBuildId.c_str());

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::TextDisabled("Generated Cell Count");
					ImGui::TableSetColumnIndex(1);
					ImGui::Text("%u", static_cast<unsigned>(Manifest.mCells.size()));

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::TextDisabled("Build Action");
					ImGui::TableSetColumnIndex(1);
					ImGui::BeginDisabled(!Settings->IsWorldPartitionEnabled());

					if (ImGui::Button("Build World Partition", ImVec2{-1.0f, 0.0f})) {
						if (Context->GetScenePath().empty()) {
							Context->AddLog("Save the scene before building World Partition.");
						} else {
							bool Saved{true};

							if (Context->IsSceneDirty()) {
								Saved = Context->SaveScene(Context->GetScenePath());
							}

							if (Saved && Context->GetEngine() != nullptr) {
								if (const Engine::FWorldContext* WorldContext{Context->GetEngine()->GetWorldContext(Context->GetWorldHandle())}) {
									Editor::FWorldPartitionBuildReport Report{};
									Editor::FWorldPartitionBuilder::BuildPartition(*WorldContext, Context->GetScenePath(), Settings->GetWorldPartitionSettings(), Report);
									Context->GetWorldPartitionCache().InvalidateBuildStatus();

									if (Report.mSucceeded) {
										Context->AddLog("World Partition build succeeded (" + std::to_string(Report.mGeneratedCellCount) + " cells)");
									} else if (!Report.mError.empty()) {
										Context->AddLog("World Partition build failed: " + Report.mError);
									}
								}
							}
						}
					}

					ImGui::EndDisabled();
					ImGui::EndTable();
				}
			}
		}

		ImGui::EndDisabled();

		// 현재 월드 런타임 상태 요약
		if (MatchesFilter(Filter, "Runtime Status WorldType GameMode Controller HUD GameInstance")) {
			if (ImGui::CollapsingHeader("Runtime Status", ImGuiTreeNodeFlags_DefaultOpen)) {
				if (ImGui::BeginTable("##WorldSettingsStatus", 2, TableFlags)) {
					ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 0.45f);
					ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.55f);

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::TextDisabled("World Type");
					ImGui::TableSetColumnIndex(1);
					ImGui::TextUnformatted(WorldTypeLabel(World->GetWorldType()));

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::TextDisabled("Active GameMode");
					ImGui::TableSetColumnIndex(1);
					const Engine::AGameMode* ActiveMode{World->GetAuthGameMode()};
					ImGui::TextUnformatted(ActiveMode != nullptr ? ActiveMode->GetName().c_str() : "None");

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::TextDisabled("Player Controller");
					ImGui::TableSetColumnIndex(1);
					const Engine::APlayerController* ActiveController{World->GetFirstPlayerController()};
					ImGui::TextUnformatted(ActiveController != nullptr ? ActiveController->GetName().c_str() : "None");

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::TextDisabled("HUD");
					ImGui::TableSetColumnIndex(1);
					const Engine::AHUD* ActiveHud{World->GetHUD()};
					ImGui::TextUnformatted(ActiveHud != nullptr ? ActiveHud->GetName().c_str() : "None");

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::TextDisabled("GameInstance Pawn");
					ImGui::TableSetColumnIndex(1);
					const Engine::UGameInstance* GameInstance{World->GetGameInstance()};
					const Core::FString SelectedPawn{GameInstance != nullptr ? GameInstance->GetSelectedPlayerPawnClassName() : Core::FString{}};
					ImGui::TextUnformatted(SelectedPawn.empty() ? "None" : SelectedPawn.c_str());

					ImGui::EndTable();
				}
			}
		}
	}

}
