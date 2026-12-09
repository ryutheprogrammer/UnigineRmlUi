// Schema reflection and field wrappers (RmlUiSchema.h): pure game-side code.
#include <doctest/doctest.h>

#include <plugins/Ryutp/RmlUi/RmlUiSchema.h>

#include <cstring>

using RmlUiSchema::FieldInfo;
using RmlUiSchema::StructInfo;
using RmlUiSchema::Type;
using RmlUiSchema::Value;

namespace
{
struct Item
{
	RML_VALUE(Unigine::String, name);
	RML_VALUE(int, count, 1);
};

struct Schema
{
	RML_VALUE(bool, flag);
	RML_VALUE(int, gold, 100);
	RML_VALUE(float, power);
	RML_VALUE(double, ratio);
	RML_VALUE(Unigine::String, title, "hello");
	RML_LIST(Item, items);
	RML_EVENT(close);
	RML_EVENT(use, int, Unigine::String);
};

const FieldInfo &field(const StructInfo &info, const char *name)
{
	const FieldInfo *result = info.find(name);
	REQUIRE(result != nullptr);
	return *result;
}

Value intValue(long long i)
{
	Value value;
	value.type = Type::Int;
	value.i = i;
	return value;
}

Value stringValue(const char *s)
{
	Value value;
	value.type = Type::String;
	value.s = s;
	return value;
}
} // namespace

TEST_CASE("structInfo lists fields in declaration order with types")
{
	const StructInfo &info = RmlUiSchema::structInfo<Schema>();
	REQUIRE(info.fields.size() == 8);
	const char *names[] = {"flag", "gold", "power", "ratio", "title", "items", "close", "use"};
	const Type types[] = {Type::Bool, Type::Int, Type::Float, Type::Double, Type::String, Type::List, Type::Event, Type::Event};
	for (size_t i = 0; i < info.fields.size(); ++i)
	{
		CHECK(std::strcmp(info.fields[i].name, names[i]) == 0);
		CHECK(info.fields[i].type == types[i]);
	}
	CHECK(field(info, "use").arity == 2);
	CHECK(field(info, "close").arity == 0);
	CHECK(info.find("missing") == nullptr);
}

TEST_CASE("structInfo is computed once and offsets address the real members")
{
	const StructInfo &info = RmlUiSchema::structInfo<Schema>();
	CHECK(&info == &RmlUiSchema::structInfo<Schema>());

	Schema schema;
	auto *base = reinterpret_cast<unsigned char *>(&schema);
	CHECK(base + field(info, "gold").offset == reinterpret_cast<unsigned char *>(&schema.gold));
	CHECK(base + field(info, "items").offset == reinterpret_cast<unsigned char *>(&schema.items));

	// Instances created outside of structInfo() do not register anything.
	CHECK(info.fields.size() == 8);
}

TEST_CASE("list item layout is described by item_info")
{
	const FieldInfo &items = field(RmlUiSchema::structInfo<Schema>(), "items");
	const StructInfo &item = items.item_info();
	REQUIRE(item.fields.size() == 2);
	CHECK(item.fields[0].type == Type::String);
	CHECK(item.fields[1].type == Type::Int);
}

TEST_CASE("RmlValue: default value, dirty flag and get/set through the descriptor")
{
	Schema schema;
	CHECK(schema.gold.get() == 100);
	CHECK(schema.title.get() == "hello");

	const FieldInfo &gold = field(RmlUiSchema::structInfo<Schema>(), "gold");
	CHECK(gold.is_dirty(&schema.gold)); // a new value has to reach the document
	gold.clear_dirty(&schema.gold);
	CHECK_FALSE(gold.is_dirty(&schema.gold));

	schema.gold = 100; // same value
	CHECK_FALSE(gold.is_dirty(&schema.gold));
	schema.gold = 120;
	CHECK(gold.is_dirty(&schema.gold));

	Value value;
	gold.get(&schema.gold, value);
	CHECK(value.type == Type::Int);
	CHECK(value.i == 120);
}

TEST_CASE("RmlValue: assignments from the UI convert types and notify")
{
	Schema schema;
	const StructInfo &info = RmlUiSchema::structInfo<Schema>();

	int notified = 0;
	Unigine::EventConnections connections;
	schema.power.getEventChanged().connect(connections, [&](const float &) { ++notified; });

	const FieldInfo &power = field(info, "power");
	power.clear_dirty(&schema.power);
	CHECK(power.set(&schema.power, intValue(40)));
	CHECK(schema.power.get() == doctest::Approx(40.0f));
	CHECK_FALSE(power.is_dirty(&schema.power)); // RmlUi already shows it
	CHECK(notified == 0);                       // delivered later by the plugin
	power.notify(&schema.power);
	CHECK(notified == 1);

	CHECK_FALSE(power.set(&schema.power, stringValue("40")));
	CHECK_FALSE(field(info, "title").set(&schema.title, intValue(1)));
	CHECK(field(info, "flag").set(&schema.flag, intValue(2)));
	CHECK(schema.flag.get());
}

TEST_CASE("RmlList: add, edit, remove and resize")
{
	Schema schema;
	const FieldInfo &items = field(RmlUiSchema::structInfo<Schema>(), "items");
	items.clear_dirty(&schema.items);

	Item &first = schema.items.add();
	first.name = "Sword";
	CHECK(schema.items.size() == 1);
	CHECK(items.is_dirty(&schema.items));
	CHECK(items.size(&schema.items) == 1);
	CHECK(items.at(&schema.items, 0) == &schema.items[0]);
	CHECK(schema.items[0].count.get() == 1);

	schema.items.add().name = "Shield";
	schema.items.remove(0);
	CHECK(schema.items[0].name.get() == "Shield");

	items.resize(&schema.items, 3);
	CHECK(schema.items.size() == 3);
	schema.items.clear();
	CHECK(schema.items.empty());
}

TEST_CASE("RmlEvent: arguments are converted and checked")
{
	Schema schema;
	const FieldInfo &use = field(RmlUiSchema::structInfo<Schema>(), "use");

	int index = -1;
	Unigine::String label;
	Unigine::EventConnections connections;
	schema.use.getEvent().connect(connections, [&](int i, Unigine::String s) {
		index = i;
		label = s;
	});

	const Value args[] = {intValue(3), stringValue("potion")};
	CHECK(use.invoke(&schema.use, args, 2));
	CHECK(index == 3);
	CHECK(label == "potion");

	CHECK_FALSE(use.invoke(&schema.use, args, 1)); // arity
	const Value swapped[] = {stringValue("potion"), intValue(3)};
	CHECK_FALSE(use.invoke(&schema.use, swapped, 2)); // types
	CHECK(index == 3);

	int closed = 0;
	schema.close.getEvent().connect(connections, [&]() { ++closed; });
	CHECK(field(RmlUiSchema::structInfo<Schema>(), "close").invoke(&schema.close, nullptr, 0));
	CHECK(closed == 1);
}
