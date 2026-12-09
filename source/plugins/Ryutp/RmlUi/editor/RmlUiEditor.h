#pragma once
#include "RmlUiXml.h"

#include <plugins/Ryutp/RmlUi/RmlUi.h>

#include <memory>
#include <string>
#include <vector>

namespace Rml
{
class Context;
class Element;
} // namespace Rml

class RmlUiBinding;

// What the editor needs from the plugin beyond its public API.
class RmlUiEditorServices
{
public:
	virtual unsigned long long loadBound(const char *path, const Unigine::EngineWindowPtr &window, std::unique_ptr<RmlUiBinding> binding) = 0;
	virtual Rml::Context *getDocumentContext(unsigned long long id) = 0;
	virtual RmlUi &getApi() = 0;
	// Exact pixels per dp of a document (0: computed as usual).
	virtual void setDocumentScaleOverride(unsigned long long id, float scale) = 0;
	// Lays a document out at its area / zoom and draws it scaled to the area.
	virtual void setDocumentZoom(unsigned long long id, float zoom) = 0;

protected:
	~RmlUiEditorServices() = default;
};

// UI of the editor itself (data/plugins/Ryutp/RmlUi/editor.rml, a mount in game projects).
struct EditorOption
{
	RML_VALUE(Unigine::String, value);
	RML_VALUE(Unigine::String, label);
};

// One row of the inspector: a style property with a control of its kind.
struct EditorProperty
{
	RML_VALUE(Unigine::String, header); // section title above this row, "" for none
	RML_VALUE(Unigine::String, name);   // RCSS property
	RML_VALUE(Unigine::String, label);
	RML_VALUE(Unigine::String, kind);   // "enum", "length", "color", "number"
	RML_VALUE(Unigine::String, value);  // enum / color / number
	RML_VALUE(Unigine::String, number); // length: the number...
	RML_VALUE(Unigine::String, unit);   // ...and its unit
	RML_VALUE(Unigine::String, swatch, "transparent"); // color preview (always a valid color)
	RML_VALUE(bool, is_set);      // in the element's inline style
	RML_VALUE(bool, from_style);  // not inline, but set by an RCSS rule: shown muted
	RML_LIST(EditorOption, options);
};

struct EditorPaletteItem
{
	RML_VALUE(Unigine::String, header); // group title above this item, "" for none
	RML_VALUE(Unigine::String, kind);
	RML_VALUE(Unigine::String, label);
	RML_VALUE(Unigine::String, hint);
};

struct EditorTreeRow
{
	RML_VALUE(Unigine::String, label);
	RML_VALUE(int, depth);
	RML_VALUE(int, node);
	RML_VALUE(bool, selected);
};

struct EditorAttribute
{
	RML_VALUE(Unigine::String, name);
	RML_VALUE(Unigine::String, value);
	RML_VALUE(bool, browsable);
};

struct EditorCrumb
{
	RML_VALUE(Unigine::String, label);
	RML_VALUE(int, node);
	RML_VALUE(bool, last);
};

struct EditorMenuItem
{
	RML_VALUE(Unigine::String, label);
	RML_VALUE(Unigine::String, shortcut);
	RML_VALUE(Unigine::String, action);
	RML_VALUE(bool, separator); // a line above this item
};

struct EditorSheet
{
	RML_VALUE(Unigine::String, href);
};

struct EditorClass
{
	RML_VALUE(Unigine::String, name);
	RML_VALUE(bool, on);
};

struct EditorFile
{
	RML_VALUE(Unigine::String, path);
};

struct EditorUi
{
	// Toolbar.
	RML_VALUE(Unigine::String, file);
	RML_VALUE(bool, dirty);
	RML_VALUE(Unigine::String, status);
	RML_VALUE(bool, play);
	RML_VALUE(bool, can_undo);
	RML_VALUE(bool, can_redo);
	RML_EVENT(new_file);
	RML_EVENT(open_file);
	RML_EVENT(open_settings);
	RML_EVENT(save);
	RML_EVENT(undo);
	RML_EVENT(redo);
	RML_EVENT(toggle_play);
	// Canvas: screen size previewed ("fit" or "WxH") and the game's reference
	// resolution ("" or "WxH", see RmlUi::setReferenceResolution()).
	RML_VALUE(Unigine::String, screen, "fit");
	RML_VALUE(Unigine::String, reference);
	RML_VALUE(Unigine::String, zoom);

	// "+ Add" menu.
	RML_VALUE(bool, add_menu_open);
	RML_EVENT(toggle_add_menu);
	RML_VALUE(Unigine::String, palette_filter);
	RML_LIST(EditorPaletteItem, palette);
	RML_EVENT(palette_down, int, int, int); // index, mouse x, y

