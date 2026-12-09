#pragma once
#include <plugins/Ryutp/RmlUi/RmlUi.h>

#include <memory>
#include <vector>

// One example of the RmlUi plugin. It is created when chosen in the example
// browser and destroyed when another one is chosen; its documents are unloaded
// in the destructor (RmlUiView does it by itself).
class Example
{
public:
	virtual ~Example() = default;
	virtual void start(const Unigine::EngineWindowPtr &window) = 0;
	virtual void update() {}
	// The document F9 opens the RmlUi debugger on.
	virtual RmlUiDocument getDocument() = 0;
	// True while all documents of the example are loaded (used by the tests).
	virtual bool isLoaded() = 0;
};

struct ExampleInfo
{
	const char *title;
	const char *description;
	std::unique_ptr<Example> (*create)();
};

const std::vector<ExampleInfo> &getExamples();
