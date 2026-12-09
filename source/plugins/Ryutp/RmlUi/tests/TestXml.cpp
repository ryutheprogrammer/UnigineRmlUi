// XML model of the visual editor: exact round trips and structural edits.
#include <doctest/doctest.h>

#include "editor/RmlUiXml.h"

#include <filesystem>
#include <fstream>
#include <sstream>

using RmlUiXml::Document;
using RmlUiXml::Node;

namespace
{
Document parsed(const std::string &source)
{
	Document document;
	std::string error;
	INFO(error);
	REQUIRE(document.parse(source, &error));
	return document;
}

std::string readFile(const std::filesystem::path &path)
{
	std::ifstream file(path, std::ios::binary);
	std::stringstream content;
	content << file.rdbuf();
	return content.str();
}

Node *byTag(Document &document, const std::string &tag)
{
	Node *node = document.root().findElement(tag);
	REQUIRE(node != nullptr);
	return node;
}
} // namespace

TEST_CASE("every .rml file of the project survives parse + serialize unchanged")
{
	// The tests run from bin/.
	const std::filesystem::path data = std::filesystem::current_path() / ".." / "data";
	REQUIRE(std::filesystem::exists(data));
	int files = 0;
	for (const auto &entry : std::filesystem::recursive_directory_iterator(data))
	{
		if (entry.path().extension() != ".rml")
			continue;
		const std::string source = readFile(entry.path());
		Document document;
		std::string error;
		INFO(entry.path().string() << ": " << error);
		CHECK(document.parse(source, &error));
		CHECK(document.serialize() == source);
		++files;
	}
	CHECK(files > 0);
}

TEST_CASE("round trip keeps comments, quotes, spacing and entities")
{
	const std::string source = "<?xml version=\"1.0\"?>\n<!-- c -->\n<rml>\n<head><style>\n a > b { color: red; }\n</style></head>\n"
							   "<body   data-model='ui'  >\n  <p class=\"a\"\n     id=\"x\">A &amp; B &lt;3</p><input checked/>\n</body>\n</rml>\n";
	Document document = parsed(source);
	CHECK(document.serialize() == source);
}

TEST_CASE("parse errors name the line")
{
	Document document;
	std::string error;
	CHECK_FALSE(document.parse("<rml>\n<body>\n<p>text</div>\n</body></rml>", &error));
	CHECK(error.find("line 3") != std::string::npos);
	CHECK(error.find("expected </p>") != std::string::npos);

	CHECK_FALSE(document.parse("<rml><body>", &error));
	CHECK(error.find("not closed") != std::string::npos);

	CHECK_FALSE(document.parse("<rml><p class=x></p></rml>", &error));
	CHECK(error.find("quoted value") != std::string::npos);
}

TEST_CASE("attributes: read unescaped, write escaped, remove")
{
	Document document = parsed("<rml><body><p title=\"a &amp; b\">x</p></body></rml>");
	Node *p = byTag(document, "p");
	CHECK(p->getAttribute("title") == "a & b");
	CHECK(p->getAttribute("missing", "fallback") == "fallback");

	p->setAttribute("title", "say \"hi\" <now>");
	p->setAttribute("id", "greeting");
	CHECK(document.serialize() == "<rml><body><p title=\"say &quot;hi&quot; &lt;now&gt;\" id=\"greeting\">x</p></body></rml>");
	CHECK(p->getAttribute("title") == "say \"hi\" <now>");

	p->removeAttribute("title");
	CHECK(document.serialize() == "<rml><body><p id=\"greeting\">x</p></body></rml>");
}

TEST_CASE("text of text-only elements")
{
	Document document = parsed("<rml><body><button> OK &amp; go </button><div><p>a</p></div><input/></body></rml>");
	Node *button = byTag(document, "button");
	CHECK(button->hasOnlyText());
	CHECK(button->getText() == "OK & go");
	button->setText("Cancel <x>");
	CHECK(button->getText() == "Cancel <x>");
	CHECK_FALSE(byTag(document, "div")->hasOnlyText());
	CHECK_FALSE(byTag(document, "input")->hasOnlyText());
}

