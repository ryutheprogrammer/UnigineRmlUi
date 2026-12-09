#include "RmlUiBinding.h"
#include "RmlUiRenderProxy.h"
#include "RmlUiSystemProxy.h"
#include "RmlUiWindowHost.h"
#include "editor/RmlUiEditor.h"

#include <UnigineInput.h>

#include <plugins/Ryutp/RmlUi/RmlUi.h>

#include <RmlUi/Core/Core.h>
#include <RmlUi/Debugger/Debugger.h>
#include <UnigineCallback.h>
#include <UnigineConsole.h>
#include <UnigineLog.h>
#include <UniginePlugin.h>

#include <memory>
#include <unordered_map>
#include <vector>

class RmlUiPlugin final: public Unigine::Plugin, public RmlUi, public RmlUiEditorServices
{
public:
	const char *get_name() override { return RmlUi::PLUGIN_NAME; }
	void *get_data() override { return static_cast<RmlUi *>(this); }
	int get_order() override { return 0; }

	int init() override;
	int shutdown() override;
	void update() override;

	// Console: "rmlui_editor <path from data/>" opens the visual editor on the
	// main window, "rmlui_editor" alone closes it. No application code needed.
	void editorConsoleCommand(int argc, char **argv);

	// RmlUi
	RmlUiDocument load(const char *path, const Unigine::EngineWindowPtr &window) override;
	unsigned long long loadSchema(const char *path, const Unigine::EngineWindowPtr &window,
		const RmlUiSchema::StructInfo &schema, void *storage) override;
	bool loadFont(const char *path, bool fallback) override;
	bool isMouseCaptured(const Unigine::EngineWindowPtr &window) const override;
	bool isKeyboardCaptured(const Unigine::EngineWindowPtr &window) const override;
	RmlUiDocument getFocusedDocument(const Unigine::EngineWindowPtr &window) const override;
	void clearFocus(const Unigine::EngineWindowPtr &window) override;
	void setGamepadEnabled(bool enabled) override;
	bool isGamepadEnabled() const override { return gamepad_enabled_; }
	void setAutoReload(bool enabled) override;
	bool isAutoReload() const override { return auto_reload_; }
	const char *getLastError() const override { return last_error_.c_str(); }
	bool openEditor(const char *path, const Unigine::EngineWindowPtr &window) override;
	void closeEditor() override;
	bool isEditorOpen() const override { return editor_ != nullptr; }
	bool editorCommand(const char *command) override { return editor_ && command && editor_->command(command); }
	bool saveScreenshot(const Unigine::EngineWindowPtr &window, const char *path) override
	{
		RmlUiWindowHost *host = window && path ? findHost(window) : nullptr;
		if (host)
			host->requestScreenshot(path);
		return host != nullptr;
	}
	void showDebugger(unsigned long long document_id) override;
	void hideDebugger() override;
	unsigned long long getDebuggerTarget() const override;
	void setMultisampling(bool enabled) override { render_.setMultisampling(enabled); }
	bool isMultisampling() const override { return render_.multisampling(); }

