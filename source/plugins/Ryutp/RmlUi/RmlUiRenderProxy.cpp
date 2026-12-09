#include "RmlUiRenderProxy.h"

#include <UnigineFfp.h>
#include <UnigineImage.h>
#include <UnigineLog.h>
#include <UnigineMeshDynamic.h>
#include <UnigineVector.h>

#include <RmlUi/Core/Matrix4.h>

#include <cmath>

using namespace Unigine;
using namespace Unigine::Math;
namespace
{
struct Vertex
{
	vec4 position, uv, color;
};
struct Geometry
{
	MeshDynamicPtr mesh;
};
struct TextureResource
{
	TexturePtr texture;
};

// Attribute semantics and in-memory shader compilation follow the UNIGINE
// Shader API example and code/uusl/semantics.md. RmlUi colors are premultiplied.
constexpr const char *vertex_shader = R"(
#include <core/materials/shaders/api/common.h>
CBUFFER(ui_parameters)
    float4 ui_viewport;
    float4 ui_translation;
    float4 ui_row0;
    float4 ui_row1;
    float4 ui_row2;
    float4 ui_row3;
    float4 ui_offset;
END
struct VertexInput { float4 position : POSITION; float4 uv : TEXCOORD0; float4 color : TEXCOORD1; };
struct VertexOutput { float4 position : SV_POSITION; float2 uv : TEXCOORD0; float4 color : TEXCOORD1; };
VertexOutput main(VertexInput input) {
    float4 local = float4(input.position.xy + ui_translation.xy, 0.0, 1.0);
    float4 p = float4(dot(ui_row0, local), dot(ui_row1, local), dot(ui_row2, local), dot(ui_row3, local));
    // Zoom and position of the document's area in the window, applied after its transforms.
    p.xy = p.xy * ui_offset.z + ui_offset.xy * p.w;
    VertexOutput output;
    output.position = float4(2.0 * p.x / ui_viewport.x - p.w,
                            (p.w - 2.0 * p.y / ui_viewport.y) * ui_viewport.z, 0.0, p.w);
    output.uv = input.uv.xy;
    output.color = input.color;
    return output;
})";
constexpr const char *fragment_shader = R"(
#include <core/materials/shaders/api/common.h>
#include <core/materials/shaders/api/texture.h>
INIT_TEXTURE(0, ui_texture)
float4 main(float4 position : SV_POSITION, float2 uv : TEXCOORD0, float4 color : TEXCOORD1) : SV_TARGET {
    return TEXTURE(ui_texture, uv) * color;
})";
constexpr const char *screen_vertex = R"(
float4 main(float2 position : POSITION) : SV_POSITION { return float4(position, 0.0, 1.0); }
)";
constexpr const char *screen_fragment = R"(
#include <core/materials/shaders/api/common.h>
#include <core/materials/shaders/api/texture.h>
INIT_TEXTURE(0, ui_texture)
float4 main(float4 position : SV_POSITION) : SV_TARGET { return TEXTURE_FETCH(ui_texture, int2(position.xy)); }
)";
constexpr const char *screen_fragment_msaa = R"(
#include <core/materials/shaders/api/common.h>
#include <core/materials/shaders/api/texture.h>
INIT_TEXTURE_MSAA(0, ui_texture)
float4 main(float4 position : SV_POSITION) : SV_TARGET {
    int2 pixel = int2(position.xy);
    return (TEXTURE_MSAA(ui_texture, pixel, 0) + TEXTURE_MSAA(ui_texture, pixel, 1)
          + TEXTURE_MSAA(ui_texture, pixel, 2) + TEXTURE_MSAA(ui_texture, pixel, 3)) * 0.25;
})";
constexpr int sampler = Texture::SAMPLER_FILTER_LINEAR | Texture::SAMPLER_WRAP_CLAMP;
} // namespace

bool RmlUiRenderProxy::initialize()
{
	shader_ = Shader::create();
	composite_[0] = Shader::create();
	composite_[1] = Shader::create();
	// Shader::compileVertFrag does not supply the material compiler's wrapper defines.
	// Use the engine UUSL bindings (including Vulkan descriptor sets and bindless textures).
	const String prelude = Render::getAPI() == Render::API_VULKAN
							   ? "#define HLSL_WRAPPER\n#define VULKAN\n"
							   : "#define HLSL_WRAPPER\n";
	if (!shader_->compileVertFrag((prelude + vertex_shader).get(), (prelude + fragment_shader).get()) || !composite_[0]->compileVertFrag(screen_vertex, (prelude + screen_fragment).get()) || !composite_[1]->compileVertFrag(screen_vertex, (prelude + screen_fragment_msaa).get()))
		return false;
	auto image = Image::create();
	if (!image->create2D(1, 1, Image::FORMAT_RGBA8))
		return false;
	std::memset(image->getPixels(), 255, 4);
	white_ = Texture::create();
	if (!white_->create(image, sampler))
		return false;
	return true;
}

