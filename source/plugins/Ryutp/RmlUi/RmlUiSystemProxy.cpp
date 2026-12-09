#include "RmlUiSystemProxy.h"

#include "RmlUiLoader.h"

#include <UnigineInput.h>
#include <UnigineLog.h>
#include <UnigineStreams.h>
#include <UnigineTimer.h>

#include <cstdio>

using namespace Unigine;

double RmlUiSystemProxy::GetElapsedTime()
{
	static const double start = Time::getSeconds();
	return Time::getSeconds() - start;
}

bool RmlUiSystemProxy::LogMessage(Rml::Log::Type type, const Rml::String &message)
{
	RmlUiCapture::onLog(type, message);

	switch (type)
	{
		case Rml::Log::LT_ASSERT:
		case Rml::Log::LT_ERROR: Log::error("RMLUI: %s\n", message.c_str()); break;
		case Rml::Log::LT_WARNING: Log::warning("RMLUI: %s\n", message.c_str()); break;
		default: Log::message("RMLUI: %s\n", message.c_str()); break;
	}
	return true;
}

void RmlUiSystemProxy::SetClipboardText(const Rml::String &text)
{
	Input::setClipboard(text.c_str());
}

void RmlUiSystemProxy::GetClipboardText(Rml::String &text)
{
	const char *clipboard = Input::getClipboard();
	text = clipboard ? clipboard : "";
}

Rml::FileHandle RmlUiFileProxy::Open(const Rml::String &path)
{
	FilePtr file = File::create();
	if (!file->open(path.c_str(), "rb"))
		return 0;
	RmlUiCapture::onOpen(path);
	// The handle keeps its own reference; released in Close().
	return reinterpret_cast<Rml::FileHandle>(new FilePtr(file));
}

void RmlUiFileProxy::Close(Rml::FileHandle handle)
{
	auto *file = reinterpret_cast<FilePtr *>(handle);
	(*file)->close();
	delete file;
}

size_t RmlUiFileProxy::Read(void *buffer, size_t size, Rml::FileHandle handle)
{
	return (*reinterpret_cast<FilePtr *>(handle))->readFile(buffer, 1, size);
}

bool RmlUiFileProxy::Seek(Rml::FileHandle handle, long offset, int origin)
{
	const FilePtr &file = *reinterpret_cast<FilePtr *>(handle);
	switch (origin)
	{
		case SEEK_SET: return file->seekSet(size_t(offset)) != 0;
		case SEEK_CUR: return file->seekCur(size_t(offset)) != 0;
		case SEEK_END: return file->seekEnd(size_t(offset)) != 0;
		default: return false;
	}
}

size_t RmlUiFileProxy::Tell(Rml::FileHandle handle)
{
	return (*reinterpret_cast<FilePtr *>(handle))->tell();
}

size_t RmlUiFileProxy::Length(Rml::FileHandle handle)
{
	return (*reinterpret_cast<FilePtr *>(handle))->getSize();
}
