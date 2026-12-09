#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include "RmlUiLoader.h"
#include "TestHelpers.h"

#include <atomic>

bool TestSystemInterface::LogMessage(Rml::Log::Type type, const Rml::String &message)
{
	RmlUiCapture::onLog(type, message);
	messages.push_back(message);
	return true;
}

TestSystemInterface &testSystem()
{
	static TestSystemInterface system;
	return system;
}

TempFiles::TempFiles()
{
	static std::atomic<int> counter{0};
	dir_ = std::filesystem::temp_directory_path() / ("rmlui_tests_" + std::to_string(counter++));
	std::filesystem::create_directories(dir_);
}

TempFiles::~TempFiles()
{
	std::error_code error;
	std::filesystem::remove_all(dir_, error);
}

std::string TempFiles::write(const std::string &name, const std::string &content)
{
	const std::filesystem::path path = dir_ / name;
	std::ofstream(path, std::ios::binary) << content;
	return path.string();
}

TestContext::TestContext()
{
	static int counter = 0;
	name_ = "test_" + std::to_string(counter++);
	context_ = Rml::CreateContext(name_, {800, 600});
}

TestContext::~TestContext()
{
	Rml::RemoveContext(name_);
}

std::string rml(const std::string &body, const std::string &body_attributes)
{
	return "<rml><head><title>test</title></head><body " + body_attributes + ">" + body + "</body></rml>";
}

int main(int argc, char **argv)
{
	NullRenderInterface render;
	Rml::SetSystemInterface(&testSystem());
	Rml::SetRenderInterface(&render);
	if (!Rml::Initialise())
		return 1;

	doctest::Context runner(argc, argv);
	const int result = runner.run();

	Rml::Shutdown();
	return result;
}
