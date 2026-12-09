#pragma once
#include <RmlUi/Core.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

// Headless RmlUi: geometry and textures are accepted and dropped.
class NullRenderInterface final: public Rml::RenderInterface
{
public:
	Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>, Rml::Span<const int>) override { return 1; }
	void RenderGeometry(Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle) override {}
	void ReleaseGeometry(Rml::CompiledGeometryHandle) override {}
	Rml::TextureHandle LoadTexture(Rml::Vector2i &size, const Rml::String &) override
	{
		size = {1, 1};
		return 1;
	}
	Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override { return 1; }
	void ReleaseTexture(Rml::TextureHandle) override {}
	void EnableScissorRegion(bool) override {}
	void SetScissorRegion(Rml::Rectanglei) override {}
};

// Feeds the capture of the plugin's loader, like the plugin's own system interface,
// and keeps every message for assertions.
class TestSystemInterface final: public Rml::SystemInterface
{
public:
	bool LogMessage(Rml::Log::Type type, const Rml::String &message) override;
	std::vector<Rml::String> messages;
};

TestSystemInterface &testSystem();

// Writes files into a temporary directory and removes it afterwards.
class TempFiles
{
public:
	TempFiles();
	~TempFiles();
	// Returns the absolute path of the written file.
	std::string write(const std::string &name, const std::string &content);

private:
	std::filesystem::path dir_;
};

// A context that is removed at the end of the test.
class TestContext
{
public:
	TestContext();
	~TestContext();
	Rml::Context *operator->() const { return context_; }
	Rml::Context *get() const { return context_; }

private:
	Rml::String name_;
	Rml::Context *context_;
};

// Minimal well-formed document around a body.
std::string rml(const std::string &body, const std::string &body_attributes = "data-model=\"ui\"");
