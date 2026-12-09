// 03. Events: buttons call C++ through RML_EVENT, with or without arguments.
// Markup: data/rmlui_examples/03_events.rml
#include "Example.h"

namespace
{
struct EventsUi
{
	RML_VALUE(int, counter);
	RML_VALUE(Unigine::String, message, "—");
	RML_EVENT(increment);             // data-event-click="increment"
	RML_EVENT(add, int);              // data-event-click="add(10)"
	RML_EVENT(reset);                 // data-event-click="reset"
	RML_EVENT(say, Unigine::String);  // data-event-click="say('привет')"
};

class EventsExample final: public Example
{
public:
	void start(const Unigine::EngineWindowPtr &window) override
	{
		ui_ = RmlUi::get()->load<EventsUi>("rmlui_examples/03_events.rml", window);

		// Handlers are ordinary UNIGINE events. They run after the UI of the frame
		// is processed, so they may even unload the document.
		ui_->increment.getEvent().connect(connections_, [this]() { ui_->counter = ui_->counter + 1; });
		ui_->add.getEvent().connect(connections_, [this](int amount) { ui_->counter = ui_->counter + amount; });
		ui_->reset.getEvent().connect(connections_, [this]() { ui_->counter = 0; });
		ui_->say.getEvent().connect(connections_, [this](Unigine::String text) { ui_->message = text; });
	}

	RmlUiDocument getDocument() override { return ui_.getDocument(); }
	bool isLoaded() override { return ui_.isValid(); }

private:
	RmlUiView<EventsUi> ui_;
	Unigine::EventConnections connections_;
};
} // namespace

std::unique_ptr<Example> createEventsExample()
{
	return std::make_unique<EventsExample>();
}
