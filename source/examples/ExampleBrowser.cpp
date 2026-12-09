#include "ExampleBrowser.h"

#include <UnigineConsole.h>
#include <UnigineInput.h>

using namespace Unigine;

bool ExampleBrowser::init(const EngineWindowPtr &window)
{
	window_ = window;
	menu_ = RmlUi::get()->load<MenuUi>("rmlui_examples/menu.rml", window);
	if (!menu_)
		return false;
	for (const ExampleInfo &info : getExamples())
		menu_->entries.add().title = info.title;
	// Opening an example from its own click handler is fine: handlers run after
	// RmlUi has finished with the frame.
	menu_->open.getEvent().connect(connections_, [this](int index) { open(index); });
	return true;
}

void ExampleBrowser::open(int index)
{
	RmlUi::get()->hideDebugger();
	example_.reset();
	menu_->current = index;
	if (index < 0 || index >= int(getExamples().size()))
	{
		menu_->description = "Выбери пример.";
		return;
	}
	const ExampleInfo &info = getExamples()[size_t(index)];
	menu_->description = info.description;
	example_ = info.create();
	example_->start(window_);
}

void ExampleBrowser::update()
{
	if (example_)
		example_->update();

	if (Console::isActive() || RmlUi::get()->isKeyboardCaptured(window_))
		return;
	if (Input::isKeyDown(Input::KEY_F9))
	{
		RmlUi *ui = RmlUi::get();
		if (ui->getDebuggerTarget())
			ui->hideDebugger();
		else
			ui->showDebugger(example_ ? example_->getDocument().getID() : menu_.getDocument().getID());
	}
}

void ExampleBrowser::shutdown()
{
	connections_.disconnectAll();
	example_.reset();
	menu_.unload();
}
