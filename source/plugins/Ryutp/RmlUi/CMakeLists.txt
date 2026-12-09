##==============================================================================
## General.
##==============================================================================

cmake_minimum_required(VERSION 3.19)
project(RmlUiProject LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED TRUE)
set(CMAKE_CXX_EXTENSIONS FALSE)

set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
set(CMAKE_SKIP_BUILD_RPATH TRUE)
set(CMAKE_INSTALL_RPATH "$ORIGIN")

##==============================================================================
## Variables.
##==============================================================================
# Variables listed below are used to construct proper names for target binaries in accordance with UNIGINE Plugin Naming Convention:
#   - Windows: <VENDOR_NAME><target>_plugin_<precision>_x64.* for Windows binaries
#   - Linux: lib<VENDOR_NAME><target>_plugin_<precision>_x64.so for Linux binaries
# (https://developer.unigine.com/en/docs/latest/code/cpp/plugin?rlang=cpp#naming)

# DOUBLE_PRECISION - double (TRUE) or single (FALSE) precision for the target.
# VENDOR_NAME - name of a company or person offering the plugin.
# target - name of the plugin.
# UNIGINE_DOUBLE and UNIGINE_SDK_PATH come from the project's CMakeLists.txt when
# the plugin is added with add_subdirectory, or from -D when it is built alone
# (build.sh: against an SDK, output to <repo>/bin).
if (NOT DEFINED UNIGINE_DOUBLE)
	set(UNIGINE_DOUBLE 0)
endif()
set(vendor_name Ryutp)
set(target RmlUi)

set(binary_name ${vendor_name}${target}_plugin)
if (UNIGINE_DOUBLE)
	string(APPEND binary_name "_double")
endif()
string(APPEND binary_name "_x64")


##==============================================================================
## Environment.
##==============================================================================
if (NOT DEFINED UNIGINE_SDK_PATH)
	set(UNIGINE_SDK_PATH ${PROJECT_SOURCE_DIR}/../../../../)
endif()
string(REGEX REPLACE "/*$" "/" UNIGINE_SDK_PATH "${UNIGINE_SDK_PATH}")
# Overridable so a standalone build finds the engine in the SDK (LIB/INCLUDE)
# yet drops the .so into the repo (BIN -> OUTPUT_PLUGIN_DIR).
if (NOT DEFINED UNIGINE_BIN_DIR)
	set(UNIGINE_BIN_DIR ${UNIGINE_SDK_PATH}bin)
endif()
if (NOT DEFINED UNIGINE_LIB_DIR)
	set(UNIGINE_LIB_DIR ${UNIGINE_SDK_PATH}lib)
endif()
if (NOT DEFINED UNIGINE_INCLUDE_DIR)
	set(UNIGINE_INCLUDE_DIR ${UNIGINE_SDK_PATH}include)
endif()
set(OUTPUT_PLUGIN_DIR ${UNIGINE_BIN_DIR}/plugins/${vendor_name}/${target})

# The plugin's public headers (<plugins/Ryutp/RmlUi/...>) live in <repo>/include.
get_filename_component(RMLUI_REPO_ROOT "${PROJECT_SOURCE_DIR}/../../../.." ABSOLUTE)
set(RMLUI_PUBLIC_INCLUDE_DIR ${RMLUI_REPO_ROOT}/include)

##==============================================================================
## Dependencies.
##==============================================================================
list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)
find_package(Engine REQUIRED MODULE QUIET)

include(FetchContent)

