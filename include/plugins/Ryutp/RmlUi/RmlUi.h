#pragma once
#include <UnigineEngine.h>
#include <UnigineThread.h>
#include <UnigineWindowManager.h>

#include "RmlUiSchema.h"

class RmlUiDocument;
template <class T> class RmlUiView;

// Public interface of the RyutpRmlUi plugin. RmlUi headers are never exposed here:
// game code works with documents through lightweight RmlUiDocument handles.
class RmlUi
{
public:
	static constexpr const char *PLUGIN_NAME = "RyutpRmlUi";

	// Returns nullptr if the plugin is not loaded (see -extern_plugin RyutpRmlUi).
	static RmlUi *get()
	{
		// Handles may outlive the engine (e.g. members of the system logic).
		if (!Unigine::Engine::isInitialized())
			return nullptr;

		static RmlUi *instance = nullptr;
		static Unigine::EventConnection connection;
		static Unigine::Mutex m;

		if (instance == nullptr)
		{
			Unigine::ScopedLock l(m);
			if (instance == nullptr)
			{
				if (!connection.isValid())
				{
					Unigine::Engine::get()->getEventPluginRemoved().connect(
						connection,
						[](const char *name) {
						if (Unigine::String::equal(name, PLUGIN_NAME))
						{
							instance = nullptr;
							connection.disconnect();
						}
					});
				}
				instance = Unigine::Engine::get()->getPlugin<RmlUi>(PLUGIN_NAME);
			}
		}
		return instance;
	}

	// Loads a .rml document (path relative to the data directory) on top of the
	// given window. Each document gets its own RmlUi context; documents loaded
	// later are drawn above earlier ones. Returns an invalid handle on failure.
	virtual RmlUiDocument load(const char *path, const Unigine::EngineWindowPtr &window) = 0;

	// Loads a document bound to the schema struct T (see RmlUiSchema.h). The
	// document must use data-model="ui" and may reference only T's fields and
	// events; any mismatch is reported to the log and asserts in debug builds.
	template <class T>
	RmlUiView<T> load(const char *path, const Unigine::EngineWindowPtr &window);

	// Registers an additional font face (.ttf/.otf) for use in RCSS font-family.
	// "Noto Sans" regular/bold/italic from core/gui are registered by default.
	virtual bool loadFont(const char *path, bool fallback = false) = 0;

	// True while the cursor is over a UI element of this window (not over an empty
	// document body), a UI element holds a pressed mouse button, or a modal document is shown.
	// Game code should ignore mouse clicks in that case.
	virtual bool isMouseCaptured(const Unigine::EngineWindowPtr &window) const = 0;
	// True while a text field (<input type="text|password">, <textarea>) of this
	// window has focus. Game hotkeys should be ignored in that case.
	virtual bool isKeyboardCaptured(const Unigine::EngineWindowPtr &window) const = 0;

	// Keyboard and gamepad navigation of a window go to its focused document:
	// Tab/Shift+Tab move between elements with "tab-index: auto", arrows between
	// elements with "nav: auto", Enter/Space click the focused element.
	// Gamepad: D-pad / left stick = arrows, A = Enter, B = Escape, LB/RB = Shift+Tab/Tab.
	// A click on a document focuses it; a click outside the UI returns the keys to the game.
	// Returns the focused document, invalid if the keys belong to the game.
	virtual RmlUiDocument getFocusedDocument(const Unigine::EngineWindowPtr &window) const = 0;
	virtual void clearFocus(const Unigine::EngineWindowPtr &window) = 0;
	virtual void setGamepadEnabled(bool enabled) = 0;
	virtual bool isGamepadEnabled() const = 0;

	// Visual editor of an .rml file (path relative to data/; a missing file starts
	// a new document) on the given window, above everything else. One at a time.
	// Run it with ./edit_rml.sh <path>. Returns false if the file cannot be parsed.
	virtual bool openEditor(const char *path, const Unigine::EngineWindowPtr &window) = 0;
	virtual void closeEditor() = 0;
	virtual bool isEditorOpen() const = 0;
	// Scripted editing for tests and tools: "select-body", "select-child <n>",
	// "select-parent", "add <panel|div|p|button|input|checkbox|range|img>",
	// "remove", "duplicate", "move <-1|1>", "set-text <text>",
	// "set-attribute <name> <value>", "set-style <property> <value>",
	// "undo", "redo", "save". Returns false for an unknown or impossible command.
	virtual bool editorCommand(const char *command) = 0;

