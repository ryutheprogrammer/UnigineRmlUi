#include "RmlUiWindowHost.h"
#include "RmlUiLoader.h"

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Factory.h>
#include <UnigineGui.h>
#include <UnigineFileSystem.h>
#include <UnigineLog.h>
#include <UnigineTimer.h>
#include <UnigineProfiler.h>
#include <UnigineRender.h>

#include <algorithm>
#include <cmath>

using namespace Unigine;
using namespace Unigine::Math;

RmlUiWindowHost::RmlUiWindowHost(const EngineWindowPtr &window, RmlUiRenderProxy &render_proxy, Rml::String &last_error, const ivec2 &reference)
	: window_(window)
	, window_id_(window->getID())
	, render_(render_proxy)
	, last_error_(last_error)
	, reference_(reference)
{
	// Drawn at the start of this window's GUI pass: above the 3D scene, below the
	// engine's own GUI (console, profiler, ordinary UNIGINE widgets).
	window_->getEventFuncBeginRenderGui().connect(connections_, [this](const GuiPtr &) { render(); });
}

RmlUiWindowHost::~RmlUiWindowHost()
{
	connections_.disconnectAll();
	input_.cancel(inputOrder());
	destroyOverlay();
	for (auto &document : documents_)
	{
		input_.forget(document->context);
		Rml::RemoveContext(document->context_name);
	}
	documents_.clear();
	target_.release();
}

RmlUiWindowHost::Document *RmlUiWindowHost::findDocument(unsigned long long id)
{
	for (auto &document : documents_)
		if (document->id == id)
			return document.get();
	return nullptr;
}

const RmlUiWindowHost::Document *RmlUiWindowHost::find(unsigned long long id) const
{
	return const_cast<RmlUiWindowHost *>(this)->findDocument(id);
}

RmlUiBinding *RmlUiWindowHost::getBinding(unsigned long long id)
{
	Document *document = findDocument(id);
	return document ? document->binding.get() : nullptr;
}

Rml::ElementDocument *RmlUiWindowHost::loadChecked(Document &document)
{
	const char *path = document.path.get();
	RmlUiLoadResult result = rmlUiLoadDocument(document.context, path, document.binding.get());
	watch(document, result.files);
	if (result.document)
		return result.document;

	const bool schema = result.schema_mismatch;
	Rml::String text = schema ? Rml::CreateString("\"%s\" does not match its schema:", path) : Rml::String();
	Log::error("RMLUI: %s\n", schema ? text.c_str() : result.errors.front().c_str());
	for (const Rml::String &error : result.errors)
	{
		if (schema)
			Log::error("RMLUI:   %s\n", error.c_str());
		text += schema ? "\n" + error : error;
	}
	last_error_ = text;
	return nullptr;
}

void RmlUiWindowHost::watch(Document &document, const std::vector<Rml::String> &files)
{
	// A failed attempt may not reach every file; keep watching the old ones too.
	for (const Rml::String &file : files)
	{
		auto it = std::find_if(document.watched.begin(), document.watched.end(), [&](const auto &w) { return w.first == file; });
		if (it == document.watched.end())
			document.watched.emplace_back(file, 0);
	}
	for (auto &file : document.watched)
		file.second = FileSystem::getMTime(file.first.c_str());
}

void RmlUiWindowHost::checkFiles()
{
	// FileSystem::getMTime() is not free: check twice a second.
	const double now = Time::getSeconds();
	if (now < next_check_)
		return;
	next_check_ = now + 0.5;

	std::vector<unsigned long long> changed;
	for (auto &document : documents_)
		for (const auto &file : document->watched)
			if (FileSystem::getMTime(file.first.c_str()) != file.second)
			{
				changed.push_back(document->id);
				break;
			}
	for (unsigned long long id : changed)
	{
		Log::message("RMLUI: \"%s\" changed on disk, reloading\n", find(id)->path.get());
		reload(id);
	}
}

bool RmlUiWindowHost::load(unsigned long long id, const char *path, std::unique_ptr<RmlUiBinding> binding)
{
	auto document = std::make_unique<Document>();
	document->id = id;
	document->path = path;
	document->context_name = Rml::CreateString("rmlui:%llu", id);
	document->binding = std::move(binding);

	const ivec2 size = window_->getClientRenderSize();
	document->context = Rml::CreateContext(document->context_name, {max(size.x, 1), max(size.y, 1)});
	if (!document->context)
	{
		Log::error("RMLUI: cannot create context for \"%s\"\n", path);
		return false;
	}
	last_error_.clear();
	if (document->binding && !document->binding->bind(document->context))
	{
		Log::error("RMLUI: cannot create the data model for \"%s\"\n", path);
		Rml::RemoveContext(document->context_name);
		return false;
	}

	document->document = loadChecked(*document);
	if (!document->document)
	{
		Rml::RemoveContext(document->context_name);
		return false;
	}
	// Loading a HUD must not take keyboard focus from the game.
	document->document->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
	documents_.push_back(std::move(document));
	return true;
}