# RmlUi is linked statically into the plugin: no extra shared libraries next to
# it, and RmlUi symbols stay hidden from the application.
set(BUILD_SHARED_LIBS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

FetchContent_Declare(RmlUi
	GIT_REPOSITORY https://github.com/mikke89/RmlUi
	GIT_TAG 6.3
)
FetchContent_MakeAvailable(RmlUi)

##==============================================================================
## Target.
##==============================================================================
add_library(${target} SHARED
	${CMAKE_CURRENT_SOURCE_DIR}/${target}Plugin.cpp
	RmlUiRenderProxy.h RmlUiRenderProxy.cpp
	RmlUiInputProxy.h RmlUiInputProxy.cpp
	RmlUiSystemProxy.h RmlUiSystemProxy.cpp
	RmlUiWindowHost.h RmlUiWindowHost.cpp
	RmlUiBinding.h RmlUiBinding.cpp
	RmlUiLoader.h RmlUiLoader.cpp
	editor/RmlUiXml.h editor/RmlUiXml.cpp
	editor/RmlUiEditor.h editor/RmlUiEditor.cpp
	${RMLUI_PUBLIC_INCLUDE_DIR}/plugins/Ryutp/RmlUi/RmlUiSchema.h
	${RMLUI_PUBLIC_INCLUDE_DIR}/plugins/Ryutp/RmlUi/RmlUi.h
	)

if(UNIX)
	set_target_properties(${target} PROPERTIES
		C_VISIBILITY_PRESET hidden
		CXX_VISIBILITY_PRESET hidden
	)
endif()

target_include_directories(${target} SYSTEM
	PRIVATE
	${UNIGINE_INCLUDE_DIR}
	${RMLUI_PUBLIC_INCLUDE_DIR}
	${CMAKE_CURRENT_SOURCE_DIR}
	)

target_link_libraries(${target}
	PRIVATE
	Unigine::Engine
	RmlUi::RmlUi
)

##==============================================================================
## Target compiling options and properties.
##==============================================================================
target_compile_definitions(${target}
	PRIVATE
	$<$<BOOL:${UNIX}>:_LINUX>
	)

if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
	set(UNIGINE_COMPILER_IS_MSVC TRUE)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
	set(UNIGINE_COMPILER_IS_CLANG TRUE)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	set(UNIGINE_COMPILER_IS_GNU TRUE)
endif()

if (UNIGINE_COMPILER_IS_MSVC)
	target_compile_definitions(${target}
		PRIVATE
		_CRT_SECURE_NO_DEPRECATE
	)
	include(ProcessorCount)
	ProcessorCount(proc_count)
	target_compile_options(${target}
		PRIVATE
		/TP				# Specifies all source files are C++.
		/FS				# Forces writes to the program database (PDB) file to be serialized through MSPDBSRV.EXE.
		/fp:fast		# Specifies floating-point behavior.
		/bigobj			# Increases the number of addressable sections in an .obj file.
		/EHsc			# Specifies the kind of exception handling used by the compiler.
		/MP${proc_count}	# Build with Multiple Processes.
	)
	unset(proc_count)
	target_link_options(${target} INTERFACE "/FIXED:NO")

elseif(UNIGINE_COMPILER_IS_GNU OR UNIGINE_COMPILER_IS_CLANG)

	target_compile_options(${target}
		PRIVATE
		-m64
		-march=athlon64
		-msse4.2
		# Optimizations.
		-ffast-math
		-fno-strict-aliasing
		$<$<NOT:$<CONFIG:Debug>>:-fomit-frame-pointer>
		# Warnings.
		$<$<CONFIG:Debug>:-Wall>
		$<$<CONFIG:Debug>:-Wno-unknown-pragmas>
		$<$<CONFIG:Debug>:-Wno-unused-parameter>
	)
endif ()

set_target_properties(${target}
	PROPERTIES
	OUTPUT_NAME ${binary_name}$<$<CONFIG:Debug>:d>
	LIBRARY_OUTPUT_DIRECTORY_RELEASE ${OUTPUT_PLUGIN_DIR}
	LIBRARY_OUTPUT_DIRECTORY_DEBUG ${OUTPUT_PLUGIN_DIR}
	RUNTIME_OUTPUT_DIRECTORY_RELEASE ${OUTPUT_PLUGIN_DIR}
	RUNTIME_OUTPUT_DIRECTORY_DEBUG ${OUTPUT_PLUGIN_DIR}
	CXX_VISIBILITY_PRESET hidden
	)

option(RMLUI_BUILD_TESTS "Build the RmlUi plugin unit tests (fetches doctest)" OFF)
if (RMLUI_BUILD_TESTS)
	add_subdirectory(tests)
endif()
