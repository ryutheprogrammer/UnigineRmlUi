#pragma once
#include <UnigineEvent.h>
#include <UnigineString.h>

#include <cstddef>
#include <initializer_list>
#include <memory>
#include <new>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

// Typed contract between C++ and a .rml document, checked when the document is loaded.
//
// struct InventoryUi
// {
//     RML_VALUE(int, gold);                 // {{gold}}
//     RML_VALUE(Unigine::String, filter);   // <input type="text" data-value="filter"/>
//     RML_LIST(ItemView, items);            // <div data-for="it : items">{{it.name}}</div>
//     RML_EVENT(use, int);                  // data-event-click="use(it_index)"
//     RML_EVENT(close);                     // data-event-click="close"
// };
//
// The document binds these names through data-model="ui" on its <body>.
// Supported value types: bool, int, float, double, Unigine::String.

#define RML_VALUE(TYPE, NAME, ...) RmlValue<TYPE> NAME{#NAME, ##__VA_ARGS__}
#define RML_LIST(ITEM, NAME) RmlList<ITEM> NAME{#NAME}
#define RML_EVENT(NAME, ...) RmlEvent<__VA_ARGS__> NAME{#NAME}

namespace RmlUiSchema
{

enum class Type
{
	Bool,
	Int,
	Float,
	Double,
	String,
	List,
	Event,
};

// Value passed between the plugin and game code.
struct Value
{
	Type type = Type::Int;
	bool b = false;
	long long i = 0;
	double d = 0.0;
	Unigine::String s;
};

struct StructInfo;

// Type-erased description of one schema field. Function pointers are generated
// from templates in game code, so the plugin never needs the field's C++ type.
struct FieldInfo
{
	const char *name = nullptr;
	Type type = Type::Int;
	size_t offset = 0;

	bool (*is_dirty)(const void *field) = nullptr;
	void (*clear_dirty)(void *field) = nullptr;

	// Values.
	void (*get)(const void *field, Value &out) = nullptr;
	// Assignment coming from the UI: no dirty flag, returns false on a type mismatch.
	bool (*set)(void *field, const Value &in) = nullptr;
	// Fires the "changed" event after a UI assignment.
	void (*notify)(void *field) = nullptr;

	// Lists.
	const StructInfo &(*item_info)() = nullptr;
	int (*size)(const void *field) = nullptr;
	void (*resize)(void *field, int size) = nullptr;
	void *(*at)(void *field, int index) = nullptr;
	// A default-constructed item, read in place of items past the end: RmlUi
	// may evaluate a removed row once more while a list shrinks.
	void *(*blank)() = nullptr;

	// Events.
	int arity = 0;
	bool (*invoke)(void *field, const Value *args, int count) = nullptr;
};

struct StructInfo
{
	std::vector<FieldInfo> fields;

