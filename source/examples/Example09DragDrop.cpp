// 09. Drag and drop: an inventory of items of different sizes (Resident Evil style).
// Markup: data/rmlui_examples/09_dragdrop.rml
//
// RmlUi moves a copy of the item with the mouse and reports where it is: the
// cells call hover_cell(i) on "dragover" and drop_cell(i) on "dragdrop". All the
// rules live here: which cells the item would take, whether they are free.
#include "Example.h"

#include <algorithm>
#include <random>
#include <string>
#include <vector>

namespace
{
constexpr int columns = 10;
constexpr int rows = 6;

struct InventoryCell
{
	RML_VALUE(int, state); // 0, 1: the dragged item fits here, 2: it does not
};

struct InventoryItem
{
	RML_VALUE(Unigine::String, name);
	RML_VALUE(Unigine::String, kind); // weapon, ammo, heal, key
	RML_VALUE(int, x);
	RML_VALUE(int, y);
	RML_VALUE(int, w, 1);
	RML_VALUE(int, h, 1);
};

struct DragDropUi
{
	RML_LIST(InventoryCell, cells);
	RML_LIST(InventoryItem, items);
	RML_VALUE(int, dragged, -1);
	RML_VALUE(Unigine::String, info, "Перетащи предмет на свободное место.");
	RML_EVENT(grab, int);
	RML_EVENT(hover_cell, int);
	RML_EVENT(leave_cell, int);
	RML_EVENT(drop_cell, int);
	RML_EVENT(release);
	RML_EVENT(press, int, int);
	RML_EVENT(discard);
	RML_EVENT(pick_up);
	RML_EVENT(arrange);
};

struct Loot
{
	const char *name;
	const char *kind;
	int w, h;
};

const Loot loot[] = {{"Винтовка", "weapon", 6, 2}, {"Пистолет", "weapon", 3, 2}, {"Дробовик", "weapon", 5, 2},
	{"Патроны", "ammo", 2, 1}, {"Дробь", "ammo", 2, 1}, {"Аптечка", "heal", 1, 2}, {"Трава", "heal", 1, 1},
	{"Граната", "weapon", 1, 2}, {"Ключ", "key", 1, 1}, {"Кейс", "key", 2, 2}};

class DragDropExample final: public Example
{
public:
	void start(const Unigine::EngineWindowPtr &window) override
	{
		ui_ = RmlUi::get()->load<DragDropUi>("rmlui_examples/09_dragdrop.rml", window);
		ui_->cells.resize(columns * rows);
		add(loot[0], 0, 0);
		add(loot[1], 6, 0);
		add(loot[3], 0, 2);
		add(loot[5], 9, 0);
		add(loot[6], 2, 2);
		add(loot[6], 3, 2);
		add(loot[8], 0, 5);

		ui_->grab.getEvent().connect(connections_, [this](int index) {
			ui_->dragged = index;
			grab_pending_ = true; // the first cell under the mouse tells which part was taken
		});
		ui_->hover_cell.getEvent().connect(connections_, [this](int cell) { hover(cell); });
		ui_->leave_cell.getEvent().connect(connections_, [this](int cell) {
			takeGrab(cell);
			hover(-1);
		});
		ui_->drop_cell.getEvent().connect(connections_, [this](int cell) { drop(cell); });
		ui_->release.getEvent().connect(connections_, [this]() {
			ui_->dragged = -1;
			hover(-1);
		});
		ui_->press.getEvent().connect(connections_, [this](int index, int button) {
			if (button == 1)
				rotate(index);
		});
		ui_->discard.getEvent().connect(connections_, [this]() { discard(); });
		ui_->pick_up.getEvent().connect(connections_, [this]() { pickUp(); });
		ui_->arrange.getEvent().connect(connections_, [this]() { arrange(); });
	}

	RmlUiDocument getDocument() override { return ui_.getDocument(); }
	bool isLoaded() override { return ui_.isValid(); }

private:
	void add(const Loot &what, int x, int y, bool rotated = false)
	{
		InventoryItem &item = ui_->items.add();
		item.name = what.name;
		item.kind = what.kind;
		item.x = x;
		item.y = y;
		item.w = rotated ? what.h : what.w;
		item.h = rotated ? what.w : what.h;
	}

	// Inside the grid and over no other item (except the one being moved).
	bool fits(int x, int y, int w, int h, int ignored) const
	{
		if (x < 0 || y < 0 || x + w > columns || y + h > rows)
			return false;
		for (int i = 0; i < ui_->items.size(); ++i)
		{
			const InventoryItem &other = ui_->items[i];
			if (i != ignored && x < other.x.get() + other.w.get() && other.x.get() < x + w && y < other.y.get() + other.h.get() &&
				other.y.get() < y + h)
				return false;
		}
		return true;
	}

	// Where the dragged item would go with the mouse over this cell.
	void target(int cell, int &x, int &y) const
	{
		x = cell % columns - grab_x_;
		y = cell / columns - grab_y_;
	}