void RmlUiRenderTarget::release()
{
	if (target)
		target->unbindAll();
	target = nullptr;
	color = depth = nullptr;
	size = ivec2(0, 0);
}

void RmlUiRenderProxy::setMultisampling(bool enabled)
{
	// Window targets are recreated with the new sample count on their next frame.
	multisampling_ = enabled;
}

void RmlUiRenderProxy::shutdown()
{
	current_ = nullptr;
	white_ = nullptr;
	shader_ = composite_[0] = composite_[1] = nullptr;
	size_ = ivec2(0, 0);
}

bool RmlUiRenderProxy::resize(RmlUiRenderTarget &target, ivec2 size)
{
	if (target.target && size == target.size && target.multisampled == multisampling_)
		return true;
	auto color = Texture::create();
	auto depth = Texture::create();
	const int flags = Texture::FORMAT_USAGE_RENDER | (multisampling_ ? Texture::FORMAT_MULTISAMPLE_4 : 0);
	if (!color->create2D(size.x, size.y, Texture::FORMAT_RGBA8, flags | sampler) || !depth->create2D(size.x, size.y, Texture::FORMAT_D24S8, flags))
		return false;
	if (multisampling_ && color->getMultisample() != 4)
	{
		Log::error("RMLUI: 4x MSAA target was not created\n");
		return false;
	}
	if (!target.target)
		target.target = RenderTarget::create();
	target.target->unbindAll();
	target.color = color;
	target.depth = depth;
	target.target->bindColorTexture(0, target.color);
	target.target->bindDepthTexture(target.depth);
	target.size = size;
	target.multisampled = multisampling_;
	return true;
}

bool RmlUiRenderProxy::beginFrame(RmlUiRenderTarget &target, ivec2 size)
{
	draw_calls_ = 0;
	if (size.x <= 0 || size.y <= 0)
		return false;
	if (!resize(target, size))
		return false;
	current_ = &target;
	size_ = size;
	area_ = ivec4(0, 0, size.x, size.y);
	RenderState::saveState();
	RenderState::clearStates();
	target.target->enable();
	RenderState::setViewport(0, 0, size.x, size.y);
	RenderState::setScissorTest(ivec4(0, 0, size.x, size.y));
	RenderState::setBufferMask(0, RenderState::BUFFER_ALL);
	RenderState::clearBuffer(RenderState::BUFFER_ALL, vec4(0.f), 0.f, 0);
	RenderState::setBufferMask(0, RenderState::BUFFER_COLOR);
	RenderState::setDepthFunc(RenderState::DEPTH_NONE);
	RenderState::setDepthWrite(false);
	RenderState::setPolygonCull(RenderState::CULL_NONE);
	RenderState::setBlendFunc(RenderState::BLEND_ONE, RenderState::BLEND_ONE_MINUS_SRC_ALPHA);
	RenderState::setStencilFunc(RenderState::STENCIL_NONE);
	scissor_enabled_ = clip_enabled_ = false;
	stencil_reference_ = 1;
	SetTransform(nullptr);
	return true;
}

void RmlUiRenderProxy::endFrame()
{
	current_->target->disable();
	RenderState::restoreState();
	RenderState::saveState();
	RenderState::clearStates();
	RenderState::setViewport(0, 0, size_.x, size_.y);
	RenderState::setScissorTest(ivec4(0, 0, size_.x, size_.y));
	RenderState::setBufferMask(0, RenderState::BUFFER_COLOR);
	RenderState::setDepthFunc(RenderState::DEPTH_NONE);
	RenderState::setDepthWrite(false);
	RenderState::setPolygonCull(RenderState::CULL_NONE);
	RenderState::setBlendFunc(RenderState::BLEND_ONE, RenderState::BLEND_ONE_MINUS_SRC_ALPHA);
	RenderState::setTexture(RenderState::BIND_FRAGMENT, 0, current_->color);
	const auto &shader = composite_[current_->multisampled ? 1 : 0];
	shader->bind();
	shader->flushParameters();
	Ffp::renderScreen();
	++draw_calls_;
	shader->unbind();
	RenderState::restoreState();
	current_ = nullptr;
}