	// Hierarchy.
	RML_LIST(EditorTreeRow, tree);
	RML_EVENT(tree_down, int, int, int, int); // node, mouse x, y, button

	// Context menu (right click on the canvas or in the hierarchy).
	RML_VALUE(bool, menu_open);
	RML_VALUE(float, menu_x);
	RML_VALUE(float, menu_y);
	RML_LIST(EditorMenuItem, menu);
	RML_EVENT(menu_pick, int);

	// Inspector.
	RML_VALUE(bool, has_selection);
	RML_LIST(EditorCrumb, crumbs);
	RML_EVENT(select, int); // a breadcrumb
	RML_VALUE(Unigine::String, tag);
	RML_VALUE(Unigine::String, element_id);
	RML_VALUE(Unigine::String, classes);
	RML_LIST(EditorClass, known_classes); // classes found in the document's style sheets
	RML_EVENT(toggle_class, int);
	// <body> selected: the document's style sheets.
	RML_VALUE(bool, is_body);
	RML_LIST(EditorSheet, sheets);
	RML_EVENT(remove_sheet, int);
	RML_EVENT(add_sheet);
	RML_EVENT(new_sheet);
	RML_EVENT(add_control_styles);
	RML_VALUE(bool, has_text);
	RML_VALUE(Unigine::String, text);
	RML_LIST(EditorProperty, properties);
	RML_EVENT(reset_property, int);
	RML_VALUE(bool, show_advanced);
	RML_EVENT(toggle_advanced);
	RML_LIST(EditorAttribute, attributes);
	RML_EVENT(remove_attribute, int);
	RML_EVENT(browse_attribute, int);
	RML_VALUE(Unigine::String, new_name);
	RML_VALUE(Unigine::String, new_value);
	RML_EVENT(add_attribute);

	// Pointer (window pixels).
	RML_EVENT(pointer_down, int, int, int); // x, y, button
	RML_EVENT(pointer_move, int, int);
	RML_EVENT(pointer_up, int, int);
	RML_EVENT(resize_start, int, int);

	// Overlays over the canvas (window pixels).
	RML_VALUE(float, canvas_x);
	RML_VALUE(float, canvas_y);
	RML_VALUE(float, canvas_w);
	RML_VALUE(float, canvas_h);
	RML_VALUE(bool, box_visible);
	RML_VALUE(float, box_x);
	RML_VALUE(float, box_y);
	RML_VALUE(float, box_w);
	RML_VALUE(float, box_h);
	RML_VALUE(bool, hover_visible);
	RML_VALUE(float, hover_x);
	RML_VALUE(float, hover_y);
	RML_VALUE(float, hover_w);
	RML_VALUE(float, hover_h);
	// Snap guides: a segment between the moved element and the one it snaps to.
	RML_VALUE(bool, guide_x_visible);
	RML_VALUE(float, guide_x);
	RML_VALUE(float, guide_x_from);
	RML_VALUE(float, guide_x_size);
	RML_VALUE(bool, guide_y_visible);
	RML_VALUE(float, guide_y);
	RML_VALUE(float, guide_y_from);
	RML_VALUE(float, guide_y_size);
	RML_VALUE(Unigine::String, measure);
	RML_VALUE(float, measure_x);
	RML_VALUE(float, measure_y);

	// Drag and drop from the palette and in the hierarchy.
	RML_VALUE(Unigine::String, ghost);
	RML_VALUE(float, ghost_x);
	RML_VALUE(float, ghost_y);
	RML_VALUE(bool, drop_visible);
	RML_VALUE(bool, drop_inside);
	RML_VALUE(float, drop_x);
	RML_VALUE(float, drop_y);
	RML_VALUE(float, drop_w);
	RML_VALUE(float, drop_h);

	// A one-line prompt (new document, new style sheet, preset name).
	RML_VALUE(bool, prompt_open);
	RML_VALUE(Unigine::String, prompt_title);
	RML_VALUE(Unigine::String, prompt_hint);
	RML_VALUE(Unigine::String, prompt_value);
	RML_EVENT(prompt_ok);
	RML_EVENT(prompt_cancel);

	// Settings (kept with screen / reference in rmlui_editor.cfg).
	RML_VALUE(bool, settings_open);
	RML_VALUE(Unigine::String, default_unit, "dp"); // for new elements and drags of unit-less values
	RML_VALUE(bool, snapping, true);
	RML_VALUE(Unigine::String, snap_distance, "6");
	RML_EVENT(close_settings);

	// File picker.
	RML_VALUE(bool, picker_open);
	RML_VALUE(Unigine::String, picker_title);
	RML_VALUE(Unigine::String, picker_filter);
	RML_VALUE(Unigine::String, picker_note);
	RML_LIST(EditorFile, picker_files);
	RML_EVENT(pick, int);
	RML_EVENT(close_picker);
};

