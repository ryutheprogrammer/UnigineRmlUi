#pragma once
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/Types.h>

#include <vector>

namespace Rml
{
class Context;
class ElementDocument;
} // namespace Rml

class RmlUiBinding;

// What happens while a document loads: data binding problems reported by RmlUi
// and the files it reads. Fed by the system and file interfaces (the plugin's
// proxies or the ones of the unit tests).
namespace RmlUiCapture
{
void onLog(Rml::Log::Type type, const Rml::String &message);
void onOpen(const Rml::String &path);
bool isDataBindingMessage(const Rml::String &message);
} // namespace RmlUiCapture

struct RmlUiLoadResult
{
	// nullptr if the document could not be loaded or does not match its schema.
	Rml::ElementDocument *document = nullptr;
	std::vector<Rml::String> errors;
	// The document loaded but does not match its schema (errors list the mismatches).
	bool schema_mismatch = false;
	// .rml/.rcss files read while loading (for auto-reload).
	std::vector<Rml::String> files;
};

// Loads a document into the context. With a binding, also checks the document
// against its schema: on any mismatch the document is closed and errors are
// returned. Without one, the context gets a permissive "ui" data model so
// bound markup can be previewed without its C++ side.
RmlUiLoadResult rmlUiLoadDocument(Rml::Context *context, const Rml::String &path, RmlUiBinding *binding);