	bool isDocumentValid(unsigned long long id) const override { return documents_.count(id) != 0; }
	void unloadDocument(unsigned long long id) override;
	bool reloadDocument(unsigned long long id) override;
	void setDocumentVisible(unsigned long long id, bool visible) override;
	bool isDocumentVisible(unsigned long long id) const override;
	void bringDocumentToFront(unsigned long long id) override;
	bool focusDocument(unsigned long long id) override;
	void setDocumentArea(unsigned long long id, int x, int y, int width, int height) override;
	void setDocumentReferenceResolution(unsigned long long id, int width, int height) override
	{
		if (RmlUiWindowHost *host = documentHost(id))
			host->setReference(id, Unigine::Math::ivec2(width, height));
	}
	float getDocumentScale(unsigned long long id) const override
	{
		RmlUiWindowHost *host = documentHost(id);
		return host && host->find(id) ? host->find(id)->scale : 1.0f;
	}
	void setReferenceResolution(int width, int height) override { reference_ = Unigine::Math::ivec2(std::max(width, 0), std::max(height, 0)); }
	int getReferenceWidth() const override { return reference_.x; }
	int getReferenceHeight() const override { return reference_.y; }
	void setDocumentModal(unsigned long long id, bool modal) override;
	bool isDocumentModal(unsigned long long id) const override;
	const char *getDocumentPath(unsigned long long id) const override;

private:
	// RmlUiEditorServices
	unsigned long long loadBound(const char *path, const Unigine::EngineWindowPtr &window, std::unique_ptr<RmlUiBinding> binding) override
	{
		return loadDocument(path, window, std::move(binding));
	}
	Rml::Context *getDocumentContext(unsigned long long id) override
	{
		RmlUiWindowHost *host = documentHost(id);
		return host ? host->getContext(id) : nullptr;
	}
	RmlUi &getApi() override { return *this; }
	void setDocumentScaleOverride(unsigned long long id, float scale) override
	{
		if (RmlUiWindowHost *host = documentHost(id))
			host->setScaleOverride(id, scale);
	}
	void setDocumentZoom(unsigned long long id, float zoom) override
	{
		if (RmlUiWindowHost *host = documentHost(id))
			host->setZoom(id, zoom);
	}

	// RmlUi is started on first use: the renderer is not guaranteed to be ready
	// when the engine initializes plugins.
	bool ensureInitialized();
	void release();
	unsigned long long loadDocument(const char *path, const Unigine::EngineWindowPtr &window, std::unique_ptr<RmlUiBinding> binding);
	void dispatchEvents();
	RmlUiWindowHost *findHost(const Unigine::EngineWindowPtr &window) const;
	RmlUiWindowHost *documentHost(unsigned long long id) const;
	void removeHost(unsigned long long window_id);

private:
	RmlUiRenderProxy render_;
	RmlUiSystemProxy system_;
	RmlUiFileProxy file_;
	bool initialized_ = false;
	bool failed_ = false;

	std::vector<std::unique_ptr<RmlUiWindowHost>> hosts_;
	std::unordered_map<unsigned long long, RmlUiWindowHost *> documents_;
	unsigned long long next_id_ = 0;
	bool gamepad_enabled_ = true;
	bool auto_reload_ = false;
	Rml::String last_error_;
	Unigine::Math::ivec2 reference_{0, 0};
	// The debugger lives in the overlay context of one window at a time.
	RmlUiWindowHost *debugger_host_ = nullptr;
	unsigned long long debugger_target_ = 0;
	std::unique_ptr<RmlUiEditor> editor_;
	// Mouse state of the application while the editor holds a free cursor.
	Unigine::Input::MOUSE_HANDLE editor_mouse_handle_ = Unigine::Input::MOUSE_HANDLE_USER;
	bool editor_mouse_grab_ = false;
	bool editor_cursor_hide_ = false;
	Unigine::EventConnections connections_;
};

//%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
//%%%%%%%%%%%%%%%%% Functions %%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
//%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
using namespace Unigine;

int RmlUiPlugin::init()
{
	WindowManager::getEventWindowRemoved().connect(connections_,
		[this](const EngineWindowPtr &window) { removeHost(window->getID()); });
	Console::addCommand("rmlui_editor", "Opens the RmlUi visual editor: rmlui_editor <path from data/>; without a path closes it",
		MakeCallback(this, &RmlUiPlugin::editorConsoleCommand));
	return 1;
}

void RmlUiPlugin::editorConsoleCommand(int argc, char **argv)
{
	if (argc < 2)
	{
		closeEditor();
		return;
	}
	if (!openEditor(argv[1], WindowManager::getMainWindow()))
		Log::error("rmlui_editor: cannot open \"%s\"\n", argv[1]);
}

