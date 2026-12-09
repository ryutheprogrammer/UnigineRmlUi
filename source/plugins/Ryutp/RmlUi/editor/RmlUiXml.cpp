#include "RmlUiXml.h"

#include <algorithm>
#include <cctype>

namespace RmlUiXml
{
namespace
{
bool isSpace(char c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool isNameChar(char c)
{
	return std::isalnum((unsigned char)c) || c == '_' || c == '-' || c == ':' || c == '.';
}

bool isBlank(const std::string &text)
{
	return std::all_of(text.begin(), text.end(), isSpace);
}

std::string trim(const std::string &text)
{
	size_t begin = 0, end = text.size();
	while (begin < end && isSpace(text[begin]))
		++begin;
	while (end > begin && isSpace(text[end - 1]))
		--end;
	return text.substr(begin, end - begin);
}

// Content of these elements is not markup (CSS, scripts).
bool isRawContent(const std::string &tag)
{
	return tag == "style" || tag == "script";
}

std::unique_ptr<Node> makeText(const std::string &text, Node *parent)
{
	auto node = std::make_unique<Node>();
	node->type = Node::Type::Text;
	node->text = text;
	node->parent = parent;
	return node;
}

// Whitespace (newline + indentation) that precedes node in its parent, or "".
std::string leadingWhitespace(const Node &node)
{
	const int index = node.indexInParent();
	if (index <= 0)
		return "";
	const Node &before = *node.parent->children[size_t(index - 1)];
	if (before.type != Node::Type::Text)
		return "";
	const size_t newline = before.text.rfind('\n');
	if (newline == std::string::npos || !isBlank(before.text.substr(newline)))
		return "";
	return before.text.substr(newline);
}

void serializeElement(const Node &node, bool editor_ids, int copies, bool as_template, std::string &out);

void serializeNode(const Node &node, bool editor_ids, int copies, std::string &out)
{
	switch (node.type)
	{
		case Node::Type::Document:
			for (const auto &child : node.children)
				serializeNode(*child, editor_ids, copies, out);
			return;
		case Node::Type::Text:
		case Node::Type::Comment:
		case Node::Type::Other: out += node.text; return;
		case Node::Type::Element: break;
	}
	const bool repeat = editor_ids && copies > 0 && node.findAttribute("data-for");
	for (int copy = 0; copy < (repeat ? copies : 1); ++copy)
	{
		if (copy > 0)
			out += ' ';
		serializeElement(node, editor_ids, copies, repeat, out);
	}
}

void serializeElement(const Node &node, bool editor_ids, int copies, bool as_template, std::string &out)
{
	out += '<';
	out += node.name;
	for (const Attribute &attribute : node.attributes)
	{
		if (as_template && attribute.name == "data-for")
			continue;
		out += attribute.before.empty() ? " " : attribute.before;
		out += attribute.name;
		if (attribute.quote)
		{
			out += '=';
			out += attribute.quote;
			out += attribute.value;
			out += attribute.quote;
		}
	}
	if (editor_ids)
		out += " rmlui-editor-id=\"" + std::to_string(node.id) + "\"";
	if (as_template)
		out += " rmlui-editor-template=\"1\"";
	// Empty containers are invisible and cannot be dropped into: on the canvas
	// they get an outline and a placeholder child. (A child is needed: RmlUi
	// ignores min-width/min-height of a flex container without items.)
	const bool empty = editor_ids && !isRawContent(node.name) && node.name != "body" && node.name != "head" && node.name != "rml" &&
					   node.name != "input" && node.name != "img" && node.name != "br" && node.name != "hr" &&
					   std::all_of(node.children.begin(), node.children.end(), [](const auto &c) { return c->type == Node::Type::Text && isBlank(c->text); });
	if (empty)
	{
		out += " rmlui-editor-empty=\"1\"" + node.tag_tail + "><div rmlui-editor-placeholder=\"1\"></div></" + node.name + ">";
		return;
	}
	out += node.tag_tail;
	if (node.self_closing)
	{
		out += "/>";
		return;
	}
	out += '>';
	for (const auto &child : node.children)
		serializeNode(*child, editor_ids, copies, out);
	out += "</" + node.name + ">";
}
} // namespace

std::string markupOf(const Node &node)
{
	std::string out;
	serializeNode(node, false, 0, out);
	const std::string base = leadingWhitespace(node);
	if (!base.empty())
		for (size_t at = out.find(base); at != std::string::npos; at = out.find(base, at + 1))
			out.replace(at, base.size(), "\n");
	return out;
}

std::string escape(const std::string &text)
{
	std::string out;
	out.reserve(text.size());
	for (char c : text)
	{
		switch (c)
		{
			case '&': out += "&amp;"; break;
			case '<': out += "&lt;"; break;
			case '>': out += "&gt;"; break;
			case '"': out += "&quot;"; break;
			default: out += c; break;
		}
	}
	return out;
}

std::string unescape(const std::string &text)
{
	static const std::pair<const char *, char> entities[] = {
		{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
	std::string out;
	out.reserve(text.size());
	for (size_t i = 0; i < text.size();)
	{
		bool replaced = false;
		if (text[i] == '&')
		{
			for (const auto &entity : entities)
			{
				const std::string name = entity.first;
				if (text.compare(i, name.size(), name) == 0)
				{
					out += entity.second;
					i += name.size();
					replaced = true;
					break;
				}
			}
		}
		if (!replaced)
			out += text[i++];
	}
	return out;
}

//////////////////////////////////////////////////////////////////////////
// Node
//////////////////////////////////////////////////////////////////////////

const Attribute *Node::findAttribute(const std::string &attribute) const
{
	for (const Attribute &a : attributes)
		if (a.name == attribute)
			return &a;
	return nullptr;
}

std::string Node::getAttribute(const std::string &attribute, const std::string &fallback) const
{
	const Attribute *a = findAttribute(attribute);
	return a ? unescape(a->value) : fallback;
}

void Node::setAttribute(const std::string &attribute, const std::string &value)
{
	if (attribute.empty())
		return;
	for (Attribute &a : attributes)
	{
		if (a.name != attribute)
			continue;
		a.value = escape(value);
		if (!a.quote)
			a.quote = '"';
		return;
	}
	attributes.push_back({" ", attribute, escape(value), '"'});
}

void Node::removeAttribute(const std::string &attribute)
{
	attributes.erase(std::remove_if(attributes.begin(), attributes.end(), [&](const Attribute &a) { return a.name == attribute; }),
		attributes.end());
}

bool Node::hasOnlyText() const
{
	if (!isElement() || self_closing || isRawContent(name))
		return false;
	for (const auto &child : children)
		if (child->type == Type::Element)
			return false;
	return true;
}

std::string Node::getText() const
{
	std::string text;
	for (const auto &child : children)
		if (child->type == Type::Text)
			text += child->text;
	return trim(unescape(text));
}

void Node::setText(const std::string &value)
{
	children.clear();
	self_closing = false;
	children.push_back(makeText(escape(value), this));
}

int Node::indexInParent() const
{
	if (!parent)
		return -1;
	for (size_t i = 0; i < parent->children.size(); ++i)
		if (parent->children[i].get() == this)
			return int(i);
	return -1;
}

Node *Node::findById(int node_id)
{
	if (id == node_id && isElement())
		return this;
	for (auto &child : children)
		if (Node *found = child->findById(node_id))
			return found;
	return nullptr;
}

Node *Node::findElement(const std::string &tag)
{
	if (isElement() && name == tag)
		return this;
	for (auto &child : children)
		if (Node *found = child->findElement(tag))
			return found;
	return nullptr;
}

//////////////////////////////////////////////////////////////////////////
// Document
//////////////////////////////////////////////////////////////////////////

Document::Document(Document &&other) noexcept
{
	*this = std::move(other);
}

Document &Document::operator=(Document &&other) noexcept
{
	root_ = std::move(other.root_);
	next_id_ = other.next_id_;
	for (auto &child : root_.children)
		child->parent = &root_;
	other.root_ = Node();
	other.root_.type = Node::Type::Document;
	return *this;
}

bool Document::parse(const std::string &source, std::string *error)
{
	root_ = Node();
	root_.type = Node::Type::Document;
	next_id_ = 1;

	auto fail = [&](const std::string &message, size_t at) {
		if (error)
		{
			const int line = 1 + int(std::count(source.begin(), source.begin() + std::min(at, source.size()), '\n'));
			*error = "line " + std::to_string(line) + ": " + message;
		}
		return false;
	};

	Node *current = &root_;
	const size_t n = source.size();
	size_t i = 0;
	auto addOther = [&](Node::Type type, size_t end) {
		auto node = std::make_unique<Node>();
		node->type = type;
		node->text = source.substr(i, end - i);
		node->parent = current;
		current->children.push_back(std::move(node));
		i = end;
	};

	while (i < n)
	{
		if (source[i] != '<')
		{
			const size_t end = std::min(source.find('<', i), n);
			current->children.push_back(makeText(source.substr(i, end - i), current));
			i = end;
			continue;
		}
		if (source.compare(i, 4, "<!--") == 0)
		{
			const size_t end = source.find("-->", i + 4);
			if (end == std::string::npos)
				return fail("unterminated comment", i);
			addOther(Node::Type::Comment, end + 3);
			continue;
		}
		if (source.compare(i, 9, "<![CDATA[") == 0)
		{
			const size_t end = source.find("]]>", i);
			if (end == std::string::npos)
				return fail("unterminated CDATA", i);
			addOther(Node::Type::Other, end + 3);
			continue;
		}
		if (source.compare(i, 2, "<?") == 0 || source.compare(i, 2, "<!") == 0)
		{
			const size_t end = source.find('>', i);
			if (end == std::string::npos)
				return fail("unterminated declaration", i);
			addOther(Node::Type::Other, end + 1);
			continue;
		}
		if (source.compare(i, 2, "</") == 0)
		{
			size_t j = i + 2;
			while (j < n && isNameChar(source[j]))
				++j;
			const std::string name = source.substr(i + 2, j - i - 2);
			while (j < n && isSpace(source[j]))
				++j;
			if (j >= n || source[j] != '>')
				return fail("malformed closing tag </" + name + ">", i);
			if (current == &root_ || current->name != name)
				return fail("unexpected </" + name + ">" + (current != &root_ ? ", expected </" + current->name + ">" : ""), i);
			current = current->parent;
			i = j + 1;
			continue;
		}

		// Start tag.
		auto element = std::make_unique<Node>();
		element->type = Node::Type::Element;
		element->parent = current;
		size_t j = i + 1;
		while (j < n && isNameChar(source[j]))
			++j;
		element->name = source.substr(i + 1, j - i - 1);
		if (element->name.empty())
			return fail("expected a tag name after '<'", i);
		for (;;)
		{
			const size_t ws = j;
			while (j < n && isSpace(source[j]))
				++j;
			if (j >= n)
				return fail("unterminated tag <" + element->name + ">", i);
			if (source[j] == '>' || (source[j] == '/' && j + 1 < n && source[j + 1] == '>'))
			{
				element->tag_tail = source.substr(ws, j - ws);
				element->self_closing = source[j] == '/';
				j += element->self_closing ? 2 : 1;
				break;
			}
			Attribute attribute;
			attribute.before = source.substr(ws, j - ws);
			const size_t name_start = j;
			while (j < n && !isSpace(source[j]) && source[j] != '=' && source[j] != '>' && source[j] != '/')
				++j;
			attribute.name = source.substr(name_start, j - name_start);
			if (attribute.name.empty())
				return fail("malformed attribute in <" + element->name + ">", j);
			if (j < n && source[j] == '=')
			{
				++j;
				if (j >= n || (source[j] != '"' && source[j] != '\''))
					return fail("attribute " + attribute.name + " needs a quoted value", j);
				attribute.quote = source[j];
				const size_t end = source.find(attribute.quote, j + 1);
				if (end == std::string::npos)
					return fail("unterminated value of " + attribute.name, j);
				attribute.value = source.substr(j + 1, end - j - 1);
				j = end + 1;
			} else
			{
				attribute.quote = 0; // valueless attribute
			}
			element->attributes.push_back(std::move(attribute));
		}
		i = j;

		Node *added = element.get();
		current->children.push_back(std::move(element));
		if (added->self_closing)
			continue;
		if (isRawContent(added->name))
		{
			const std::string closing = "</" + added->name;
			const size_t end = source.find(closing, i);
			if (end == std::string::npos)
				return fail("unterminated <" + added->name + ">", i);
			if (end > i)
				added->children.push_back(makeText(source.substr(i, end - i), added));
			i = end;
		}
		current = added;
	}
	if (current != &root_)
		return fail("<" + current->name + "> is not closed", n);
	assignIds(root_);
	return true;
}

std::string Document::serialize(bool editor_ids, int template_copies) const
{
	std::string out;
	serializeNode(root_, editor_ids, template_copies, out);
	return out;
}

void Document::assignIds(Node &node)
{
	if (node.isElement())
		node.id = next_id_++;
	for (auto &child : node.children)
		assignIds(*child);
}

Node *Document::insertElement(Node *parent, int index, const std::string &tag, bool self_closing)
{
	if (!parent)
		return nullptr;
	auto element = std::make_unique<Node>();
	element->type = Node::Type::Element;
	element->name = tag;
	element->self_closing = self_closing;
	element->id = next_id_++;
	return insertNode(parent, index, std::move(element));
}

namespace
{
// Re-indents the lines inside a moved subtree.
void reindent(Node &node, const std::string &from, const std::string &to)
{
	if (from == to)
		return;
	for (auto &child : node.children)
	{
		if (child->type == Node::Type::Text && isBlank(child->text))
		{
			std::string &text = child->text;
			for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
				text.replace(at, from.size(), to);
		} else
		{
			reindent(*child, from, to);
		}
	}
}
} // namespace

Node *Document::insertNode(Node *parent, int index, std::unique_ptr<Node> element)
{
	parent->self_closing = false;
	auto &children = parent->children;

	std::vector<size_t> elements;
	for (size_t i = 0; i < children.size(); ++i)
		if (children[i]->isElement())
			elements.push_back(i);

	// Indentation: like the existing element children, else one level deeper.
	const std::string parent_ws = leadingWhitespace(*parent);
	std::string child_ws = elements.empty() ? std::string() : leadingWhitespace(*children[elements.front()]);
	if (child_ws.empty())
		child_ws = (parent_ws.empty() ? std::string("\n") : parent_ws) + "    ";

	size_t position;
	if (index >= 0 && size_t(index) < elements.size())
	{
		// Before that element and its indentation: [new ws, new, old ws, old].
		position = elements[size_t(index)];
		if (position > 0 && children[position - 1]->type == Node::Type::Text && isBlank(children[position - 1]->text))
			--position;
	} else if (!elements.empty())
	{
		position = elements.back() + 1;
	} else
	{
		// No elements yet: whitespace-only content is replaced by proper lines.
		if (std::all_of(children.begin(), children.end(), [](const auto &c) { return c->type == Node::Type::Text && isBlank(c->text); }))
			children.clear();
		position = children.size();
	}

	element->parent = parent;
	Node *result = element.get();

	children.insert(children.begin() + long(position), std::move(element));
	children.insert(children.begin() + long(position), makeText(child_ws, parent));
	if (elements.empty())
		children.push_back(makeText(parent_ws.empty() ? "\n" : parent_ws, parent));
	return result;
}

std::unique_ptr<Node> Document::clone(const Node &node, Node *parent)
{
	auto copy = std::make_unique<Node>();
	copy->type = node.type;
	copy->name = node.name;
	copy->attributes = node.attributes;
	copy->tag_tail = node.tag_tail;
	copy->self_closing = node.self_closing;
	copy->text = node.text;
	copy->parent = parent;
	copy->id = node.isElement() ? next_id_++ : 0;
	for (const auto &child : node.children)
		copy->children.push_back(clone(*child, copy.get()));
	return copy;
}

Node *Document::insertCopy(Node *parent, int index, const Node &source)
{
	if (!parent || !source.isElement())
		return nullptr;
	Node *copy = insertNode(parent, index, clone(source, parent));
	const std::string indent = leadingWhitespace(*copy);
	if (!indent.empty())
		reindent(*copy, "\n", indent);
	return copy;
}

Node *Document::duplicate(Node *node)
{
	if (!node || !node->parent || node->parent == &root_)
		return nullptr;
	Node *parent = node->parent;
	const int index = node->indexInParent();
	std::string ws = leadingWhitespace(*node);
	auto copy = clone(*node, parent);
	Node *result = copy.get();
	auto &children = parent->children;
	children.insert(children.begin() + index + 1, std::move(copy));
	if (!ws.empty())
		children.insert(children.begin() + index + 1, makeText(ws, parent));
	return result;
}

void Document::remove(Node *node)
{
	if (!node || !node->parent)
		return;
	Node *parent = node->parent;
	int index = node->indexInParent();
	auto &children = parent->children;
	children.erase(children.begin() + index);
	// Drop the indentation that belonged to it.
	if (index > 0 && children[size_t(index - 1)]->type == Node::Type::Text && isBlank(children[size_t(index - 1)]->text))
		children.erase(children.begin() + index - 1);
}

std::unique_ptr<Node> Document::detach(Node *node)
{
	Node *parent = node->parent;
	auto &children = parent->children;
	const int index = node->indexInParent();
	std::unique_ptr<Node> owned = std::move(children[size_t(index)]);
	children.erase(children.begin() + index);
	if (index > 0 && children[size_t(index - 1)]->type == Node::Type::Text && isBlank(children[size_t(index - 1)]->text))
		children.erase(children.begin() + index - 1);
	owned->parent = nullptr;
	return owned;
}

bool Document::canContain(const Node &node)
{
	return node.isElement() && !isRawContent(node.name) && node.name != "input" && node.name != "img" && node.name != "br" &&
		   node.name != "hr" && node.name != "head" && node.name != "rml";
}

bool Document::move(Node *node, Node *target, Placement placement)
{
	if (!node || !target || node == target || !node->parent || !target->parent)
		return false;
	if (node->name == "rml" || node->name == "head" || node->name == "body")
		return false;
	for (const Node *p = target; p; p = p->parent)
		if (p == node)
			return false; // into itself or its descendants
	Node *parent = placement == Placement::Inside ? target : target->parent;
	if (!canContain(*parent) || (placement != Placement::Inside && (target->name == "body" || target->name == "head")))
		return false;

	const std::string old_indent = leadingWhitespace(*node);
	std::unique_ptr<Node> owned = detach(node);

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
	Node *moved = insertNode(parent, index, std::move(owned));
	const std::string new_indent = leadingWhitespace(*moved);
	if (!old_indent.empty() && !new_indent.empty())
		reindent(*moved, old_indent, new_indent);
	return true;
}

bool Document::moveSibling(Node *node, int direction)
{
	if (!node || !node->parent)
		return false;
	auto &children = node->parent->children;
	const int index = node->indexInParent();
	for (int i = index + direction; i >= 0 && i < int(children.size()); i += direction)
	{
		if (!children[size_t(i)]->isElement())
			continue;
		std::swap(children[size_t(index)], children[size_t(i)]);
		return true;
	}
	return false;
}

//////////////////////////////////////////////////////////////////////////
// Inline style
//////////////////////////////////////////////////////////////////////////

std::vector<std::pair<std::string, std::string>> parseStyle(const std::string &style)
{
	std::vector<std::pair<std::string, std::string>> result;
	size_t start = 0;
	while (start < style.size())
	{
		size_t end = style.find(';', start);
		if (end == std::string::npos)
			end = style.size();
		const std::string item = style.substr(start, end - start);
		const size_t colon = item.find(':');
		if (colon != std::string::npos)
		{
			const std::string name = trim(item.substr(0, colon));
			if (!name.empty())
				result.emplace_back(name, trim(item.substr(colon + 1)));
		}
		start = end + 1;
	}
	return result;
}

std::string formatStyle(const std::vector<std::pair<std::string, std::string>> &style)
{
	std::string out;
	for (const auto &property : style)
	{
		if (!out.empty())
			out += ' ';
		out += property.first + ": " + property.second + ";";
	}
	return out;
}

bool splitLength(const std::string &value, std::string &number, std::string &unit)
{
	const std::string text = trim(value);
	number.clear();
	unit.clear();
	if (text.empty())
		return true;
	if (text == "auto" || text == "none")
	{
		unit = text;
		return true;
	}
	size_t i = 0;
	if (i < text.size() && (text[i] == '-' || text[i] == '+'))
		++i;
	bool digits = false;
	while (i < text.size() && (std::isdigit((unsigned char)text[i]) || text[i] == '.'))
	{
		digits = true;
		++i;
	}
	if (!digits)
		return false;
	number = text.substr(0, i);
	unit = text.substr(i);
	for (char c : unit)
		if (!(std::isalpha((unsigned char)c) || c == '%'))
			return false;
	return true;
}

std::string getStyle(const Node &node, const std::string &property)
{
	for (const auto &item : parseStyle(node.getAttribute("style")))
		if (item.first == property)
			return item.second;
	return "";
}

void setStyle(Node &node, const std::string &property, const std::string &value)
{
	auto style = parseStyle(node.getAttribute("style"));
	auto it = std::find_if(style.begin(), style.end(), [&](const auto &p) { return p.first == property; });
	const std::string trimmed = trim(value);
	if (trimmed.empty())
	{
		if (it != style.end())
			style.erase(it);
	} else if (it != style.end())
	{
		it->second = trimmed;
	} else
	{
		style.emplace_back(property, trimmed);
	}
	if (style.empty())
		node.removeAttribute("style");
	else
		node.setAttribute("style", formatStyle(style));
}

} // namespace RmlUiXml