Rml::CompiledGeometryHandle RmlUiRenderProxy::CompileGeometry(Rml::Span<const Rml::Vertex> vertices, Rml::Span<const int> indices)
{
	auto *geometry = new Geometry;
	geometry->mesh = MeshDynamic::create(MeshDynamic::USAGE_IMMUTABLE_ALL);
	const MeshDynamic::Attribute attributes[] = {{0, MeshDynamic::TYPE_FLOAT, 4},
		{16, MeshDynamic::TYPE_FLOAT, 4}, {32, MeshDynamic::TYPE_FLOAT, 4}};
	static_assert(sizeof(Vertex) == 48, "UI vertex layout must match shader attributes");
	geometry->mesh->setVertexFormat(attributes, 3);
	Vector<Vertex> native;
	native.resize(int(vertices.size()));
	for (int i = 0; i < native.size(); ++i)
	{
		const auto &v = vertices[i];
		native[i] = {vec4(v.position.x, v.position.y, 0, 1), vec4(v.tex_coord.x, v.tex_coord.y, 0, 0),
			vec4(v.colour.red, v.colour.green, v.colour.blue, v.colour.alpha) / 255.f};
	}
	geometry->mesh->setVertexArray(native.get(), native.size());
	geometry->mesh->setIndicesArray(indices.data(), int(indices.size()));
	geometry->mesh->flushVertex();
	geometry->mesh->flushIndices();
	return reinterpret_cast<Rml::CompiledGeometryHandle>(geometry);
}

void RmlUiRenderProxy::draw(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation, Rml::TextureHandle texture)
{
	// An empty scissor disables the hardware test in UNIGINE; it must instead
	// discard this draw, including geometry used to build a clipping mask.
	if (scissor_enabled_ && (scissor_.z <= 0 || scissor_.w <= 0))
		return;
	++draw_calls_;
	auto *geometry = reinterpret_cast<Geometry *>(handle);
	auto *resource = reinterpret_cast<TextureResource *>(texture);
	shader_->bind();
	shader_->setParameterFloat4("ui_viewport", vec4(float(size_.x), float(size_.y), 1.f, 0));
	shader_->setParameterFloat4("ui_translation", vec4(translation.x, translation.y, 0, 0));
	shader_->setParameterFloat4("ui_row0", rows_[0]);
	shader_->setParameterFloat4("ui_row1", rows_[1]);
	shader_->setParameterFloat4("ui_row2", rows_[2]);
	shader_->setParameterFloat4("ui_row3", rows_[3]);
	shader_->setParameterFloat4("ui_offset", vec4(float(area_.x), float(area_.y), zoom_, 0));
	shader_->flushParameters();
	RenderState::setTexture(RenderState::BIND_FRAGMENT, 0, resource ? resource->texture : white_, sampler);
	geometry->mesh->bind();
	geometry->mesh->renderSurface(MeshDynamic::MODE_TRIANGLES);
	geometry->mesh->unbind();
	shader_->unbind();
}

void RmlUiRenderProxy::RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation, Rml::TextureHandle texture)
{
	draw(geometry, translation, texture);
}

void RmlUiRenderProxy::ReleaseGeometry(Rml::CompiledGeometryHandle geometry)
{
	delete reinterpret_cast<Geometry *>(geometry);
}

Rml::TextureHandle RmlUiRenderProxy::GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i size)
{
	auto image = Image::create();
	if (!image->create2D(size.x, size.y, Image::FORMAT_RGBA8))
		return 0;
	std::memcpy(image->getPixels(), source.data(), source.size());
	auto texture = Texture::create();
	if (!texture->create(image, sampler))
		return 0;
	return reinterpret_cast<Rml::TextureHandle>(new TextureResource{texture});
}

Rml::TextureHandle RmlUiRenderProxy::LoadTexture(Rml::Vector2i &size, const Rml::String &source)
{
	auto image = Image::create();
	if (!image->load(source.c_str()) || !image->convertToFormat(Image::FORMAT_RGBA8))
		return 0;
	size = {image->getWidth(), image->getHeight()};
	// External images have straight alpha; generated RmlUi atlases already have premultiplied alpha.
	auto *pixels = image->getPixels();
	for (int i = 0; i < size.x * size.y; ++i)
		for (int c = 0; c < 3; ++c)
			pixels[4 * i + c] = (int(pixels[4 * i + c]) * pixels[4 * i + 3] + 127) / 255;
	auto texture = Texture::create();
	if (!texture->create(image, sampler))
		return 0;
	return reinterpret_cast<Rml::TextureHandle>(new TextureResource{texture});
}

