#include "RmlUiInputProxy.h"
#include <RmlUi/Core/ElementDocument.h>
#include <UnigineConsole.h>
#include <UnigineLog.h>
#include <UnigineTimer.h>

#include <algorithm>
#include <cmath>
#include <iterator>

using EngineInput = Unigine::Input;

namespace
{
Rml::Input::KeyIdentifier convertKey(EngineInput::KEY key)
{
	using namespace Rml::Input;
	switch (key)
	{
#define KEY(engine, rml) \
	case EngineInput::KEY_##engine: return KI_##rml
		KEY(A, A);
		KEY(B, B);
		KEY(C, C);
		KEY(D, D);
		KEY(E, E);
		KEY(F, F);
		KEY(G, G);
		KEY(H, H);
		KEY(I, I);
		KEY(J, J);
		KEY(K, K);
		KEY(L, L);
		KEY(M, M);
		KEY(N, N);
		KEY(O, O);
		KEY(P, P);
		KEY(Q, Q);
		KEY(R, R);
		KEY(S, S);
		KEY(T, T);
		KEY(U, U);
		KEY(V, V);
		KEY(W, W);
		KEY(X, X);
		KEY(Y, Y);
		KEY(Z, Z);
		KEY(DIGIT_0, 0);
		KEY(DIGIT_1, 1);
		KEY(DIGIT_2, 2);
		KEY(DIGIT_3, 3);
		KEY(DIGIT_4, 4);
		KEY(DIGIT_5, 5);
		KEY(DIGIT_6, 6);
		KEY(DIGIT_7, 7);
		KEY(DIGIT_8, 8);
		KEY(DIGIT_9, 9);
		KEY(ESC, ESCAPE);
		KEY(TAB, TAB);
		KEY(ENTER, RETURN);
		KEY(SPACE, SPACE);
		KEY(BACKSPACE, BACK);
		KEY(DELETE, DELETE);
		KEY(INSERT, INSERT);
		KEY(LEFT, LEFT);
		KEY(RIGHT, RIGHT);
		KEY(UP, UP);
		KEY(DOWN, DOWN);
		KEY(HOME, HOME);
		KEY(END, END);
		KEY(PGUP, PRIOR);
		KEY(PGDOWN, NEXT);
		KEY(LEFT_SHIFT, LSHIFT);
		KEY(RIGHT_SHIFT, RSHIFT);
		KEY(LEFT_CTRL, LCONTROL);
		KEY(RIGHT_CTRL, RCONTROL);
		KEY(LEFT_ALT, LMENU);
		KEY(RIGHT_ALT, RMENU);
		KEY(F1, F1);
		KEY(F2, F2);
		KEY(F3, F3);
		KEY(F4, F4);
		KEY(F5, F5);
		KEY(F6, F6);
		KEY(F7, F7);
		KEY(F8, F8);
		KEY(F9, F9);
		KEY(F10, F10);
		KEY(F11, F11);
		KEY(F12, F12);
		KEY(NUMPAD_DIGIT_0, NUMPAD0);
		KEY(NUMPAD_DIGIT_1, NUMPAD1);
		KEY(NUMPAD_DIGIT_2, NUMPAD2);
		KEY(NUMPAD_DIGIT_3, NUMPAD3);
		KEY(NUMPAD_DIGIT_4, NUMPAD4);
		KEY(NUMPAD_DIGIT_5, NUMPAD5);
		KEY(NUMPAD_DIGIT_6, NUMPAD6);
		KEY(NUMPAD_DIGIT_7, NUMPAD7);
		KEY(NUMPAD_DIGIT_8, NUMPAD8);
		KEY(NUMPAD_DIGIT_9, NUMPAD9);
		KEY(NUMPAD_ENTER, NUMPADENTER);
		KEY(NUMPAD_PLUS, ADD);
		KEY(NUMPAD_MINUS, SUBTRACT);
		KEY(NUMPAD_MULTIPLY, MULTIPLY);
		KEY(NUMPAD_DIVIDE, DIVIDE);
		KEY(NUMPAD_DOT, DECIMAL);
#undef KEY
		default: return KI_UNKNOWN;
	}
}
} // namespace

bool RmlUiInputProxy::isOverElement(Rml::Context *context)
{
	// Unlike Context::IsMouseInteracting(), hovering the document body itself does
	// not count: a full-screen HUD must not swallow clicks meant for the world.
	Rml::Element *hover = context->GetHoverElement();
	return hover && hover != context->GetRootElement() && hover != hover->GetOwnerDocument();
}

