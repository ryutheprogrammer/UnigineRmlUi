// 07. Playground: everything together, with hotkeys to poke at the plugin.
// Markup: data/rmlui_examples/playground/
//   F2 panel on/off   F3 swap HUD and panel   F4 MSAA   F5 reload
//   F6 reopen the second window   F7 / gamepad Start: focus the panel
//   F8 modal panel   Esc: keys back to the game
#include "Example.h"

#include <UnigineConsole.h>
#include <UnigineInput.h>
#include <UnigineLog.h>
#include <UnigineTimer.h>
#include <UnigineWindowManager.h>

#include <cmath>

using namespace Unigine;

namespace
{
struct HudSlot
{
	RML_VALUE(Unigine::String, name);
	RML_VALUE(bool, active);
};

struct HudUi
{
	RML_VALUE(int, hp, 100);
	RML_VALUE(int, mp, 50);
	RML_LIST(HudSlot, slots);
	RML_EVENT(use, int);
};

struct PanelRow
{
	RML_VALUE(Unigine::String, text);
	RML_VALUE(bool, selected);
};

struct PanelUi
{
	RML_VALUE(Unigine::String, name, "Привет, RmlUi");
	RML_VALUE(bool, flag, true);
	RML_VALUE(float, power, 40.0f);
	RML_VALUE(Unigine::String, status);
	RML_LIST(PanelRow, rows);
	RML_EVENT(select, int);
	RML_EVENT(add_row);
	RML_EVENT(remove_row);
	RML_EVENT(ok);
};

struct SecondUi
{
	RML_VALUE(int, clicks);
	RML_VALUE(Unigine::String, message, "Это второе окно");
	RML_EVENT(click);
	RML_EVENT(heal);
};

class PlaygroundExample final: public Example
{
public:
	~PlaygroundExample() override
	{
		const bool window_alive = second_.isValid();
		second_.unload();
		if (window_alive)
			second_window_->close();
	}

	void start(const EngineWindowPtr &window) override
	{
		window_ = window;
		RmlUi *ui = RmlUi::get();
		hud_ = ui->load<HudUi>("rmlui_examples/playground/hud.rml", window);
		panel_ = ui->load<PanelUi>("rmlui_examples/playground/panel.rml", window);

		const char *spells[] = {"Огонь", "Лёд", "Молния", "Щит", "Лечение"};
		for (const char *spell : spells)
			hud_->slots.add().name = spell;
		hud_->use.getEvent().connect(connections_, [this](int index) {
			for (int i = 0; i < hud_->slots.size(); ++i)
				hud_->slots[i].active = i == index;
			hud_->mp = (hud_->mp + 85) % 100;
		});

		for (int i = 1; i <= 3; ++i)
			panel_->rows.add().text = String::format("Строка %d", i);
		panel_->select.getEvent().connect(connections_, [this](int index) { selectRow(index); });
		panel_->add_row.getEvent().connect(connections_, [this]() {
			panel_->rows.add().text = String::format("Строка %d", panel_->rows.size());
		});
		panel_->remove_row.getEvent().connect(connections_, [this]() {
			if (selected_ < 0 || selected_ >= panel_->rows.size())
				return;
			panel_->rows.remove(selected_);
			selectRow(-1);
		});
		panel_->ok.getEvent().connect(connections_, [this]() {
			Log::message("07: ok: name=\"%s\" flag=%d power=%.0f rows=%d\n", panel_->name.get().get(),
				int(panel_->flag.get()), panel_->power.get(), panel_->rows.size());
		});
		panel_->name.getEventChanged().connect(connections_, [this](const String &name) {
			panel_->status = String::format("Имя: %s", name.get());
		});
		panel_->power.getEventChanged().connect(connections_, [this](const float &power) {
			panel_->status = String::format("Сила: %.0f", power);
		});

		openSecondWindow();
	}

