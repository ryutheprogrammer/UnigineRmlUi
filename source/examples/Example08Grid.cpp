// 08. An inventory grid: RML_LIST + a wrapping flex container.
// Markup: data/rmlui_examples/08_grid.rml
#include "Example.h"

#include <algorithm>
#include <random>
#include <string>
#include <vector>

namespace
{
struct InventorySlot
{
	RML_VALUE(Unigine::String, name);
	RML_VALUE(Unigine::String, kind); // weapon, armor, potion, gem; "" for an empty slot
	RML_VALUE(int, count);
};

struct GridUi
{
	RML_LIST(InventorySlot, slots);
	RML_VALUE(int, selected, -1);
	RML_VALUE(Unigine::String, info, "Выбери ячейку.");
	RML_EVENT(pick, int);
	RML_EVENT(sort);
	RML_EVENT(shuffle);
};

struct Item
{
	std::string name;
	std::string kind;
	int count;
};

class GridExample final: public Example
{
public:
	void start(const Unigine::EngineWindowPtr &window) override
	{
		ui_ = RmlUi::get()->load<GridUi>("rmlui_examples/08_grid.rml", window);

		// 24 slots, some of them filled. The markup decides how they are laid out.
		const Item items[] = {{"Меч", "weapon", 1}, {"Зелье здоровья", "potion", 5}, {"Щит", "armor", 1},
			{"Рубин", "gem", 3}, {"Лук", "weapon", 1}, {"Зелье маны", "potion", 2}, {"Шлем", "armor", 1}, {"Сапфир", "gem", 7}};
		ui_->slots.resize(24);
		for (int i = 0; i < 8; ++i)
			fill(i * 3, items[i]);

		ui_->pick.getEvent().connect(connections_, [this](int index) {
			ui_->selected = index;
			const InventorySlot &slot = ui_->slots[index];
			ui_->info = slot.kind.get().empty() ? Unigine::String("Пустая ячейка")
												: Unigine::String::format("%s × %d", slot.name.get().get(), slot.count.get());
		});
		ui_->sort.getEvent().connect(connections_, [this]() { sort(); });
		ui_->shuffle.getEvent().connect(connections_, [this]() { shuffle(); });
	}

	RmlUiDocument getDocument() override { return ui_.getDocument(); }
	bool isLoaded() override { return ui_.isValid(); }

private:
	void fill(int index, const Item &item)
	{
		InventorySlot &slot = ui_->slots[index];
		slot.name = item.name.c_str();
		slot.kind = item.kind.c_str();
		slot.count = item.count;
	}

	// The filled slots, in order.
	std::vector<Item> collect() const
	{
		std::vector<Item> items;
		for (int i = 0; i < ui_->slots.size(); ++i)
		{
			const InventorySlot &slot = ui_->slots[i];
			if (!slot.kind.get().empty())
				items.push_back({slot.name.get().get(), slot.kind.get().get(), slot.count});
		}
		return items;
	}

	// Empties every slot, then puts items[i] into slot positions[i].
	void place(const std::vector<Item> &items, const std::vector<int> &positions)
	{
		for (int i = 0; i < ui_->slots.size(); ++i)
			fill(i, {"", "", 0});
		for (size_t i = 0; i < items.size(); ++i)
			fill(positions[i], items[i]);
		ui_->selected = -1;
		ui_->info = "Выбери ячейку.";
	}

	void sort()
	{
		std::vector<Item> items = collect();
		std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.kind < b.kind; });
		std::vector<int> positions(items.size());
		for (size_t i = 0; i < positions.size(); ++i)
			positions[i] = int(i);
		place(items, positions);
	}

	void shuffle()
	{
		std::vector<int> positions(size_t(ui_->slots.size()));
		for (size_t i = 0; i < positions.size(); ++i)
			positions[i] = int(i);
		std::shuffle(positions.begin(), positions.end(), random_);
		place(collect(), positions);
	}

	RmlUiView<GridUi> ui_;
	Unigine::EventConnections connections_;
	std::mt19937 random_{42};
};
} // namespace

std::unique_ptr<Example> createGridExample()
{
	return std::make_unique<GridExample>();
}
