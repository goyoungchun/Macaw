#include "Engine/UI/UCanvasPanel.h"

namespace Engine {

	UCanvasPanel::UCanvasPanel() = default;

	UCanvasPanel::~UCanvasPanel() = default;

	void UCanvasPanel::CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const {
		if (!IsRendered()) {
			return;
		}

		const float NextOpacity{EffectiveOpacity * GetRenderOpacity()};

		if (NextOpacity <= 0.0001f) {
			return;
		}

		const Int32 NextZOrder{BaseZOrder + GetZOrder()};

		for (const auto& Child : mChildren) {
			if (Child == nullptr || !Child->IsRendered()) {
				continue;
			}

			const Engine::FWidgetRect ChildRect{Child->ComputeRect(AllocatedRect)};
			Child->CollectDrawCommands(ChildRect, NextOpacity, NextZOrder, OutDrawList);
		}
	}

	bool UCanvasPanel::HandlePointerMove(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		if (!IsRendered()) {
			return false;
		}

		bool Handled{};

		for (Index_t Index{mChildren.size()}; Index > 0; --Index) {
			Engine::UWidget* Child{mChildren[Index - 1].get()};

			if (Child == nullptr || !Child->IsRendered()) {
				continue;
			}

			const Engine::FWidgetRect ChildRect{Child->ComputeRect(AllocatedRect)};

			if (Child->HandlePointerMove(ChildRect, PointerPosition)) {
				Handled = true;
			}
		}

		return Handled;
	}

	bool UCanvasPanel::HandlePointerDown(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		if (!IsHitTestable()) {
			return false;
		}

		for (Index_t Index{mChildren.size()}; Index > 0; --Index) {
			Engine::UWidget* Child{mChildren[Index - 1].get()};

			if (Child == nullptr || !Child->IsHitTestable()) {
				continue;
			}

			const Engine::FWidgetRect ChildRect{Child->ComputeRect(AllocatedRect)};

			if (Child->HandlePointerDown(ChildRect, PointerPosition)) {
				return true;
			}
		}

		return false;
	}

	bool UCanvasPanel::HandlePointerUp(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		if (!IsRendered()) {
			return false;
		}

		bool Handled{};

		for (Index_t Index{mChildren.size()}; Index > 0; --Index) {
			Engine::UWidget* Child{mChildren[Index - 1].get()};

			if (Child == nullptr || !Child->IsRendered()) {
				continue;
			}

			const Engine::FWidgetRect ChildRect{Child->ComputeRect(AllocatedRect)};

			if (Child->HandlePointerUp(ChildRect, PointerPosition)) {
				Handled = true;
			}
		}

		return Handled;
	}

}
