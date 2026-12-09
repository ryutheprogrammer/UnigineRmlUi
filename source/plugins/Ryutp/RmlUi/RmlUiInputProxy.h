#pragma once
#include <RmlUi/Core/Context.h>
#include <UnigineInput.h>
#include <UnigineWindowManager.h>

#include <unordered_map>
#include <vector>

// Routes UNIGINE input of one window to the contexts of its documents.
// Mouse goes to the topmost context with an element under the cursor (an empty
// document body lets events through); a pressed button stays with the context
// that received the press. Keyboard and gamepad go to the focused context: the
// one clicked last or focused explicitly.
class RmlUiInputProxy final
{
public:
	// contexts are ordered from top to bottom and end at the topmost modal
	// context (if any), which then keeps the mouse and the focus.
	void update(const std::vector<Rml::Context *> &contexts, Rml::Context *modal, const Unigine::EngineWindowPtr &window);
	// Releases held keys/buttons and focus, e.g. when the window loses focus.
	void cancel(const std::vector<Rml::Context *> &contexts);
	// Must be called before a context is removed.
	void forget(Rml::Context *context);

	// Keyboard/gamepad navigation target; nullptr returns the keys to the game.
	void setFocus(Rml::Context *context);
	Rml::Context *getFocus() const { return focus_; }

	void setGamepadEnabled(bool enabled) { gamepad_enabled_ = enabled; }
	// Window rectangle (pixels) of a context that does not cover the whole window,
	// drawn scaled by zoom.
	void setArea(Rml::Context *context, Unigine::Math::ivec4 area, float zoom = 1.0f);

	bool isMouseCaptured() const;
	bool isKeyboardCaptured() const;

private:
	static bool isOverElement(Rml::Context *context);
	// Mouse position relative to the context; false if outside of its area.
	bool toLocal(Rml::Context *context, int x, int y, Unigine::Math::ivec2 &local) const;
	void mouseMove(const std::vector<Rml::Context *> &contexts, int x, int y);
	void updateGamepad();
	void gamepadKey(Rml::Input::KeyIdentifier key, bool down, int modifiers = 0);
	void releaseKeys();
	int modifiers() const;

private:
	bool keys_[Unigine::Input::NUM_KEYS]{};
	Rml::Context *hover_ = nullptr;
	Rml::Context *capture_[3]{};
	Rml::Context *focus_ = nullptr;
	Rml::Context *modal_ = nullptr;
	struct Area
	{
		Unigine::Math::ivec4 rect;
		float zoom;
	};
	std::unordered_map<Rml::Context *, Area> areas_;
	bool active_ = false;

	// Gamepad navigation: directions repeat while held.
	bool gamepad_enabled_ = true;
	bool direction_held_[4]{};
	double direction_repeat_[4]{};
};
