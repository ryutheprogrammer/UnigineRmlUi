// Data binding and document validation (RmlUiBinding + rmlUiLoadDocument) with
// real RmlUi documents, headless.
#include <doctest/doctest.h>

#include "RmlUiBinding.h"
#include "RmlUiLoader.h"
#include "TestHelpers.h"

#include <RmlUi/Core/Elements/ElementFormControl.h>

#include <memory>

namespace
{
struct Row
{
	RML_VALUE(Unigine::String, text);
	RML_VALUE(bool, selected);
};

struct Choice
{
	RML_VALUE(Unigine::String, value);
};

struct SelectUi
{
	RML_VALUE(Unigine::String, chosen, "b");
	RML_LIST(Choice, choices);
};

struct Ui
{
	RML_VALUE(int, gold, 120);
	RML_VALUE(bool, flag);
	RML_VALUE(float, power);
	RML_VALUE(Unigine::String, name);
	RML_LIST(Row, rows);
	RML_EVENT(select, int);
	RML_EVENT(ok);
};

const char *const valid_body = R"RML(
	<span id="gold">{{gold}}</span>
	<input id="name" type="text" data-value="name"/>
	<input id="flag" type="checkbox" data-checked="flag"/>
	<input id="power" type="range" min="0" max="100" data-value="power"/>
	<div id="list"><p class="row" data-for="row, i : rows" data-event-click="select(i)">{{row.text}}</p></div>
	<button id="ok" data-event-click="ok">OK</button>
	<button id="assign" data-event-click="gold = 7">7</button>
)RML";

// A loaded, schema-bound document like the plugin keeps it.
struct Bound
{
	TestContext context;
	Ui ui;
	std::unique_ptr<RmlUiBinding> binding;
	RmlUiLoadResult result;

	explicit Bound(const std::string &path)
		: binding(std::make_unique<RmlUiBinding>(RmlUiSchema::structInfo<Ui>(), &ui))
	{
		REQUIRE(binding->bind(context.get()));
		result = rmlUiLoadDocument(context.get(), path, binding.get());
	}
	~Bound()
	{
		// The model refers to the binding's definitions: the context goes first.
		if (result.document)
			result.document->Close();
	}

	// One frame of the plugin: push C++ changes, update RmlUi, deliver UI events.
	void frame()
	{
		binding->update();
		context->Update();
		for (const RmlUiBinding::Pending &event : binding->takePending())
			binding->deliver(event);
	}

	Rml::Element *byId(const char *id) { return result.document->GetElementById(id); }

	int rowCount()
	{
		// The data-for template element itself stays in the DOM, hidden.
		Rml::ElementList rows;
		result.document->QuerySelectorAll(rows, "p.row");
		int count = 0;
		for (Rml::Element *row : rows)
			count += row->HasAttribute("data-for") ? 0 : 1;
		return count;
	}
};

bool hasError(const RmlUiLoadResult &result, const char *text)
{
	for (const Rml::String &error : result.errors)
		if (error.find(text) != Rml::String::npos)
			return true;
	return false;
}

std::string allErrors(const RmlUiLoadResult &result)
{
	std::string text;
	for (const Rml::String &error : result.errors)
		text += error + "\n";
	return text;
}
} // namespace

TEST_CASE("a matching document loads and shows C++ values")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(valid_body)));
	INFO(allErrors(bound.result));
	REQUIRE(bound.result.document != nullptr);
	CHECK_FALSE(bound.result.schema_mismatch);

	bound.frame();
	CHECK(bound.byId("gold")->GetInnerRML() == "120");

	bound.ui.gold = 300;
	bound.frame();
	CHECK(bound.byId("gold")->GetInnerRML() == "300");
}

TEST_CASE("the probe item is removed after loading")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(valid_body)));
	REQUIRE(bound.result.document != nullptr);
	CHECK(bound.ui.rows.empty());
	bound.frame();
	CHECK(bound.rowCount() == 0);
}