// Visual editor of an .rml file. The file is the source of truth: the editor
// keeps an XML model of it, writes a copy with element ids next to it for the
// canvas (so relative style sheets resolve) and renders that copy with RmlUi
// itself, so the canvas looks exactly like the game. Saving writes the model
// back; formatting and comments of untouched parts are preserved.
class RmlUiEditor
{
public:
	RmlUiEditor(RmlUiEditorServices &services, const Unigine::EngineWindowPtr &window);
	~RmlUiEditor();

	// path is relative to the data directory. A missing file starts a new document.
	bool open(const char *path);
	void update();

	// Scripted editing (tests, automation): see RmlUi::editorCommand().
	bool command(const std::string &command);

	// Operations (also used by the UI).
	void select(int node);
	void add(const std::string &kind);
	void removeSelected();
	void duplicateSelected();
	bool moveNode(int node, int target, RmlUiXml::Document::Placement placement, bool at_point = false, int x = 0, int y = 0);
	void undo();
	void redo();
	bool save();

private:
	struct Snapshot
	{
		std::string source;
		std::vector<int> selection; // element path from the root
	};
	struct Box
	{
		float x = 0, y = 0, w = 0, h = 0;
	};
	enum class Drag
	{
		None,
		PalettePending, // pressed on a palette item: click or drag
		Palette,
		TreePending,    // pressed on a hierarchy row: click or drag
		Tree,
		MovePending,    // pressed on an in-flow element: a drag moves its positioned ancestor
		Move,           // absolute element on the canvas
		Resize,
	};
	enum class Picker
	{
		None,
		Attribute,
		Open,
		StyleSheet,
	};
	// A line elements can snap to, with the extent of its element along it.
	struct SnapLine
	{
		float position, from, to;
	};
	struct Snapped
	{
		float delta;
		bool active;
		SnapLine line;
	};
	struct DropTarget
	{
		int node = 0;
		RmlUiXml::Document::Placement placement = RmlUiXml::Document::Placement::Inside;
		bool valid = false;
		bool on_canvas = false; // dropped on the canvas (has a point), not in the hierarchy
	};

	bool loadDocument(const std::string &path);
	void unloadCanvas();
	RmlUiXml::Node *selected();
	std::vector<int> pathOf(const RmlUiXml::Node *node) const;
	RmlUiXml::Node *nodeAt(const std::vector<int> &path);
	RmlUiXml::Node *nodeAtBodyPath(const std::string &path);

	// Record an undo step before a change. Consecutive edits with the same key
	// (typing into one field) form one step.
	void beginChange(const std::string &key = std::string());
	void changed(); // model changed: rewrite the canvas, refresh panels
	void writeCanvas();
	RmlUiXml::Node *insertTemplate(const std::string &kind, RmlUiXml::Node *target, RmlUiXml::Document::Placement placement);
	bool isFlexContainer(RmlUiXml::Node *node) const;
	// Positions an element for its (new) container; at_point: dropped there (window pixels).
	void place(RmlUiXml::Node *node, bool at_point = false, int x = 0, int y = 0);

	// Palette: built-in snippets and the user's presets (data/rmlui_editor/presets.rml).
	struct PaletteEntry
	{
		std::string group, kind, label, hint, markup;
	};
	std::vector<PaletteEntry> paletteEntries() const;
	const PaletteEntry *findEntry(const std::string &kind) const;
	void loadPresets();
	bool savePreset(const std::string &name);
	std::vector<PaletteEntry> presets_;

	// Context menu and its actions.
	void openMenu(int x, int y);
	void runAction(const std::string &action);
	void wrapSelected(const std::string &kind);
	// Rewrites every length of the subtree's inline styles in unit (dp, px, %),
	// keeping the elements where they are.
	void convertSubtree(RmlUiXml::Node *node, const std::string &unit);

	// Document section (<body> selected) and the classes of the style sheets.
	RmlUiXml::Node *head();
	std::vector<RmlUiXml::Node *> styleSheetLinks();
	void addStyleSheet(const std::string &path); // data-relative
	void addControlStyles();                     // a <style> block that makes the controls visible
	std::vector<std::string> styleSheetClasses();
	std::string relativeToDocument(const std::string &path) const;

	// One-line prompt.
	enum class Prompt
	{
		None,
		NewDocument,
		NewStyleSheet,
		SavePreset,
	};
	void openPrompt(Prompt purpose, const char *title, const char *hint, const std::string &value);
	void promptDone();
	Prompt prompt_ = Prompt::None;
	void openDocument(const std::string &path); // with the unsaved-changes check