	const FieldInfo *find(const char *name) const
	{
		for (const FieldInfo &field : fields)
			if (Unigine::String::equal(field.name, name))
				return &field;
		return nullptr;
	}
};

namespace Detail
{
// Active while a schema struct is constructed to collect its fields.
struct Builder
{
	StructInfo *info;
	const unsigned char *base;
	size_t size;
};

inline Builder *&currentBuilder()
{
	static thread_local Builder *builder = nullptr;
	return builder;
}

inline void registerField(const void *field, FieldInfo info)
{
	Builder *builder = currentBuilder();
	if (!builder)
		return;
	const auto *address = static_cast<const unsigned char *>(field);
	if (address < builder->base || address >= builder->base + builder->size)
		return;
	info.offset = size_t(address - builder->base);
	builder->info->fields.push_back(info);
}

template <class T> struct TypeOf;
template <> struct TypeOf<bool> { static constexpr Type value = Type::Bool; };
template <> struct TypeOf<int> { static constexpr Type value = Type::Int; };
template <> struct TypeOf<float> { static constexpr Type value = Type::Float; };
template <> struct TypeOf<double> { static constexpr Type value = Type::Double; };
template <> struct TypeOf<Unigine::String> { static constexpr Type value = Type::String; };

inline void toValue(bool v, Value &out) { out.type = Type::Bool; out.b = v; }
inline void toValue(int v, Value &out) { out.type = Type::Int; out.i = v; }
inline void toValue(float v, Value &out) { out.type = Type::Double; out.d = v; }
inline void toValue(double v, Value &out) { out.type = Type::Double; out.d = v; }
inline void toValue(const Unigine::String &v, Value &out) { out.type = Type::String; out.s = v; }

inline bool numeric(const Value &in, double &out)
{
	switch (in.type)
	{
		case Type::Bool: out = in.b ? 1.0 : 0.0; return true;
		case Type::Int: out = double(in.i); return true;
		case Type::Float:
		case Type::Double: out = in.d; return true;
		default: return false;
	}
}

inline bool fromValue(const Value &in, bool &out)
{
	double d;
	if (!numeric(in, d))
		return false;
	out = d != 0.0;
	return true;
}
inline bool fromValue(const Value &in, int &out)
{
	double d;
	if (!numeric(in, d))
		return false;
	out = in.type == Type::Int ? int(in.i) : int(d);
	return true;
}
inline bool fromValue(const Value &in, float &out)
{
	double d;
	if (!numeric(in, d))
		return false;
	out = float(d);
	return true;
}
inline bool fromValue(const Value &in, double &out)
{
	return numeric(in, out);
}
inline bool fromValue(const Value &in, Unigine::String &out)
{
	if (in.type != Type::String)
		return false;
	out = in.s;
	return true;
}
} // namespace Detail

// Field layout of a schema struct, collected once by constructing a probe instance.
template <class S> const StructInfo &structInfo()
{
	static const StructInfo info = [] {
		StructInfo result;
		void *storage = ::operator new(sizeof(S));
		Detail::Builder builder{&result, static_cast<const unsigned char *>(storage), sizeof(S)};
		Detail::Builder *previous = Detail::currentBuilder();
		Detail::currentBuilder() = &builder;
		S *object = new (storage) S();
		Detail::currentBuilder() = previous;
		object->~S();
		::operator delete(storage);
		return result;
	}();
	return info;
}

} // namespace RmlUiSchema

// A value shown in the document: {{name}}, data-attr-*, data-class-*, data-if...
// Assigning a different value updates the document on the next frame.
// Controls bound with data-value / data-checked write back and fire getEventChanged().
template <class T>
class RmlValue
{
public:
	explicit RmlValue(const char *name, const T &value = T())
		: value_(value)
	{
		RmlUiSchema::FieldInfo info;
		info.name = name;
		info.type = RmlUiSchema::Detail::TypeOf<T>::value;
		info.is_dirty = [](const void *field) { return static_cast<const RmlValue *>(field)->dirty_; };
		info.clear_dirty = [](void *field) { static_cast<RmlValue *>(field)->dirty_ = false; };
		info.get = [](const void *field, RmlUiSchema::Value &out) {
			RmlUiSchema::Detail::toValue(static_cast<const RmlValue *>(field)->value_, out);
		};
		info.set = [](void *field, const RmlUiSchema::Value &in) {
			return RmlUiSchema::Detail::fromValue(in, static_cast<RmlValue *>(field)->value_);
		};
		info.notify = [](void *field) {
			auto *self = static_cast<RmlValue *>(field);
			self->changed_.run(self->value_);
		};
		RmlUiSchema::Detail::registerField(this, info);
	}
	RmlValue(const RmlValue &) = delete;
	RmlValue &operator=(const RmlValue &) = delete;

	RmlValue &operator=(const T &value)
	{
		set(value);
		return *this;
	}
	void set(const T &value)
	{
		if (value_ == value)
			return;
		value_ = value;
		dirty_ = true;
	}
	const T &get() const { return value_; }
	operator const T &() const { return value_; }

