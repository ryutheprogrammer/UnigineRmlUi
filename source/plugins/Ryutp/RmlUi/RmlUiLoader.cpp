#include "RmlUiLoader.h"
#include "RmlUiBinding.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/StringUtilities.h>

#include <algorithm>

namespace
{
std::vector<Rml::String> *capture_errors = nullptr;
std::vector<Rml::String> *capture_files = nullptr;

bool hasExtension(const Rml::String &path, const char *extension)
{
	const Rml::String lower = Rml::StringUtilities::ToLower(path);
	const size_t length = std::char_traits<char>::length(extension);
	return lower.size() >= length && lower.compare(lower.size() - length, length, extension) == 0;
}

void addUnique(std::vector<Rml::String> &list, const Rml::String &value)
{
	if (std::find(list.begin(), list.end(), value) == list.end())
		list.push_back(value);
}
} // namespace

namespace RmlUiCapture
{
bool isDataBindingMessage(const Rml::String &message)
{
	static const char *const markers[] = {"data variable", "data model", "data struct", "data list", "data view", "data-for",
		"data expression", "data event", "data-event", "data controller", "variable name", "data interpreter"};
	const Rml::String lower = Rml::StringUtilities::ToLower(message);
	for (const char *marker : markers)
		if (lower.find(marker) != Rml::String::npos)
			return true;
	return false;
}

void onLog(Rml::Log::Type type, const Rml::String &message)
{
	if (capture_errors && type <= Rml::Log::LT_WARNING && isDataBindingMessage(message))
		addUnique(*capture_errors, message);
}

void onOpen(const Rml::String &path)
{
	if (capture_files && (hasExtension(path, ".rml") || hasExtension(path, ".rcss")))
		addUnique(*capture_files, path);
}
} // namespace RmlUiCapture

RmlUiLoadResult rmlUiLoadDocument(Rml::Context *context, const Rml::String &path, RmlUiBinding *binding)
{
	RmlUiLoadResult result;
	std::vector<Rml::String> errors;
	capture_files = &result.files;

	if (binding)
	{
		binding->beginProbe();
		capture_errors = &errors;
	} else if (context->GetDataModels().count(RmlUiBinding::MODEL_NAME) == 0)
	{
		// Unknown variables and events resolve to nothing instead of warnings.
		context->CreateDataModel(RmlUiBinding::MODEL_NAME, nullptr, true);
	}

	Rml::ElementDocument *document = context->LoadDocument(path);
	if (document && binding)
	{
		// Instantiates the data-for contents of the probe items.
		context->Update();
		binding->validate(document, errors);
	}

	capture_errors = nullptr;
	capture_files = nullptr;
	if (binding)
		binding->endProbe();

	if (!document)
	{
		result.errors.push_back("cannot load document \"" + path + "\" (missing file or invalid RML, see the log)");
		return result;
	}

	// The data-for template and its probe item report the same problems.
	for (const Rml::String &error : errors)
		addUnique(result.errors, error);
	if (!result.errors.empty())
	{
		result.schema_mismatch = true;
		document->Close();
		return result;
	}
	result.document = document;
	return result;
}
