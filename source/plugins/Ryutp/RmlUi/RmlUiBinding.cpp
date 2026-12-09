#include "RmlUiBinding.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/StringUtilities.h>

#include <cctype>

using RmlUiSchema::FieldInfo;
using RmlUiSchema::StructInfo;
using RmlUiSchema::Type;
using RmlUiSchema::Value;

namespace
{
const char *typeName(Type type)
{
	switch (type)
	{
		case Type::Bool: return "bool";
		case Type::Int: return "int";
		case Type::Float: return "float";
		case Type::Double: return "double";
		case Type::String: return "String";
		case Type::List: return "list";
		case Type::Event: return "event";
	}
	return "?";
}

bool isNumber(Type type)
{
	return type == Type::Int || type == Type::Float || type == Type::Double;
}

void toVariant(const Value &value, Rml::Variant &variant)
{
	switch (value.type)
	{
		case Type::Bool: variant = value.b; break;
		case Type::Int: variant = int64_t(value.i); break;
		case Type::Float:
		case Type::Double: variant = value.d; break;
		case Type::String: variant = Rml::String(value.s.get()); break;
		default: variant.Clear(); break;
	}
}

bool sameValue(const Value &a, const Value &b)
{
	if (a.type != b.type)
		return false;
	switch (a.type)
	{
		case Type::Bool: return a.b == b.b;
		case Type::Int: return a.i == b.i;
		case Type::Float:
		case Type::Double: return a.d == b.d;
		case Type::String: return a.s == b.s;
		default: return false;
	}
}

bool fromVariant(const Rml::Variant &variant, Value &value)
{
	switch (variant.GetType())
	{
		case Rml::Variant::BOOL:
			value.type = Type::Bool;
			value.b = variant.Get<bool>();
			return true;
		case Rml::Variant::BYTE:
		case Rml::Variant::CHAR:
		case Rml::Variant::INT:
		case Rml::Variant::INT64:
		case Rml::Variant::UINT:
		case Rml::Variant::UINT64:
			value.type = Type::Int;
			value.i = variant.Get<int64_t>();
			return true;
		case Rml::Variant::FLOAT:
		case Rml::Variant::DOUBLE:
			value.type = Type::Double;
			value.d = variant.Get<double>();
			return true;
		case Rml::Variant::STRING:
			value.type = Type::String;
			value.s = variant.GetReference<Rml::String>().c_str();
			return true;
		default: return false;
	}
}

// Splits "a(1, 2); b = 3; c" into statements and reports event calls with their
// number of arguments. Assignments are skipped.
struct EventCall
{
	Rml::String name;
	int arity;
};

std::vector<EventCall> parseEventCalls(const Rml::String &expression)
{
	std::vector<EventCall> calls;
	size_t i = 0;
	const size_t n = expression.size();
	auto skipSpaces = [&] {
		while (i < n && std::isspace((unsigned char)expression[i]))
			++i;
	};
	while (i < n)
	{
		skipSpaces();
		size_t start = i;
		while (i < n && (std::isalnum((unsigned char)expression[i]) || expression[i] == '_' || expression[i] == '.'))
			++i;
		EventCall call{expression.substr(start, i - start), 0};
		skipSpaces();
		const bool assignment = i < n && expression[i] == '=' && (i + 1 >= n || expression[i + 1] != '=');
		if (i < n && expression[i] == '(')
		{
			int depth = 0;
			bool any = false;
			char quote = 0;
			for (; i < n; ++i)
			{
				const char c = expression[i];
				if (quote)
				{
					quote = c == quote ? 0 : quote;
					continue;
				}
				if (c == '\'' || c == '"')
					quote = c;
				else if (c == '(')
				{
					if (++depth == 1)
						continue;
				} else if (c == ')')
				{
					if (--depth == 0)
					{
						++i;
						break;
					}
				} else if (c == ',' && depth == 1)
				{
					++call.arity;
					continue;
				}
				if (depth >= 1 && !std::isspace((unsigned char)c))
					any = true;
			}
			call.arity += any ? 1 : 0;
		}
		// Skip the rest of the statement.
		char quote = 0;
		while (i < n && (quote || expression[i] != ';'))
		{
			const char c = expression[i++];
			if (quote)
				quote = c == quote ? 0 : quote;
			else if (c == '\'' || c == '"')
				quote = c;
		}
		++i;
		if (!assignment && !call.name.empty())
			calls.push_back(call);
	}
	return calls;
}
} // namespace