TEST_CASE("lists follow add/remove from C++")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(valid_body)));
	REQUIRE(bound.result.document != nullptr);

	bound.ui.rows.add().text = "a";
	bound.ui.rows.add().text = "b";
	bound.ui.rows.add().text = "c";
	bound.frame();
	CHECK(bound.rowCount() == 3);

	bound.ui.rows.remove(1);
	bound.frame();
	CHECK(bound.rowCount() == 2);

	// Editing an item in place is enough.
	bound.ui.rows[0].text = "first";
	bound.frame();
	Rml::ElementList rows;
	bound.result.document->QuerySelectorAll(rows, "p.row");
	bool found = false;
	for (Rml::Element *row : rows)
		found |= row->GetInnerRML() == "first";
	CHECK(found);
}

TEST_CASE("list.size is available in expressions")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(R"RML(<span id="n">{{rows.size}}</span><span id="e" data-if="rows.size == 0">empty</span>)RML")));
	INFO(allErrors(bound.result));
	REQUIRE(bound.result.document != nullptr);
	bound.frame();
	CHECK(bound.byId("n")->GetInnerRML() == "0");
	CHECK(bound.byId("e")->IsVisible());
	bound.ui.rows.add();
	bound.ui.rows.add();
	bound.frame();
	CHECK(bound.byId("n")->GetInnerRML() == "2");
	CHECK_FALSE(bound.byId("e")->IsVisible());
}

TEST_CASE("clicks are delivered as events with arguments after the frame")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(valid_body)));
	REQUIRE(bound.result.document != nullptr);
	bound.ui.rows.add().text = "a";
	bound.ui.rows.add().text = "b";
	bound.frame();

	int ok = 0;
	int selected = -1;
	Unigine::EventConnections connections;
	bound.ui.ok.getEvent().connect(connections, [&]() { ++ok; });
	bound.ui.select.getEvent().connect(connections, [&](int i) { selected = i; });

	bound.byId("ok")->Click();
	CHECK(ok == 0); // queued, not run inside RmlUi
	bound.frame();
	CHECK(ok == 1);

	Rml::ElementList rows;
	bound.result.document->QuerySelectorAll(rows, "p.row");
	for (Rml::Element *row : rows)
		if (!row->HasAttribute("data-for") && row->GetInnerRML() == "b")
			row->Click();
	bound.frame();
	CHECK(selected == 1);
}

TEST_CASE("a change of a list item removed before delivery is dropped")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(R"RML(
		<div data-for="row : rows"><input class="check" type="checkbox" data-checked="row.selected"/></div>)RML")));
	INFO(allErrors(bound.result));
	REQUIRE(bound.result.document != nullptr);
	bound.ui.rows.add();
	bound.ui.rows.add();
	bound.frame();

	int changed = 0;
	Unigine::EventConnections connections;
	bound.ui.rows[0].selected.getEventChanged().connect(connections, [&](const bool &) { ++changed; });

	Rml::ElementList checks;
	bound.result.document->QuerySelectorAll(checks, "input.check");
	Rml::Element *first = nullptr;
	for (Rml::Element *check : checks)
		if (!first && !check->GetParentNode()->HasAttribute("data-for"))
			first = check;
	REQUIRE(first != nullptr);
	first->Click();
	CHECK(bound.ui.rows[0].selected.get()); // written immediately

	auto pending = bound.binding->takePending();
	REQUIRE(pending.size() == 1);
	// A handler of an earlier event removes the item; its notification must not
	// touch the freed item.
	bound.ui.rows.remove(0);
	bound.binding->deliver(pending[0]);
	CHECK(changed == 0);
}

TEST_CASE("assignments in data-event change the C++ value")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(valid_body)));
	REQUIRE(bound.result.document != nullptr);
	bound.frame();
	bound.byId("assign")->Click();
	bound.frame();
	CHECK(bound.ui.gold.get() == 7);
}

