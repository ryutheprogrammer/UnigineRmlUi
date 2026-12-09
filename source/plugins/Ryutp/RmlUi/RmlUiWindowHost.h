#pragma once
#include "RmlUiBinding.h"
#include "RmlUiInputProxy.h"
#include "RmlUiRenderProxy.h"
#include "RmlUiSystemProxy.h"

#include <UnigineString.h>
#include <UnigineWindowManager.h>

#include <memory>
#include <vector>

namespace Rml
{
class ElementDocument;
}

// All documents shown on one engine window. Every document has its own RmlUi
// context (so documents never share data models or ids), while the window has a
// single offscreen target and a single composite pass.
class RmlUiWindowHost final
{
public:
	struct Document
	{
		unsigned long long id = 0;
		Unigine::String path;
		Rml::String context_name;
		Rml::Context *context = nullptr;
		Rml::ElementDocument *document = nullptr;
		bool visible = true;
		bool modal = false;
		// Window rectangle (pixels); zero size: the whole window.
		Unigine::Math::ivec4 area{0, 0, 0, 0};
		// Reference resolution: -1 follows the plugin's, 0 is off.
		Unigine::Math::ivec2 reference{-1, -1};
		// Exact pixels per dp (the editor's screen previews); 0: computed.
		float scale_override = 0.0f;
		// The context is laid out at area / zoom and drawn scaled to the area
		// (the editor's previews of screens larger than the canvas).
		float zoom = 1.0f;
		float scale = 1.0f;
		// Destroyed after the context: the data model refers to its definitions.
		std::unique_ptr<RmlUiBinding> binding;
		// .rml/.rcss files of the document and their modification times.
		std::vector<std::pair<Rml::String, long long>> watched;
	};

	RmlUiWindowHost(const Unigine::EngineWindowPtr &window, RmlUiRenderProxy &render_proxy, Rml::String &last_error,
		const Unigine::Math::ivec2 &reference);
	~RmlUiWindowHost();

	unsigned long long getWindowID() const { return window_id_; }
	bool isEmpty() const { return documents_.empty(); }

	bool load(unsigned long long id, const char *path, std::unique_ptr<RmlUiBinding> binding = nullptr);
	void unload(unsigned long long id);
	bool reload(unsigned long long id);
	void setVisible(unsigned long long id, bool visible);
	void bringToFront(unsigned long long id);
	void setModal(unsigned long long id, bool modal);
	void setArea(unsigned long long id, const Unigine::Math::ivec4 &area);
	void setReference(unsigned long long id, const Unigine::Math::ivec2 &reference);
	void setScaleOverride(unsigned long long id, float scale);
	void setZoom(unsigned long long id, float zoom);
	bool focus(unsigned long long id);
	void clearFocus() { input_.setFocus(nullptr); }
	unsigned long long getFocusedID() const;
	void setGamepadEnabled(bool enabled) { input_.setGamepadEnabled(enabled); }
	void setAutoReload(bool enabled) { auto_reload_ = enabled; }
	const Document *find(unsigned long long id) const;
	RmlUiBinding *getBinding(unsigned long long id);

	void update();

	// Service context above all documents of the window (hosts the RmlUi debugger).
	Rml::Context *createOverlay();
	void destroyOverlay();
	Rml::Context *getContext(unsigned long long id) const;
	// Saves the UI of the window (no 3D) to an image at the end of the next frame.
	void requestScreenshot(const std::string &path) { screenshot_ = path; }

	bool isMouseCaptured() const { return input_.isMouseCaptured(); }
	bool isKeyboardCaptured() const { return input_.isKeyboardCaptured(); }

private:
	Document *findDocument(unsigned long long id);
	// Loads document->path into its context and checks it against the binding.
	// Returns nullptr (errors logged) on failure.
	Rml::ElementDocument *loadChecked(Document &document);
	void watch(Document &document, const std::vector<Rml::String> &files);
	void checkFiles();
	// Visible contexts, topmost first, down to the topmost visible modal one.
	std::vector<Rml::Context *> inputOrder() const;
	Rml::Context *modalContext() const;
	void render();

private:
	Unigine::EngineWindowPtr window_;
	unsigned long long window_id_ = 0;
	RmlUiRenderProxy &render_;
	Rml::String &last_error_;
	const Unigine::Math::ivec2 &reference_;
	std::string screenshot_;
	bool auto_reload_ = false;
	double next_check_ = 0.0;
	RmlUiRenderTarget target_;
	RmlUiInputProxy input_;
	// Drawing order: the last document is on top.
	std::vector<std::unique_ptr<Document>> documents_;
	Rml::Context *overlay_ = nullptr;
	Rml::String overlay_name_;
	Unigine::EventConnections connections_;
};