void RmlUiWindowHost::unload(unsigned long long id)
{
	auto it = std::find_if(documents_.begin(), documents_.end(), [id](const auto &d) { return d->id == id; });
	if (it == documents_.end())
		return;
	input_.forget((*it)->context);
	Rml::RemoveContext((*it)->context_name);
	documents_.erase(it);
}

bool RmlUiWindowHost::reload(unsigned long long id)
{
	Document *document = findDocument(id);
	if (!document)
		return false;

	Rml::Factory::ClearStyleSheetCache();
	Rml::Factory::ClearTemplateCache();
	last_error_.clear();
	Rml::ElementDocument *next = loadChecked(*document);
	if (!next)
	{
		Log::error("RMLUI: previous version of \"%s\" retained\n", document->path.get());
		return false;
	}
	document->document->Close();
	document->document = next;
	if (document->visible)
		next->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
	return true;
}

void RmlUiWindowHost::setVisible(unsigned long long id, bool visible)
{
	Document *document = findDocument(id);
	if (!document || document->visible == visible)
		return;
	document->visible = visible;
	if (visible)
	{
		document->document->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
	} else
	{
		// Release whatever the hidden document held (pressed buttons, focus).
		input_.cancel(inputOrder());
		if (input_.getFocus() == document->context)
			input_.setFocus(nullptr);
		document->document->Hide();
	}
}

void RmlUiWindowHost::bringToFront(unsigned long long id)
{
	auto it = std::find_if(documents_.begin(), documents_.end(), [id](const auto &d) { return d->id == id; });
	if (it == documents_.end())
		return;
	std::rotate(it, it + 1, documents_.end());
}

Rml::Context *RmlUiWindowHost::createOverlay()
{
	if (overlay_)
		return overlay_;
	const ivec2 size = window_->getClientRenderSize();
	overlay_name_ = Rml::CreateString("rmlui:overlay:%llu", window_id_);
	overlay_ = Rml::CreateContext(overlay_name_, {max(size.x, 1), max(size.y, 1)});
	return overlay_;
}

void RmlUiWindowHost::destroyOverlay()
{
	if (!overlay_)
		return;
	input_.forget(overlay_);
	Rml::RemoveContext(overlay_name_);
	overlay_ = nullptr;
}

Rml::Context *RmlUiWindowHost::getContext(unsigned long long id) const
{
	const Document *document = find(id);
	return document ? document->context : nullptr;
}

std::vector<Rml::Context *> RmlUiWindowHost::inputOrder() const
{
	std::vector<Rml::Context *> contexts;
	contexts.reserve(documents_.size() + 1);
	if (overlay_)
		contexts.push_back(overlay_);
	for (auto it = documents_.rbegin(); it != documents_.rend(); ++it)
	{
		if (!(*it)->visible)
			continue;
		contexts.push_back((*it)->context);
		// Nothing below a modal document gets input.
		if ((*it)->modal)
			break;
	}
	return contexts;
}

Rml::Context *RmlUiWindowHost::modalContext() const
{
	for (auto it = documents_.rbegin(); it != documents_.rend(); ++it)
		if ((*it)->visible && (*it)->modal)
			return (*it)->context;
	return nullptr;
}

void RmlUiWindowHost::setArea(unsigned long long id, const ivec4 &area)
{
	Document *document = findDocument(id);
	if (!document)
		return;
	document->area = area.z > 0 && area.w > 0 ? area : ivec4(0, 0, 0, 0);
	input_.setArea(document->context, document->area, document->zoom);
}

void RmlUiWindowHost::setZoom(unsigned long long id, float zoom)
{
	Document *document = findDocument(id);
	if (!document)
		return;
	document->zoom = zoom > 0.0f ? zoom : 1.0f;
	input_.setArea(document->context, document->area, document->zoom);
}

void RmlUiWindowHost::setReference(unsigned long long id, const ivec2 &reference)
{
	if (Document *document = findDocument(id))
		document->reference = reference;
}

void RmlUiWindowHost::setScaleOverride(unsigned long long id, float scale)
{
	if (Document *document = findDocument(id))
		document->scale_override = scale;
}