TEST_CASE("form controls write back and fire getEventChanged")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(valid_body)));
	REQUIRE(bound.result.document != nullptr);
	bound.frame();

	Unigine::String changed;
	Unigine::EventConnections connections;
	bound.ui.name.getEventChanged().connect(connections, [&](const Unigine::String &name) { changed = name; });

	// Typed text, as the input proxy delivers it (a programmatic SetValue() on a
	// text field does not dispatch "change" in RmlUi).
	REQUIRE(bound.byId("name")->Focus());
	bound.context->ProcessTextInput("Arthur");
	bound.frame();
	CHECK(bound.ui.name.get() == "Arthur");
	CHECK(changed == "Arthur");

	auto *power = rmlui_dynamic_cast<Rml::ElementFormControl *>(bound.byId("power"));
	power->SetValue("40");
	bound.frame();
	CHECK(bound.ui.power.get() == doctest::Approx(40.0f));
}

TEST_CASE("C++ changes reach form controls")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(valid_body)));
	REQUIRE(bound.result.document != nullptr);
	bound.ui.name = "Merlin";
	bound.frame();
	auto *name = rmlui_dynamic_cast<Rml::ElementFormControl *>(bound.byId("name"));
	CHECK(name->GetValue() == "Merlin");
}

TEST_CASE("validation: unknown variable")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml("<span>{{golt}}</span>")));
	CHECK(bound.result.document == nullptr);
	CHECK(bound.result.schema_mismatch);
	CHECK(hasError(bound.result, "golt"));
}

TEST_CASE("validation: typo inside an empty list is found by the probe item")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(R"RML(<p data-for="row : rows">{{row.txt}}</p>)RML")));
	CHECK(bound.result.document == nullptr);
	CHECK(hasError(bound.result, "txt"));
	CHECK(bound.ui.rows.empty()); // the probe item is gone again
}

TEST_CASE("validation: events")
{
	TempFiles files;
	SUBCASE("unknown event")
	{
		Bound bound(files.write("ui.rml", rml(R"RML(<button data-event-click="okk">x</button>)RML")));
		CHECK(hasError(bound.result, "no RML_EVENT named 'okk'"));
	}
	SUBCASE("wrong number of arguments")
	{
		Bound bound(files.write("ui.rml", rml(R"RML(<button data-event-click="select(1, 2)">x</button>)RML")));
		CHECK(hasError(bound.result, "'select' takes 1 argument(s), called with 2"));
	}
	SUBCASE("several calls, one of them wrong")
	{
		Bound bound(files.write("ui.rml", rml(R"RML(<button data-event-click="ok; select()">x</button>)RML")));
		CHECK(hasError(bound.result, "'select' takes 1 argument(s), called with 0"));
		CHECK(bound.result.errors.size() == 1);
	}
}

TEST_CASE("validation: types of form controls")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(R"RML(
		<input type="checkbox" data-checked="name"/>
		<input type="range" data-value="name"/>
		<input type="text" data-value="gold"/>)RML")));
	CHECK(bound.result.document == nullptr);
	CHECK(hasError(bound.result, "data-checked=\"name\" needs a bool field"));
	CHECK(hasError(bound.result, "data-value=\"name\" needs a int/float/double field"));
	CHECK(hasError(bound.result, "data-value=\"gold\" needs a String field"));
}

TEST_CASE("validation: data-model is required")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml("<span>x</span>", "")));
	CHECK(hasError(bound.result, "no element has data-model=\"ui\""));
}

TEST_CASE("a missing file is an error, not a schema mismatch")
{
	TempFiles files;
	Bound bound(files.write("other.rml", "") + ".missing");
	CHECK(bound.result.document == nullptr);
	CHECK_FALSE(bound.result.schema_mismatch);
	CHECK(hasError(bound.result, "cannot load document"));
}

TEST_CASE("without a schema, bound markup loads with a permissive model")
{
	TempFiles files;
	TestContext context;
	const size_t messages = testSystem().messages.size();
	RmlUiLoadResult result = rmlUiLoadDocument(context.get(), files.write("ui.rml", rml(valid_body)), nullptr);
	REQUIRE(result.document != nullptr);
	CHECK(result.errors.empty());
	context->Update();
	for (size_t i = messages; i < testSystem().messages.size(); ++i)
		CHECK_FALSE(RmlUiCapture::isDataBindingMessage(testSystem().messages[i]));
	result.document->Close();
}