bool RmlUiInputProxy::isMouseCaptured() const
{
	return hover_ || capture_[0] || capture_[1] || capture_[2] || modal_;
}

bool RmlUiInputProxy::isKeyboardCaptured() const
{
	if (!focus_)
		return false;
	// Any element is focusable by a click (focus: auto), so only text entry counts:
	// a focused button or panel must not block the game's hotkeys.
	Rml::Element *focus = focus_->GetFocusElement();
	if (!focus)
		return false;
	const Rml::String &tag = focus->GetTagName();
	if (tag == "textarea")
		return true;
	if (tag != "input")
		return false;
	const Rml::String type = focus->GetAttribute<Rml::String>("type", "text");
	return type == "text" || type == "password";
}

void RmlUiInputProxy::setArea(Rml::Context *context, Unigine::Math::ivec4 area, float zoom)
{
	if (area.z > 0 && area.w > 0)
		areas_[context] = {area, zoom > 0.0f ? zoom : 1.0f};
	else
		areas_.erase(context);
}

bool RmlUiInputProxy::toLocal(Rml::Context *context, int x, int y, Unigine::Math::ivec2 &local) const
{
	auto it = areas_.find(context);
	if (it == areas_.end())
	{
		local = Unigine::Math::ivec2(x, y);
		return true;
	}
	const Unigine::Math::ivec4 &area = it->second.rect;
	const float zoom = it->second.zoom;
	local = Unigine::Math::ivec2(int(std::floor(float(x - area.x) / zoom)), int(std::floor(float(y - area.y) / zoom)));
	return x >= area.x && y >= area.y && x < area.x + area.z && y < area.y + area.w;
}

void RmlUiInputProxy::forget(Rml::Context *context)
{
	areas_.erase(context);
	if (hover_ == context)
		hover_ = nullptr;
	for (auto &capture : capture_)
		if (capture == context)
			capture = nullptr;
	if (focus_ == context)
	{
		std::fill(std::begin(keys_), std::end(keys_), false);
		focus_ = nullptr;
	}
	if (modal_ == context)
		modal_ = nullptr;
}

void RmlUiInputProxy::releaseKeys()
{
	for (int i = 0; i < int(EngineInput::NUM_KEYS); ++i)
	{
		if (!keys_[i])
			continue;
		keys_[i] = false;
		const auto converted = convertKey(EngineInput::KEY(i));
		if (focus_ && converted != Rml::Input::KI_UNKNOWN)
			focus_->ProcessKeyUp(converted, 0);
	}
}

void RmlUiInputProxy::setFocus(Rml::Context *context)
{
	if (context == focus_)
		return;
	releaseKeys();
	std::fill(std::begin(direction_held_), std::end(direction_held_), false);
	if (focus_)
	{
		if (auto *element = focus_->GetFocusElement())
			element->Blur();
	}
	focus_ = context;
}

void RmlUiInputProxy::cancel(const std::vector<Rml::Context *> &contexts)
{
	if (!active_)
		return;

	for (int i = 0; i < 3; ++i)
	{
		if (capture_[i])
			capture_[i]->ProcessMouseButtonUp(i, 0);
		capture_[i] = nullptr;
	}
	for (auto *context : contexts)
		context->ProcessMouseLeave();
	hover_ = nullptr;
	// The focused document stays focused (e.g. a menu after Alt+Tab); only the
	// keys held at this moment are released.
	releaseKeys();
	std::fill(std::begin(direction_held_), std::end(direction_held_), false);
	active_ = false;
}

void RmlUiInputProxy::mouseMove(const std::vector<Rml::Context *> &contexts, int x, int y)
{
	Rml::Context *hover = nullptr;
	for (auto *context : contexts)
	{
		Unigine::Math::ivec2 local;
		if (!toLocal(context, x, y, local))
			continue;
		context->ProcessMouseMove(local.x, local.y, modifiers());
		if (isOverElement(context))
		{
			hover = context;
			break;
		}
	}
	// Contexts below the hovered one did not get the move; take the mouse away
	// from the one that had it before.
	if (hover_ && hover_ != hover)
	{
		bool moved = false;
		for (auto *context : contexts)
		{
			if (context == hover_)
				break;
			moved |= context == hover;
		}
		if (moved || !hover)
			hover_->ProcessMouseLeave();
	}
	hover_ = hover;
}