void RmlUiWindowHost::setModal(unsigned long long id, bool modal)
{
	if (Document *document = findDocument(id))
		document->modal = modal;
}

bool RmlUiWindowHost::focus(unsigned long long id)
{
	Document *document = findDocument(id);
	if (!document || !document->visible)
		return false;
	// Documents under a modal one cannot take the focus.
	const std::vector<Rml::Context *> order = inputOrder();
	if (std::find(order.begin(), order.end(), document->context) == order.end())
		return false;
	input_.setFocus(document->context);

	// Keep an element that already has focus; otherwise an "autofocus" element,
	// otherwise the first element with "tab-index: auto", as Tab would pick it.
	auto focusedElement = [document]() {
		Rml::Element *element = document->context->GetFocusElement();
		return element && element != document->context->GetRootElement() && element != document->document;
	};
	if (!focusedElement())
		document->document->Show(Rml::ModalFlag::None, Rml::FocusFlag::Auto);
	if (!focusedElement())
	{
		document->context->ProcessKeyDown(Rml::Input::KI_TAB, 0);
		document->context->ProcessKeyUp(Rml::Input::KI_TAB, 0);
	}
	return true;
}

unsigned long long RmlUiWindowHost::getFocusedID() const
{
	for (const auto &document : documents_)
		if (document->context == input_.getFocus())
			return document->id;
	return 0;
}

void RmlUiWindowHost::update()
{
	if (documents_.empty() && !overlay_)
		return;

	const ivec2 pixels = window_->getClientRenderSize();
	const ivec2 units = window_->getClientSize();
	if (pixels.x <= 0 || pixels.y <= 0 || units.x <= 0)
		return;

	ScopedProfiler scope("RmlUi update");
	if (auto_reload_)
		checkFiles();
	const float dpi_scale = float(pixels.x) / units.x;
	for (auto &document : documents_)
	{
		const bool has_area = document->area.z > 0;
		const ivec2 size = has_area ? ivec2(std::max(int(std::lround(float(document->area.z) / document->zoom)), 1),
										 std::max(int(std::lround(float(document->area.w) / document->zoom)), 1))
									: pixels;
		const ivec2 reference = document->reference.x < 0 ? reference_ : document->reference;
		if (document->scale_override > 0.0f)
			document->scale = document->scale_override;
		else if (reference.x > 0 && reference.y > 0)
			document->scale = min(float(size.x) / float(reference.x), float(size.y) / float(reference.y));
		else
			document->scale = dpi_scale;
		document->context->SetDimensions({size.x, size.y});
		document->context->SetDensityIndependentPixelRatio(document->scale);
	}
	if (overlay_)
	{
		overlay_->SetDimensions({pixels.x, pixels.y});
		overlay_->SetDensityIndependentPixelRatio(float(pixels.x) / units.x);
	}
	input_.update(inputOrder(), modalContext(), window_);
	for (auto &document : documents_)
	{
		if (!document->visible)
			continue;
		if (document->binding)
			document->binding->update();
		document->context->Update();
	}
	if (overlay_)
		overlay_->Update();
}

void RmlUiWindowHost::render()
{
	if (documents_.empty() && !overlay_)
		return;
	const ivec2 size = window_->getClientRenderSize();
	if (size.x <= 0 || size.y <= 0)
		return;

	ScopedProfiler scope("RmlUi render and composite", true);
	if (!render_.beginFrame(target_, size))
	{
		Log::error("RMLUI: cannot create UI render target %dx%d\n", size.x, size.y);
		return;
	}
	for (auto &document : documents_)
	{
		if (!document->visible)
			continue;
		render_.setArea(document->area, document->zoom);
		document->context->Render();
	}
	render_.setArea(ivec4(0, 0, 0, 0));
	if (overlay_)
		overlay_->Render();
	render_.endFrame();

	if (!screenshot_.empty())
	{
		if (target_.multisampled)
		{
			Log::error("RMLUI: screenshots need multisampling off (RmlUi::setMultisampling(false))\n");
		} else
		{
			const std::string path = screenshot_;
			Render::transferTextureToImage(MakeCallback([path](ImagePtr image) {
				if (!Render::isFlipped())
					image->flipY();
				if (image->save(path.c_str()))
					Log::message("RMLUI: screenshot %s\n", path.c_str());
				else
					Log::error("RMLUI: cannot save screenshot %s\n", path.c_str());
			}),
				target_.color);
		}
		screenshot_.clear();
	}
}
