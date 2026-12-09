#pragma once
#include <RmlUi/Core/FileInterface.h>
#include <RmlUi/Core/SystemInterface.h>


class RmlUiSystemProxy final: public Rml::SystemInterface
{
public:
	double GetElapsedTime() override;
	bool LogMessage(Rml::Log::Type type, const Rml::String &message) override;
	void SetClipboardText(const Rml::String &text) override;
	void GetClipboardText(Rml::String &text) override;
};

// Reads documents, style sheets, fonts and images through the UNIGINE file
// system, so paths are relative to the data directory and packages are supported.
class RmlUiFileProxy final: public Rml::FileInterface
{
public:
	Rml::FileHandle Open(const Rml::String &path) override;
	void Close(Rml::FileHandle file) override;
	size_t Read(void *buffer, size_t size, Rml::FileHandle file) override;
	bool Seek(Rml::FileHandle file, long offset, int origin) override;
	size_t Tell(Rml::FileHandle file) override;
	size_t Length(Rml::FileHandle file) override;
};