//////////////////////////////////////////////////////////////////////////
// Variable definitions over the type-erased schema
//////////////////////////////////////////////////////////////////////////

class RmlUiBinding::ScalarDefinition final: public Rml::VariableDefinition
{
public:
	ScalarDefinition(RmlUiBinding &binding, const FieldInfo &field)
		: Rml::VariableDefinition(Rml::DataVariableType::Scalar)
		, binding_(binding)
		, field_(field)
	{}

	bool Get(void *ptr, Rml::Variant &variant) override
	{
		Value value;
		field_.get(ptr, value);
		toVariant(value, variant);
		return true;
	}

	bool Set(void *ptr, const Rml::Variant &variant) override
	{
		Value value, before, after;
		field_.get(ptr, before);
		if (!fromVariant(variant, value) || !field_.set(ptr, value))
		{
			Rml::Log::Message(Rml::Log::LT_WARNING, "Cannot assign a value of this type to data variable '%s' (%s).", field_.name,
				typeName(field_.type));
			return false;
		}
		// A control echoing the value C++ just gave it is not a change.
		field_.get(ptr, after);
		if (!sameValue(before, after))
			binding_.queue(ptr, field_, {});
		return true;
	}

private:
	RmlUiBinding &binding_;
	const FieldInfo &field_;
};

class RmlUiBinding::ListDefinition final: public Rml::VariableDefinition
{
public:
	ListDefinition(const FieldInfo &field, Rml::VariableDefinition *item)
		: Rml::VariableDefinition(Rml::DataVariableType::Array)
		, field_(field)
		, item_(item)
	{}

	int Size(void *ptr) override { return field_.size(ptr); }

	Rml::DataVariable Child(void *ptr, const Rml::DataAddressEntry &address) override
	{
		// "list.size", as RmlUi's own array definitions provide it.
		if (address.index < 0 && address.name == "size")
			return Rml::MakeLiteralIntVariable(field_.size(ptr));
		if (address.index < 0 || address.index >= field_.size(ptr))
		{
			// A row being removed is read once more while the list shrinks: give it
			// a blank item instead of an error.
			if (address.index >= 0 && field_.blank)
				return Rml::DataVariable(item_, field_.blank());
			Rml::Log::Message(Rml::Log::LT_WARNING, "Index %d out of range in data list '%s'.", address.index, field_.name);
			return Rml::DataVariable();
		}
		return Rml::DataVariable(item_, field_.at(ptr, address.index));
	}

private:
	const FieldInfo &field_;
	Rml::VariableDefinition *item_;
};

class RmlUiBinding::StructDefinition final: public Rml::VariableDefinition
{
public:
	explicit StructDefinition(const StructInfo &info)
		: Rml::VariableDefinition(Rml::DataVariableType::Struct)
		, info_(info)
	{}

	void setMembers(std::vector<Rml::VariableDefinition *> members) { members_ = std::move(members); }

	Rml::DataVariable Child(void *ptr, const Rml::DataAddressEntry &address) override
	{
		for (size_t i = 0; i < info_.fields.size(); ++i)
			if (members_[i] && address.name == info_.fields[i].name)
				return Rml::DataVariable(members_[i], static_cast<unsigned char *>(ptr) + info_.fields[i].offset);
		Rml::Log::Message(Rml::Log::LT_WARNING, "Could not find variable name '%s' in data struct.", address.name.c_str());
		return Rml::DataVariable();
	}

	Rml::StringList ReflectMemberNames() override
	{
		Rml::StringList names;
		for (const FieldInfo &field : info_.fields)
			if (field.type != Type::Event)
				names.push_back(field.name);
		return names;
	}

private:
	const StructInfo &info_;
	std::vector<Rml::VariableDefinition *> members_;
};

//////////////////////////////////////////////////////////////////////////
// RmlUiBinding
//////////////////////////////////////////////////////////////////////////

RmlUiBinding::RmlUiBinding(const StructInfo &schema, void *storage)
	: schema_(schema)
	, storage_(static_cast<unsigned char *>(storage))
{}

RmlUiBinding::~RmlUiBinding() = default;