void RmlUiInputProxy::update(const std::vector<Rml::Context *> &contexts, Rml::Context *modal, const Unigine::EngineWindowPtr &window)
{
	modal_ = modal;
	// A modal document keeps the focus unless something above it has it.
	if (modal_ && std::find(contexts.begin(), contexts.end(), focus_) == contexts.end())
		setFocus(modal_);

	if (!window->isFocused() || Unigine::Console::isActive())
	{
		cancel(contexts);
		return;
	}

	active_ = true;

	auto size = window->getClientSize();
	auto pixels = window->getClientRenderSize();

	if (size.x <= 0 || size.y <= 0)
		return;

	float scale_x = float(pixels.x) / size.x;
	float scale_y = float(pixels.y) / size.y;
	bool initial_down[EngineInput::NUM_KEYS]{};

	Unigine::Vector<Unigine::InputEventPtr> events;
	EngineInput::getEventsBuffer(0, events);
	for (const auto &event : events)
	{
		if (event->getType() == Unigine::InputEvent::INPUT_EVENT_KEYBOARD)
		{
			if (!focus_)
				continue;

			const auto *key = static_cast<Unigine::InputEventKeyboard *>(event.get());
			auto code = key->getKey();
			bool up = key->getAction() == Unigine::InputEventKeyboard::ACTION_UP;
			// A key pressed before the focus moved here is released elsewhere.
			if (up && !keys_[code])
				continue;
			keys_[code] = !up;

			if (key->getAction() == Unigine::InputEventKeyboard::ACTION_DOWN)
				initial_down[code] = true;

			if (key->getAction() == Unigine::InputEventKeyboard::ACTION_REPEAT && initial_down[code])
				continue;

			const auto converted = convertKey(code);
			if (converted == Rml::Input::KI_UNKNOWN)
				continue;

			if (up)
				focus_->ProcessKeyUp(converted, modifiers());
			else
				focus_->ProcessKeyDown(converted, modifiers());

		} else if (event->getType() == Unigine::InputEvent::INPUT_EVENT_TEXT)
		{
			auto code = static_cast<Unigine::InputEventText *>(event.get())->getUnicode();
			if (focus_ && code >= 32 && code != 127)
				focus_->ProcessTextInput(Rml::Character(code));
		} else if (event->getType() == Unigine::InputEvent::INPUT_EVENT_MOUSE_MOTION || event->getType() == Unigine::InputEvent::INPUT_EVENT_MOUSE_BUTTON || event->getType() == Unigine::InputEvent::INPUT_EVENT_MOUSE_WHEEL)
		{
			auto pos = window->globalToLocalUnitPosition(event->getMousePosition());
			const int x = int(pos.x * scale_x);
			const int y = int(pos.y * scale_y);
			// While a button is held, the pressing context keeps receiving the mouse
			// (drag of a slider or scrollbar outside its document).
			Rml::Context *captured = nullptr;
			for (auto *capture : capture_)
				captured = captured ? captured : capture;
			if (captured)
			{
				// A drag goes on outside of the document's area.
				Unigine::Math::ivec2 local;
				toLocal(captured, x, y, local);
				captured->ProcessMouseMove(local.x, local.y, modifiers());
			} else
			{
				mouseMove(contexts, x, y);
			}

			if (event->getType() == Unigine::InputEvent::INPUT_EVENT_MOUSE_BUTTON)
			{
				const auto *button = static_cast<Unigine::InputEventMouseButton *>(event.get());
				int index = -1;

				switch (button->getButton())
				{
					case EngineInput::MOUSE_BUTTON_LEFT: index = 0; break;
					case EngineInput::MOUSE_BUTTON_RIGHT: index = 1; break;
					case EngineInput::MOUSE_BUTTON_MIDDLE: index = 2; break;
					default: index = -1; break;
				}

				if (index < 0)
					continue;

				if (button->getAction() == Unigine::InputEventMouseButton::ACTION_DOWN)
				{
					// A click outside of any UI element returns the keyboard to the game
					// (or to the modal document).
					setFocus(hover_ ? hover_ : modal_);
					if (hover_ && !capture_[index])
					{
						capture_[index] = hover_;
						hover_->ProcessMouseButtonDown(index, modifiers());
					}
				} else if (capture_[index])
				{
					Rml::Context *context = capture_[index];
					capture_[index] = nullptr;
					context->ProcessMouseButtonUp(index, modifiers());
					// Hover was frozen during the capture; recompute it.
					mouseMove(contexts, x, y);
				}
			} else if (event->getType() == Unigine::InputEvent::INPUT_EVENT_MOUSE_WHEEL)
			{
				const auto *wheel = static_cast<Unigine::InputEventMouseWheel *>(event.get());
				if (hover_)
					hover_->ProcessMouseWheel(Rml::Vector2f(-float(wheel->getWheelHorizontal()), -float(wheel->getWheel())), modifiers());
			}
		}
	}

	if (gamepad_enabled_ && focus_)
		updateGamepad();
}

