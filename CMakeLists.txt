cmake_minimum_required(VERSION 3.21)

########################################################################################################################
## Define project
########################################################################################################################

project(
	CompassNavigationOverhaul
	VERSION 2.3.9
	LANGUAGES CXX RC
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_DEBUG OFF)

configure_file(
	${CMAKE_CURRENT_SOURCE_DIR}/cmake/version.rc.in
	${CMAKE_CURRENT_BINARY_DIR}/version.rc
	@ONLY
)

file(GLOB_RECURSE headers "include/*.h")
file(GLOB_RECURSE sources "source/*.cpp")

source_group(
	TREE
		${CMAKE_CURRENT_SOURCE_DIR}
	FILES
		${headers}
		${sources}
)

########################################################################################################################
## Configure target DLL
########################################################################################################################

set(CNO_COMMONLIB_ROOT "" CACHE PATH "CommonLibSSE-NG v13.1.0 source checkout")
set(CNO_MENU_API_ROOT "" CACHE PATH "SKSE Menu Framework client API checkout")
if(NOT EXISTS "${CNO_COMMONLIB_ROOT}/CMakeLists.txt" OR NOT EXISTS "${CNO_MENU_API_ROOT}/SKSEMenuFramework.h")
    message(FATAL_ERROR "Set CNO_COMMONLIB_ROOT and CNO_MENU_API_ROOT as described in BUILD.md")
endif()

find_package(directxtk CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_path(XBYAK_INCLUDE_DIRS NAMES xbyak/xbyak.h REQUIRED)
find_path(RAPIDCSV_INCLUDE_DIRS NAMES rapidcsv.h REQUIRED)

set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SKSE_SUPPORT_XBYAK ON CACHE BOOL "" FORCE)
set(SKSE_SUPPORT_PATCH_SAFETY ON CACHE BOOL "" FORCE)
set(COMMONLIB_PREBUILT OFF CACHE BOOL "" FORCE)
set(COMMONLIB_ENABLE_IPO OFF CACHE BOOL "" FORCE)
add_subdirectory("${CNO_COMMONLIB_ROOT}" "${CMAKE_BINARY_DIR}/commonlib")
target_include_directories(CommonLibSSE PRIVATE "${XBYAK_INCLUDE_DIRS}")

configure_file(cmake/Plugin.cpp.in "${CMAKE_CURRENT_BINARY_DIR}/Plugin.cpp" @ONLY)
add_library(${PROJECT_NAME} SHARED ${headers} ${sources} "${CMAKE_CURRENT_BINARY_DIR}/Plugin.cpp" "${CMAKE_CURRENT_BINARY_DIR}/version.rc")
add_library("${PROJECT_NAME}::${PROJECT_NAME}" ALIAS "${PROJECT_NAME}")

target_include_directories(
	${PROJECT_NAME}
	BEFORE PRIVATE
		${CMAKE_CURRENT_SOURCE_DIR}/include
		${XBYAK_INCLUDE_DIRS}
		${CNO_MENU_API_ROOT}
)

target_link_libraries(
	${PROJECT_NAME}
	PRIVATE
		CommonLibSSE::CommonLibSSE
		spdlog::spdlog_header_only
)

target_compile_definitions(
	${PROJECT_NAME}
	PRIVATE
		NOMINMAX
)

target_compile_options(
	${PROJECT_NAME}
	PRIVATE
		/Z7 /Zc:preprocessor
)

if (MSVC)
	target_link_options(
		${PROJECT_NAME}
		PRIVATE
			/DEBUG:FULL /Brepro /PDBALTPATH:CompassNavigationOverhaul.pdb
			"$<$<CONFIG:DEBUG>:/INCREMENTAL;/OPT:NOREF;/OPT:NOICF>"
			"$<$<CONFIG:RELEASE>:/INCREMENTAL:NO;/OPT:REF;/OPT:ICF>"
	)
endif()

target_precompile_headers(
	${PROJECT_NAME}
	PRIVATE
		include/pch.h
)

option(CNO_PRIVACY_PROBE "Build the small full-symbol privacy qualification DLL" OFF)
if(CNO_PRIVACY_PROBE)
    add_library(cno_privacy_probe SHARED tests/privacy_probe.cpp)
    target_link_libraries(cno_privacy_probe PRIVATE spdlog::spdlog)
    target_compile_options(cno_privacy_probe PRIVATE /Z7)
    target_link_options(cno_privacy_probe PRIVATE /DEBUG:FULL /INCREMENTAL:NO /Brepro /PDBALTPATH:cno_privacy_probe.pdb)
    add_executable(cno_settings_tests tests/settings_native.cpp source/Settings.cpp)
    target_include_directories(cno_settings_tests BEFORE PRIVATE include ${XBYAK_INCLUDE_DIRS})
    target_link_libraries(cno_settings_tests PRIVATE CommonLibSSE::CommonLibSSE)
    target_compile_definitions(cno_settings_tests PRIVATE NOMINMAX)
    target_precompile_headers(cno_settings_tests PRIVATE include/pch.h)
    add_executable(cno_menu_tests tests/menu_native.cpp source/Settings.cpp)
    target_include_directories(cno_menu_tests BEFORE PRIVATE tests/menu_stub include ${XBYAK_INCLUDE_DIRS})
    target_link_libraries(cno_menu_tests PRIVATE CommonLibSSE::CommonLibSSE)
    target_compile_definitions(cno_menu_tests PRIVATE NOMINMAX)
    target_precompile_headers(cno_menu_tests PRIVATE include/pch.h)
    add_executable(cno_marker_focus_tests tests/marker_focus.cpp)
    target_include_directories(cno_marker_focus_tests PRIVATE include)
endif()

