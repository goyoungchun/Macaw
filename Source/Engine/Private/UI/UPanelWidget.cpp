#include "Engine/UI/UPanelWidget.h"

#include <algorithm>
#include <utility>

namespace Engine {

	UPanelWidget::UPanelWidget() = default;

	UPanelWidget::~UPanelWidget() {
		ClearChildren();
	}

	Engine::UWidget* UPanelWidget::AddChild(std::unique_ptr<Engine::UWidget> Child) {
		if (Child == nullptr || Child.get() == this) {
			return nullptr;
		}

		Engine::UWidget* RawChild{Child.get()};
		RawChild->SetParentWidget(this);
		RawChild->SetOuter(this);
		mChildren.push_back(std::move(Child));

		return RawChild;
	}

	bool UPanelWidget::RemoveChild(Engine::UWidget* Child) {
		if (Child == nullptr) {
			return false;
		}

		for (Core::TArray<std::unique_ptr<Engine::UWidget>>::iterator It{mChildren.begin()}; It != mChildren.end(); ++It) {
			if (It->get() == Child) {
				(*It)->SetParentWidget(nullptr);
				mChildren.erase(It);

				return true;
			}
		}

		return false;
	}

	void UPanelWidget::ClearChildren() {
		for (const auto& Child : mChildren) {
			if (Child != nullptr) {
				Child->SetParentWidget(nullptr);
			}
		}

		mChildren.clear();
	}

	const Core::TArray<std::unique_ptr<Engine::UWidget>>& UPanelWidget::GetChildren() const {
		return mChildren;
	}

	Index_t UPanelWidget::GetChildrenCount() const {
		return mChildren.size();
	}

	void UPanelWidget::NativeTick(float DeltaTime) {
		Engine::UWidget::NativeTick(DeltaTime);

		for (const auto& Child : mChildren) {
			if (Child != nullptr) {
				Child->NativeTick(DeltaTime);
			}
		}
	}

}