	// Development: saves the UI of a window (without the 3D scene) to an image
	// file (.png, .tga...) at the end of the frame. Needs setMultisampling(false).
	virtual bool saveScreenshot(const Unigine::EngineWindowPtr &window, const char *path) = 0;

	// Development: reload documents as soon as their .rml/.rcss files change on
	// disk (checked twice a second). A document that stops matching its schema
	// keeps its previous version; see getLastError().
	virtual void setAutoReload(bool enabled) = 0;
	virtual bool isAutoReload() const = 0;
	// Errors of the last failed load()/reload (including auto-reload), "" if it succeeded.
	virtual const char *getLastError() const = 0;

	// RmlUi inspector (elements, styles, events, log) for the given document,
	// drawn above all documents of its window. One target at a time.
	virtual void showDebugger(unsigned long long document_id) = 0;
	virtual void hideDebugger() = 0;
	// Id of the inspected document, 0 while the debugger is hidden.
	virtual unsigned long long getDebuggerTarget() const = 0;

	// UI scale. With a reference resolution (e.g. 1920x1080, the one the UI is
	// designed for), 1dp is min(width / 1920, height / 1080) pixels of the
	// document's window or area: the UI keeps its proportions on any screen.
	// 0x0 (default): 1dp follows the screen DPI only.
	virtual void setReferenceResolution(int width, int height) = 0;
	virtual int getReferenceWidth() const = 0;
	virtual int getReferenceHeight() const = 0;

	// Rendering UI with 4x MSAA (default) or without antialiasing.
	virtual void setMultisampling(bool enabled) = 0;
	virtual bool isMultisampling() const = 0;

	// Low-level document access by id. Prefer load<T>() and the RmlUiDocument methods.
	// storage must stay alive until the document is unloaded. Returns 0 on failure.
	virtual unsigned long long loadSchema(const char *path, const Unigine::EngineWindowPtr &window,
		const RmlUiSchema::StructInfo &schema, void *storage) = 0;
	virtual bool isDocumentValid(unsigned long long id) const = 0;
	virtual void unloadDocument(unsigned long long id) = 0;
	virtual bool reloadDocument(unsigned long long id) = 0;
	virtual void setDocumentVisible(unsigned long long id, bool visible) = 0;
	virtual bool isDocumentVisible(unsigned long long id) const = 0;
	virtual void bringDocumentToFront(unsigned long long id) = 0;
	virtual bool focusDocument(unsigned long long id) = 0;
	virtual void setDocumentArea(unsigned long long id, int x, int y, int width, int height) = 0;
	// -1x-1: the global reference resolution; 0x0: no scaling for this document.
	virtual void setDocumentReferenceResolution(unsigned long long id, int width, int height) = 0;
	// Pixels per dp of the document right now.
	virtual float getDocumentScale(unsigned long long id) const = 0;
	virtual void setDocumentModal(unsigned long long id, bool modal) = 0;
	virtual bool isDocumentModal(unsigned long long id) const = 0;
	virtual const char *getDocumentPath(unsigned long long id) const = 0;

protected:
	virtual ~RmlUi() = default;
};

// Value handle of a loaded document. It is cheap to copy and does not own the
// document: it becomes invalid after unload(), after its window is removed, or
// after the plugin is unloaded. All calls on an invalid handle are no-ops.
class RmlUiDocument
{
public:
	RmlUiDocument() = default;
	explicit RmlUiDocument(unsigned long long id)
		: id_(id)
	{}

	unsigned long long getID() const { return id_; }

	bool isValid() const
	{
		RmlUi *ui = id_ ? RmlUi::get() : nullptr;
		return ui && ui->isDocumentValid(id_);
	}
	explicit operator bool() const { return isValid(); }

	void unload()
	{
		if (RmlUi *ui = RmlUi::get())
			ui->unloadDocument(id_);
		id_ = 0;
	}

	// Re-reads the .rml and its style sheets from disk, keeping the handle valid.
	bool reload()
	{
		RmlUi *ui = RmlUi::get();
		return ui && ui->reloadDocument(id_);
	}