	// The part of the item that was taken: the cell of the first cell event after
	// "dragstart". RmlUi sends no "dragover" to the cell under the item where the
	// drag began (only "dragout" when the mouse leaves it), so both events count.
	void takeGrab(int cell)
	{
		const int index = ui_->dragged;
		if (!grab_pending_ || cell < 0 || index < 0 || index >= ui_->items.size())
			return;
		const InventoryItem &item = ui_->items[index];
		grab_pending_ = false;
		grab_x_ = std::max(0, std::min(cell % columns - item.x.get(), item.w.get() - 1));
		grab_y_ = std::max(0, std::min(cell / columns - item.y.get(), item.h.get() - 1));
	}

	void hover(int cell)
	{
		for (int i = 0; i < ui_->cells.size(); ++i)
			ui_->cells[i].state = 0;
		const int index = ui_->dragged;
		if (cell < 0 || index < 0 || index >= ui_->items.size())
			return;
		takeGrab(cell);
		const InventoryItem &item = ui_->items[index];
		int x = 0, y = 0;
		target(cell, x, y);
		const int state = fits(x, y, item.w, item.h, index) ? 1 : 2;
		for (int cy = std::max(y, 0); cy < std::min(y + item.h.get(), rows); ++cy)
			for (int cx = std::max(x, 0); cx < std::min(x + item.w.get(), columns); ++cx)
				ui_->cells[cy * columns + cx].state = state;
	}

	void drop(int cell)
	{
		const int index = ui_->dragged;
		if (index < 0 || index >= ui_->items.size())
			return;
		if (grab_pending_)
			return; // dropped where it was taken
		InventoryItem &item = ui_->items[index];
		int x = 0, y = 0;
		target(cell, x, y);
		if (!fits(x, y, item.w, item.h, index))
		{
			ui_->info = Unigine::String::format("%s сюда не помещается.", item.name.get().get());
			return;
		}
		item.x = x;
		item.y = y;
		ui_->info = Unigine::String::format("%s: клетка %d, %d.", item.name.get().get(), x, y);
	}

	void rotate(int index)
	{
		InventoryItem &item = ui_->items[index];
		if (!fits(item.x, item.y, item.h, item.w, index))
		{
			ui_->info = Unigine::String::format("%s: для поворота нет места.", item.name.get().get());
			return;
		}
		const int w = item.w;
		item.w = item.h.get();
		item.h = w;
	}

	void discard()
	{
		const int index = ui_->dragged;
		if (index < 0 || index >= ui_->items.size())
			return;
		ui_->info = Unigine::String::format("%s выброшен.", ui_->items[index].name.get().get());
		ui_->items.remove(index);
		ui_->dragged = -1;
	}

	// The first free place, row by row; lying or standing.
	bool findPlace(int w, int h, int ignored, int &x, int &y) const
	{
		for (y = 0; y < rows; ++y)
			for (x = 0; x < columns; ++x)
				if (fits(x, y, w, h, ignored))
					return true;
		return false;
	}

	void pickUp()
	{
		const Loot &what = loot[std::uniform_int_distribution<int>(0, int(sizeof(loot) / sizeof(loot[0])) - 1)(random_)];
		int x = 0, y = 0;
		if (findPlace(what.w, what.h, -1, x, y))
			add(what, x, y);
		else if (findPlace(what.h, what.w, -1, x, y))
			add(what, x, y, true);
		else
		{
			ui_->info = Unigine::String::format("%s (%d × %d): нет места.", what.name, what.w, what.h);
			return;
		}
		ui_->info = Unigine::String::format("Подобран: %s.", what.name);
	}

	// Biggest first, each into the first place it fits.
	void arrange()
	{
		struct Saved
		{
			int x, y, w, h;
		};
		std::vector<Saved> before;
		std::vector<int> order;
		for (int i = 0; i < ui_->items.size(); ++i)
		{
			const InventoryItem &item = ui_->items[i];
			before.push_back({item.x, item.y, item.w, item.h});
			order.push_back(i);
		}
		std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return before[a].w * before[a].h > before[b].w * before[b].h; });
		// Out of the way while placing: nothing is placed yet.
		for (int i : order)
			ui_->items[i].x = -100;
		for (int i : order)
		{
			InventoryItem &item = ui_->items[i];
			const int w = std::max(before[i].w, before[i].h), h = std::min(before[i].w, before[i].h);
			int x = 0, y = 0;
			if (findPlace(w, h, i, x, y) || findPlace(h, w, i, x, y))
			{
				const bool lying = fits(x, y, w, h, i);
				item.x = x;
				item.y = y;
				item.w = lying ? w : h;
				item.h = lying ? h : w;
				continue;
			}
			// Does not pack: put everything back.
			for (size_t j = 0; j < before.size(); ++j)
			{
				InventoryItem &back = ui_->items[int(j)];
				back.x = before[j].x;
				back.y = before[j].y;
				back.w = before[j].w;
				back.h = before[j].h;
			}
			ui_->info = "Не получилось разложить плотнее.";
			return;
		}
		ui_->info = "Разложено: большие предметы первыми.";
	}

	RmlUiView<DragDropUi> ui_;
	Unigine::EventConnections connections_;
	bool grab_pending_ = false;
	int grab_x_ = 0, grab_y_ = 0;
	std::mt19937 random_{7};
};
} // namespace

std::unique_ptr<Example> createDragDropExample()
{
	return std::make_unique<DragDropExample>();
}
