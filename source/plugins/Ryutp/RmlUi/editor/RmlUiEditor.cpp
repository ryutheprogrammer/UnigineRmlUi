#include "RmlUiEditor.h"
#include "../RmlUiBinding.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/StringUtilities.h>

#include <UnigineConsole.h>
#include <UnigineEngine.h>
#include <UnigineInput.h>
#include <UnigineLog.h>
#include <UnigineTimer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace Unigine;
using XmlNode = RmlUiXml::Node;
using Placement = RmlUiXml::Document::Placement;

namespace
{
const char *const background_rml = "plugins/Ryutp/RmlUi/background.rml";
const char *const editor_rml = "plugins/Ryutp/RmlUi/editor.rml";

// Panel sizes in dp, as in editor.rcss.
constexpr float left_panel = 260.0f;
constexpr float right_panel = 300.0f;
constexpr float toolbar = 40.0f;
// Drag threshold, pixels.
constexpr int drag_threshold = 4;

// RmlUi has no default look for the controls: without these rules text fields,
// check boxes, sliders and drop-down lists are invisible. One rule per line.
const char *const control_styles_marker = "/* Controls: RmlUi has no default look for them. */";
const char *const control_styles[] = {
	"button { display: inline-block; padding: 6dp 14dp; background-color: #222d44; border: 1dp #34435e; border-radius: 6dp; text-align: center; cursor: pointer; }",
	"button:hover { background-color: #34425f; }",
	"button:active { background-color: #4b5a80; }",
	"input[type=text], input[type=password], textarea { display: inline-block; width: 200dp; padding: 4dp 8dp; background-color: #0d1220; border: 1dp #34435e; border-radius: 4dp; }",
	"input[type=text]:focus, input[type=password]:focus, textarea:focus { border-color: #8fa3ff; }",
	"input[type=checkbox], input[type=radio] { display: inline-block; width: 18dp; height: 18dp; border: 2dp #64738f; border-radius: 4dp; background-color: #0d1220; cursor: pointer; }",
	"input[type=radio] { border-radius: 9dp; }",
	"input[type=checkbox]:checked, input[type=radio]:checked { background-color: #8fa3ff; border-color: #dfe5ff; }",
	"input[type=range] { display: inline-block; width: 200dp; height: 28dp; }",
	"input[type=range] slidertrack { height: 6dp; margin-top: 11dp; background-color: #303d57; border-radius: 3dp; }",
	"input[type=range] sliderprogress { height: 6dp; background-color: #8fa3ff; border-radius: 3dp; }",
	"input[type=range] sliderbar { width: 18dp; height: 18dp; margin-top: 5dp; background-color: #e7edf8; border-radius: 9dp; }",
	"input[type=range] sliderarrowdec, input[type=range] sliderarrowinc { display: none; }",
	"select { display: inline-block; width: 200dp; height: 28dp; padding: 4dp 22dp 4dp 8dp; background-color: #0d1220; border: 1dp #34435e; border-radius: 4dp; cursor: pointer; }",
	"select selectvalue { display: block; height: 100%; white-space: nowrap; overflow: hidden; }",
	"select selectarrow { width: 0; height: 0; margin: 6dp -15dp 0 0; border-left: 5dp transparent; border-right: 5dp transparent; border-top: 6dp #8a96ae; }",
	"select selectbox { margin-top: 2dp; padding: 3dp 0; background-color: #1a2236; border: 1dp #4b5a80; border-radius: 4dp; }",
	"select selectbox option { display: block; padding: 4dp 8dp; cursor: pointer; }",
	"select selectbox option:hover, select selectbox option:checked { background-color: #34425f; }",
	"tabset tabs { display: block; border-bottom: 1dp #2a354d; }",
	"tabset tab { display: inline-block; padding: 4dp 12dp; color: #99a7c1; cursor: pointer; }",
	"tabset tab:selected { color: #e7edf8; border-bottom: 2dp #8fa3ff; }",
	"tabset panels { display: block; }",
	"scrollbarvertical { width: 8dp; }",
	"scrollbarvertical sliderbar { min-height: 24dp; background-color: #2f3a52; border-radius: 4dp; }",
	"scrollbarvertical sliderarrowdec, scrollbarvertical sliderarrowinc { height: 0; }",
	"scrollbarhorizontal { height: 8dp; }",
	"scrollbarhorizontal sliderbar { min-width: 24dp; background-color: #2f3a52; border-radius: 4dp; }",
	"scrollbarhorizontal sliderarrowdec, scrollbarhorizontal sliderarrowinc { width: 0; }",
};

// The rules above as the lines of a <style> block, each line after `indent`.
std::string controlStyles(const std::string &indent)
{
	std::string text = indent + control_styles_marker + "\n";
	for (const char *rule : control_styles)
		text += indent + rule + "\n";
	return text;
}

std::string newDocument()
{
	return "<rml>\n"
		   "<head>\n"
		   "    <title>New document</title>\n"
		   "    <style>\n"
		   "        * { box-sizing: border-box; }\n"
		   "        div, p { display: block; }\n"
		   "        body { width: 100%; height: 100%; margin: 0; font-family: Noto Sans; font-size: 16dp; color: #e7edf8; }\n" +
		controlStyles("        ") +
		"    </style>\n"
		"</head>\n"
		"<body>\n"
		"</body>\n"
		"</rml>\n";
}

//////////////////////////////////////////////////////////////////////////
// What the inspector offers. Everything else stays reachable through the
// raw attributes in "Advanced".
//////////////////////////////////////////////////////////////////////////

enum class When
{
	Always,
	Flex,       // the element is a flex container
	Positioned, // position is not static
};

struct PropertySpec
{
	const char *section;
	const char *name;
	const char *label;
	const char *kind; // enum, length, color, number
	std::vector<const char *> options;
	When when;
};

const std::vector<PropertySpec> &propertySpecs()
{
	static const std::vector<PropertySpec> specs = {
		{"Layout", "display", "display", "enum", {"block", "inline-block", "flex", "none"}, When::Always},
		{"Layout", "flex-direction", "direction", "enum", {"row", "column"}, When::Flex},
		{"Layout", "justify-content", "justify", "enum", {"flex-start", "center", "flex-end", "space-between", "space-around"}, When::Flex},
		{"Layout", "align-items", "align", "enum", {"flex-start", "center", "flex-end", "stretch", "baseline"}, When::Flex},
		{"Layout", "flex-wrap", "wrap", "enum", {"nowrap", "wrap"}, When::Flex},
		{"Layout", "align-content", "rows align", "enum", {"flex-start", "center", "flex-end", "space-between", "stretch"}, When::Flex},
		{"Layout", "gap", "gap", "length", {}, When::Flex},
		{"Layout", "flex", "grow (flex)", "number", {}, When::Always},
		{"Position", "position", "position", "enum", {"static", "relative", "absolute"}, When::Always},
		{"Position", "left", "left", "length", {}, When::Positioned},
		{"Position", "top", "top", "length", {}, When::Positioned},
		{"Position", "right", "right", "length", {}, When::Positioned},
		{"Position", "bottom", "bottom", "length", {}, When::Positioned},
		{"Size", "width", "width", "length", {}, When::Always},
		{"Size", "height", "height", "length", {}, When::Always},
		{"Spacing", "margin", "margin", "length", {}, When::Always},
		{"Spacing", "padding", "padding", "length", {}, When::Always},
		{"Appearance", "background-color", "background", "color", {}, When::Always},
		{"Appearance", "color", "text color", "color", {}, When::Always},
		{"Appearance", "border-width", "border", "length", {}, When::Always},
		{"Appearance", "border-color", "border color", "color", {}, When::Always},
		{"Appearance", "border-radius", "radius", "length", {}, When::Always},
		{"Appearance", "opacity", "opacity", "number", {}, When::Always},
		{"Text", "font-size", "size", "length", {}, When::Always},
		{"Text", "font-weight", "weight", "enum", {"normal", "bold"}, When::Always},
		{"Text", "text-align", "align", "enum", {"left", "center", "right"}, When::Always},
		{"Text", "white-space", "wrap", "enum", {"normal", "nowrap", "pre"}, When::Always},
	};
	return specs;
}

// Built-in palette: RML snippets. Line breaks inside keep their relative
// indentation when inserted. Lengths are in dp (see the "default unit" setting).
struct PaletteSpec
{
	const char *group;
	const char *kind;
	const char *label;
	const char *hint;
	const char *markup;
};

const std::vector<PaletteSpec> &paletteSpecs()
{
	static const std::vector<PaletteSpec> specs = {
		{"Layout", "panel", "Panel", "free position",
			R"(<div style="position: absolute; left: 40dp; top: 40dp; width: 240dp; height: 160dp; padding: 8dp; background-color: #161e30; border-width: 1dp; border-color: #2a354d;"></div>)"},
		{"Layout", "window", "Window", "panel with a title bar",
			"<div style=\"position: absolute; left: 40dp; top: 40dp; width: 320dp; background-color: #161e30; border-width: 1dp; border-color: #2a354d; border-radius: 8dp;\">\n"
			"    <handle move_target=\"#parent\" style=\"display: block; padding: 8dp 12dp; background-color: #222d44; font-weight: bold; drag: drag; cursor: move;\">Window</handle>\n"
			"    <div style=\"display: flex; flex-direction: column; gap: 8dp; padding: 12dp;\">\n"
			"        <p>Content</p>\n"
			"    </div>\n"
			"</div>"},
		{"Layout", "row", "Row", "items side by side", R"(<div style="display: flex; flex-direction: row; gap: 8dp; min-height: 32dp;"></div>)"},
		{"Layout", "column", "Column", "items stacked", R"(<div style="display: flex; flex-direction: column; gap: 8dp; min-height: 32dp;"></div>)"},
		{"Layout", "center", "Center", "centers content", R"(<div style="display: flex; justify-content: center; align-items: center; min-height: 64dp;"></div>)"},
		{"Layout", "grid", "Grid", "wrapping tiles",
			"<div style=\"display: flex; flex-wrap: wrap; gap: 8dp; align-content: flex-start;\">\n"
			"    <div style=\"width: 64dp; height: 64dp; background-color: #222d44; border-radius: 6dp;\"></div>\n"
			"    <div style=\"width: 64dp; height: 64dp; background-color: #222d44; border-radius: 6dp;\"></div>\n"
			"    <div style=\"width: 64dp; height: 64dp; background-color: #222d44; border-radius: 6dp;\"></div>\n"
			"    <div style=\"width: 64dp; height: 64dp; background-color: #222d44; border-radius: 6dp;\"></div>\n"
			"</div>"},
		{"Layout", "tile", "Tile", "fixed-size cell", R"(<div style="width: 64dp; height: 64dp; background-color: #222d44; border-radius: 6dp;"></div>)"},
		{"Layout", "scroll", "Scroll", "scrolling area", R"(<div style="overflow-y: auto; height: 200dp;"></div>)"},
		{"Layout", "spacer", "Spacer", "takes free space", R"(<div style="flex: 1;"></div>)"},
		{"Layout", "divider", "Divider", "horizontal line", R"(<div style="height: 1dp; margin: 8dp 0; background-color: #2a354d;"></div>)"},
		{"Text", "heading", "Heading", "large title", R"(<div style="font-size: 24dp; font-weight: bold;">Heading</div>)"},
		{"Text", "text", "Text", "paragraph", "<p>Text</p>"},
		{"Text", "label", "Label", "inline text", "<span>Label</span>"},
		{"Controls", "button", "Button", "clickable", "<button>Button</button>"},
		{"Controls", "textfield", "Text field", "one line input", R"(<input type="text" value=""/>)"},
		{"Controls", "textarea", "Text area", "multi-line input", R"(<textarea style="width: 240dp; height: 80dp;"></textarea>)"},
		{"Controls", "checkbox", "Checkbox", "on / off", R"(<input type="checkbox"/>)"},
		{"Controls", "radio", "Radio", "one of a group", R"(<input type="radio" name="group" value="a"/>)"},
		{"Controls", "slider", "Slider", "number range", R"(<input type="range" min="0" max="100" value="50"/>)"},
		{"Controls", "dropdown", "Dropdown", "select one",
			"<select>\n"
			"    <option value=\"a\">Option A</option>\n"
			"    <option value=\"b\">Option B</option>\n"
			"</select>"},
		{"Controls", "progress", "Progress", "bar, 0..100%",
			"<div style=\"height: 10dp; background-color: #303d57; border-radius: 5dp; overflow: hidden;\">\n"
			"    <div style=\"width: 60%; height: 100%; background-color: #5f8cff;\"></div>\n"
			"</div>"},
		{"Controls", "tabs", "Tabs", "pages with tabs",
			"<tabset>\n"
			"    <tab style=\"padding: 4dp 12dp; cursor: pointer;\">Tab 1</tab>\n"
			"    <panel style=\"display: block; padding: 8dp;\">First page</panel>\n"
			"    <tab style=\"padding: 4dp 12dp; cursor: pointer;\">Tab 2</tab>\n"
			"    <panel style=\"display: block; padding: 8dp;\">Second page</panel>\n"
			"</tabset>"},
		{"Media", "image", "Image", "picture file", R"(<img src="" style="width: 64dp; height: 64dp;"/>)"},
		{"Media", "icon", "Icon", "small picture", R"(<img src="" style="width: 24dp; height: 24dp;"/>)"},
		{"Data", "list", "List", "rows from an RML_LIST",
			"<div style=\"display: flex; flex-direction: column; gap: 4dp;\">\n"
			"    <div data-for=\"item, i : items\" style=\"padding: 4dp 8dp; background-color: #222d44;\">{{item.name}}</div>\n"
			"</div>"},
	};
	return specs;
}

//////////////////////////////////////////////////////////////////////////
// Helpers
//////////////////////////////////////////////////////////////////////////

std::string absolute(const std::string &relative)
{
	return std::string(Engine::get()->getDataPath()) + relative;
}

bool readFile(const std::string &path, std::string &content)
{
	std::ifstream file(path, std::ios::binary);
	if (!file)
		return false;
	std::stringstream stream;
	stream << file.rdbuf();
	content = stream.str();
	return true;
}

bool writeFile(const std::string &path, const std::string &content)
{
	std::ofstream file(path, std::ios::binary | std::ios::trunc);
	file << content;
	return bool(file);
}

// "ui/menu.rml" -> "ui/.menu.editor.rml": next to the original, so relative
// links to style sheets and images resolve the same way.
std::string canvasPathFor(const std::string &path)
{
	const size_t slash = path.find_last_of('/');
	const std::string dir = slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
	std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
	const size_t dot = name.rfind('.');
	if (dot != std::string::npos)
		name = name.substr(0, dot);
	return dir + "." + name + ".editor.rml";
}

std::string lower(std::string text)
{
	std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	return text;
}

float pixelRatio(Rml::Context *context)
{
	return context ? context->GetDensityIndependentPixelRatio() : 1.0f;
}

std::string dp(float pixels, float ratio)
{
	return std::to_string(int(std::lround(pixels / (ratio > 0.0f ? ratio : 1.0f)))) + "dp";
}

std::string label(const XmlNode &node)
{
	std::string text = node.name;
	const std::string id = node.getAttribute("id");
	if (!id.empty())
		text += "#" + id;
	const std::string classes = node.getAttribute("class");
	if (!classes.empty())
		text += "." + classes.substr(0, classes.find(' '));
	if (node.hasOnlyText())
	{
		std::string content = node.getText();
		if (content.size() > 24)
			content = content.substr(0, 24) + "...";
		if (!content.empty())
			text += "  \"" + content + "\"";
	}
	return text;
}

Unigine::String toString(const std::string &text)
{
	return Unigine::String(text.c_str());
}

std::string trimmed(const std::string &value)
{
	const size_t begin = value.find_first_not_of(" \t\n");
	const size_t end = value.find_last_not_of(" \t\n");
	return begin == std::string::npos ? std::string() : value.substr(begin, end - begin + 1);
}

std::string trimmed(const Unigine::String &text)
{
	return trimmed(std::string(text.get()));
}

bool isAncestor(const XmlNode *ancestor, const XmlNode *node)
{
	for (; node; node = node->parent)
		if (node == ancestor)
			return true;
	return false;
}

bool isStructural(const XmlNode &node)
{
	return node.name == "rml" || node.name == "head" || node.name == "body";
}

// Elements meant to hold others. Text elements (labels, buttons, paragraphs
// with text) could, but adding next to them is what one means.
bool takesChildren(const XmlNode &node)
{
	return RmlUiXml::Document::canContain(node) && !(node.hasOnlyText() && !node.getText().empty());
}
} // namespace

//////////////////////////////////////////////////////////////////////////
// Lifetime
//////////////////////////////////////////////////////////////////////////

RmlUiEditor::RmlUiEditor(RmlUiEditorServices &services, const EngineWindowPtr &window)
	: services_(services)
	, window_(window)
	, ui_(std::make_unique<EditorUi>())
{}

RmlUiEditor::~RmlUiEditor()
{
	connections_.disconnectAll();
	property_connections_.disconnectAll();
	attribute_connections_.disconnectAll();
	RmlUi &api = services_.getApi();
	unloadCanvas();
	for (unsigned long long id : {editor_, background_})
		if (id)
			api.unloadDocument(id);
}

bool RmlUiEditor::open(const char *path)
{
	RmlUi &api = services_.getApi();
	background_ = api.load(background_rml, window_).getID();
	editor_ = services_.loadBound(editor_rml, window_, std::make_unique<RmlUiBinding>(RmlUiSchema::structInfo<EditorUi>(), ui_.get()));
	if (!editor_)
		return false;
	// The editor's own UI does not follow the game's UI scale.
	api.setDocumentReferenceResolution(background_, 0, 0);
	api.setDocumentReferenceResolution(editor_, 0, 0);
	if (api.getReferenceWidth() > 0)
		ui_->reference = toString(std::to_string(api.getReferenceWidth()) + "x" + std::to_string(api.getReferenceHeight()));
	loadSettings();
	loadPresets();
	connectEvents();
	if (!loadDocument(path))
		return false;
	// Style sheets edited elsewhere show up on the canvas.
	api.setAutoReload(true);
	refreshPalette();
	Log::message("RMLUI_EDITOR opened %s\n", path);
	return true;
}

bool RmlUiEditor::loadDocument(const std::string &path)
{
	std::string source;
	std::string error;
	bool is_new = false;
	if (!readFile(absolute(path), source))
	{
		source = newDocument();
		is_new = true;
	}
	RmlUiXml::Document parsed;
	if (!parsed.parse(source, &error) || !parsed.body())
	{
		if (error.empty())
			error = "no <body>";
		Log::error("RMLUI_EDITOR: cannot open %s: %s\n", path.c_str(), error.c_str());
		ui_->status = toString("Cannot open " + path + ": " + error);
		return false;
	}

	unloadCanvas();
	model_ = std::move(parsed);
	path_ = path;
	canvas_path_ = canvasPathFor(path_);
	selected_ = model_.body()->id;
	hover_ = 0;
	dirty_ = is_new;
	confirm_discard_ = false;
	undo_.clear();
	redo_.clear();
	last_change_key_.clear();

	RmlUi &api = services_.getApi();
	writeCanvas();
	canvas_ = api.load(canvas_path_.c_str(), window_).getID();
	if (!canvas_)
	{
		Log::error("RMLUI_EDITOR: cannot show %s: %s\n", path.c_str(), api.getLastError());
		return false;
	}
	// The canvas goes between the backdrop and the editor.
	api.bringDocumentToFront(editor_);
	canvas_area_ = Math::ivec4(0, 0, 0, 0);
	layout();
	mapCanvas();

	ui_->file = toString(path_);
	ui_->status = is_new ? "New document" : "";
	refreshPanels(true);
	return true;
}

void RmlUiEditor::unloadCanvas()
{
	if (!canvas_)
		return;
	RmlUi &api = services_.getApi();
	if (api.getDebuggerTarget() == canvas_)
		api.hideDebugger();
	api.unloadDocument(canvas_);
	canvas_ = 0;
	canvas_elements_.clear();
	std::remove(absolute(canvas_path_).c_str());
}

//////////////////////////////////////////////////////////////////////////
// Model, selection, undo
//////////////////////////////////////////////////////////////////////////

XmlNode *RmlUiEditor::selected()
{
	return selected_ ? model_.findById(selected_) : nullptr;
}

std::vector<int> RmlUiEditor::pathOf(const XmlNode *node) const
{
	std::vector<int> path;
	for (; node && node->parent; node = node->parent)
	{
		int index = 0;
		for (const auto &sibling : node->parent->children)
		{
			if (sibling.get() == node)
				break;
			index += sibling->isElement() ? 1 : 0;
		}
		path.insert(path.begin(), index);
	}
	return path;
}

XmlNode *RmlUiEditor::nodeAt(const std::vector<int> &path)
{
	XmlNode *node = &model_.root();
	for (int index : path)
	{
		XmlNode *next = nullptr;
		int element = 0;
		for (auto &child : node->children)
			if (child->isElement() && element++ == index)
			{
				next = child.get();
				break;
			}
		if (!next)
			return nullptr;
		node = next;
	}
	return node->isElement() ? node : nullptr;
}

XmlNode *RmlUiEditor::nodeAtBodyPath(const std::string &path)
{
	std::vector<int> indices = pathOf(model_.body());
	std::stringstream stream(path);
	std::string part;
	while (std::getline(stream, part, '/'))
		if (!part.empty())
			indices.push_back(std::atoi(part.c_str()));
	return nodeAt(indices);
}

void RmlUiEditor::beginChange(const std::string &key)
{
	const double now = Time::getSeconds();
	if (!key.empty() && key == last_change_key_ && now - last_change_time_ < 2.0)
	{
		last_change_time_ = now;
		return;
	}
	undo_.push_back({model_.serialize(), pathOf(selected())});
	if (undo_.size() > 200)
		undo_.erase(undo_.begin());
	redo_.clear();
	last_change_key_ = key;
	last_change_time_ = now;
}

void RmlUiEditor::changed()
{
	dirty_ = true;
	confirm_discard_ = false;
	writeCanvas();
	services_.getApi().reloadDocument(canvas_);
	mapCanvas();
	refreshPanels(false);
	updateBoxes();
}

void RmlUiEditor::writeCanvas()
{
	// List templates (data-for) are shown three times: there is no C++ data here.
	std::string canvas = model_.serialize(true, 3);
	// Empty containers get an outline and a minimum size, on the canvas only.
	const size_t head = canvas.find("</head>");
	if (head != std::string::npos)
		canvas.insert(head, "<style>[rmlui-editor-empty] { border-width: 1dp; border-color: #8fa3ff60; }"
							"[rmlui-editor-placeholder] { display: block; width: 24dp; height: 24dp; }</style>");
	if (!writeFile(absolute(canvas_path_), canvas))
		ui_->status = toString("Cannot write " + canvas_path_);
}

void RmlUiEditor::undo()
{
	if (undo_.empty())
		return;
	redo_.push_back({model_.serialize(), pathOf(selected())});
	Snapshot snapshot = std::move(undo_.back());
	undo_.pop_back();
	model_.parse(snapshot.source);
	XmlNode *node = nodeAt(snapshot.selection);
	selected_ = node ? node->id : model_.body()->id;
	last_change_key_.clear();
	changed();
	refreshPanels(true);
}

void RmlUiEditor::redo()
{
	if (redo_.empty())
		return;
	undo_.push_back({model_.serialize(), pathOf(selected())});
	Snapshot snapshot = std::move(redo_.back());
	redo_.pop_back();
	model_.parse(snapshot.source);
	XmlNode *node = nodeAt(snapshot.selection);
	selected_ = node ? node->id : model_.body()->id;
	last_change_key_.clear();
	changed();
	refreshPanels(true);
}

bool RmlUiEditor::save()
{
	if (!writeFile(absolute(path_), model_.serialize()))
	{
		ui_->status = toString("Cannot save " + path_);
		return false;
	}
	dirty_ = false;
	confirm_discard_ = false;
	ui_->status = "Saved";
	refreshPanels(false);
	return true;
}

void RmlUiEditor::select(int node)
{
	if (!model_.findById(node))
		return;
	const bool other = node != selected_;
	selected_ = node;
	last_change_key_.clear();
	refreshPanels(other);
	updateBoxes();
}

bool RmlUiEditor::isFlexContainer(XmlNode *node) const
{
	if (!node)
		return false;
	if (Rml::Element *element = canvasElement(node->id))
		return element->GetComputedValues().display() == Rml::Style::Display::Flex;
	return RmlUiXml::getStyle(*node, "display") == "flex";
}

void RmlUiEditor::place(XmlNode *node, bool at_point, int x, int y)
{
	// Where an added or moved element goes, decided by its new container:
	//  - a flex container (row, column, grid) arranges it;
	//  - <body> (the screen) and containers that already hold free (absolute)
	//    children place it freely: at the drop point, else at 0,0 + 16dp steps;
	//  - anything else takes it into the flow (a row in an empty panel spans its width).
	XmlNode *parent = node ? node->parent : nullptr;
	if (!parent)
		return;
	auto clearPosition = [node]() {
		for (const char *property : {"position", "left", "top", "right", "bottom"})
			RmlUiXml::setStyle(*node, property, "");
	};
	if (isFlexContainer(parent))
	{
		clearPosition();
		return;
	}
	bool flow_children = false;
	int free_children = 0;
	for (const auto &child : parent->children)
	{
		if (child.get() == node)
			continue;
		if (child->type == XmlNode::Type::Text && !trimmed(child->text).empty())
			flow_children = true;
		if (!child->isElement())
			continue;
		Rml::Element *element = canvasElement(child->id);
		const auto position = element ? element->GetComputedValues().position() : Rml::Style::Position::Static;
		const bool free = element ? position == Rml::Style::Position::Absolute || position == Rml::Style::Position::Fixed
								  : RmlUiXml::getStyle(*child, "position") == "absolute";
		free ? ++free_children : flow_children = true;
	}
	const bool free = !flow_children && (parent == model_.body() || free_children > 0);
	if (!free)
	{
		clearPosition();
		return;
	}

	// Offsets are relative to the containing block: the nearest positioned
	// ancestor (as for the free siblings), else the document.
	Rml::Element *block = canvasElement(parent->id);
	while (block && block->GetParentNode() && block != block->GetOwnerDocument() &&
		   block->GetComputedValues().position() == Rml::Style::Position::Static)
		block = block->GetParentNode();
	const float ratio = pixelRatio(services_.getDocumentContext(canvas_));
	float left = 0.0f, top = 0.0f;
	if (at_point && block)
	{
		const Rml::Vector2f origin = block->GetAbsoluteOffset(Rml::BoxArea::Padding);
		left = std::max(0.0f, float(x - canvas_area_.x) / canvas_zoom_ - origin.x);
		top = std::max(0.0f, float(y - canvas_area_.y) / canvas_zoom_ - origin.y);
	} else
	{
		left = top = 16.0f * float(free_children % 10) * ratio;
	}
	RmlUiXml::setStyle(*node, "right", "");
	RmlUiXml::setStyle(*node, "bottom", "");
	RmlUiXml::setStyle(*node, "position", "absolute");
	RmlUiXml::setStyle(*node, "left", length(left, ui_->default_unit.get().get(), 0.0f));
	RmlUiXml::setStyle(*node, "top", length(top, ui_->default_unit.get().get(), 0.0f));
}

std::vector<RmlUiEditor::PaletteEntry> RmlUiEditor::paletteEntries() const
{
	std::vector<PaletteEntry> entries;
	for (const PaletteSpec &spec : paletteSpecs())
		entries.push_back({spec.group, spec.kind, spec.label, spec.hint, spec.markup});
	entries.insert(entries.end(), presets_.begin(), presets_.end());
	return entries;
}

const RmlUiEditor::PaletteEntry *RmlUiEditor::findEntry(const std::string &kind) const
{
	static thread_local PaletteEntry found;
	for (const PaletteEntry &entry : paletteEntries())
		if (entry.kind == kind)
		{
			found = entry;
			return &found;
		}
	return nullptr;
}

namespace
{
const char *const presets_file = "rmlui_editor/presets.rml";
}

void RmlUiEditor::loadPresets()
{
	// <presets><preset name="..."> markup </preset>...</presets>
	presets_.clear();
	std::string source;
	RmlUiXml::Document document;
	if (!readFile(absolute(presets_file), source) || !document.parse(source))
		return;
	XmlNode *root = document.root().findElement("presets");
	if (!root)
		return;
	for (auto &preset : root->children)
	{
		if (!preset->isElement() || preset->name != "preset")
			continue;
		for (auto &child : preset->children)
			if (child->isElement())
			{
				const std::string name = preset->getAttribute("name");
				presets_.push_back({"Presets", "preset:" + name, name, "your preset", RmlUiXml::markupOf(*child)});
				break;
			}
	}
}

bool RmlUiEditor::savePreset(const std::string &name)
{
	XmlNode *node = selected();
	if (!node || isStructural(*node) || name.empty())
		return false;
	loadPresets();
	const std::string markup = RmlUiXml::markupOf(*node);
	auto it = std::find_if(presets_.begin(), presets_.end(), [&](const PaletteEntry &p) { return p.label == name; });
	if (it != presets_.end())
		it->markup = markup; // same name: replaced
	else
		presets_.push_back({"Presets", "preset:" + name, name, "your preset", markup});

	std::string out = "<!-- Presets of the RmlUi editor: \"Save as preset\" in the context menu.\n"
					  "     Each <preset> holds one element; edit or delete them here freely. -->\n<presets>\n";
	for (const PaletteEntry &preset : presets_)
	{
		std::string body = preset.markup;
		for (size_t at = body.find('\n'); at != std::string::npos; at = body.find('\n', at + 9))
			body.replace(at, 1, "\n        ");
		out += "    <preset name=\"" + RmlUiXml::escape(preset.label) + "\">\n        " + body + "\n    </preset>\n";
	}
	out += "</presets>\n";
	if (!writeFile(absolute(presets_file), out))
		return false;
	refreshPalette();
	ui_->status = toString("Preset saved: " + name);
	return true;
}

XmlNode *RmlUiEditor::insertTemplate(const std::string &kind, XmlNode *target, Placement placement)
{
	const PaletteEntry *entry = findEntry(kind);
	if (!entry || !target)
		return nullptr;
	const bool builtin = kind.compare(0, 7, "preset:") != 0;
	RmlUiXml::Document snippet;
	if (!snippet.parse(entry->markup))
		return nullptr;
	const XmlNode *source = nullptr;
	for (const auto &child : snippet.root().children)
		if (child->isElement() && !source)
			source = child.get();
	if (!source)
		return nullptr;

	XmlNode *parent = placement == Placement::Inside ? target : target->parent;
	if (!parent || !RmlUiXml::Document::canContain(*parent) || (placement != Placement::Inside && isStructural(*target)))
		return nullptr;
	int index = -1;
	if (placement != Placement::Inside)
	{
		index = 0;
		for (const auto &child : parent->children)
		{
			if (child.get() == target)
				break;
			index += child->isElement() ? 1 : 0;
		}
		if (placement == Placement::After)
			++index;
	}
	XmlNode *node = model_.insertCopy(parent, index, *source);
	// Built-in snippets are in dp; presets stay as they were saved.
	if (node && builtin && ui_->default_unit.get() != "dp")
		convertSubtree(node, ui_->default_unit.get().get());
	return node;
}

void RmlUiEditor::add(const std::string &kind)
{
	XmlNode *target = selected();
	if (!target || target->name == "rml" || target->name == "head")
		target = model_.body();
	if (!findEntry(kind))
	{
		ui_->status = toString("Unknown element: " + kind);
		return;
	}
	// Into a container; next to anything else.
	const Placement placement = takesChildren(*target) || target == model_.body() ? Placement::Inside : Placement::After;
	beginChange();
	XmlNode *node = insertTemplate(kind, target, placement);
	if (!node)
	{
		undo_.pop_back();
		return;
	}
	place(node);
	selected_ = node->id;
	changed();
	refreshPanels(true);
}

void RmlUiEditor::removeSelected()
{
	XmlNode *node = selected();
	if (!node || isStructural(*node))
		return;
	XmlNode *parent = node->parent;
	beginChange();
	model_.remove(node);
	selected_ = parent->id;
	changed();
	refreshPanels(true);
}

void RmlUiEditor::duplicateSelected()
{
	XmlNode *node = selected();
	if (!node || isStructural(*node))
		return;
	beginChange();
	XmlNode *copy = model_.duplicate(node);
	if (copy)
		selected_ = copy->id;
	changed();
	refreshPanels(true);
}

bool RmlUiEditor::moveNode(int node_id, int target_id, Placement placement, bool at_point, int x, int y)
{
	XmlNode *node = model_.findById(node_id);
	XmlNode *target = model_.findById(target_id);
	if (!node || !target)
		return false;
	beginChange();
	if (!model_.move(node, target, placement))
	{
		undo_.pop_back();
		ui_->status = "Cannot move there";
		return false;
	}
	place(node, at_point, x, y);
	selected_ = node_id;
	changed();
	refreshPanels(true);
	return true;
}

void RmlUiEditor::applyField(const char *field, const Unigine::String &value)
{
	XmlNode *node = selected();
	if (!node || refreshing_)
		return;
	const std::string current = std::string(field) == "text" ? node->getText() : node->getAttribute(field);
	if (current == value.get())
		return;
	beginChange(std::string("field:") + field + ":" + std::to_string(selected_));
	const std::string text = trimmed(value);
	const std::string name = field;
	if (name == "text")
		node->setText(value.get());
	else if (text.empty())
		node->removeAttribute(name);
	else
		node->setAttribute(name, text);
	changed();
}

void RmlUiEditor::applyProperty(int row)
{
	XmlNode *node = selected();
	if (!node || refreshing_ || inspectorBusy() || row < 0 || row >= ui_->properties.size())
		return;
	EditorProperty &property = ui_->properties[row];
	const std::string name = property.name.get().get();
	const std::string kind = property.kind.get().get();
	std::string value;
	if (kind == "length")
	{
		std::string number = trimmed(property.number.get());
		const std::string unit = property.unit.get().get();
		// Only the unit changed: convert the number so the element stays put.
		std::string old_value = RmlUiXml::getStyle(*node, name);
		if (old_value.empty())
			old_value = styleSheetValue(selected_, name.c_str());
		std::string old_number, old_unit;
		if (RmlUiXml::splitLength(old_value, old_number, old_unit) && !old_number.empty() && number == old_number && unit != old_unit &&
			unit != "auto" && unit != "none" && !unit.empty())
			number = convertLength(name, old_number, old_unit, unit);
		if (unit == "auto" || unit == "none")
			value = unit;
		else if (number.empty())
			value.clear();
		else if (number.find(' ') != std::string::npos || number == "0")
			value = number; // several values or a plain zero: as typed
		else
			value = number + (unit.empty() ? "dp" : unit);
	} else
	{
		value = trimmed(property.value.get());
	}
	if (value == RmlUiXml::getStyle(*node, name) || (!property.is_set && value == styleSheetValue(selected_, name.c_str())))
		return;
	beginChange("property:" + name + ":" + std::to_string(selected_));
	RmlUiXml::setStyle(*node, name, value);
	changed();
}

//////////////////////////////////////////////////////////////////////////
// Panels
//////////////////////////////////////////////////////////////////////////

void RmlUiEditor::connectEvents()
{
	EditorUi &ui = *ui_;
	ui.new_file.getEvent().connect(connections_, [this]() {
		const std::string folder = std::filesystem::path(path_).parent_path().generic_string();
		openPrompt(Prompt::NewDocument, "New document", "Path from data/ (an existing file is opened)",
			(folder.empty() ? std::string() : folder + "/") + "untitled.rml");
	});
	ui.open_file.getEvent().connect(connections_, [this]() { openPicker(Picker::Open, {".rml"}, "Open document"); });
	ui.open_settings.getEvent().connect(connections_, [this]() { ui_->settings_open = true; });
	ui.close_settings.getEvent().connect(connections_, [this]() {
		ui_->settings_open = false;
		saveSettings();
	});
	ui.prompt_ok.getEvent().connect(connections_, [this]() { promptDone(); });
	ui.prompt_cancel.getEvent().connect(connections_, [this]() {
		ui_->prompt_open = false;
		prompt_ = Prompt::None;
	});
	ui.menu_pick.getEvent().connect(connections_, [this](int index) {
		if (index < 0 || index >= ui_->menu.size())
			return;
		const std::string action = ui_->menu[index].action.get().get();
		ui_->menu_open = false;
		runAction(action);
	});
	ui.toggle_class.getEvent().connect(connections_, [this](int index) {
		XmlNode *node = selected();
		if (!node || index < 0 || index >= ui_->known_classes.size())
			return;
		const std::string name = ui_->known_classes[index].name.get().get();
		std::vector<std::string> classes;
		std::istringstream words(node->getAttribute("class"));
		for (std::string word; words >> word;)
			classes.push_back(word);
		auto it = std::find(classes.begin(), classes.end(), name);
		if (it != classes.end())
			classes.erase(it);
		else
			classes.push_back(name);
		std::string value;
		for (const std::string &item : classes)
			value += (value.empty() ? "" : " ") + item;
		beginChange();
		if (value.empty())
			node->removeAttribute("class");
		else
			node->setAttribute("class", value);
		changed();
	});
	ui.remove_sheet.getEvent().connect(connections_, [this](int index) {
		std::vector<XmlNode *> links = styleSheetLinks();
		if (index < 0 || index >= int(links.size()))
			return;
		beginChange();
		model_.remove(links[size_t(index)]);
		changed();
	});
	ui.add_sheet.getEvent().connect(connections_, [this]() { openPicker(Picker::StyleSheet, {".rcss"}, "Link a style sheet"); });
	ui.add_control_styles.getEvent().connect(connections_, [this]() { addControlStyles(); });
	ui.new_sheet.getEvent().connect(connections_, [this]() {
		const std::filesystem::path document(path_);
		openPrompt(Prompt::NewStyleSheet, "New style sheet", "Path from data/; the file is created and linked",
			(document.parent_path() / (document.stem().string() + ".rcss")).generic_string());
	});
	ui.save.getEvent().connect(connections_, [this]() { save(); });
	ui.undo.getEvent().connect(connections_, [this]() { undo(); });
	ui.redo.getEvent().connect(connections_, [this]() { redo(); });
	ui.toggle_play.getEvent().connect(connections_, [this]() {
		ui_->play = !ui_->play;
		ui_->status = ui_->play ? "Play: the canvas works like in the game" : "";
		updateBoxes();
	});

	ui.toggle_add_menu.getEvent().connect(connections_, [this]() {
		ui_->add_menu_open = !ui_->add_menu_open;
		if (ui_->add_menu_open)
		{
			ui_->palette_filter = "";
			refreshPalette();
		}
	});
	ui.palette_filter.getEventChanged().connect(connections_, [this](const Unigine::String &) { refreshPalette(); });
	ui.screen.getEventChanged().connect(connections_, [this](const Unigine::String &) { saveSettings(); });
	ui.reference.getEventChanged().connect(connections_, [this](const Unigine::String &) { saveSettings(); });
	ui.palette_down.getEvent().connect(connections_, [this](int index, int x, int y) {
		ui_->menu_open = false;
		if (index < 0 || index >= ui_->palette.size())
			return;
		drag_ = Drag::PalettePending;
		drag_kind_ = ui_->palette[index].kind.get().get();
		drag_start_x_ = x;
		drag_start_y_ = y;
	});
	ui.tree_down.getEvent().connect(connections_, [this](int node, int x, int y, int button) {
		ui_->menu_open = false;
		select(node);
		if (button == 1)
		{
			openMenu(x, y);
			return;
		}
		drag_ = Drag::TreePending;
		drag_node_ = node;
		drag_start_x_ = x;
		drag_start_y_ = y;
	});
	ui.select.getEvent().connect(connections_, [this](int node) { select(node); });

	ui.element_id.getEventChanged().connect(connections_, [this](const Unigine::String &v) { applyField("id", v); });
	ui.classes.getEventChanged().connect(connections_, [this](const Unigine::String &v) { applyField("class", v); });
	ui.text.getEventChanged().connect(connections_, [this](const Unigine::String &v) { applyField("text", v); });
	ui.reset_property.getEvent().connect(connections_, [this](int row) {
		XmlNode *node = selected();
		if (!node || row < 0 || row >= ui_->properties.size())
			return;
		beginChange();
		RmlUiXml::setStyle(*node, ui_->properties[row].name.get().get(), "");
		changed();
	});
	ui.toggle_advanced.getEvent().connect(connections_, [this]() { ui_->show_advanced = !ui_->show_advanced; });

	ui.remove_attribute.getEvent().connect(connections_, [this](int index) {
		XmlNode *node = selected();
		if (!node || index < 0 || index >= ui_->attributes.size())
			return;
		beginChange();
		node->removeAttribute(ui_->attributes[index].name.get().get());
		changed();
	});
	ui.browse_attribute.getEvent().connect(connections_, [this](int index) {
		if (index < 0 || index >= ui_->attributes.size())
			return;
		picker_attribute_ = ui_->attributes[index].name.get().get();
		openPicker(Picker::Attribute, {".png", ".jpg", ".jpeg", ".tga", ".dds", ".svg"}, "Choose an image");
	});
	ui.add_attribute.getEvent().connect(connections_, [this]() {
		XmlNode *node = selected();
		const std::string name = trimmed(ui_->new_name.get());
		if (!node || name.empty())
			return;
		beginChange();
		node->setAttribute(name, ui_->new_value.get().get());
		ui_->new_name = "";
		ui_->new_value = "";
		changed();
	});

	ui.pointer_down.getEvent().connect(connections_, [this](int x, int y, int button) { pointerDown(x, y, button); });
	ui.pointer_move.getEvent().connect(connections_, [this](int x, int y) { pointerMove(x, y); });
	ui.pointer_up.getEvent().connect(connections_, [this](int x, int y) { pointerUp(x, y); });
	ui.resize_start.getEvent().connect(connections_, [this](int x, int y) { resizeStart(x, y); });

	ui.picker_filter.getEventChanged().connect(connections_, [this](const Unigine::String &) { filterPicker(); });
	ui.pick.getEvent().connect(connections_, [this](int index) {
		if (index >= 0 && index < ui_->picker_files.size())
			picked(ui_->picker_files[index].path.get().get());
	});
	ui.close_picker.getEvent().connect(connections_, [this]() {
		ui_->picker_open = false;
		picker_ = Picker::None;
	});
}

void RmlUiEditor::refreshPalette()
{
	const std::string filter = lower(trimmed(ui_->palette_filter.get()));
	std::vector<PaletteEntry> shown;
	for (const PaletteEntry &entry : paletteEntries())
	{
		const std::string text = lower(entry.group + " " + entry.label + " " + entry.hint);
		if (filter.empty() || text.find(filter) != std::string::npos)
			shown.push_back(entry);
	}
	ui_->palette.resize(int(shown.size()));
	std::string group;
	for (size_t i = 0; i < shown.size(); ++i)
	{
		EditorPaletteItem &item = ui_->palette[int(i)];
		item.header = toString(group != shown[i].group ? shown[i].group : std::string());
		item.kind = toString(shown[i].kind);
		item.label = toString(shown[i].label);
		item.hint = toString(shown[i].hint);
		group = shown[i].group;
	}
}

void RmlUiEditor::refreshPanels(bool rebuild_lists)
{
	EditorUi &ui = *ui_;
	refreshing_ = true;
	ui.dirty = dirty_;
	ui.can_undo = !undo_.empty();
	ui.can_redo = !redo_.empty();

	// Hierarchy: elements of <body>, depth first. Rows are reused in place.
	std::vector<std::pair<XmlNode *, int>> rows;
	std::vector<std::pair<XmlNode *, int>> stack{{model_.body(), 0}};
	while (!stack.empty())
	{
		auto item = stack.back();
		stack.pop_back();
		rows.push_back(item);
		for (auto it = item.first->children.rbegin(); it != item.first->children.rend(); ++it)
			if ((*it)->isElement())
				stack.emplace_back(it->get(), item.second + 1);
	}
	ui.tree.resize(int(rows.size()));
	for (size_t i = 0; i < rows.size(); ++i)
	{
		EditorTreeRow &row = ui.tree[int(i)];
		row.label = toString(label(*rows[i].first));
		row.depth = rows[i].second;
		row.node = rows[i].first->id;
		row.selected = rows[i].first->id == selected_;
	}

	XmlNode *node = selected();
	ui.has_selection = node != nullptr;
	// Breadcrumbs: body > ... > selection; a click selects that level.
	std::vector<XmlNode *> path;
	for (XmlNode *level = node; level && level->isElement() && level->name != "html"; level = level->parent)
	{
		path.insert(path.begin(), level);
		if (level == model_.body())
			break;
	}
	ui.crumbs.resize(int(path.size()));
	for (size_t i = 0; i < path.size(); ++i)
	{
		std::string text = path[i]->name;
		const std::string id = path[i]->getAttribute("id");
		const std::string classes = path[i]->getAttribute("class");
		if (!id.empty())
			text += "#" + id;
		else if (!classes.empty())
			text += "." + classes.substr(0, classes.find(' '));
		ui.crumbs[int(i)].label = toString(text);
		ui.crumbs[int(i)].node = path[i]->id;
		ui.crumbs[int(i)].last = i + 1 == path.size();
	}
	if (node)
	{
		ui.tag = toString(node->name);
		ui.element_id = toString(node->getAttribute("id"));
		ui.classes = toString(node->getAttribute("class"));
		ui.is_body = node == model_.body();
		const std::vector<XmlNode *> links = styleSheetLinks();
		ui.sheets.resize(int(links.size()));
		for (size_t i = 0; i < links.size(); ++i)
			ui.sheets[int(i)].href = toString(links[i]->getAttribute("href"));
		// Classes from the style sheets, as chips that switch them on the element.
		const std::vector<std::string> known = styleSheetClasses();
		std::vector<std::string> own;
		std::istringstream words(node->getAttribute("class"));
		for (std::string word; words >> word;)
			own.push_back(word);
		ui.known_classes.resize(int(known.size()));
		for (size_t i = 0; i < known.size(); ++i)
		{
			ui.known_classes[int(i)].name = toString(known[i]);
			ui.known_classes[int(i)].on = std::find(own.begin(), own.end(), known[i]) != own.end();
		}
		ui.has_text = node->hasOnlyText();
		ui.text = toString(node->getText());
		refreshProperties(*node, rebuild_lists);
		refreshAttributes(*node, rebuild_lists);
	}
	refreshing_ = false;
}

void RmlUiEditor::refreshProperties(XmlNode &node, bool rebuild)
{
	EditorUi &ui = *ui_;
	// Which rows apply: from the computed style when the element is on the
	// canvas (classes count too), else from its inline style.
	bool flex = RmlUiXml::getStyle(node, "display") == "flex";
	const std::string position = RmlUiXml::getStyle(node, "position");
	bool positioned = !position.empty() && position != "static";
	if (Rml::Element *element = canvasElement(node.id))
	{
		flex = element->GetComputedValues().display() == Rml::Style::Display::Flex;
		positioned = element->GetComputedValues().position() != Rml::Style::Position::Static;
	}

	std::vector<const PropertySpec *> specs;
	for (const PropertySpec &spec : propertySpecs())
		if (spec.when == When::Always || (spec.when == When::Flex && flex) || (spec.when == When::Positioned && positioned))
			specs.push_back(&spec);

	bool same = !rebuild && int(specs.size()) == ui.properties.size();
	for (size_t i = 0; same && i < specs.size(); ++i)
		same = ui.properties[int(i)].name.get() == specs[i]->name;
	if (!same && (ui.properties.size() > 0 || properties_wait_ > 0))
	{
		// Emptied in update(), outside of any handler (see inspectorBusy()).
		properties_stale_ = ui.properties.size() > 0;
		return;
	}
	if (!same)
	{
		// Rebuilt only when the set of rows changes: a field being typed into keeps focus.
		property_connections_.disconnectAll();
		ui.properties.clear();
		std::string section;
		for (size_t i = 0; i < specs.size(); ++i)
		{
			const PropertySpec &spec = *specs[i];
			EditorProperty &row = ui.properties.add();
			row.header = section != spec.section ? spec.section : "";
			section = spec.section;
			row.name = spec.name;
			row.label = spec.label;
			row.kind = spec.kind;
			// The swatch exists (hidden) in every row: it needs a valid color.
			row.swatch = "transparent";
			if (std::string(spec.kind) == "enum")
			{
				EditorOption &unset = row.options.add();
				unset.value = "";
				unset.label = "—";
				for (const char *option : spec.options)
				{
					EditorOption &item = row.options.add();
					item.value = option;
					item.label = option;
				}
				// A value written by hand (or in a style sheet) that the list does not
				// know stays selectable.
				std::string current = RmlUiXml::getStyle(node, spec.name);
				if (current.empty())
					current = styleSheetValue(node.id, spec.name);
				if (!current.empty() && std::none_of(spec.options.begin(), spec.options.end(), [&](const char *o) { return current == o; }))
				{
					EditorOption &item = row.options.add();
					item.value = toString(current);
					item.label = toString(current);
				}
			}
			const int index = int(i);
			auto apply = [this, index](const Unigine::String &) { applyProperty(index); };
			row.value.getEventChanged().connect(property_connections_, apply);
			row.number.getEventChanged().connect(property_connections_, apply);
			row.unit.getEventChanged().connect(property_connections_, apply);
		}
	}

	for (size_t i = 0; i < specs.size(); ++i)
	{
		EditorProperty &row = ui.properties[int(i)];
		std::string current = RmlUiXml::getStyle(node, specs[i]->name);
		row.is_set = !current.empty();
		// Not inline: what the style sheets set, muted. Editing it makes it inline.
		if (current.empty())
			current = styleSheetValue(node.id, specs[i]->name);
		row.from_style = !row.is_set && !current.empty();
		if (std::string(specs[i]->kind) == "length")
		{
			std::string number, unit;
			if (!RmlUiXml::splitLength(current, number, unit))
			{
				number = current; // e.g. "4dp 8dp": shown and kept as typed
				unit.clear();
			}
			row.number = toString(number);
			row.unit = toString(unit);
		} else
		{
			row.value = toString(current);
			const bool color = std::string(specs[i]->kind) == "color";
			row.swatch = color && !current.empty() ? toString(current) : Unigine::String("transparent");
		}
	}
}

std::string RmlUiEditor::styleSheetValue(int node, const char *property) const
{
	Rml::Element *element = canvasElement(node);
	const Rml::Property *value = element ? element->GetLocalProperty(property) : nullptr;
	return value ? value->ToString() : std::string();
}

void RmlUiEditor::refreshAttributes(XmlNode &node, bool rebuild)
{
	EditorUi &ui = *ui_;
	// id and class have their own fields; the rest (style included) is raw.
	std::vector<std::pair<std::string, std::string>> attributes;
	for (const RmlUiXml::Attribute &attribute : node.attributes)
		if (attribute.name != "id" && attribute.name != "class")
			attributes.emplace_back(attribute.name, node.getAttribute(attribute.name));
	bool same = !rebuild && int(attributes.size()) == ui.attributes.size();
	for (size_t i = 0; same && i < attributes.size(); ++i)
		same = attributes[i].first == ui.attributes[int(i)].name.get().get();
	if (!same && (ui.attributes.size() > 0 || attributes_wait_ > 0))
	{
		attributes_stale_ = ui.attributes.size() > 0;
		return;
	}
	if (!same)
	{
		for (const auto &attribute : attributes)
		{
			EditorAttribute &item = ui.attributes.add();
			item.name = toString(attribute.first);
			item.browsable = attribute.first == "src";
			const std::string name = attribute.first;
			item.value.getEventChanged().connect(attribute_connections_, [this, name](const Unigine::String &value) {
				XmlNode *target = selected();
				if (!target || refreshing_ || inspectorBusy() || target->getAttribute(name) == value.get())
					return;
				beginChange("attribute:" + name + ":" + std::to_string(selected_));
				target->setAttribute(name, value.get());
				changed();
			});
		}
	}
	for (size_t i = 0; i < attributes.size(); ++i)
		ui.attributes[int(i)].value = toString(attributes[i].second);
}

std::string RmlUiEditor::settingsPath() const
{
	return std::string(Engine::get()->getSavePath()) + settings_file_;
}

void RmlUiEditor::loadSettings()
{
	std::ifstream file(settingsPath());
	std::string line;
	while (std::getline(file, line))
	{
		const size_t equals = line.find('=');
		if (equals == std::string::npos)
			continue;
		const std::string key = trimmed(line.substr(0, equals));
		const std::string value = trimmed(line.substr(equals + 1));
		if (key == "screen")
			ui_->screen = toString(value);
		else if (key == "reference")
			ui_->reference = toString(value);
		else if (key == "default_unit" && (value == "dp" || value == "px"))
			ui_->default_unit = toString(value);
		else if (key == "snapping")
			ui_->snapping = value == "1";
		else if (key == "snap_distance")
			ui_->snap_distance = toString(value);
	}
}

void RmlUiEditor::saveSettings() const
{
	std::ofstream file(settingsPath(), std::ios::trunc);
	file << "screen=" << ui_->screen.get().get() << "\n";
	file << "reference=" << ui_->reference.get().get() << "\n";
	file << "default_unit=" << ui_->default_unit.get().get() << "\n";
	file << "snapping=" << (ui_->snapping.get() ? 1 : 0) << "\n";
	file << "snap_distance=" << ui_->snap_distance.get().get() << "\n";
}

namespace
{
bool parseSize(const std::string &text, int &width, int &height)
{
	return std::sscanf(text.c_str(), "%dx%d", &width, &height) == 2 && width > 0 && height > 0;
}
} // namespace

void RmlUiEditor::layout()
{
	Rml::Context *editor = services_.getDocumentContext(editor_);
	const float ratio = pixelRatio(editor);
	const Math::ivec2 size = window_->getClientRenderSize();
	const int left = int(std::lround(left_panel * ratio));
	const int right = int(std::lround(right_panel * ratio));
	const int top = int(std::lround(toolbar * ratio));
	const Math::ivec4 available(left, top, std::max(size.x - left - right, 1), std::max(size.y - top, 1));

	// The previewed screen, fitted into the available space.
	int screen_w = available.z, screen_h = available.w;
	const bool fit = !parseSize(ui_->screen.get().get(), screen_w, screen_h);
	if (fit)
	{
		screen_w = available.z;
		screen_h = available.w;
	}
	const float zoom = fit ? 1.0f : std::min(float(available.z) / float(screen_w), float(available.w) / float(screen_h));
	const int area_w = std::max(int(std::lround(screen_w * zoom)), 1);
	const int area_h = std::max(int(std::lround(screen_h * zoom)), 1);
	const Math::ivec4 area(available.x + (available.z - area_w) / 2, available.y + (available.w - area_h) / 2, area_w, area_h);

	// Pixels per dp on that screen, as the game computes it. The canvas is laid
	// out at the screen's own size and drawn zoomed, so px are exact as well.
	int reference_w = 0, reference_h = 0;
	const float scale = parseSize(ui_->reference.get().get(), reference_w, reference_h)
							? std::min(float(screen_w) / float(reference_w), float(screen_h) / float(reference_h))
							: ratio;

	if (area != canvas_area_ || scale != canvas_scale_ || zoom != canvas_zoom_)
	{
		canvas_area_ = area;
		canvas_scale_ = scale;
		canvas_zoom_ = zoom;
		services_.setDocumentZoom(canvas_, zoom);
		services_.getApi().setDocumentArea(canvas_, area.x, area.y, area.z, area.w);
		services_.setDocumentScaleOverride(canvas_, scale);
		ui_->canvas_x = float(area.x);
		ui_->canvas_y = float(area.y);
		ui_->canvas_w = float(area.z);
		ui_->canvas_h = float(area.w);
		std::string label = std::to_string(screen_w) + " x " + std::to_string(screen_h);
		if (!fit)
			label += "  " + std::to_string(int(std::lround(zoom * 100.0f))) + "%";
		ui_->zoom = toString(label);
	}
}

//////////////////////////////////////////////////////////////////////////
// Canvas
//////////////////////////////////////////////////////////////////////////

void RmlUiEditor::mapCanvas()
{
	canvas_elements_.clear();
	Rml::Context *context = services_.getDocumentContext(canvas_);
	if (!context)
		return;
	// Newest document first: while a reloaded one is still closing, its
	// elements come later and are ignored by canvasElement().
	std::vector<Rml::Element *> stack;
	for (int i = 0; i < context->GetNumDocuments(); ++i)
		stack.push_back(context->GetDocument(i));
	while (!stack.empty())
	{
		Rml::Element *element = stack.back();
		stack.pop_back();
		if (const int id = element->GetAttribute<int>("rmlui-editor-id", 0))
			canvas_elements_.emplace_back(id, element);
		for (int i = 0; i < element->GetNumChildren(); ++i)
			stack.push_back(element->GetChild(i));
	}
}

Rml::Element *RmlUiEditor::canvasElement(int node) const
{
	for (const auto &entry : canvas_elements_)
		if (entry.first == node)
			return entry.second;
	return nullptr;
}

bool RmlUiEditor::canvasBox(int node, Box &box) const
{
	Rml::Element *element = canvasElement(node);
	if (!element)
		return false;
	const Rml::Vector2f offset = element->GetAbsoluteOffset(Rml::BoxArea::Border);
	const Rml::Vector2f size = element->GetBox().GetSize(Rml::BoxArea::Border);
	box.x = float(canvas_area_.x) + offset.x * canvas_zoom_;
	box.y = float(canvas_area_.y) + offset.y * canvas_zoom_;
	box.w = size.x * canvas_zoom_;
	box.h = size.y * canvas_zoom_;
	return true;
}

bool RmlUiEditor::overCanvas(int x, int y) const
{
	return x >= canvas_area_.x && y >= canvas_area_.y && x < canvas_area_.x + canvas_area_.z && y < canvas_area_.y + canvas_area_.w;
}

int RmlUiEditor::pick(int x, int y) const
{
	Rml::Context *context = services_.getDocumentContext(canvas_);
	if (!context || !overCanvas(x, y))
		return 0;
	const Rml::Vector2f point(float(x - canvas_area_.x) / canvas_zoom_, float(y - canvas_area_.y) / canvas_zoom_);
	for (Rml::Element *element = context->GetElementAtPoint(point); element; element = element->GetParentNode())
		if (const int id = element->GetAttribute<int>("rmlui-editor-id", 0))
			return id;
	return 0;
}

void RmlUiEditor::updateBoxes()
{
	EditorUi &ui = *ui_;
	Box box;
	ui.box_visible = !ui.play && canvasBox(selected_, box);
	if (ui.box_visible)
	{
		ui.box_x = box.x;
		ui.box_y = box.y;
		ui.box_w = box.w;
		ui.box_h = box.h;
		const bool outside = box.x + box.w < canvas_area_.x || box.y + box.h < canvas_area_.y || box.x > canvas_area_.x + canvas_area_.z ||
							 box.y > canvas_area_.y + canvas_area_.w;
		if (outside && drag_ == Drag::None)
			ui.status = "The selected element is outside the screen (see left/top)";
	}
	ui.hover_visible = !ui.play && drag_ == Drag::None && hover_ != selected_ && canvasBox(hover_, box);
	if (ui.hover_visible)
	{
		ui.hover_x = box.x;
		ui.hover_y = box.y;
		ui.hover_w = box.w;
		ui.hover_h = box.h;
	}
}

//////////////////////////////////////////////////////////////////////////
// Pointer
//////////////////////////////////////////////////////////////////////////

void RmlUiEditor::pointerDown(int x, int y, int button)
{
	ui_->add_menu_open = false;
	ui_->menu_open = false;
	const int node = pick(x, y);
	if (button == 1)
	{
		// Right click: the menu of the element under the cursor (or of the
		// selection, when clicked inside it).
		const XmlNode *current = selected();
		const XmlNode *picked = model_.findById(node);
		if (!(current && picked && current != model_.body() && isAncestor(current, picked)))
			select(node ? node : model_.body()->id);
		openMenu(x, y);
		return;
	}
	// Pressing inside the selection keeps it (a panel filled by its row can be
	// dragged once selected, e.g. with Esc); a click without a drag then selects
	// the element under the cursor.
	const XmlNode *current = selected();
	const XmlNode *picked = model_.findById(node);
	const bool keep = current && picked && current != model_.body() && isAncestor(current, picked);
	drill_node_ = keep && node != selected_ ? node : 0;
	if (!keep)
		select(node ? node : model_.body()->id);
	Rml::Element *element = canvasElement(selected_);
	if (!element || selected_ == model_.body()->id)
		return;
	drag_start_x_ = x;
	drag_start_y_ = y;
	drag_moved_ = false;
	last_dx_ = last_dy_ = 0.0f;
	if (element->GetComputedValues().position() != Rml::Style::Position::Static)
	{
		startMove();
		return;
	}
	// In the document flow: dragging moves the nearest positioned ancestor (a
	// panel is grabbed by any of its content); a click keeps this selection.
	for (const XmlNode *parent = model_.findById(selected_)->parent; parent && parent != model_.body(); parent = parent->parent)
	{
		Rml::Element *candidate = canvasElement(parent->id);
		if (candidate && candidate->GetComputedValues().position() != Rml::Style::Position::Static)
		{
			drag_ = Drag::MovePending;
			drag_node_ = parent->id;
			return;
		}
	}
	ui_->status = "In the document flow: drag it in the hierarchy to reorder";
}

bool RmlUiEditor::startMove()
{
	Rml::Element *element = canvasElement(selected_);
	if (!element)
		return false;
	// Which side moves, and its current value in pixels. An element pinned by
	// right/bottom keeps that pin (setting left too would stretch it); a relative
	// one without an offset starts at 0; an absolute one without one starts where
	// its margin box is inside the containing block.
	using Length = Rml::Style::LengthPercentageAuto;
	const auto &values = element->GetComputedValues();
	const bool relative = values.position() == Rml::Style::Position::Relative;
	measureContext(element);
	anchor_right_ = values.left().type == Length::Auto && values.right().type != Length::Auto;
	anchor_bottom_ = values.top().type == Length::Auto && values.bottom().type != Length::Auto;
	// Where the margin box is now, from each side of the containing block (px).
	Rml::Vector2f placed(0.0f, 0.0f);
	if (!relative)
	{
		Rml::Element *parent = element->GetOffsetParent();
		placed = element->GetAbsoluteOffset(Rml::BoxArea::Margin) - (parent ? parent->GetAbsoluteOffset(Rml::BoxArea::Padding) : Rml::Vector2f(0.0f, 0.0f));
	}
	const Rml::Vector2f margin_box = element->GetBox().GetSize(Rml::BoxArea::Margin);
	const Rml::Vector2f placed_far(block_w_ - placed.x - margin_box.x, block_h_ - placed.y - margin_box.y);
	auto pixels = [](const Length &value, float placed_value) { return value.type == Length::Length ? value.value : placed_value; };
	start_left_ = anchor_right_ ? pixels(values.right(), placed_far.x) : pixels(values.left(), placed.x);
	start_top_ = anchor_bottom_ ? pixels(values.bottom(), placed_far.y) : pixels(values.top(), placed.y);
	unit_x_ = unitOf(selected_, anchor_right_ ? "right" : "left");
	unit_y_ = unitOf(selected_, anchor_bottom_ ? "bottom" : "top");
	canvasBox(selected_, start_box_);
	collectSnapLines();
	drag_ = Drag::Move;
	return true;
}

void RmlUiEditor::resizeStart(int x, int y)
{
	Rml::Element *element = canvasElement(selected_);
	if (!element)
		return;
	measureContext(element);
	unit_w_ = unitOf(selected_, "width");
	unit_h_ = unitOf(selected_, "height");
	const bool border_box = element->GetComputedValues().box_sizing() == Rml::Style::BoxSizing::BorderBox;
	const Rml::Vector2f size = element->GetBox().GetSize(border_box ? Rml::BoxArea::Border : Rml::BoxArea::Content);
	start_width_ = size.x;
	start_height_ = size.y;
	canvasBox(selected_, start_box_);
	collectSnapLines();
	drag_ = Drag::Resize;
	drag_start_x_ = x;
	drag_start_y_ = y;
	drag_moved_ = false;
	last_dx_ = last_dy_ = 0.0f;
}

void RmlUiEditor::measureContext(Rml::Element *element)
{
	// Containing block: the offset parent's padding box (absolute), else the
	// parent's content box (relative); the canvas without one.
	Rml::Element *parent = element->GetComputedValues().position() == Rml::Style::Position::Relative ? element->GetParentNode() : element->GetOffsetParent();
	const Rml::Vector2f block = parent ? parent->GetBox().GetSize(element->GetComputedValues().position() == Rml::Style::Position::Relative ? Rml::BoxArea::Content : Rml::BoxArea::Padding)
									   : Rml::Vector2f(float(canvas_area_.z) / canvas_zoom_, float(canvas_area_.w) / canvas_zoom_);
	block_w_ = block.x;
	block_h_ = block.y;
	font_size_ = std::max(1.0f, element->GetComputedValues().font_size());
}

std::string RmlUiEditor::unitOf(int node, const char *property) const
{
	// The unit the element already uses for it: inline, else from the style sheets.
	const XmlNode *xml = const_cast<RmlUiEditor *>(this)->model_.findById(node);
	std::string value = xml ? RmlUiXml::getStyle(*xml, property) : std::string();
	if (value.empty())
		value = styleSheetValue(node, property);
	std::string number, unit;
	if (!RmlUiXml::splitLength(value, number, unit) || number.empty())
		return ui_->default_unit.get().get(); // a new length: the unit from the settings
	return unit == "%" || unit == "px" || unit == "em" ? unit : "dp";
}

std::string RmlUiEditor::convertLength(const std::string &property, const std::string &number, const std::string &from, const std::string &to,
	int node)
{
	const float scale = pixelRatio(services_.getDocumentContext(canvas_));
	// dp <-> px needs only the scale (also for elements not on the canvas yet).
	if ((from == "dp" || from == "px") && (to == "dp" || to == "px"))
	{
		const float pixels = float(std::atof(number.c_str())) * (from == "dp" ? scale : 1.0f);
		std::string converted_number, unit;
		RmlUiXml::splitLength(length(pixels, to, 0.0f), converted_number, unit);
		return converted_number;
	}
	Rml::Element *element = canvasElement(node ? node : selected_);
	if (!element)
		return number;
	measureContext(element);
	// What % and em refer to for this property.
	const bool vertical = property == "top" || property == "bottom" || property == "height";
	float reference = vertical ? block_h_ : block_w_;
	if (property == "font-size")
	{
		Rml::Element *parent = element->GetParentNode();
		font_size_ = parent ? parent->GetComputedValues().font_size() : font_size_;
		reference = font_size_;
	}
	const float ratio = pixelRatio(services_.getDocumentContext(canvas_));
	const float value = float(std::atof(number.c_str()));
	float pixels = value;
	if (from == "dp")
		pixels = value * ratio;
	else if (from == "%")
		pixels = value / 100.0f * reference;
	else if (from == "em")
		pixels = value * font_size_;
	std::string converted = length(pixels, to, reference);
	std::string converted_number, unit;
	RmlUiXml::splitLength(converted, converted_number, unit);
	return converted_number;
}

std::string RmlUiEditor::length(float pixels, const std::string &unit, float reference) const
{
	char text[32];
	if (unit == "%" && reference > 0.0f)
	{
		std::snprintf(text, sizeof(text), "%g%%", std::round(pixels / reference * 1000.0f) / 10.0f);
		return text;
	}
	if (unit == "px")
		return std::to_string(int(std::lround(pixels))) + "px";
	if (unit == "em")
	{
		std::snprintf(text, sizeof(text), "%gem", std::round(pixels / font_size_ * 100.0f) / 100.0f);
		return text;
	}
	return dp(pixels, pixelRatio(services_.getDocumentContext(canvas_)));
}

void RmlUiEditor::collectSnapLines()
{
	// The parent's edges and center, and those of the siblings: what one aligns
	// to. Each line remembers its element's extent, for drawing the guide.
	snap_x_.clear();
	snap_y_.clear();
	const XmlNode *dragged = selected();
	if (!dragged || !dragged->parent)
		return;
	std::vector<int> candidates{dragged->parent->id};
	for (const auto &child : dragged->parent->children)
		if (child->isElement() && child.get() != dragged)
			candidates.push_back(child->id);
	for (int id : candidates)
	{
		Box box;
		if (!canvasBox(id, box) || box.w <= 0 || box.h <= 0)
			continue;
		for (float x : {box.x, box.x + box.w * 0.5f, box.x + box.w})
			snap_x_.push_back({x, box.y, box.y + box.h});
		for (float y : {box.y, box.y + box.h * 0.5f, box.y + box.h})
			snap_y_.push_back({y, box.x, box.x + box.w});
	}
}

RmlUiEditor::Snapped RmlUiEditor::snap(float delta, const std::vector<float> &edges, const std::vector<SnapLine> &lines) const
{
	Snapped result{delta, false, {0, 0, 0}};
	const float snap_distance = std::max(1.0f, float(std::atof(ui_->snap_distance.get().get())));
	float best = snap_distance + 1.0f;
	for (float edge : edges)
		for (const SnapLine &line : lines)
		{
			const float difference = line.position - (edge + delta);
			if (std::fabs(difference) < std::fabs(best))
			{
				best = difference;
				result.line = line;
			}
		}
	if (std::fabs(best) <= snap_distance)
	{
		result.delta = delta + best;
		result.active = true;
	}
	return result;
}

RmlUiEditor::DropTarget RmlUiEditor::dropTarget(int x, int y, int dragged)
{
	DropTarget result;
	ui_->drop_visible = false;
	const XmlNode *moving = dragged ? model_.findById(dragged) : nullptr;
	auto acceptable = [&](int node_id, Placement placement) {
		const XmlNode *target = model_.findById(node_id);
		if (!target)
			return false;
		const XmlNode *parent = placement == Placement::Inside ? target : target->parent;
		if (!parent || !RmlUiXml::Document::canContain(*parent) || (placement != Placement::Inside && isStructural(*target)))
			return false;
		if (placement == Placement::Inside && !takesChildren(*target) && target != model_.body())
			return false;
		return !moving || !isAncestor(moving, target);
	};
	auto show = [&](float bx, float by, float bw, float bh, bool inside) {
		ui_->drop_visible = true;
		ui_->drop_inside = inside;
		ui_->drop_x = bx;
		ui_->drop_y = by;
		ui_->drop_w = bw;
		ui_->drop_h = inside ? bh : 2.0f;
	};

	// Over a hierarchy row: before / inside / after depending on the height.
	Rml::Context *editor = services_.getDocumentContext(editor_);
	Rml::Element *tree = nullptr;
	for (int i = 0; editor && !tree && i < editor->GetNumDocuments(); ++i)
		tree = editor->GetDocument(i)->GetElementById("tree");
	if (tree)
	{
		int row_index = 0;
		for (int i = 0; i < tree->GetNumChildren(); ++i)
		{
			Rml::Element *row = tree->GetChild(i);
			if (row->HasAttribute("data-for"))
				continue;
			const int index = row_index++;
			const Rml::Vector2f offset = row->GetAbsoluteOffset(Rml::BoxArea::Border);
			const Rml::Vector2f size = row->GetBox().GetSize(Rml::BoxArea::Border);
			if (x < offset.x || x >= offset.x + size.x || y < offset.y || y >= offset.y + size.y || index >= ui_->tree.size())
				continue;
			const int node = ui_->tree[index].node;
			const float relative = (float(y) - offset.y) / std::max(size.y, 1.0f);
			Placement placement = relative < 0.25f ? Placement::Before : relative > 0.75f ? Placement::After : Placement::Inside;
			if (placement == Placement::Inside && !acceptable(node, placement))
				placement = relative < 0.5f ? Placement::Before : Placement::After;
			if (!acceptable(node, placement))
				return result;
			result.node = node;
			result.placement = placement;
			result.valid = true;
			show(offset.x, placement == Placement::After ? offset.y + size.y - 1.0f : offset.y, size.x, size.y, placement == Placement::Inside);
			return result;
		}
	}

	// Over the canvas: into the container under the cursor, else after the element.
	if (overCanvas(x, y))
	{
		const int picked = pick(x, y);
		const int node = picked ? picked : model_.body()->id;
		Placement placement = acceptable(node, Placement::Inside) ? Placement::Inside : Placement::After;
		if (!acceptable(node, placement))
			return result;
		Box box;
		if (canvasBox(node, box))
			show(box.x, placement == Placement::After ? box.y + box.h : box.y, box.w, box.h, placement == Placement::Inside);
		result.node = node;
		result.placement = placement;
		result.valid = true;
		result.on_canvas = true;
	}
	return result;
}

void RmlUiEditor::endDrag()
{
	drag_ = Drag::None;
	ui_->ghost = "";
	ui_->drop_visible = false;
	ui_->guide_x_visible = false;
	ui_->guide_y_visible = false;
	ui_->measure = "";
}

void RmlUiEditor::pointerMove(int x, int y)
{
	const int dx = x - drag_start_x_;
	const int dy = y - drag_start_y_;
	const bool past_threshold = std::abs(dx) + std::abs(dy) > drag_threshold;

	switch (drag_)
	{
		case Drag::None: hover_ = pick(x, y); return;
		case Drag::PalettePending:
		case Drag::TreePending:
			if (!past_threshold)
				return;
			if (drag_ == Drag::PalettePending)
			{
				drag_ = Drag::Palette;
				ui_->add_menu_open = false; // out of the way of the drop targets
				const PaletteEntry *entry = findEntry(drag_kind_);
				ui_->ghost = toString(entry ? entry->label : drag_kind_);
			} else
			{
				drag_ = Drag::Tree;
				if (const XmlNode *node = model_.findById(drag_node_))
					ui_->ghost = toString(label(*node));
			}
			// fall through
		case Drag::Palette:
		case Drag::Tree:
			ui_->ghost_x = float(x + 14);
			ui_->ghost_y = float(y + 10);
			dropTarget(x, y, drag_ == Drag::Tree ? drag_node_ : 0);
			return;
		case Drag::MovePending:
			if (!past_threshold)
				return;
			select(drag_node_);
			if (!startMove())
			{
				drag_ = Drag::None;
				return;
			}
			break;
		case Drag::Move:
		case Drag::Resize: break;
	}

	drag_moved_ |= past_threshold;
	Rml::Element *element = canvasElement(selected_);
	if (!element || !drag_moved_)
		return;
	// Alt: no snapping (or the other way round when it is off in the settings).
	const bool alt = Input::isKeyPressed(Input::KEY_LEFT_ALT) || Input::isKeyPressed(Input::KEY_RIGHT_ALT);
	const bool snapping = ui_->snapping.get() != alt;
	const Box &b = start_box_;
	Snapped sx{float(dx), false, {0, 0, 0}};
	Snapped sy{float(dy), false, {0, 0, 0}};
	if (drag_ == Drag::Move)
	{
		if (snapping)
		{
			sx = snap(sx.delta, {b.x, b.x + b.w * 0.5f, b.x + b.w}, snap_x_);
			sy = snap(sy.delta, {b.y, b.y + b.h * 0.5f, b.y + b.h}, snap_y_);
		}
		// Preview directly on the canvas; the model changes on release.
		const float dx_canvas = sx.delta / canvas_zoom_, dy_canvas = sy.delta / canvas_zoom_;
		const float left = anchor_right_ ? start_left_ - dx_canvas : start_left_ + dx_canvas;
		const float top = anchor_bottom_ ? start_top_ - dy_canvas : start_top_ + dy_canvas;
		element->SetProperty(anchor_right_ ? "right" : "left", Rml::CreateString("%gpx", left));
		element->SetProperty(anchor_bottom_ ? "bottom" : "top", Rml::CreateString("%gpx", top));
		ui_->measure = toString(std::string(anchor_right_ ? "right " : "") + length(left, unit_x_, block_w_) + ", " + (anchor_bottom_ ? "bottom " : "") +
								length(top, unit_y_, block_h_));
	} else
	{
		if (snapping)
		{
			sx = snap(sx.delta, {b.x + b.w}, snap_x_);
			sy = snap(sy.delta, {b.y + b.h}, snap_y_);
		}
		const float width = std::max(4.0f, start_width_ + sx.delta / canvas_zoom_);
		const float height = std::max(4.0f, start_height_ + sy.delta / canvas_zoom_);
		element->SetProperty("width", Rml::CreateString("%gpx", width));
		element->SetProperty("height", Rml::CreateString("%gpx", height));
		ui_->measure = toString(length(width, unit_w_, block_w_) + " x " + length(height, unit_h_, block_h_));
	}

	// Guides from the moved box (where it is now) to the element snapped to.
	const float moved_top = b.y + (drag_ == Drag::Move ? sy.delta : 0.0f);
	const float moved_bottom = drag_ == Drag::Move ? moved_top + b.h : b.y + b.h + sy.delta;
	const float moved_left = b.x + (drag_ == Drag::Move ? sx.delta : 0.0f);
	const float moved_right = drag_ == Drag::Move ? moved_left + b.w : b.x + b.w + sx.delta;
	ui_->guide_x_visible = sx.active;
	if (sx.active)
	{
		const float from = std::min(moved_top, sx.line.from);
		ui_->guide_x = sx.line.position;
		ui_->guide_x_from = from;
		ui_->guide_x_size = std::max(moved_bottom, sx.line.to) - from;
	}
	ui_->guide_y_visible = sy.active;
	if (sy.active)
	{
		const float from = std::min(moved_left, sy.line.from);
		ui_->guide_y = sy.line.position;
		ui_->guide_y_from = from;
		ui_->guide_y_size = std::max(moved_right, sy.line.to) - from;
	}
	ui_->measure_x = float(x + 14);
	ui_->measure_y = float(y + 14);
	// The snapped offsets (in canvas pixels) are what the release commits.
	last_dx_ = sx.delta / canvas_zoom_;
	last_dy_ = sy.delta / canvas_zoom_;
}

void RmlUiEditor::pointerUp(int x, int y)
{
	const Drag drag = drag_;
	endDrag();
	// A click (no drag) inside the selection selects what is under the cursor.
	if ((drag == Drag::Move || drag == Drag::MovePending) && !drag_moved_ && drill_node_)
	{
		select(drill_node_);
		drill_node_ = 0;
		return;
	}
	switch (drag)
	{
		case Drag::None:
		case Drag::TreePending:
		case Drag::MovePending: return;
		case Drag::PalettePending:
			ui_->add_menu_open = false;
			add(drag_kind_);
			return;
		case Drag::Palette:
		case Drag::Tree:
		{
			const DropTarget target = dropTarget(x, y, drag == Drag::Tree ? drag_node_ : 0);
			ui_->drop_visible = false;
			if (!target.valid)
				return;
			// Dropped on the canvas: free elements land where they were dropped.
			if (drag == Drag::Tree)
			{
				moveNode(drag_node_, target.node, target.placement, target.on_canvas, x, y);
				return;
			}
			beginChange();
			XmlNode *node = insertTemplate(drag_kind_, model_.findById(target.node), target.placement);
			if (!node)
			{
				undo_.pop_back();
				return;
			}
			place(node, target.on_canvas, x, y);
			selected_ = node->id;
			changed();
			refreshPanels(true);
			return;
		}
		case Drag::Move:
		case Drag::Resize: break;
	}

	XmlNode *node = selected();
	if (!drag_moved_ || !node)
		return;
	beginChange();
	if (drag == Drag::Move)
	{
		RmlUiXml::setStyle(*node, anchor_right_ ? "right" : "left", length(anchor_right_ ? start_left_ - last_dx_ : start_left_ + last_dx_, unit_x_, block_w_));
		RmlUiXml::setStyle(*node, anchor_bottom_ ? "bottom" : "top", length(anchor_bottom_ ? start_top_ - last_dy_ : start_top_ + last_dy_, unit_y_, block_h_));
	} else
	{
		RmlUiXml::setStyle(*node, "width", length(std::max(4.0f, start_width_ + last_dx_), unit_w_, block_w_));
		RmlUiXml::setStyle(*node, "height", length(std::max(4.0f, start_height_ + last_dy_), unit_h_, block_h_));
	}
	changed();
}

//////////////////////////////////////////////////////////////////////////
// File picker
//////////////////////////////////////////////////////////////////////////

void RmlUiEditor::openPicker(Picker purpose, const std::vector<std::string> &extensions, const char *title)
{
	namespace fs = std::filesystem;
	picker_ = purpose;
	picker_all_.clear();
	const fs::path root = Engine::get()->getDataPath();
	std::error_code error;
	int scanned = 0;
	for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end; !error && it != end && scanned < 50000;
		 it.increment(error), ++scanned)
	{
		const std::string name = it->path().filename().string();
		// Hidden folders and files (.runtimes, editor copies...) are not offered.
		if (!name.empty() && name[0] == '.')
		{
			if (it->is_directory(error))
				it.disable_recursion_pending();
			continue;
		}
		if (!it->is_regular_file(error))
			continue;
		const std::string extension = lower(it->path().extension().string());
		if (std::find(extensions.begin(), extensions.end(), extension) != extensions.end())
			picker_all_.push_back(it->path().lexically_relative(root).generic_string());
	}
	std::sort(picker_all_.begin(), picker_all_.end());
	ui_->picker_title = title;
	ui_->picker_filter = "";
	ui_->picker_open = true;
	filterPicker();
}

void RmlUiEditor::filterPicker()
{
	const std::string filter = lower(trimmed(ui_->picker_filter.get()));
	constexpr int limit = 400;
	std::vector<const std::string *> shown;
	for (const std::string &path : picker_all_)
		if (filter.empty() || lower(path).find(filter) != std::string::npos)
			shown.push_back(&path);
	const int count = std::min(int(shown.size()), limit);
	ui_->picker_files.resize(count);
	for (int i = 0; i < count; ++i)
		ui_->picker_files[i].path = toString(*shown[size_t(i)]);
	std::string note = std::to_string(shown.size()) + " file(s)";
	if (int(shown.size()) > limit)
		note += ", first " + std::to_string(limit) + " shown";
	ui_->picker_note = toString(note);
}

void RmlUiEditor::picked(const std::string &path)
{
	const Picker purpose = picker_;
	ui_->picker_open = false;
	picker_ = Picker::None;
	if (purpose == Picker::Attribute)
	{
		XmlNode *node = selected();
		if (!node || picker_attribute_.empty())
			return;
		// Relative to the document, as RmlUi resolves it.
		const std::filesystem::path base = std::filesystem::path(path_).parent_path();
		const std::string relative = std::filesystem::path(path).lexically_relative(base).generic_string();
		beginChange();
		node->setAttribute(picker_attribute_, relative.empty() ? path : relative);
		changed();
	} else if (purpose == Picker::Open)
	{
		openDocument(path);
	} else if (purpose == Picker::StyleSheet)
	{
		addStyleSheet(path);
	}
}

void RmlUiEditor::openDocument(const std::string &path)
{
	if (dirty_ && !confirm_discard_)
	{
		confirm_discard_ = true;
		ui_->status = "Unsaved changes: save first, or do it again to discard them";
		return;
	}
	loadDocument(path);
}

//////////////////////////////////////////////////////////////////////////
// Prompt
//////////////////////////////////////////////////////////////////////////

void RmlUiEditor::openPrompt(Prompt purpose, const char *title, const char *hint, const std::string &value)
{
	prompt_ = purpose;
	ui_->prompt_title = title;
	ui_->prompt_hint = hint;
	ui_->prompt_value = toString(value);
	ui_->prompt_open = true;
}

void RmlUiEditor::promptDone()
{
	const Prompt purpose = prompt_;
	const std::string value = trimmed(ui_->prompt_value.get());
	ui_->prompt_open = false;
	prompt_ = Prompt::None;
	if (value.empty())
		return;
	switch (purpose)
	{
		case Prompt::NewDocument:
			openDocument(value.size() > 4 && value.compare(value.size() - 4, 4, ".rml") == 0 ? value : value + ".rml");
			break;
		case Prompt::NewStyleSheet:
		{
			const std::string path = value.size() > 5 && value.compare(value.size() - 5, 5, ".rcss") == 0 ? value : value + ".rcss";
			std::string existing;
			if (!readFile(absolute(path), existing) &&
				!writeFile(absolute(path), "/* Style sheet of " + path_ + ". Classes defined here show up as chips under \"class\". */\n\n"
											"/* RmlUi refuses a style sheet without rules: keep at least one. */\n"
											".example {\n    color: #ffffff;\n}\n"))
			{
				ui_->status = toString("Cannot create " + path);
				return;
			}
			addStyleSheet(path);
			break;
		}
		case Prompt::SavePreset: savePreset(value); break;
		case Prompt::None: break;
	}
}

//////////////////////////////////////////////////////////////////////////
// Style sheets of the document
//////////////////////////////////////////////////////////////////////////

std::string RmlUiEditor::relativeToDocument(const std::string &path) const
{
	const std::filesystem::path base = std::filesystem::path(path_).parent_path();
	const std::string relative = std::filesystem::path(path).lexically_relative(base).generic_string();
	return relative.empty() ? path : relative;
}

void RmlUiEditor::addControlStyles()
{
	XmlNode *target = head();
	if (!target)
		return;
	for (auto &child : target->children)
		if (child->isElement() && child->name == "style" && RmlUiXml::markupOf(*child).find(control_styles_marker) != std::string::npos)
		{
			ui_->status = "The control styles are already in <head>";
			return;
		}
	beginChange();
	XmlNode *style = model_.insertElement(target, -1, "style", false);
	// Lines one level deeper than the <style> tag, the closing tag under it.
	std::string indent = "    ";
	const int index = style->indexInParent();
	if (index > 0 && target->children[size_t(index - 1)]->type == XmlNode::Type::Text)
	{
		const std::string &before = target->children[size_t(index - 1)]->text;
		const size_t line = before.rfind('\n');
		indent = line == std::string::npos ? before : before.substr(line + 1);
	}
	// setText() escapes &, <, > and quotes: the rules have none of them.
	style->setText("\n" + controlStyles(indent + "    ") + indent);
	changed();
	ui_->status = "Control styles added to <head>";
}

XmlNode *RmlUiEditor::head()
{
	if (XmlNode *found = model_.root().findElement("head"))
		return found;
	XmlNode *rml = model_.root().findElement("rml");
	return rml ? model_.insertElement(rml, 0, "head", false) : nullptr;
}

std::vector<XmlNode *> RmlUiEditor::styleSheetLinks()
{
	std::vector<XmlNode *> links;
	XmlNode *found = model_.root().findElement("head");
	if (!found)
		return links;
	for (auto &child : found->children)
		if (child->isElement() && child->name == "link" && child->getAttribute("type") == "text/rcss")
			links.push_back(child.get());
	return links;
}

void RmlUiEditor::addStyleSheet(const std::string &path)
{
	const std::string href = relativeToDocument(path);
	for (XmlNode *link : styleSheetLinks())
		if (link->getAttribute("href") == href)
			return;
	beginChange();
	XmlNode *target = head();
	if (!target)
	{
		undo_.pop_back();
		return;
	}
	// After the existing links, so its rules win over theirs.
	const std::vector<XmlNode *> links = styleSheetLinks();
	int index = -1;
	if (!links.empty())
	{
		index = 0;
		for (const auto &child : target->children)
		{
			if (!child->isElement())
				continue;
			++index;
			if (child.get() == links.back())
				break;
		}
	}
	XmlNode *link = model_.insertElement(target, index, "link", true);
	link->setAttribute("type", "text/rcss");
	link->setAttribute("href", href);
	changed();
	refreshPanels(true);
	ui_->status = toString("Linked " + href);
}

std::vector<std::string> RmlUiEditor::styleSheetClasses()
{
	// Class names used in the rules of the linked style sheets and <style> blocks.
	std::string text;
	const std::filesystem::path base = std::filesystem::path(path_).parent_path();
	for (XmlNode *link : styleSheetLinks())
	{
		std::string content;
		if (readFile(absolute((base / link->getAttribute("href")).lexically_normal().generic_string()), content))
			text += content + "\n";
	}
	if (XmlNode *found = model_.root().findElement("head"))
		for (auto &child : found->children)
			if (child->isElement() && child->name == "style")
				for (auto &content : child->children)
					text += content->text + "\n";

	std::vector<std::string> classes;
	bool in_block = false, in_comment = false;
	for (size_t i = 0; i < text.size(); ++i)
	{
		if (in_comment)
		{
			if (text.compare(i, 2, "*/") == 0)
				in_comment = false;
			continue;
		}
		if (text.compare(i, 2, "/*") == 0)
			in_comment = true;
		else if (text[i] == '{')
			in_block = true; // inside declarations: ".5em" is not a class
		else if (text[i] == '}')
			in_block = false;
		else if (!in_block && text[i] == '.' && i + 1 < text.size() && (std::isalpha((unsigned char)text[i + 1]) || text[i + 1] == '_'))
		{
			size_t end = i + 1;
			while (end < text.size() && (std::isalnum((unsigned char)text[end]) || text[end] == '_' || text[end] == '-'))
				++end;
			const std::string name = text.substr(i + 1, end - i - 1);
			if (std::find(classes.begin(), classes.end(), name) == classes.end())
				classes.push_back(name);
			i = end - 1;
		}
	}
	std::sort(classes.begin(), classes.end());
	if (classes.size() > 60)
		classes.resize(60);
	return classes;
}

//////////////////////////////////////////////////////////////////////////
// Context menu
//////////////////////////////////////////////////////////////////////////

void RmlUiEditor::openMenu(int x, int y)
{
	XmlNode *node = selected();
	if (!node)
		return;
	struct Item
	{
		const char *label, *shortcut, *action;
		bool separator;
	};
	std::vector<Item> items;
	const bool body = node == model_.body();
	if (!body)
	{
		items.push_back({"Duplicate", "Ctrl+D", "duplicate", false});
		items.push_back({"Delete", "Del", "delete", false});
		items.push_back({"Select parent", "Esc", "parent", false});
		items.push_back({"Wrap in Row", "", "wrap row", true});
		items.push_back({"Wrap in Column", "", "wrap column", false});
		items.push_back({"Bring to front", "", "front", true});
		items.push_back({"Send to back", "", "back", false});
	}
	items.push_back({"Lengths in dp", "", "units dp", true});
	items.push_back({"Lengths in px", "", "units px", false});
	items.push_back({"Lengths in %", "", "units %", false});
	if (!body)
		items.push_back({"Save as preset...", "", "preset", true});
	ui_->menu.resize(int(items.size()));
	for (size_t i = 0; i < items.size(); ++i)
	{
		EditorMenuItem &item = ui_->menu[int(i)];
		item.label = items[i].label;
		item.shortcut = items[i].shortcut;
		item.action = items[i].action;
		item.separator = items[i].separator;
	}
	// Inside the window.
	const Math::ivec2 size = window_->getClientRenderSize();
	const float ratio = pixelRatio(services_.getDocumentContext(editor_));
	ui_->menu_x = float(std::min(x, size.x - int(200 * ratio)));
	ui_->menu_y = float(std::min(y, size.y - int((items.size() * 26 + 16) * ratio)));
	ui_->menu_open = true;
}

void RmlUiEditor::runAction(const std::string &action)
{
	XmlNode *node = selected();
	if (!node)
		return;
	if (action == "duplicate")
		duplicateSelected();
	else if (action == "delete")
		removeSelected();
	else if (action == "parent" && node != model_.body() && node->parent)
		select(node->parent->id);
	else if (action == "wrap row" || action == "wrap column")
		wrapSelected(action.substr(5));
	else if ((action == "front" || action == "back") && node->parent)
	{
		// Later siblings are drawn above earlier ones.
		XmlNode *edge = nullptr;
		for (auto &child : node->parent->children)
			if (child->isElement() && child.get() != node && (action == "back" ? !edge : true))
				edge = child.get();
		if (edge)
			moveNode(node->id, edge->id, action == "front" ? Placement::After : Placement::Before);
	} else if (action.compare(0, 6, "units ") == 0)
	{
		beginChange();
		convertSubtree(node, action.substr(6));
		changed();
		ui_->status = toString("Lengths of the subtree in " + action.substr(6));
	} else if (action == "control-styles")
		addControlStyles();
	else if (action == "preset")
		openPrompt(Prompt::SavePreset, "Save as preset", "Name in the \"+ Add\" menu (an existing one is replaced)", label(*node));
}

void RmlUiEditor::wrapSelected(const std::string &kind)
{
	XmlNode *node = selected();
	if (!node || isStructural(*node))
		return;
	beginChange();
	XmlNode *wrapper = insertTemplate(kind, node, Placement::Before);
	if (!wrapper)
	{
		undo_.pop_back();
		return;
	}
	// The wrapper takes the element's place (and its free position, if any).
	for (const char *property : {"position", "left", "top", "right", "bottom"})
	{
		RmlUiXml::setStyle(*wrapper, property, RmlUiXml::getStyle(*node, property));
		RmlUiXml::setStyle(*node, property, "");
	}
	model_.move(node, wrapper, Placement::Inside);
	selected_ = wrapper->id;
	changed();
	refreshPanels(true);
}

void RmlUiEditor::convertSubtree(XmlNode *node, const std::string &unit)
{
	if (!node || !node->isElement())
		return;
	static const char *const single[] = {"left", "top", "right", "bottom", "width", "height", "min-width", "min-height", "max-width",
		"max-height", "font-size"};
	auto style = RmlUiXml::parseStyle(node->getAttribute("style"));
	bool touched = false;
	for (auto &property : style)
	{
		const bool is_single = std::find_if(std::begin(single), std::end(single), [&](const char *p) { return property.first == p; }) != std::end(single);
		// Several values ("4dp 8dp", "1dp #fff"): every length token; % only where
		// the reference is unambiguous (a single value).
		std::istringstream tokens(property.second);
		std::string token, result;
		bool any = false;
		while (tokens >> token)
		{
			std::string number, from;
			std::string converted = token;
			if (RmlUiXml::splitLength(token, number, from) && !number.empty() && from != unit &&
				(from == "dp" || from == "px" || from == "%" || from == "em") && (is_single || (unit != "%" && from != "%")))
			{
				converted = convertLength(property.first, number, from, unit, node->id) + unit;
				any = true;
			}
			result += (result.empty() ? "" : " ") + converted;
		}
		if (any)
		{
			property.second = result;
			touched = true;
		}
	}
	if (touched)
		node->setAttribute("style", RmlUiXml::formatStyle(style));
	for (auto &child : node->children)
		convertSubtree(child.get(), unit);
}

//////////////////////////////////////////////////////////////////////////
// Frame
//////////////////////////////////////////////////////////////////////////

void RmlUiEditor::update()
{
	RmlUi &api = services_.getApi();
	layout();
	// The canvas may be reloaded at any time (edits, style sheets saved elsewhere).
	mapCanvas();
	updateBoxes();
	// Stale inspector lists: empty them here, where no handler is running, and
	// fill them once RmlUi has dropped their old elements.
	if (properties_stale_)
	{
		property_connections_.disconnectAll();
		ui_->properties.clear();
		properties_stale_ = false;
		properties_wait_ = 2;
	}
	if (attributes_stale_)
	{
		attribute_connections_.disconnectAll();
		ui_->attributes.clear();
		attributes_stale_ = false;
		attributes_wait_ = 2;
	}
	bool fill = false;
	if (properties_wait_ > 0 && --properties_wait_ == 0)
		fill = true;
	if (attributes_wait_ > 0 && --attributes_wait_ == 0)
		fill = true;
	if (fill)
	{
		refreshPanels(false);
		settle_frames_ = 2;
	} else if (settle_frames_ > 0)
	{
		--settle_frames_;
	}

	if (Input::isKeyDown(Input::KEY_ESC))
	{
		if (ui_->picker_open)
		{
			ui_->picker_open = false;
			picker_ = Picker::None;
		} else if (ui_->menu_open)
		{
			ui_->menu_open = false;
		} else if (ui_->prompt_open)
		{
			ui_->prompt_open = false;
			prompt_ = Prompt::None;
		} else if (ui_->settings_open)
		{
			ui_->settings_open = false;
			saveSettings();
		} else if (ui_->add_menu_open)
		{
			ui_->add_menu_open = false;
		} else if (drag_ != Drag::None)
		{
			endDrag();
			api.reloadDocument(canvas_); // drops the preview
		} else if (!api.isKeyboardCaptured(window_))
		{
			// Esc walks up to the parent.
			XmlNode *node = selected();
			if (node && node != model_.body() && node->parent)
				select(node->parent->id);
		}
	}
	// Enter accepts the prompt (its text field has the keyboard).
	if (ui_->prompt_open && (Input::isKeyDown(Input::KEY_ENTER) || Input::isKeyDown(Input::KEY_NUMPAD_ENTER)))
		promptDone();
	if (Console::isActive() || api.isKeyboardCaptured(window_))
		return;
	const bool ctrl = Input::isKeyPressed(Input::KEY_LEFT_CTRL) || Input::isKeyPressed(Input::KEY_RIGHT_CTRL);
	const bool shift = Input::isKeyPressed(Input::KEY_LEFT_SHIFT) || Input::isKeyPressed(Input::KEY_RIGHT_SHIFT);
	if (ctrl && Input::isKeyDown(Input::KEY_S))
		save();
	if (ctrl && Input::isKeyDown(Input::KEY_Z))
		shift ? redo() : undo();
	if (ctrl && Input::isKeyDown(Input::KEY_Y))
		redo();
	if (ctrl && Input::isKeyDown(Input::KEY_D))
		duplicateSelected();
	if (ctrl && Input::isKeyDown(Input::KEY_O))
		openPicker(Picker::Open, {".rml"}, "Open document");
	if (Input::isKeyDown(Input::KEY_DELETE))
		removeSelected();
	if (Input::isKeyDown(Input::KEY_F2))
	{
		ui_->play = !ui_->play;
		updateBoxes();
	}
	if (Input::isKeyDown(Input::KEY_F9))
	{
		if (api.getDebuggerTarget())
			api.hideDebugger();
		else
			api.showDebugger(canvas_);
	}
}

bool RmlUiEditor::command(const std::string &line)
{
	std::istringstream stream(line);
	std::string verb;
	stream >> verb;
	std::string rest;
	std::getline(stream, rest);
	if (!rest.empty() && rest[0] == ' ')
		rest.erase(0, 1);
	auto placementOf = [](const std::string &word, Placement &placement) {
		if (word == "before")
			placement = Placement::Before;
		else if (word == "after")
			placement = Placement::After;
		else if (word == "inside")
			placement = Placement::Inside;
		else
			return false;
		return true;
	};

	XmlNode *node = selected();
	if (verb == "select-body")
	{
		select(model_.body()->id);
	} else if (verb == "select")
	{
		XmlNode *target = nodeAtBodyPath(rest);
		if (!target)
			return false;
		select(target->id);
	} else if (verb == "select-parent" && node && node->parent && node->parent->isElement())
	{
		select(node->parent->id);
	} else if (verb == "select-child" && node)
	{
		const int index = std::atoi(rest.c_str());
		int element = 0;
		for (auto &child : node->children)
			if (child->isElement() && element++ == index)
			{
				select(child->id);
				return true;
			}
		return false;
	} else if (verb == "add")
	{
		if (!findEntry(rest))
			return false;
		add(rest);
	} else if (verb == "drop" || verb == "insert")
	{
		// drop <before|after|inside> <path>: moves the selection.
		// insert <kind> <before|after|inside> <path>: adds a new element.
		std::istringstream words(rest);
		std::string kind, where, path;
		if (verb == "insert")
			words >> kind;
		words >> where >> path;
		Placement placement;
		XmlNode *target = nodeAtBodyPath(path);
		if (!placementOf(where, placement) || !target)
			return false;
		if (verb == "drop")
			return node && moveNode(node->id, target->id, placement);
		beginChange();
		XmlNode *added = insertTemplate(kind, target, placement);
		if (!added)
		{
			undo_.pop_back();
			return false;
		}
		place(added);
		selected_ = added->id;
		changed();
		refreshPanels(true);
	} else if (verb == "pointer-down" || verb == "pointer-move" || verb == "pointer-up" || verb == "resize-start")
	{
		// Mouse in window pixels, as the editor document reports it.
		int x = 0, y = 0;
		std::istringstream(rest) >> x >> y;
		if (verb == "pointer-down")
			pointerDown(x, y);
		else if (verb == "pointer-move")
			pointerMove(x, y);
		else if (verb == "resize-start")
			resizeStart(x, y);
		else
			pointerUp(x, y);
	} else if (verb == "screen" || verb == "reference")
	{
		(verb == "screen" ? ui_->screen : ui_->reference) = toString(rest);
		layout();
		saveSettings();
	} else if (verb == "set-unit")
	{
		// set-unit <property> <unit>: as choosing the unit in the inspector.
		std::istringstream words(rest);
		std::string property, unit;
		words >> property >> unit;
		refreshPanels(false);
		const int settle = settle_frames_;
		settle_frames_ = 0; // a scripted edit is deliberate
		for (int i = 0; i < ui_->properties.size(); ++i)
			if (ui_->properties[i].name.get() == property.c_str())
			{
				ui_->properties[i].unit = toString(unit);
				applyProperty(i);
				settle_frames_ = settle;
				return true;
			}
		settle_frames_ = settle;
		return false;
	} else if (verb == "add-menu")
	{
		ui_->add_menu_open = rest != "close";
		ui_->palette_filter = rest == "close" ? Unigine::String() : toString(rest);
		refreshPalette();
	} else if (verb == "canvas-source")
	{
		std::string source;
		readFile(absolute(canvas_path_), source);
		Log::message("RMLUI_EDITOR canvas:\n%s\n", source.c_str());
	} else if (verb == "pick")
	{
		// Diagnostics: what the canvas has at a window point.
		int x = 0, y = 0;
		std::istringstream(rest) >> x >> y;
		Rml::Context *context = services_.getDocumentContext(canvas_);
		Rml::Element *element = context ? context->GetElementAtPoint(Rml::Vector2f(float(x - canvas_area_.x) / canvas_zoom_, float(y - canvas_area_.y) / canvas_zoom_)) : nullptr;
		const int id = pick(x, y);
		const XmlNode *found = model_.findById(id);
		Log::message("RMLUI_EDITOR pick %d %d: element %s, node %d <%s>\n", x, y, element ? element->GetAddress().c_str() : "none", id,
			found ? found->name.c_str() : "");
		for (const auto &entry : canvas_elements_)
		{
			Box box;
			canvasBox(entry.first, box);
			Log::message("RMLUI_EDITOR   node %d %s: %g %g %g x %g, doc %p\n", entry.first, entry.second->GetAddress().c_str(), box.x, box.y, box.w, box.h,
				(void *)entry.second->GetOwnerDocument());
		}
	} else if (verb == "ui-right")
	{
		Rml::Context *context = services_.getDocumentContext(editor_);
		int x = 0, y = 0;
		std::istringstream(rest) >> x >> y;
		if (!context)
			return false;
		context->ProcessMouseMove(x, y, 0);
		context->ProcessMouseButtonDown(1, 0);
		context->ProcessMouseButtonUp(1, 0);
	} else if (verb == "open-prompt")
	{
		// open-prompt <new|sheet|preset>: as the New... buttons / "Save as preset".
		const std::filesystem::path document(path_);
		if (rest == "new")
			openPrompt(Prompt::NewDocument, "New document", "", "untitled.rml");
		else if (rest == "sheet")
			openPrompt(Prompt::NewStyleSheet, "New style sheet", "", (document.parent_path() / (document.stem().string() + ".rcss")).generic_string());
		else if (rest == "preset")
			openPrompt(Prompt::SavePreset, "Save as preset", "", "preset");
		else
			return false;
	} else if (verb == "action")
	{
		runAction(rest); // a context menu item, e.g. "units px", "wrap row", "front"
	} else if (verb == "prompt")
	{
		// Answers the open prompt (new document / style sheet, preset name).
		if (!ui_->prompt_open)
			return false;
		ui_->prompt_value = toString(rest);
		promptDone();
	} else if (verb == "settings-file")
	{
		// settings-file <name>: settings from (and saved to) another file in the
		// save directory, starting from the defaults. Tests keep the user's file intact.
		if (rest.empty() || rest.find_first_of("/\\") != std::string::npos)
			return false;
		settings_file_ = rest;
		ui_->screen = toString("fit");
		ui_->reference = toString("");
		ui_->default_unit = toString("dp");
		ui_->snapping = true;
		ui_->snap_distance = toString("6");
		loadSettings();
	} else if (verb == "set-setting")
	{
		std::istringstream words(rest);
		std::string key, value;
		words >> key >> value;
		if (key == "default_unit")
			ui_->default_unit = toString(value);
		else if (key == "snapping")
			ui_->snapping = value == "1";
		else if (key == "snap_distance")
			ui_->snap_distance = toString(value);
		else
			return false;
		saveSettings();
	} else if (verb == "ui-down" || verb == "ui-move" || verb == "ui-up" || verb == "ui-click")
	{
		// Real mouse input into the editor document, through RmlUi and its events.
		Rml::Context *context = services_.getDocumentContext(editor_);
		int x = 0, y = 0;
		std::istringstream(rest) >> x >> y;
		if (!context)
			return false;
		context->ProcessMouseMove(x, y, 0);
		if (verb == "ui-down" || verb == "ui-click")
			context->ProcessMouseButtonDown(0, 0);
		if (verb == "ui-up" || verb == "ui-click")
			context->ProcessMouseButtonUp(0, 0);
	} else if (verb == "palette-down")
	{
		// palette-down <kind> <x> <y>: press on a palette item.
		std::istringstream words(rest);
		int x = 0, y = 0;
		words >> drag_kind_ >> x >> y;
		if (!findEntry(drag_kind_))
			return false;
		drag_ = Drag::PalettePending;
		drag_start_x_ = x;
		drag_start_y_ = y;
	} else if (verb == "remove")
	{
		removeSelected();
	} else if (verb == "duplicate")
	{
		duplicateSelected();
	} else if (verb == "undo")
	{
		undo();
	} else if (verb == "redo")
	{
		redo();
	} else if (verb == "save")
	{
		return save();
	} else if ((verb == "set-attribute" || verb == "set-style") && node)
	{
		const size_t space = rest.find(' ');
		const std::string name = rest.substr(0, space);
		const std::string value = space == std::string::npos ? std::string() : rest.substr(space + 1);
		beginChange();
		if (verb == "set-attribute")
			node->setAttribute(name, value);
		else
			RmlUiXml::setStyle(*node, name, value);
		changed();
		refreshPanels(true);
	} else if (verb == "set-text" && node)
	{
		beginChange();
		node->setText(rest);
		changed();
	} else
	{
		return false;
	}
	return true;
}