void RmlUiRenderProxy::ReleaseTexture(Rml::TextureHandle texture)
{
	delete reinterpret_cast<TextureResource *>(texture);
}

void RmlUiRenderProxy::applyScissor()
{
	// scissor_ is relative to the area (in context pixels, before the zoom);
	// without one, the area itself clips.
	ivec4 r = area_;
	if (scissor_enabled_)
	{
		const int left = int(std::floor(float(scissor_.x) * zoom_));
		const int top = int(std::floor(float(scissor_.y) * zoom_));
		r = ivec4(area_.x + left, area_.y + top, int(std::ceil(float(scissor_.x + scissor_.z) * zoom_)) - left,
			int(std::ceil(float(scissor_.y + scissor_.w) * zoom_)) - top);
	}
	// UNIGINE 2.22's integer overload takes corner coordinates in its
	// bottom-origin render convention; RmlUi supplies a top-origin extent.
	RenderState::setScissorTest(ivec4(r.x, size_.y - r.y - r.w, r.x + r.z, size_.y - r.y));
}

void RmlUiRenderProxy::setArea(ivec4 area, float zoom)
{
	const bool has_area = area.z > 0 && area.w > 0;
	area_ = has_area ? area : ivec4(0, 0, size_.x, size_.y);
	zoom_ = has_area && zoom > 0.0f ? zoom : 1.0f;
	scissor_enabled_ = false;
	applyScissor();
}

void RmlUiRenderProxy::EnableScissorRegion(bool enable)
{
	scissor_enabled_ = enable;
	applyScissor();
}

void RmlUiRenderProxy::SetScissorRegion(Rml::Rectanglei region)
{
	// The context's own size: the area before the zoom.
	const int width = int(std::ceil(float(area_.z) / zoom_));
	const int height = int(std::ceil(float(area_.w) / zoom_));
	const int left = clamp(region.Left(), 0, width);
	const int top = clamp(region.Top(), 0, height);
	const int right = clamp(region.Right(), left, width);
	const int bottom = clamp(region.Bottom(), top, height);
	scissor_ = ivec4(left, top, right - left, bottom - top);
	applyScissor();
}

void RmlUiRenderProxy::SetTransform(const Rml::Matrix4f *matrix)
{
	const auto &value = matrix ? *matrix : Rml::Matrix4f::Identity();
	for (int i = 0; i < 4; ++i)
	{
		const auto row = value.GetRow(i);
		rows_[i] = vec4(row[0], row[1], row[2], row[3]);
	}
}

void RmlUiRenderProxy::EnableClipMask(bool enabled)
{
	clip_enabled_ = enabled;
	RenderState::setStencilFunc(enabled ? RenderState::STENCIL_EQUAL : RenderState::STENCIL_NONE);
	RenderState::setStencilRef(stencil_reference_);
	RenderState::setStencilPass(RenderState::STENCIL_KEEP);
}

void RmlUiRenderProxy::RenderToClipMask(Rml::ClipMaskOperation operation, Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation)
{
	RenderState::setBufferMask(0, RenderState::BUFFER_STENCIL);
	if (operation == Rml::ClipMaskOperation::Intersect)
	{
		RenderState::setStencilFunc(RenderState::STENCIL_EQUAL);
		RenderState::setStencilRef(stencil_reference_);
		RenderState::setStencilPass(RenderState::STENCIL_INCR);
		++stencil_reference_;
	} else
	{
		const bool inverse = operation == Rml::ClipMaskOperation::SetInverse;
		// Clear the entire private stencil buffer, not just the current scissor.
		RenderState::setScissorTest(ivec4(0, 0, size_.x, size_.y));
		RenderState::clearBuffer(RenderState::BUFFER_STENCIL, vec4(0.f), 0.f, inverse ? 1 : 0);
		applyScissor();
		RenderState::setStencilFunc(RenderState::STENCIL_ALWAYS);
		RenderState::setStencilRef(inverse ? 0 : 1);
		RenderState::setStencilPass(RenderState::STENCIL_REPLACE);
		stencil_reference_ = 1;
	}
	draw(geometry, translation, 0);
	RenderState::setBufferMask(0, RenderState::BUFFER_COLOR);
	EnableClipMask(clip_enabled_);
}
