##==============================================================================
## Unit tests of the RmlUi plugin: schema reflection, data binding and document
## validation, with real RmlUi but without the engine runtime or a GPU.
##==============================================================================
include(FetchContent)
# Header-only; its own CMakeLists.txt is too old for CMake 4, so it is not added.
FetchContent_Declare(doctest
	GIT_REPOSITORY https://github.com/doctest/doctest
	GIT_TAG v2.4.11
	SOURCE_SUBDIR do-not-add
)
FetchContent_MakeAvailable(doctest)

set(plugin_dir ${CMAKE_CURRENT_LIST_DIR}/..)

add_executable(RmlUiTests
	TestMain.cpp
	TestSchema.cpp
	TestBinding.cpp
	TestXml.cpp
	TestHelpers.h
	${plugin_dir}/RmlUiBinding.cpp
	${plugin_dir}/RmlUiLoader.cpp
	${plugin_dir}/editor/RmlUiXml.cpp
)
set_target_properties(RmlUiTests PROPERTIES
	CXX_STANDARD 17
	OUTPUT_NAME RmlUiTests_x64
	DEBUG_POSTFIX d
	RUNTIME_OUTPUT_DIRECTORY ${UNIGINE_BIN_DIR}
	RUNTIME_OUTPUT_DIRECTORY_DEBUG ${UNIGINE_BIN_DIR}
	RUNTIME_OUTPUT_DIRECTORY_RELEASE ${UNIGINE_BIN_DIR}
	BUILD_RPATH "\$ORIGIN"
)
target_include_directories(RmlUiTests PRIVATE ${UNIGINE_INCLUDE_DIR} ${RMLUI_PUBLIC_INCLUDE_DIR} ${plugin_dir} ${doctest_SOURCE_DIR})
target_compile_definitions(RmlUiTests PRIVATE $<$<BOOL:${UNIX}>:_LINUX>)
target_link_libraries(RmlUiTests PRIVATE Unigine::Engine rmlui_core)

enable_testing()
add_test(NAME RmlUiTests COMMAND RmlUiTests WORKING_DIRECTORY ${UNIGINE_BIN_DIR})
set_tests_properties(RmlUiTests PROPERTIES ENVIRONMENT "LD_LIBRARY_PATH=${UNIGINE_BIN_DIR}")
