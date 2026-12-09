// 01. Load a document without C++ data and unload it.
// Markup: data/rmlui_examples/01_hello.rml
#include "Example.h"

namespace
{
class HelloExample final: public Example
{
public:
	~HelloExample() override
	{
		// A plain RmlUiDocument is just a handle: unload explicitly.
		document_.unload();
	}

	void start(const Unigine::EngineWindowPtr &window) override
	{
		document_ = RmlUi::get()->load("rmlui_examples/01_hello.rml", window);
	}

	RmlUiDocument getDocument() override { return document_; }
	bool isLoaded() override { return document_.isValid(); }

private:
	RmlUiDocument document_;
};
} // namespace

std::unique_ptr<Example> createHelloExample()
{
	return std::make_unique<HelloExample>();
}