	void update() override
	{
		RmlUi *ui = RmlUi::get();
		hud_->hp = 50 + int(50.0 * std::sin(Time::getSeconds()));

		bool start = false;
		for (int i = 0; i < Input::getNumGamePads(); ++i)
		{
			InputGamePadPtr pad = Input::getGamePad(i);
			if (!pad || !pad->isAvailable())
				continue;
			start |= pad->isButtonDown(Input::GAMEPAD_BUTTON_START);
			// Diagnostics: which buttons UNIGINE reports for this gamepad.
			for (int b = 0; b < Input::NUM_GAMEPAD_BUTTONS; ++b)
				if (pad->isButtonDown(Input::GAMEPAD_BUTTON(b)))
					Log::message("07: pad %d \"%s\" model=%d: button %d down\n", i, pad->getName(), int(pad->getModelType()), b);
		}
		if (start || (Input::isKeyDown(Input::KEY_F7) && !ui->isKeyboardCaptured(window_)))
		{
			if (ui->getFocusedDocument(window_).getID() == panel_.getDocument().getID())
				ui->clearFocus(window_);
			else
				panel_.getDocument().focus();
		}
		if (Input::isKeyDown(Input::KEY_ESC) && !panel_.getDocument().isModal())
			ui->clearFocus(window_);

		// Hotkeys must not fire while typing into a UI text field.
		const bool typing = ui->isKeyboardCaptured(window_) || (second_ && ui->isKeyboardCaptured(second_window_));
		if (Console::isActive() || typing)
			return;

		if (Input::isKeyDown(Input::KEY_F5))
		{
			const bool hud_ok = hud_.getDocument().reload();
			const bool second_ok = !second_ || second_.getDocument().reload();
			const bool ok = panel_.getDocument().reload() && hud_ok && second_ok;
			Log::message("07: F5 reload %s\n", ok ? "ok" : "failed");
		}
		if (Input::isKeyDown(Input::KEY_F2))
		{
			RmlUiDocument &panel = panel_.getDocument();
			panel.setVisible(!panel.isVisible());
		}
		if (Input::isKeyDown(Input::KEY_F3))
		{
			panel_on_top_ = !panel_on_top_;
			(panel_on_top_ ? panel_.getDocument() : hud_.getDocument()).bringToFront();
		}
		if (Input::isKeyDown(Input::KEY_F8))
		{
			RmlUiDocument &panel = panel_.getDocument();
			panel.setModal(!panel.isModal());
			if (panel.isModal())
			{
				panel.setVisible(true);
				panel.bringToFront();
				panel.focus();
			}
		}
		if (Input::isKeyDown(Input::KEY_F6) && !second_)
			openSecondWindow();
		if (Input::isKeyDown(Input::KEY_F4))
			ui->setMultisampling(!ui->isMultisampling());

		// Clicks on UI elements are not clicks into the world.
		if (Input::isMouseButtonDown(Input::MOUSE_BUTTON_LEFT))
			Log::message("07: click: %s\n", ui->isMouseCaptured(window_) ? "UI" : "world");
	}

	RmlUiDocument getDocument() override { return panel_.getDocument(); }
	bool isLoaded() override { return hud_.isValid() && panel_.isValid() && second_.isValid(); }

private:
	void openSecondWindow()
	{
		second_.unload();
		second_connections_.disconnectAll();

		second_window_ = EngineWindowViewport::create("RmlUi: второе окно", 720, 480);
		second_window_->setPosition(Math::ivec2(80, 80));
		second_window_->show();

		second_ = RmlUi::get()->load<SecondUi>("rmlui_examples/playground/second.rml", second_window_);
		// UI of one window drives documents of another one: it is all plain game code.
		second_->click.getEvent().connect(second_connections_, [this]() {
			second_->clicks = second_->clicks + 1;
			panel_->status = String::format("Клик из второго окна #%d", second_->clicks.get());
		});
		second_->heal.getEvent().connect(second_connections_, [this]() {
			hud_->mp = 100;
			second_->message = "MP в HUD главного окна восстановлена";
		});
	}

	void selectRow(int index)
	{
		selected_ = index;
		for (int i = 0; i < panel_->rows.size(); ++i)
			panel_->rows[i].selected = i == index;
		panel_->status = index >= 0 ? String::format("Выбрана строка %d", index + 1) : String("");
	}

	EngineWindowPtr window_;
	RmlUiView<HudUi> hud_;
	RmlUiView<PanelUi> panel_;
	EngineWindowViewportPtr second_window_;
	RmlUiView<SecondUi> second_;
	EventConnections connections_;
	EventConnections second_connections_;
	int selected_ = -1;
	bool panel_on_top_ = true;
};
} // namespace

std::unique_ptr<Example> createPlaygroundExample()
{
	return std::make_unique<PlaygroundExample>();
}