Rml::VariableDefinition *RmlUiBinding::definition(const FieldInfo &field)
{
	auto it = by_info_.find(&field);
	if (it != by_info_.end())
		return it->second;

	Rml::VariableDefinition *result = nullptr;
	if (field.type == Type::List)
	{
		Rml::VariableDefinition *item = structDefinition(field.item_info());
		definitions_.push_back(std::make_unique<ListDefinition>(field, item));
		result = definitions_.back().get();
	} else if (field.type != Type::Event)
	{
		definitions_.push_back(std::make_unique<ScalarDefinition>(*this, field));
		result = definitions_.back().get();
	}
	by_info_[&field] = result;
	return result;
}

Rml::VariableDefinition *RmlUiBinding::structDefinition(const StructInfo &info)
{
	auto it = by_info_.find(&info);
	if (it != by_info_.end())
		return it->second;

	auto owned = std::make_unique<StructDefinition>(info);
	StructDefinition *result = owned.get();
	definitions_.push_back(std::move(owned));
	by_info_[&info] = result;

	std::vector<Rml::VariableDefinition *> members;
	for (const FieldInfo &field : info.fields)
		members.push_back(definition(field));
	result->setMembers(std::move(members));
	return result;
}

bool RmlUiBinding::bind(Rml::Context *context)
{
	Rml::DataModelConstructor constructor = context->CreateDataModel(MODEL_NAME);
	if (!constructor)
		return false;

	bool ok = true;
	for (const FieldInfo &field : schema_.fields)
	{
		void *ptr = storage_ + field.offset;
		if (field.type == Type::Event)
		{
			const FieldInfo *info = &field;
			ok &= constructor.BindEventCallback(field.name,
				[this, info, ptr](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &arguments) {
				std::vector<Value> args(arguments.size());
				for (size_t i = 0; i < arguments.size(); ++i)
				{
					if (!fromVariant(arguments[i], args[i]))
					{
						Rml::Log::Message(Rml::Log::LT_WARNING, "Unsupported argument %d of data event '%s'.", int(i), info->name);
						return;
					}
				}
				queue(ptr, *info, std::move(args));
			});
		} else
		{
			ok &= constructor.BindCustomDataVariable(field.name, Rml::DataVariable(definition(field), ptr));
		}
	}
	model_ = constructor.GetModelHandle();
	return ok;
}

void RmlUiBinding::probe(const StructInfo &info, void *base)
{
	for (const FieldInfo &field : info.fields)
	{
		if (field.type != Type::List)
			continue;
		void *list = static_cast<unsigned char *>(base) + field.offset;
		if (field.size(list) == 0)
		{
			field.resize(list, 1);
			probes_.emplace_back(&field, list);
		}
		probe(field.item_info(), field.at(list, 0));
	}
}

void RmlUiBinding::beginProbe()
{
	probe(schema_, storage_);
}

void RmlUiBinding::endProbe()
{
	// Innermost lists first: they live inside the probe items of outer lists.
	for (auto it = probes_.rbegin(); it != probes_.rend(); ++it)
		it->first->resize(it->second, 0);
	probes_.clear();
	for (const FieldInfo &field : schema_.fields)
		if (field.type == Type::List)
			model_.DirtyVariable(field.name);
}

bool RmlUiBinding::listDirty(const FieldInfo &field, void *list)
{
	bool dirty = field.is_dirty(list);
	field.clear_dirty(list);
	const StructInfo &item = field.item_info();
	const int size = field.size(list);
	for (int i = 0; i < size; ++i)
	{
		auto *base = static_cast<unsigned char *>(field.at(list, i));
		for (const FieldInfo &member : item.fields)
		{
			void *ptr = base + member.offset;
			if (member.type == Type::List)
			{
				dirty |= listDirty(member, ptr);
			} else if (member.type != Type::Event)
			{
				dirty |= member.is_dirty(ptr);
				member.clear_dirty(ptr);
			}
		}
	}
	return dirty;
}

void RmlUiBinding::update()
{
	for (const FieldInfo &field : schema_.fields)
	{
		void *ptr = storage_ + field.offset;
		bool dirty = false;
		if (field.type == Type::List)
		{
			dirty = listDirty(field, ptr);
		} else if (field.type != Type::Event)
		{
			dirty = field.is_dirty(ptr);
			field.clear_dirty(ptr);
		}
		if (dirty)
			model_.DirtyVariable(field.name);
	}
}