	void connectEvents();
	void refreshPanels(bool rebuild_lists);
	void refreshProperties(RmlUiXml::Node &node, bool rebuild);
	void refreshAttributes(RmlUiXml::Node &node, bool rebuild);
	std::string styleSheetValue(int node, const char *property) const;
	void refreshPalette();
	void applyProperty(int row);
	void applyField(const char *field, const Unigine::String &value);
	void layout();
	// Editor settings kept between runs (screen preview, reference resolution),
	// in <save path>/rmlui_editor.cfg.
	std::string settingsPath() const;
	void loadSettings();
	void saveSettings() const;

	// Canvas.
	void mapCanvas();
	Rml::Element *canvasElement(int node) const;
	bool canvasBox(int node, Box &box) const; // window pixels
	int pick(int x, int y) const;
	bool overCanvas(int x, int y) const;
	void updateBoxes();

	// Pointer.
	void pointerDown(int x, int y, int button = 0);
	void pointerMove(int x, int y);
	void pointerUp(int x, int y);
	void resizeStart(int x, int y);
	bool startMove(); // the selection, from the press point
	void measureContext(Rml::Element *element);
	std::string unitOf(int node, const char *property) const;
	std::string length(float pixels, const std::string &unit, float reference) const;
	// number in unit `from` -> the same length in unit `to` (number only), for
	// that property of that element (% and em need its containing block / font).
	std::string convertLength(const std::string &property, const std::string &number, const std::string &from, const std::string &to,
		int node = 0);
	void collectSnapLines();
	Snapped snap(float delta, const std::vector<float> &edges, const std::vector<SnapLine> &lines) const;
	DropTarget dropTarget(int x, int y, int dragged);
	void showDrop(const DropTarget &target);
	void endDrag();

	// File picker.
	void openPicker(Picker purpose, const std::vector<std::string> &extensions, const char *title);
	void filterPicker();
	void picked(const std::string &path);

	RmlUiEditorServices &services_;
	Unigine::EngineWindowPtr window_;
	std::string path_;        // relative to data/
	std::string canvas_path_; // relative to data/
	std::string settings_file_ = "rmlui_editor.cfg"; // in the save directory
	RmlUiXml::Document model_;
	int selected_ = 0;
	bool dirty_ = false;
	bool confirm_discard_ = false;

	std::vector<Snapshot> undo_;
	std::vector<Snapshot> redo_;
	std::string last_change_key_;
	double last_change_time_ = 0.0;

	std::unique_ptr<EditorUi> ui_;
	unsigned long long background_ = 0;
	unsigned long long canvas_ = 0;
	unsigned long long editor_ = 0;
	std::vector<std::pair<int, Rml::Element *>> canvas_elements_;
	Unigine::Math::ivec4 canvas_area_{0, 0, 0, 0};
	float canvas_scale_ = 0.0f;
	float canvas_zoom_ = 1.0f; // window pixels per canvas pixel
	Unigine::EventConnections connections_;
	Unigine::EventConnections property_connections_;
	Unigine::EventConnections attribute_connections_;
	bool refreshing_ = false;
	// Inspector lists (rows with events) are never destroyed inside a handler:
	// a stale list is emptied in update(), filled two frames later on fresh
	// elements, and UI writes are ignored while that settles (rebuilt drop-down
	// lists report their reset as "changes").
	bool properties_stale_ = false, attributes_stale_ = false;
	int properties_wait_ = 0, attributes_wait_ = 0;
	int settle_frames_ = 0;
	bool inspectorBusy() const { return properties_stale_ || attributes_stale_ || properties_wait_ > 0 || attributes_wait_ > 0 || settle_frames_ > 0; }

	// Pointer interaction.
	Drag drag_ = Drag::None;
	int drag_start_x_ = 0, drag_start_y_ = 0;
	int drag_node_ = 0;
	std::string drag_kind_;
	Box start_box_;
	float start_left_ = 0, start_top_ = 0, start_width_ = 0, start_height_ = 0;
	bool drag_moved_ = false;
	float last_dx_ = 0, last_dy_ = 0; // snapped offsets of a move/resize
	int hover_ = 0;
	int drill_node_ = 0; // a click without a drag inside the selection selects this
	std::vector<SnapLine> snap_x_, snap_y_;
	bool anchor_right_ = false, anchor_bottom_ = false; // moved through right/bottom
	// Units the dragged lengths are written back in (as already used by the
	// element, dp otherwise), and what % and em refer to.
	std::string unit_x_, unit_y_, unit_w_, unit_h_;
	float block_w_ = 0, block_h_ = 0, font_size_ = 16;

	// Picker.
	Picker picker_ = Picker::None;
	std::string picker_attribute_;
	std::vector<std::string> picker_all_;
};
