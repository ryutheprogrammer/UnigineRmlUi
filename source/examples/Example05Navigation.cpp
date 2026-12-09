// 05. Keyboard / gamepad navigation and a modal dialog.
// Markup: data/rmlui_examples/05_navigation.rml, 05_dialog.rml
#include "Example.h"

#include <UnigineInput.h>

namespace
{
struct NavMenuUi
{
	RML_VALUE(Unigine::String, chosen, "—");
	RML_EVENT(choose, Unigine::String);
	RML_EVENT(quit);
};

struct DialogUi
{
	RML_EVENT(answer, bool);  // data-event-click="answer(true)"
};

class NavigationExample final: public Example
{
public:
	void start(const Unigine::EngineWindowPtr &window) override
	{
		window_ = window;
		menu_ = RmlUi::get()->load<NavMenuUi>("rmlui_examples/05_navigation.rml", window);
		dialog_ = RmlUi::get()->load<DialogUi>("rmlui_examples/05_dialog.rml", window);

		// The dialog waits hidden; modal: it blocks everything below it while shown.
		dialog_.getDocument().setVisible(false);
		dialog_.getDocument().setModal(true);

		// Keyboard and gamepad go to the menu; its "autofocus" button is focused.
		menu_.getDocument().focus();

		menu_->choose.getEvent().connect(connections_, [this](Unigine::String what) { menu_->chosen = what; });
		menu_->quit.getEvent().connect(connections_, [this]() {
			RmlUiDocument dialog = dialog_.getDocument();
			dialog.setVisible(true);
			dialog.bringToFront();
			dialog.focus();
		});
		dialog_->answer.getEvent().connect(connections_, [this](bool yes) {
			dialog_.getDocument().setVisible(false);
			menu_->chosen = yes ? "Выход (в примере ничего не происходит)" : "Остаёмся";
			menu_.getDocument().focus();
		});
	}

	void update() override
	{
		// The game decides who owns the keys: F7 gives them to the menu or back.
		if (Unigine::Input::isKeyDown(Unigine::Input::KEY_F7) && !dialog_.getDocument().isVisible())
		{
			RmlUi *ui = RmlUi::get();
			if (ui->getFocusedDocument(window_).getID() == menu_.getDocument().getID())
				ui->clearFocus(window_);
			else
				menu_.getDocument().focus();
		}
	}

	RmlUiDocument getDocument() override { return menu_.getDocument(); }
	bool isLoaded() override { return menu_.isValid() && dialog_.isValid(); }

private:
	Unigine::EngineWindowPtr window_;
	RmlUiView<NavMenuUi> menu_;
	RmlUiView<DialogUi> dialog_;
	Unigine::EventConnections connections_;
};
} // namespace

std::unique_ptr<Example> createNavigationExample()
{
	return std::make_unique<NavigationExample>();
}
