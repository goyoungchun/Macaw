#include "Editor/Subsystem/ULevelEditorSubsystem.h"
#include "Editor/EditorEngine.h"

namespace Editor {

    bool ULevelEditorSubsystem::NewLevel() {
        auto* Engine{GetEditorEngine()};
        return Engine != nullptr && Engine->GetEditorContext()->NewScene();
    }

    bool ULevelEditorSubsystem::LoadLevel(const std::filesystem::path& Path) {
        auto* Engine{GetEditorEngine()};
        return Engine != nullptr && Engine->GetEditorContext()->LoadScene(Path);
    }

    bool ULevelEditorSubsystem::SaveLevel(const std::filesystem::path& Path) {
        auto* Engine{GetEditorEngine()};
        return Engine != nullptr && Engine->GetEditorContext()->SaveScene(Path);
    }

    bool ULevelEditorSubsystem::RequestPlay(Core::FInput* Input) {
        auto* Engine{GetEditorEngine()};
        return Engine != nullptr && Engine->GetPlaySession()->Start(Input);
    }

	bool ULevelEditorSubsystem::RequestSimulate(Core::FInput* Input) {
		Editor::UEditorEngine* Engine{GetEditorEngine()};
		return Engine != nullptr && Engine->GetPlaySession()->Start(Input, Editor::FPlayInEditorSession::EMode::Simulate);
	}

    bool ULevelEditorSubsystem::RequestStop() {
        auto* Engine{GetEditorEngine()};
        return Engine != nullptr && Engine->GetPlaySession()->Stop();
    }

}