	// Fired when the UI changes the value (after the frame's input is processed).
	Unigine::Event<const T &> &getEventChanged() { return changed_; }

private:
	T value_;
	bool dirty_ = true;
	Unigine::EventInvoker<const T &> changed_;
};

// A list rendered with data-for. Item is a struct of RML_VALUE / RML_LIST fields.
template <class Item>
class RmlList
{
public:
	explicit RmlList(const char *name)
	{
		RmlUiSchema::FieldInfo info;
		info.name = name;
		info.type = RmlUiSchema::Type::List;
		info.is_dirty = [](const void *field) { return static_cast<const RmlList *>(field)->dirty_; };
		info.clear_dirty = [](void *field) { static_cast<RmlList *>(field)->dirty_ = false; };
		info.item_info = &RmlUiSchema::structInfo<Item>;
		info.size = [](const void *field) { return static_cast<const RmlList *>(field)->size(); };
		info.resize = [](void *field, int size) { static_cast<RmlList *>(field)->resize(size); };
		info.at = [](void *field, int index) -> void * { return &(*static_cast<RmlList *>(field))[index]; };
		info.blank = []() -> void * {
			static Item item;
			return &item;
		};
		RmlUiSchema::Detail::registerField(this, info);
	}
	RmlList(const RmlList &) = delete;
	RmlList &operator=(const RmlList &) = delete;

	int size() const { return int(items_.size()); }
	bool empty() const { return items_.empty(); }

	void resize(int size)
	{
		if (size == this->size())
			return;
		if (size < this->size())
		{
			items_.resize(size_t(size));
		} else
		{
			while (this->size() < size)
				items_.push_back(std::make_unique<Item>());
		}
		dirty_ = true;
	}
	Item &add()
	{
		items_.push_back(std::make_unique<Item>());
		dirty_ = true;
		return *items_.back();
	}
	void remove(int index)
	{
		items_.erase(items_.begin() + index);
		dirty_ = true;
	}
	void clear() { resize(0); }

	// Item fields track their own changes, so items can be edited in place.
	Item &operator[](int index) { return *items_[size_t(index)]; }
	const Item &operator[](int index) const { return *items_[size_t(index)]; }

private:
	// Items are heap-allocated: field wrappers are neither copyable nor movable.
	std::vector<std::unique_ptr<Item>> items_;
	bool dirty_ = true;
};

// A callback invoked from the document: data-event-click="name" or "name(arg, ...)".
// Arguments are converted to Args; the call is delivered after the frame's input.
template <class... Args>
class RmlEvent
{
public:
	explicit RmlEvent(const char *name)
	{
		RmlUiSchema::FieldInfo info;
		info.name = name;
		info.type = RmlUiSchema::Type::Event;
		info.arity = int(sizeof...(Args));
		info.invoke = [](void *field, const RmlUiSchema::Value *args, int count) {
			if (count != int(sizeof...(Args)))
				return false;
			return static_cast<RmlEvent *>(field)->invoke(args, std::index_sequence_for<Args...>{});
		};
		RmlUiSchema::Detail::registerField(this, info);
	}
	RmlEvent(const RmlEvent &) = delete;
	RmlEvent &operator=(const RmlEvent &) = delete;

	Unigine::Event<Args...> &getEvent() { return event_; }

private:
	template <size_t... I>
	bool invoke(const RmlUiSchema::Value *args, std::index_sequence<I...>)
	{
		std::tuple<std::decay_t<Args>...> values;
		bool ok = true;
		(void)args;
		(void)std::initializer_list<int>{0, (ok = ok && RmlUiSchema::Detail::fromValue(args[I], std::get<I>(values)), 0)...};
		if (!ok)
			return false;
		event_.run(std::get<I>(values)...);
		return true;
	}

	Unigine::EventInvoker<Args...> event_;
};