TEST_CASE("insertElement follows the indentation of its siblings")
{
	Document document = parsed("<rml>\n<body>\n    <div>\n        <p>a</p>\n        <p>b</p>\n    </div>\n</body>\n</rml>");
	Node *div = byTag(document, "div");

	SUBCASE("at the end")
	{
		Node *added = document.insertElement(div, -1, "button", false);
		added->setText("c");
		CHECK(document.serialize() ==
			  "<rml>\n<body>\n    <div>\n        <p>a</p>\n        <p>b</p>\n        <button>c</button>\n    </div>\n</body>\n</rml>");
	}
	SUBCASE("before the second element")
	{
		document.insertElement(div, 1, "hr", true);
		CHECK(document.serialize() ==
			  "<rml>\n<body>\n    <div>\n        <p>a</p>\n        <hr/>\n        <p>b</p>\n    </div>\n</body>\n</rml>");
	}
	SUBCASE("into an empty element")
	{
		Node *p = div->children[1].get();
		REQUIRE(p->name == "p");
		Document empty = parsed("<rml>\n<body>\n    <div></div>\n</body>\n</rml>");
		Node *added = empty.insertElement(byTag(empty, "div"), -1, "span", false);
		added->setText("x");
		CHECK(empty.serialize() == "<rml>\n<body>\n    <div>\n        <span>x</span>\n    </div>\n</body>\n</rml>");
	}
	SUBCASE("into a self-closing element")
	{
		Document doc = parsed("<rml>\n<body>\n    <div/>\n</body>\n</rml>");
		doc.insertElement(byTag(doc, "div"), -1, "p", false);
		CHECK(doc.serialize() == "<rml>\n<body>\n    <div>\n        <p></p>\n    </div>\n</body>\n</rml>");
	}
}

TEST_CASE("duplicate, remove and move keep the layout of the file")
{
	const std::string source = "<rml>\n<body>\n    <p>a</p>\n    <p>b</p>\n</body>\n</rml>";
	Document document = parsed(source);
	Node *body = document.body();
	Node *a = body->children[1].get();
	REQUIRE(a->getText() == "a");

	Node *copy = document.duplicate(a);
	REQUIRE(copy != nullptr);
	CHECK(copy->id != a->id);
	CHECK(document.serialize() == "<rml>\n<body>\n    <p>a</p>\n    <p>a</p>\n    <p>b</p>\n</body>\n</rml>");

	document.remove(copy);
	CHECK(document.serialize() == source);

	CHECK(document.moveSibling(a, +1));
	CHECK(document.serialize() == "<rml>\n<body>\n    <p>b</p>\n    <p>a</p>\n</body>\n</rml>");
	CHECK_FALSE(document.moveSibling(a, +1));
	CHECK(document.moveSibling(a, -1));
	CHECK(document.serialize() == source);
}

TEST_CASE("ids are stable and can be written for the canvas copy")
{
	Document document = parsed("<rml><body><p>a</p></body></rml>");
	Node *p = byTag(document, "p");
	CHECK(document.findById(p->id) == p);
	const std::string canvas = document.serialize(true);
	CHECK(canvas.find("<p rmlui-editor-id=\"" + std::to_string(p->id) + "\">") != std::string::npos);
	CHECK(document.serialize() == "<rml><body><p>a</p></body></rml>");
}

TEST_CASE("inline style properties")
{
	Document document = parsed("<rml><body><div style=\"left: 10dp;top:5dp\"/></body></rml>");
	Node *div = byTag(document, "div");
	CHECK(RmlUiXml::getStyle(*div, "left") == "10dp");
	CHECK(RmlUiXml::getStyle(*div, "top") == "5dp");
	RmlUiXml::setStyle(*div, "left", "20dp");
	RmlUiXml::setStyle(*div, "width", "100dp");
	RmlUiXml::setStyle(*div, "top", "");
	CHECK(div->getAttribute("style") == "left: 20dp; width: 100dp;");
	RmlUiXml::setStyle(*div, "left", "");
	RmlUiXml::setStyle(*div, "width", " ");
	CHECK(div->findAttribute("style") == nullptr);
}

