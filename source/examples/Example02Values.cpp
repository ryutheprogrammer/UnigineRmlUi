// 02. Values: RML_VALUE fields shown in the document and edited by its controls.
// Markup: data/rmlui_examples/02_values.rml
#include "Example.h"

#include <UnigineLog.h>
#include <UnigineTimer.h>

#include <cmath>

namespace
{
// Every field name must match the name used in the markup; load() checks it.
struct ValuesUi
{
	RML_VALUE(int, score);                       // {{score}}
	RML_VALUE(int, health, 75);                  // data-style-width="health + '%'"
	RML_VALUE(Unigine::String, name, "Игрок");   // <input type="text" data-value="name"/>
	RML_VALUE(bool, sound, true);                // <input type="checkbox" data-checked="sound"/>
	RML_VALUE(int, volume, 50);                  // <input type="range" data-value="volume"/>
};

class ValuesExample final: public Example
{
public:
	void start(const Unigine::EngineWindowPtr &window) override
	{
		ui_ = RmlUi::get()->load<ValuesUi>("rmlui_examples/02_values.rml", window);

		// Called when the user edits the field (after the frame's input).
		ui_->name.getEventChanged().connect(connections_, [](const Unigine::String &name) {
			Unigine::Log::message("02: name = %s\n", name.get());
		});
		ui_->sound.getEventChanged().connect(connections_, [](const bool &sound) {
			Unigine::Log::message("02: sound = %d\n", int(sound));
		});
	}

	void update() override
	{
		// Assigning a field is all it takes to update the document.
		const double t = Unigine::Time::getSeconds();
		ui_->score = int(t * 10.0) % 1000;
		ui_->health = 50 + int(50.0 * std::sin(t));
	}

	RmlUiDocument getDocument() override { return ui_.getDocument(); }
	bool isLoaded() override { return ui_.isValid(); }

private:
	RmlUiView<ValuesUi> ui_;
	Unigine::EventConnections connections_;
};
} // namespace

std::unique_ptr<Example> createValuesExample()
{
	return std::make_unique<ValuesExample>();
}
