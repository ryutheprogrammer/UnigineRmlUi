#pragma once
#include <plugins/Ryutp/RmlUi/RmlUiSchema.h>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/DataVariable.h>

#include <memory>
#include <unordered_map>
#include <vector>

namespace Rml
{
class Context;
class Element;
class ElementDocument;
} // namespace Rml

// Binds a schema struct instance (owned by game code) to the "ui" data model of
// one context: exposes its fields to RmlUi, validates documents against it,
// pushes changed values to the model and delivers UI events to game code.
class RmlUiBinding final
{
public:
	static constexpr const char *MODEL_NAME = "ui";

	RmlUiBinding(const RmlUiSchema::StructInfo &schema, void *storage);
	~RmlUiBinding();

	// Creates the data model; must precede loading the document.
	bool bind(Rml::Context *context);

	// Gives empty lists one temporary item, so the contents of data-for are
	// instantiated (and checked) while the document loads.
	void beginProbe();
	void endProbe();

	// Checks what RmlUi does not check at load time: the data-model attribute,
	// names and arity of data-event-* calls, types bound by data-value/data-checked.
	void validate(Rml::ElementDocument *document, std::vector<Rml::String> &errors) const;

	// Marks changed fields dirty in the data model. Call before Context::Update().
	void update();

	// UI events and value changes are queued while RmlUi processes the frame and
	// delivered afterwards, one by one: a handler may unload this very document.
	struct Pending
	{
		void *field;
		const RmlUiSchema::FieldInfo *info;
		std::vector<RmlUiSchema::Value> args;
	};
	std::vector<Pending> takePending();
	// Runs game code.
	void deliver(const Pending &event);

private:
	class ScalarDefinition;
	class ListDefinition;
	class StructDefinition;

	Rml::VariableDefinition *definition(const RmlUiSchema::FieldInfo &field);
	Rml::VariableDefinition *structDefinition(const RmlUiSchema::StructInfo &info);
	void queue(void *field, const RmlUiSchema::FieldInfo &info, std::vector<RmlUiSchema::Value> args);
	bool contains(const RmlUiSchema::StructInfo &info, void *base, void *field) const;
	bool listDirty(const RmlUiSchema::FieldInfo &field, void *list);
	void probe(const RmlUiSchema::StructInfo &info, void *base);
	void validateElement(Rml::Element *element, std::vector<Rml::String> &errors, bool &has_model) const;

private:
	const RmlUiSchema::StructInfo &schema_;
	unsigned char *storage_;
	Rml::DataModelHandle model_;
	std::vector<std::unique_ptr<Rml::VariableDefinition>> definitions_;
	std::unordered_map<const void *, Rml::VariableDefinition *> by_info_;
	std::vector<std::pair<const RmlUiSchema::FieldInfo *, void *>> probes_;
	std::vector<Pending> pending_;
};