TEST_CASE("move: before, after, inside, with re-indentation")
{
	const std::string source = "<rml>\n<body>\n    <div>\n        <p>a</p>\n    </div>\n    <span>s</span>\n</body>\n</rml>";
	Document document = parsed(source);
	Node *div = byTag(document, "div");
	Node *p = byTag(document, "p");
	Node *span = byTag(document, "span");
	using Placement = Document::Placement;

	SUBCASE("out of a container, before it")
	{
		CHECK(document.move(p, div, Placement::Before));
		CHECK(document.serialize() == "<rml>\n<body>\n    <p>a</p>\n    <div>\n    </div>\n    <span>s</span>\n</body>\n</rml>");
	}
	SUBCASE("into a container")
	{
		CHECK(document.move(span, div, Placement::Inside));
		CHECK(document.serialize() == "<rml>\n<body>\n    <div>\n        <p>a</p>\n        <span>s</span>\n    </div>\n</body>\n</rml>");
	}
	SUBCASE("a subtree keeps its inner layout")
	{
		Document doc = parsed("<rml>\n<body>\n    <div>\n        <p>a</p>\n    </div>\n    <section></section>\n</body>\n</rml>");
		CHECK(doc.move(byTag(doc, "div"), byTag(doc, "section"), Placement::Inside));
		CHECK(doc.serialize() ==
			  "<rml>\n<body>\n    <section>\n        <div>\n            <p>a</p>\n        </div>\n    </section>\n</body>\n</rml>");
	}
	SUBCASE("after the last element")
	{
		CHECK(document.move(div, span, Placement::After));
		CHECK(document.serialize() == "<rml>\n<body>\n    <span>s</span>\n    <div>\n        <p>a</p>\n    </div>\n</body>\n</rml>");
	}
	SUBCASE("refused moves leave the document as it was")
	{
		CHECK_FALSE(document.move(div, p, Placement::Inside));               // into its own child
		CHECK_FALSE(document.move(div, div, Placement::After));             // onto itself
		CHECK_FALSE(document.move(document.body(), div, Placement::Inside)); // body is fixed
		CHECK_FALSE(document.move(span, document.body(), Placement::Before));
		CHECK(document.serialize() == source);
	}
}

TEST_CASE("splitLength")
{
	std::string number, unit;
	CHECK(RmlUiXml::splitLength("12dp", number, unit));
	CHECK((number == "12" && unit == "dp"));
	CHECK(RmlUiXml::splitLength(" -1.5em ", number, unit));
	CHECK((number == "-1.5" && unit == "em"));
	CHECK(RmlUiXml::splitLength("50%", number, unit));
	CHECK((number == "50" && unit == "%"));
	CHECK(RmlUiXml::splitLength("auto", number, unit));
	CHECK((number.empty() && unit == "auto"));
	CHECK(RmlUiXml::splitLength("", number, unit));
	CHECK((number.empty() && unit.empty()));
	CHECK(RmlUiXml::splitLength("0", number, unit));
	CHECK((number == "0" && unit.empty()));
	CHECK_FALSE(RmlUiXml::splitLength("1dp 2dp", number, unit));
	CHECK_FALSE(RmlUiXml::splitLength("calc(1)", number, unit));
}

TEST_CASE("canvas copy: list templates are repeated without data-for")
{
	Document document = parsed("<rml><body><div data-for=\"it : items\" class=\"slot\">{{it.name}}</div></body></rml>");
	const std::string canvas = document.serialize(true, 3);
	size_t count = 0;
	for (size_t at = canvas.find("class=\"slot\""); at != std::string::npos; at = canvas.find("class=\"slot\"", at + 1))
		++count;
	CHECK(count == 3);
	CHECK(canvas.find("data-for") == std::string::npos);
	CHECK(canvas.find("rmlui-editor-template=\"1\"") != std::string::npos);
	CHECK(document.serialize() == "<rml><body><div data-for=\"it : items\" class=\"slot\">{{it.name}}</div></body></rml>");
}

TEST_CASE("canvas copy: empty containers are marked")
{
	Document document = parsed("<rml><head></head><body><div class=\"row\">\n</div><p>text</p><input/></body></rml>");
	const std::string canvas = document.serialize(true);
	CHECK(canvas.find("<div class=\"row\" rmlui-editor-id=\"4\" rmlui-editor-empty=\"1\"><div rmlui-editor-placeholder=\"1\"></div></div>") != std::string::npos);
	CHECK(canvas.find("<p rmlui-editor-id=\"5\">") != std::string::npos);
	CHECK(canvas.find("<input rmlui-editor-id=\"6\"/>") != std::string::npos);
}

TEST_CASE("insertCopy brings a snippet in, indented for its place")
{
	Document snippet = parsed("<div class=\"window\">\n    <p>title</p>\n</div>");
	Document document = parsed("<rml>\n<body>\n    <div>\n        <span>a</span>\n    </div>\n</body>\n</rml>");
	Node *source = snippet.root().findElement("div");
	Node *copy = document.insertCopy(byTag(document, "div"), -1, *source);
	REQUIRE(copy != nullptr);
	CHECK(copy->id != 0);
	CHECK(document.serialize() ==
		  "<rml>\n<body>\n    <div>\n        <span>a</span>\n        <div class=\"window\">\n            <p>title</p>\n        </div>\n    </div>\n</body>\n</rml>");
	CHECK(document.findById(copy->id) == copy);
}