int RmlUiPlugin::shutdown()
{
	Console::removeCommand("rmlui_editor");
	connections_.disconnectAll();
	release();
	return 1;
}

void RmlUiPlugin::update()
{
	for (auto &host : hosts_)
		host->update();
	dispatchEvents();
	if (editor_)
	{
		// The game may grab the mouse at any time (camera init, closing its menu):
		// the editor needs a free cursor every frame.
		Input::setMouseHandle(Input::MOUSE_HANDLE_USER);
		Input::setMouseGrab(false);
		Input::setMouseCursorHide(false);
		editor_->update();
	}
}

bool RmlUiPlugin::openEditor(const char *path, const EngineWindowPtr &window)
{
	closeEditor();
	if (!path || !window || !ensureInitialized())
		return false;
	editor_ = std::make_unique<RmlUiEditor>(*this, window);
	if (!editor_->open(path))
	{
		editor_.reset();
		return false;
	}
	editor_mouse_handle_ = Input::getMouseHandle();
	editor_mouse_grab_ = Input::isMouseGrab();
	editor_cursor_hide_ = Input::isMouseCursorHide();
	Input::setMouseHandle(Input::MOUSE_HANDLE_USER);
	Input::setMouseGrab(false);
	Input::setMouseCursorHide(false);
	return true;
}

void RmlUiPlugin::closeEditor()
{
	if (!editor_)
		return;
	editor_.reset();
	Input::setMouseHandle(editor_mouse_handle_);
	Input::setMouseGrab(editor_mouse_grab_);
	Input::setMouseCursorHide(editor_cursor_hide_);
}

void RmlUiPlugin::dispatchEvents()
{
	// Game code runs only here, after the UI of all windows has been processed.
	// Handlers may load, unload or reload documents and remove windows, so every
	// event re-validates its document.
	std::vector<unsigned long long> ids;
	ids.reserve(documents_.size());
	for (const auto &document : documents_)
		ids.push_back(document.first);

	for (unsigned long long id : ids)
	{
		RmlUiWindowHost *host = documentHost(id);
		RmlUiBinding *binding = host ? host->getBinding(id) : nullptr;
		if (!binding)
			continue;
		for (const RmlUiBinding::Pending &event : binding->takePending())
		{
			host = documentHost(id);
			binding = host ? host->getBinding(id) : nullptr;
			if (!binding)
				break;
			binding->deliver(event);
		}
	}
}

bool RmlUiPlugin::ensureInitialized()
{
	if (initialized_ || failed_)
		return initialized_;

	failed_ = true;
	if (!render_.initialize())
	{
		Log::error("RMLUI: renderer initialization failed\n");
		render_.shutdown();
		return false;
	}
	Rml::SetSystemInterface(&system_);
	Rml::SetFileInterface(&file_);
	Rml::SetRenderInterface(&render_);
	if (!Rml::Initialise())
	{
		Log::error("RMLUI: RmlUi initialization failed\n");
		render_.shutdown();
		return false;
	}
	failed_ = false;
	initialized_ = true;

	// Default font: the engine's own Noto Sans.
	Rml::LoadFontFace("core/gui/font.ttf", true);
	Rml::LoadFontFace("core/gui/fontb.ttf");
	Rml::LoadFontFace("core/gui/fonti.ttf");
	return true;
}

void RmlUiPlugin::release()
{
	editor_.reset();
	hideDebugger();
	documents_.clear();
	hosts_.clear();
	if (initialized_)
		Rml::Shutdown();
	initialized_ = false;
	render_.shutdown();
}

RmlUiWindowHost *RmlUiPlugin::findHost(const EngineWindowPtr &window) const
{
	const unsigned long long id = window->getID();
	for (auto &host : hosts_)
		if (host->getWindowID() == id)
			return host.get();
	return nullptr;
}