void RmlUiInputProxy::gamepadKey(Rml::Input::KeyIdentifier key, bool down, int modifiers)
{
	if (!focus_)
		return;
	if (down)
		focus_->ProcessKeyDown(key, modifiers);
	else
		focus_->ProcessKeyUp(key, modifiers);
}

void RmlUiInputProxy::updateGamepad()
{
	// Gamepad drives the same keyboard navigation of RmlUi: arrows move between
	// elements with "nav: auto", Enter clicks, Tab cycles "tab-index: auto" elements.
	constexpr float press_threshold = 0.5f;
	constexpr float release_threshold = 0.3f;
	constexpr double repeat_delay = 0.4;
	constexpr double repeat_interval = 0.12;

	struct ButtonKey
	{
		EngineInput::GAMEPAD_BUTTON button;
		Rml::Input::KeyIdentifier key;
		int modifiers;
	};
	static const ButtonKey buttons[] = {
		{EngineInput::GAMEPAD_BUTTON_A, Rml::Input::KI_RETURN, 0},
		{EngineInput::GAMEPAD_BUTTON_B, Rml::Input::KI_ESCAPE, 0},
		{EngineInput::GAMEPAD_BUTTON_SHOULDER_LEFT, Rml::Input::KI_TAB, Rml::Input::KM_SHIFT},
		{EngineInput::GAMEPAD_BUTTON_SHOULDER_RIGHT, Rml::Input::KI_TAB, 0},
	};
	// Up, down, left, right.
	static const EngineInput::GAMEPAD_BUTTON dpad[4] = {EngineInput::GAMEPAD_BUTTON_DPAD_UP, EngineInput::GAMEPAD_BUTTON_DPAD_DOWN,
		EngineInput::GAMEPAD_BUTTON_DPAD_LEFT, EngineInput::GAMEPAD_BUTTON_DPAD_RIGHT};
	static const Rml::Input::KeyIdentifier arrows[4] = {Rml::Input::KI_UP, Rml::Input::KI_DOWN, Rml::Input::KI_LEFT, Rml::Input::KI_RIGHT};

	bool held[4]{};
	for (int i = 0; i < EngineInput::getNumGamePads(); ++i)
	{
		Unigine::InputGamePadPtr pad = EngineInput::getGamePad(i);
		if (!pad || !pad->isAvailable())
			continue;

		for (const ButtonKey &mapping : buttons)
		{
			if (pad->isButtonDown(mapping.button))
				gamepadKey(mapping.key, true, mapping.modifiers);
			if (pad->isButtonUp(mapping.button))
				gamepadKey(mapping.key, false, mapping.modifiers);
		}

		// Stick with hysteresis, so it does not flicker around the threshold.
		const Unigine::Math::vec2 axes = pad->getAxesLeft();
		const float stick[4] = {axes.y, -axes.y, -axes.x, axes.x};
		for (int d = 0; d < 4; ++d)
		{
			const float threshold = direction_held_[d] ? release_threshold : press_threshold;
			held[d] |= pad->isButtonPressed(dpad[d]) || stick[d] > threshold;
		}
	}

	const double now = Unigine::Time::getSeconds();
	for (int d = 0; d < 4; ++d)
	{
		if (!held[d])
		{
			direction_held_[d] = false;
			continue;
		}
		const bool first = !direction_held_[d];
		if (first || now >= direction_repeat_[d])
		{
			gamepadKey(arrows[d], true);
			gamepadKey(arrows[d], false);
			direction_repeat_[d] = now + (first ? repeat_delay : repeat_interval);
		}
		direction_held_[d] = true;
	}
}

int RmlUiInputProxy::modifiers() const
{
	int result = 0;
	if (keys_[EngineInput::KEY_LEFT_SHIFT] || keys_[EngineInput::KEY_RIGHT_SHIFT])
		result |= Rml::Input::KM_SHIFT;
	if (keys_[EngineInput::KEY_LEFT_CTRL] || keys_[EngineInput::KEY_RIGHT_CTRL])
		result |= Rml::Input::KM_CTRL;
	if (keys_[EngineInput::KEY_LEFT_ALT] || keys_[EngineInput::KEY_RIGHT_ALT])
		result |= Rml::Input::KM_ALT;
	return result;
}
