#pragma once
#include <memory>
#include <string>
#include <vector>

// Editable XML model of an .rml file for the visual editor. Parsing and
// serializing an unchanged document gives back the same bytes: comments,
// whitespace, quotes and entities are kept as written, so saving after an edit
// only changes what was edited.
namespace RmlUiXml
{

struct Attribute
{
	std::string before; // whitespace before the name
	std::string name;
	std::string value;  // raw, as written (entities not decoded)
	char quote = '"';
};

struct Node
{
	enum class Type
	{
		Document, // root: the whole file
		Element,
		Text,
		Comment,  // <!-- -->
		Other,    // <?xml?>, <!DOCTYPE>, <![CDATA[]]>: kept verbatim
	};

	Type type = Type::Element;
	std::string name;               // element tag
	std::vector<Attribute> attributes;
	std::string tag_tail;           // whitespace before '>' or '/>' of the start tag
	bool self_closing = false;
	std::string text;               // Text/Comment/Other: raw content including delimiters for Other
	std::vector<std::unique_ptr<Node>> children;
	Node *parent = nullptr;
	int id = 0;                     // stable while the model lives; 0 for non-elements

	bool isElement() const { return type == Type::Element; }
	const Attribute *findAttribute(const std::string &name) const;
	std::string getAttribute(const std::string &name, const std::string &fallback = "") const;
	// Value is escaped for XML. Empty name is ignored.
	void setAttribute(const std::string &name, const std::string &value);
	void removeAttribute(const std::string &name);

	// Text content when the element contains only text (and no elements); used
	// for buttons, labels, paragraphs.
	bool hasOnlyText() const;
	std::string getText() const;   // unescaped, trimmed
	void setText(const std::string &text);

	int indexInParent() const;
	Node *findById(int id);
	Node *findElement(const std::string &tag);
};

class Document
{
public:
	Document() = default;
	// Children point at the root: moving re-links them.
	Document(Document &&other) noexcept;
	Document &operator=(Document &&other) noexcept;
	Document(const Document &) = delete;
	Document &operator=(const Document &) = delete;

	// Returns false (and an error) on malformed input.
	bool parse(const std::string &source, std::string *error = nullptr);
	// editor_ids: adds rmlui-editor-id="<id>" to every element (for the canvas copy).
	// template_copies: with editor_ids, a data-for element is written that many
	// times without data-for, so list templates are visible on the canvas.
	std::string serialize(bool editor_ids = false, int template_copies = 0) const;

	Node &root() { return root_; }
	const Node &root() const { return root_; }
	Node *body() { return root_.findElement("body"); }
	Node *findById(int id) { return root_.findById(id); }

	// New element (with matching indentation) as the last child of parent or at index.
	Node *insertElement(Node *parent, int index, const std::string &tag, bool self_closing);
	// Inserts a deep copy of node right after it; returns the copy.
	Node *duplicate(Node *node);
	// Inserts a deep copy of an element of another document (a palette snippet,
	// a preset) into parent at index (-1: last), indented for its new place.
	// Line breaks inside the copy keep their relative indentation.
	Node *insertCopy(Node *parent, int index, const Node &source);
	void remove(Node *node);
	// Moves an element among its element siblings (-1 up, +1 down).
	bool moveSibling(Node *node, int direction);

	enum class Placement
	{
		Before,
		After,
		Inside, // as the last child
	};
	// Moves an element next to or into target, re-indenting it. Refuses moving
	// <rml>/<head>/<body>, into itself or its descendants, or into raw/void elements.
	bool move(Node *node, Node *target, Placement placement);
	static bool canContain(const Node &node);

private:
	Node *insertNode(Node *parent, int index, std::unique_ptr<Node> node);
	std::unique_ptr<Node> detach(Node *node);
	void assignIds(Node &node);
	std::unique_ptr<Node> clone(const Node &node, Node *parent);

	Node root_{Node::Type::Document};
	int next_id_ = 1;
};

// RML of one element and its subtree, with its own indentation removed (line
// breaks inside keep their indentation relative to the element).
std::string markupOf(const Node &node);

std::string escape(const std::string &text);
std::string unescape(const std::string &text);

// "a: 1; b: 2" <-> ordered pairs (inline style attribute).
std::vector<std::pair<std::string, std::string>> parseStyle(const std::string &style);
std::string formatStyle(const std::vector<std::pair<std::string, std::string>> &style);
std::string getStyle(const Node &node, const std::string &property);
void setStyle(Node &node, const std::string &property, const std::string &value); // empty value removes

// "12dp" -> {"12", "dp"}, "50%" -> {"50", "%"}, "auto" -> {"", "auto"}, "" -> {"", ""}.
// Returns false for values that are not a single length (e.g. "1dp 2dp").
bool splitLength(const std::string &value, std::string &number, std::string &unit);

} // namespace RmlUiXml