	void setVisible(bool visible)
	{
		if (RmlUi *ui = RmlUi::get())
			ui->setDocumentVisible(id_, visible);
	}
	bool isVisible() const
	{
		RmlUi *ui = RmlUi::get();
		return ui && ui->isDocumentVisible(id_);
	}

	void bringToFront()
	{
		if (RmlUi *ui = RmlUi::get())
			ui->bringDocumentToFront(id_);
	}

	// Gives keyboard and gamepad navigation to this (visible) document and focuses
	// its "autofocus" element or else its first "tab-index: auto" element.
	bool focus()
	{
		RmlUi *ui = RmlUi::get();
		return ui && ui->focusDocument(id_);
	}

	// While a modal document is visible, documents below it and the world get no
	// mouse input (RmlUi::isMouseCaptured() is true) and it keeps the focus.
	void setModal(bool modal)
	{
		if (RmlUi *ui = RmlUi::get())
			ui->setDocumentModal(id_, modal);
	}
	bool isModal() const
	{
		RmlUi *ui = RmlUi::get();
		return ui && ui->isDocumentModal(id_);
	}

	// Places the document in a rectangle of its window (render pixels, origin at
	// the top left): its body gets that size, it is clipped to it and gets mouse
	// input only inside it. Zero width or height: the whole window (default).
	void setArea(int x, int y, int width, int height)
	{
		if (RmlUi *ui = RmlUi::get())
			ui->setDocumentArea(id_, x, y, width, height);
	}

	// Own reference resolution of this document (see RmlUi::setReferenceResolution());
	// 0x0 turns scaling off for it, -1x-1 follows the global one (default).
	void setReferenceResolution(int width, int height)
	{
		if (RmlUi *ui = RmlUi::get())
			ui->setDocumentReferenceResolution(id_, width, height);
	}
	// Pixels per dp right now.
	float getScale() const
	{
		RmlUi *ui = RmlUi::get();
		return ui ? ui->getDocumentScale(id_) : 1.0f;
	}

	// Opens the RmlUi inspector on this document (see RmlUi::showDebugger()).
	void showDebugger()
	{
		if (RmlUi *ui = RmlUi::get())
			ui->showDebugger(id_);
	}

	const char *getPath() const
	{
		RmlUi *ui = RmlUi::get();
		return ui ? ui->getDocumentPath(id_) : "";
	}

private:
	unsigned long long id_ = 0;
};

// Document bound to the schema struct T. Owns the T instance; unloads the
// document when destroyed. Move-only.
template <class T>
class RmlUiView
{
public:
	RmlUiView() = default;
	RmlUiView(RmlUiView &&other) noexcept
		: data_(std::move(other.data_))
		, document_(other.document_)
	{
		other.document_ = RmlUiDocument();
	}
	RmlUiView &operator=(RmlUiView &&other) noexcept
	{
		if (this != &other)
		{
			unload();
			data_ = std::move(other.data_);
			document_ = other.document_;
			other.document_ = RmlUiDocument();
		}
		return *this;
	}
	RmlUiView(const RmlUiView &) = delete;
	RmlUiView &operator=(const RmlUiView &) = delete;
	~RmlUiView() { unload(); }

	bool isValid() const { return data_ && document_.isValid(); }
	explicit operator bool() const { return isValid(); }

	T *operator->() { return data_.get(); }
	const T *operator->() const { return data_.get(); }
	T &operator*() { return *data_; }
	const T &operator*() const { return *data_; }

	RmlUiDocument &getDocument() { return document_; }

	void unload()
	{
		// The plugin must forget the storage before it is freed.
		document_.unload();
		data_.reset();
	}

private:
	friend class RmlUi;

	std::unique_ptr<T> data_;
	RmlUiDocument document_;
};

template <class T>
RmlUiView<T> RmlUi::load(const char *path, const Unigine::EngineWindowPtr &window)
{
	RmlUiView<T> view;
	view.data_ = std::make_unique<T>();
	const unsigned long long id = loadSchema(path, window, RmlUiSchema::structInfo<T>(), view.data_.get());
	UNIGINE_ASSERT(id != 0 && "RmlUi document does not match its schema, see the log");
	if (id == 0)
		view.data_.reset();
	else
		view.document_ = RmlUiDocument(id);
	return view;
}