void RmlUiBinding::queue(void *field, const FieldInfo &info, std::vector<Value> args)
{
	pending_.push_back({field, &info, std::move(args)});
}

bool RmlUiBinding::contains(const StructInfo &info, void *base, void *field) const
{
	for (const FieldInfo &member : info.fields)
	{
		void *ptr = static_cast<unsigned char *>(base) + member.offset;
		if (ptr == field)
			return true;
		if (member.type != Type::List)
			continue;
		const StructInfo &item = member.item_info();
		const int size = member.size(ptr);
		for (int i = 0; i < size; ++i)
			if (contains(item, member.at(ptr, i), field))
				return true;
	}
	return false;
}

std::vector<RmlUiBinding::Pending> RmlUiBinding::takePending()
{
	std::vector<Pending> pending;
	pending.swap(pending_);
	return pending;
}

void RmlUiBinding::deliver(const Pending &event)
{
	// An earlier handler may have removed the list item this event belongs to.
	if (!contains(schema_, storage_, event.field))
		return;
	if (event.info->type == Type::Event)
	{
		if (!event.info->invoke(event.field, event.args.data(), int(event.args.size())))
			Rml::Log::Message(Rml::Log::LT_WARNING, "Data event '%s' expects %d argument(s) of other types, got %d.",
				event.info->name, event.info->arity, int(event.args.size()));
	} else
	{
		event.info->notify(event.field);
	}
}

void RmlUiBinding::validate(Rml::ElementDocument *document, std::vector<Rml::String> &errors) const
{
	bool has_model = false;
	validateElement(document, errors, has_model);
	if (!has_model)
		errors.push_back(Rml::CreateString("no element has data-model=\"%s\" (put it on <body>)", MODEL_NAME));
}

void RmlUiBinding::validateElement(Rml::Element *element, std::vector<Rml::String> &errors, bool &has_model) const
{
	for (const auto &attribute : element->GetAttributes())
	{
		const Rml::String &name = attribute.first;
		if (name.compare(0, 5, "data-") != 0)
			continue;
		const Rml::String value = attribute.second.Get<Rml::String>();

		if (name == "data-model")
		{
			if (value == MODEL_NAME)
				has_model = true;
			else
				errors.push_back(Rml::CreateString("%s: data-model=\"%s\", expected \"%s\"", element->GetAddress().c_str(), value.c_str(), MODEL_NAME));
		} else if (name.compare(0, 11, "data-event-") == 0)
		{
			for (const EventCall &call : parseEventCalls(value))
			{
				const FieldInfo *field = schema_.find(call.name.c_str());
				if (!field || field->type != Type::Event)
					errors.push_back(Rml::CreateString("%s: %s=\"%s\": no RML_EVENT named '%s'", element->GetAddress().c_str(), name.c_str(),
						value.c_str(), call.name.c_str()));
				else if (field->arity != call.arity)
					errors.push_back(Rml::CreateString("%s: %s=\"%s\": '%s' takes %d argument(s), called with %d",
						element->GetAddress().c_str(), name.c_str(), value.c_str(), call.name.c_str(), field->arity, call.arity));
			}
		} else if (name == "data-value" || name == "data-checked")
		{
			// Only top-level fields are checked; members of list items are resolved by RmlUi.
			const FieldInfo *field = schema_.find(Rml::StringUtilities::StripWhitespace(value).c_str());
			if (!field)
				continue;
			const Rml::String tag = element->GetTagName();
			const Rml::String type = element->GetAttribute<Rml::String>("type", "text");
			const char *expected = nullptr;
			if (name == "data-checked")
				expected = field->type == Type::Bool ? nullptr : "bool";
			else if (tag == "textarea" || (tag == "input" && (type == "text" || type == "password")))
				expected = field->type == Type::String ? nullptr : "String";
			else if (tag == "input" && type == "range")
				expected = isNumber(field->type) ? nullptr : "int/float/double";
			if (expected)
				errors.push_back(Rml::CreateString("%s: %s=\"%s\" needs a %s field, '%s' is %s", element->GetAddress().c_str(), name.c_str(),
					value.c_str(), expected, field->name, typeName(field->type)));
		}
	}

	const int count = element->GetNumChildren();
	for (int i = 0; i < count; ++i)
		validateElement(element->GetChild(i), errors, has_model);
}