RmlUiWindowHost *RmlUiPlugin::documentHost(unsigned long long id) const
{
	auto it = documents_.find(id);
	return it == documents_.end() ? nullptr : it->second;
}

void RmlUiPlugin::removeHost(unsigned long long window_id)
{
	for (auto it = hosts_.begin(); it != hosts_.end(); ++it)
	{
		if ((*it)->getWindowID() != window_id)
			continue;
		if (it->get() == debugger_host_)
			hideDebugger();
		for (auto doc = documents_.begin(); doc != documents_.end();)
			doc = doc->second == it->get() ? documents_.erase(doc) : std::next(doc);
		hosts_.erase(it);
		return;
	}
}

unsigned long long RmlUiPlugin::loadDocument(const char *path, const EngineWindowPtr &window, std::unique_ptr<RmlUiBinding> binding)
{
	if (!path || !window)
	{
		last_error_ = "load() requires a document path and a window";
		Log::error("RMLUI: %s\n", last_error_.c_str());
		return 0;
	}
	if (!ensureInitialized())
		return 0;

	RmlUiWindowHost *host = findHost(window);
	if (!host)
	{
		hosts_.push_back(std::make_unique<RmlUiWindowHost>(window, render_, last_error_, reference_));
		host = hosts_.back().get();
		host->setGamepadEnabled(gamepad_enabled_);
		host->setAutoReload(auto_reload_);
	}

	const unsigned long long id = ++next_id_;
	if (!host->load(id, path, std::move(binding)))
	{
		if (host->isEmpty())
			removeHost(host->getWindowID());
		return 0;
	}
	documents_[id] = host;
	return id;
}

RmlUiDocument RmlUiPlugin::load(const char *path, const EngineWindowPtr &window)
{
	const unsigned long long id = loadDocument(path, window, nullptr);
	return id ? RmlUiDocument(id) : RmlUiDocument();
}

unsigned long long RmlUiPlugin::loadSchema(const char *path, const EngineWindowPtr &window,
	const RmlUiSchema::StructInfo &schema, void *storage)
{
	if (!storage)
		return 0;
	return loadDocument(path, window, std::make_unique<RmlUiBinding>(schema, storage));
}

bool RmlUiPlugin::loadFont(const char *path, bool fallback)
{
	return ensureInitialized() && Rml::LoadFontFace(path, fallback);
}

bool RmlUiPlugin::isMouseCaptured(const EngineWindowPtr &window) const
{
	RmlUiWindowHost *host = window ? findHost(window) : nullptr;
	return host && host->isMouseCaptured();
}

bool RmlUiPlugin::isKeyboardCaptured(const EngineWindowPtr &window) const
{
	RmlUiWindowHost *host = window ? findHost(window) : nullptr;
	return host && host->isKeyboardCaptured();
}

void RmlUiPlugin::unloadDocument(unsigned long long id)
{
	if (RmlUiWindowHost *host = documentHost(id))
	{
		if (id == debugger_target_)
			hideDebugger();
		host->unload(id);
		documents_.erase(id);
	}
}

RmlUiDocument RmlUiPlugin::getFocusedDocument(const EngineWindowPtr &window) const
{
	RmlUiWindowHost *host = window ? findHost(window) : nullptr;
	const unsigned long long id = host ? host->getFocusedID() : 0;
	return id ? RmlUiDocument(id) : RmlUiDocument();
}

void RmlUiPlugin::clearFocus(const EngineWindowPtr &window)
{
	if (RmlUiWindowHost *host = window ? findHost(window) : nullptr)
		host->clearFocus();
}

void RmlUiPlugin::setAutoReload(bool enabled)
{
	auto_reload_ = enabled;
	for (auto &host : hosts_)
		host->setAutoReload(enabled);
}

void RmlUiPlugin::setGamepadEnabled(bool enabled)
{
	gamepad_enabled_ = enabled;
	for (auto &host : hosts_)
		host->setGamepadEnabled(enabled);
}

