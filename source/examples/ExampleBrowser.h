#pragma once
#include "Example.h"

struct MenuEntry
{
	RML_VALUE(Unigine::String, title);
};

struct MenuUi
{
	RML_LIST(MenuEntry, entries);
	RML_VALUE(int, current, -1);
	RML_VALUE(Unigine::String, description, "Выбери пример.");
	RML_EVENT(open, int);
};

// The example menu (itself an RmlUi document) and the running example.
class ExampleBrowser
{
public:
	bool init(const Unigine::EngineWindowPtr &window);
	void update();
	void shutdown();

	// Stops the running example and starts another one (-1: none).
	void open(int index);
	Example *getExample() const { return example_.get(); }

private:
	Unigine::EngineWindowPtr window_;
	RmlUiView<MenuUi> menu_;
	std::unique_ptr<Example> example_;
	Unigine::EventConnections connections_;
};
