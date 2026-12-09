#pragma once
#include <UnigineMathLib.h>
#include <UnigineRender.h>
#include <UnigineShader.h>
#include <UnigineTextures.h>

#include <RmlUi/Core/RenderInterface.h>

// Offscreen color/stencil target of one window. All documents of the window are
// drawn into it, then it is composited over the window in a single pass.
struct RmlUiRenderTarget
{
	Unigine::RenderTargetPtr target;
	Unigine::TexturePtr color, depth;
	Unigine::Math::ivec2 size{0, 0};
	bool multisampled = false;

	void release();
};

class RmlUiRenderProxy: public Rml::RenderInterface
{
public:
	bool initialize();
	void shutdown();
	// Contexts rendered between beginFrame() and endFrame() go to the given target.
	bool beginFrame(RmlUiRenderTarget &target, Unigine::Math::ivec2 size);
	void endFrame();
	// Window rectangle (x, y, width, height) the next context renders into and is
	// clipped to; zero size: the whole target. The context is drawn scaled by zoom
	// (its dimensions are the area's divided by zoom).
	void setArea(Unigine::Math::ivec4 area, float zoom = 1.0f);
	void setMultisampling(bool enabled);
	bool multisampling() const { return multisampling_; }
	int drawCalls() const { return draw_calls_; }

	Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>, Rml::Span<const int>) override;
	void RenderGeometry(Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle) override;
	void ReleaseGeometry(Rml::CompiledGeometryHandle) override;
	Rml::TextureHandle LoadTexture(Rml::Vector2i &, const Rml::String &) override;
	Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override;
	void ReleaseTexture(Rml::TextureHandle) override;
	void EnableScissorRegion(bool) override;
	void SetScissorRegion(Rml::Rectanglei) override;
	void SetTransform(const Rml::Matrix4f *) override;
	void EnableClipMask(bool) override;
	void RenderToClipMask(Rml::ClipMaskOperation, Rml::CompiledGeometryHandle, Rml::Vector2f) override;

private:
	void draw(Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle);
	void applyScissor();
	bool resize(RmlUiRenderTarget &target, Unigine::Math::ivec2 size);

private:
	Unigine::ShaderPtr shader_, composite_[2];
	Unigine::TexturePtr white_;
	RmlUiRenderTarget *current_ = nullptr;
	Unigine::Math::ivec2 size_{0, 0};
	Unigine::Math::ivec4 area_{0, 0, 0, 0};
	float zoom_ = 1.0f;
	Unigine::Math::ivec4 scissor_{0, 0, 0, 0};
	Unigine::Math::vec4 rows_[4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
	bool multisampling_ = true;
	bool scissor_enabled_ = false;
	bool clip_enabled_ = false;
	int stencil_reference_ = 1;
	int draw_calls_ = 0;
};