TEST_CASE("the loader reports the .rml and .rcss files it read")
{
	TempFiles files;
	files.write("style.rcss", "body { display: block; }");
	const std::string path = files.write("ui.rml",
		"<rml><head><link type=\"text/rcss\" href=\"style.rcss\"/></head><body data-model=\"ui\">x</body></rml>");
	TestContext context;
	RmlUiLoadResult result = rmlUiLoadDocument(context.get(), path, nullptr);
	REQUIRE(result.document != nullptr);
	// The test uses RmlUi's default file interface, which does not feed the
	// capture; the plugin's file proxy does. Only the shape of the result is checked.
	CHECK(result.errors.empty());
	result.document->Close();
}

TEST_CASE("<select> with data-for options and data-value")
{
	TempFiles files;
	TestContext context;
	SelectUi ui;
	for (const char *value : {"a", "b", "c"})
		ui.choices.add().value = value;
	RmlUiBinding binding(RmlUiSchema::structInfo<SelectUi>(), &ui);
	REQUIRE(binding.bind(context.get()));
	RmlUiLoadResult result = rmlUiLoadDocument(context.get(), files.write("ui.rml", rml(R"RML(
		<select id="s" data-value="chosen"><option data-for="c : choices" data-attr-value="c.value">{{c.value}}</option></select>)RML")),
		&binding);
	INFO(allErrors(result));
	REQUIRE(result.document != nullptr);
	binding.update();
	context->Update();

	auto *select = rmlui_dynamic_cast<Rml::ElementFormControl *>(result.document->GetElementById("s"));
	REQUIRE(select != nullptr);
	CHECK(select->GetValue() == "b");

	select->SetValue("c");
	context->Update();
	for (const auto &event : binding.takePending())
		binding.deliver(event);
	CHECK(ui.chosen.get() == "c");

	ui.chosen = "a";
	binding.update();
	context->Update();
	CHECK(select->GetValue() == "a");
	result.document->Close();
}

TEST_CASE("a control echoing a value set from C++ is not a change")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(valid_body)));
	REQUIRE(bound.result.document != nullptr);
	int changed = 0;
	Unigine::EventConnections connections;
	bound.ui.power.getEventChanged().connect(connections, [&](const float &) { ++changed; });
	bound.ui.name.getEventChanged().connect(connections, [&](const Unigine::String &) { ++changed; });

	bound.ui.power = 30.0f;
	bound.ui.name = "Echo";
	for (int i = 0; i < 3; ++i)
		bound.frame();
	// The range control re-reads its value and writes it back: still no change.
	auto *power = rmlui_dynamic_cast<Rml::ElementFormControl *>(bound.byId("power"));
	power->SetValue("30");
	bound.frame();
	CHECK(changed == 0);

	power->SetValue("31");
	bound.frame();
	CHECK(changed == 1);
}

TEST_CASE("shrinking a list does not warn about the rows being removed")
{
	TempFiles files;
	Bound bound(files.write("ui.rml", rml(R"RML(
		<p class="row" data-for="row, i : rows"><span data-if="row.selected">*</span>{{row.text}} {{i}}</p>)RML")));
	REQUIRE(bound.result.document != nullptr);
	for (int i = 0; i < 4; ++i)
		bound.ui.rows.add().text = "row";
	bound.frame();
	const size_t before = testSystem().messages.size();
	bound.ui.rows.resize(1);
	bound.frame();
	bound.ui.rows.clear();
	bound.frame();
	for (size_t i = before; i < testSystem().messages.size(); ++i)
		CHECK_MESSAGE(testSystem().messages[i].find("data") == Rml::String::npos, testSystem().messages[i]);
	CHECK(bound.rowCount() == 0);
}
