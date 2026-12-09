// 06. Documents on two engine windows sharing game data.
// Markup: data/rmlui_examples/06_windows.rml
#include "Example.h"

#include <UnigineWindowManager.h>

namespace
{
struct WindowUi
{
	RML_VALUE(Unigine::String, title);
	RML_VALUE(int, counter);
	RML_EVENT(increment);
};

class WindowsExample final: public Example
{
public:
	~WindowsExample() override
	{
		// A document dies with its window: if the user closed the window, the
		// view is already invalid and the window is gone.
		const bool window_alive = second_.isValid();
		second_.unload();
		if (window_alive)
			second_window_->close();
	}

	void start(const Unigine::EngineWindowPtr &window) override
	{
		second_window_ = Unigine::EngineWindowViewport::create("RmlUi: второе окно", 480, 240);
		second_window_->setPosition(Unigine::Math::ivec2(120, 120));
		second_window_->show();

		// The same document and schema on two windows: two independent instances.
		main_ = RmlUi::get()->load<WindowUi>("rmlui_examples/06_windows.rml", window);
		second_ = RmlUi::get()->load<WindowUi>("rmlui_examples/06_windows.rml", second_window_);
		main_->title = "Главное окно";
		second_->title = "Второе окно";

		main_->increment.getEvent().connect(connections_, [this]() { increment(); });
		second_->increment.getEvent().connect(connections_, [this]() { increment(); });
	}

	RmlUiDocument getDocument() override { return main_.getDocument(); }
	bool isLoaded() override { return main_.isValid() && second_.isValid(); }

private:
	void increment()
	{
		// Game data lives in C++; each document gets a copy of it.
		++counter_;
		main_->counter = counter_;
		if (second_)
			second_->counter = counter_;
	}

	Unigine::EngineWindowViewportPtr second_window_;
	RmlUiView<WindowUi> main_;
	RmlUiView<WindowUi> second_;
	Unigine::EventConnections connections_;
	int counter_ = 0;
};
} // namespace

std::unique_ptr<Example> createWindowsExample()
{
	return std::make_unique<WindowsExample>();
}
