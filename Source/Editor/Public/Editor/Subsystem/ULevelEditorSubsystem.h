/**
 * @file
 * @brief 레벨의 생성·저장·로드와 에디터 플레이 세션 제어를 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Editor/Subsystem/UEditorSubsystem.h"
#include <filesystem>
#include "ULevelEditorSubsystem.generated.h"

namespace Core {
    class FInput;
}

namespace Editor {

    /** @brief 현재 에디터 엔진에서 레벨 파일 작업과 플레이 상태 전환을 요청합니다. */
    UCLASS()
    class ULevelEditorSubsystem final : public Editor::UEditorSubsystem {
        GENERATED_BODY()

    public:
        /**
         * @brief 에디터에서 새 장면의 생성을 요청합니다.
         * @return 새 장면을 생성했으면 true입니다.
         */
        bool NewLevel();
        /**
         * @brief 지정한 파일의 장면을 편집 월드에 엽니다.
         * @param[in] Path 열 장면 파일의 경로입니다.
         * @return 장면을 열었으면 true입니다.
         */
        bool LoadLevel(const std::filesystem::path& Path);
        /**
         * @brief 현재 편집 장면을 지정한 경로에 저장합니다.
         * @param[in] Path 저장할 장면 파일의 경로입니다.
         * @return 장면 저장에 성공했으면 true입니다.
         */
        bool SaveLevel(const std::filesystem::path& Path);

        /**
         * @brief 플레이 모드의 에디터 세션을 시작합니다.
         * @param[in] Input 플레이 세션에 전달할 입력 객체입니다.
         * @return 플레이 세션이 시작되었으면 true입니다.
         */
        bool RequestPlay(Core::FInput* Input);
        /**
         * @brief 플레이어 입력 없이 시뮬레이션 모드로 에디터 세션을 시작합니다.
         * @return 시뮬레이션 세션이 시작되었으면 true입니다.
         */
		// 시뮬레이션 모드로 세션을 시작하며 추후 빙의 전환용 입력 객체를 함께 전달 가능
		bool RequestSimulate(Core::FInput* Input = nullptr);
        /**
         * @brief 실행 중인 플레이 또는 시뮬레이션 세션에 종료를 요청합니다.
         * @return 세션 종료 요청이 성공했으면 true입니다.
         */
        bool RequestStop();
    };

}
