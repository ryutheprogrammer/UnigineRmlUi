// 04. Lists: RML_LIST rendered with data-for; C++ adds, edits and removes items.
// Markup: data/rmlui_examples/04_lists.rml
#include "Example.h"

namespace
{
// A list item: the same RML_VALUE fields as a document, read as {{item.name}}.
struct InventoryItem
{
	RML_VALUE(Unigine::String, name);
	RML_VALUE(int, count, 1);
	RML_VALUE(bool, equipped);
};

struct InventoryUi
{
	RML_LIST(InventoryItem, items);
	RML_VALUE(int, total);
	RML_EVENT(add_item);
	RML_EVENT(remove, int);  // remove(i): i is the index from data-for
	RML_EVENT(toggle, int);
};

class ListsExample final: public Example
{
public:
	void start(const Unigine::EngineWindowPtr &window) override
	{
		ui_ = RmlUi::get()->load<InventoryUi>("rmlui_examples/04_lists.rml", window);

		add("Меч", 1);
		add("Зелье", 3);

		ui_->add_item.getEvent().connect(connections_, [this]() {
			static const char *const names[] = {"Щит", "Лук", "Стрелы", "Кольцо", "Свиток"};
			const int n = next_++;
			add(names[n % 5], 1 + n % 4);
		});
		ui_->remove.getEvent().connect(connections_, [this](int index) {
			ui_->items.remove(index);
			updateTotal();
		});
		ui_->toggle.getEvent().connect(connections_, [this](int index) {
			// Items are edited in place; the document follows.
			InventoryItem &item = ui_->items[index];
			item.equipped = !item.equipped;
		});
	}

	RmlUiDocument getDocument() override { return ui_.getDocument(); }
	bool isLoaded() override { return ui_.isValid(); }

private:
	void add(const char *name, int count)
	{
		InventoryItem &item = ui_->items.add();
		item.name = name;
		item.count = count;
		updateTotal();
	}

	void updateTotal()
	{
		int total = 0;
		for (int i = 0; i < ui_->items.size(); ++i)
			total += ui_->items[i].count;
		ui_->total = total;
	}

	RmlUiView<InventoryUi> ui_;
	Unigine::EventConnections connections_;
	int next_ = 0;
};
} // namespace

std::unique_ptr<Example> createListsExample()
{
	return std::make_unique<ListsExample>();
}