void RmlUiPlugin::setDocumentArea(unsigned long long id, int x, int y, int width, int height)
{
	if (RmlUiWindowHost *host = documentHost(id))
		host->setArea(id, Math::ivec4(x, y, width, height));
}

bool RmlUiPlugin::focusDocument(unsigned long long id)
{
	RmlUiWindowHost *host = documentHost(id);
	return host && host->focus(id);
}

void RmlUiPlugin::setDocumentModal(unsigned long long id, bool modal)
{
	if (RmlUiWindowHost *host = documentHost(id))
		host->setModal(id, modal);
}

bool RmlUiPlugin::isDocumentModal(unsigned long long id) const
{
	RmlUiWindowHost *host = documentHost(id);
	return host && host->find(id)->modal;
}

void RmlUiPlugin::showDebugger(unsigned long long document_id)
{
	RmlUiWindowHost *host = documentHost(document_id);
	if (!host)
	{
		hideDebugger();
		return;
	}
	RmlUiWindowHost *previous_host = documentHost(debugger_target_);
	Rml::Context *previous = previous_host && host == debugger_host_ ? previous_host->getContext(debugger_target_) : nullptr;
	if (host != debugger_host_)
	{
		hideDebugger();
		Rml::Context *overlay = host->createOverlay();
		if (!overlay || !Rml::Debugger::Initialise(overlay))
		{
			Log::error("RMLUI: cannot start the debugger\n");
			host->destroyOverlay();
			return;
		}
		debugger_host_ = host;
	}
	Rml::Context *target = host->getContext(document_id);
	Rml::Debugger::SetContext(target);
	// The debugger unloads its hook document from the previous context, but RmlUi
	// frees it only on that context's next Update(). Do it while the debugger (the
	// owner of the hook's instancer) is alive, or a later Shutdown() leaves the
	// hook with a dangling instancer.
	if (previous && previous != target)
		previous->Update();
	Rml::Debugger::SetVisible(true);
	debugger_target_ = document_id;
}

void RmlUiPlugin::hideDebugger()
{
	if (!debugger_host_)
		return;
	// Shut down before the overlay context goes, or the next Initialise() fails.
	Rml::Debugger::Shutdown();
	debugger_host_->destroyOverlay();
	debugger_host_ = nullptr;
	debugger_target_ = 0;
}

unsigned long long RmlUiPlugin::getDebuggerTarget() const
{
	// The debugger can also be closed from its own UI.
	return debugger_host_ && Rml::Debugger::IsVisible() ? debugger_target_ : 0;
}

bool RmlUiPlugin::reloadDocument(unsigned long long id)
{
	RmlUiWindowHost *host = documentHost(id);
	return host && host->reload(id);
}

void RmlUiPlugin::setDocumentVisible(unsigned long long id, bool visible)
{
	if (RmlUiWindowHost *host = documentHost(id))
		host->setVisible(id, visible);
}

bool RmlUiPlugin::isDocumentVisible(unsigned long long id) const
{
	RmlUiWindowHost *host = documentHost(id);
	return host && host->find(id)->visible;
}

void RmlUiPlugin::bringDocumentToFront(unsigned long long id)
{
	if (RmlUiWindowHost *host = documentHost(id))
		host->bringToFront(id);
}

const char *RmlUiPlugin::getDocumentPath(unsigned long long id) const
{
	RmlUiWindowHost *host = documentHost(id);
	return host ? host->find(id)->path.get() : "";
}

//%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
//%%%%%%%%%%%%%%%%%% Extern C %%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
//%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
extern "C" {
UNIGINE_EXPORT void *CreatePlugin()
{
	return static_cast<Unigine::Plugin *>(new RmlUiPlugin);
}

UNIGINE_EXPORT void ReleasePlugin(void *plugin)
{
	delete static_cast<Unigine::Plugin *>(plugin);
}
}
