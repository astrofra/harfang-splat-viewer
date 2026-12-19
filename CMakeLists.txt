cmake_minimum_required(VERSION 3.26)
project(harfang_splat_viewer VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build configuration" FORCE)
endif()

set(HG_DIST "${CMAKE_CURRENT_SOURCE_DIR}/../install" CACHE PATH "HARFANG distribution root")
set(HG_CPPSDK_PATH "${HG_DIST}/cppsdk" CACHE PATH "Installed HARFANG C++ SDK")
set(HG_CORE_PACKAGE_PATH "${HG_DIST}/core-package" CACHE PATH "Matching HARFANG core package")
set(HG_ASSETC_PATH "${HG_DIST}/assetc/assetc${CMAKE_EXECUTABLE_SUFFIX}" CACHE FILEPATH "Installed assetc executable")

foreach(file cmake/harfangConfig.cmake cmake/cppsdkTargets.cmake
             include/engine/scene_gaussian_splat.h include/extern/imgui/imgui.h)
    if(NOT EXISTS "${HG_CPPSDK_PATH}/${file}")
        message(FATAL_ERROR "Missing ${file} in ${HG_CPPSDK_PATH}. Set HG_CPPSDK_PATH to a complete installed SDK.")
    endif()
endforeach()
find_package(Threads REQUIRED)
# Avoid reusing a cached package from a different SDK installation.
set(harfang_DIR "${HG_CPPSDK_PATH}/cmake")
find_package(harfang CONFIG REQUIRED COMPONENTS cppsdk PATHS "${HG_CPPSDK_PATH}" NO_DEFAULT_PATH)
message(STATUS "HARFANG ${HG_VERSION} (${HG_GRAPHIC_API}) from ${harfang_DIR}")

set(viewer harfang-splat-viewer)
set(output_dir "${CMAKE_CURRENT_BINARY_DIR}/bin/$<CONFIG>")
set(app_name "HARFANG Splat Viewer")
if(APPLE AND HG_GRAPHIC_API STREQUAL "MTL")
    set(asset_platform osx)
    set(asset_dir "${output_dir}/${app_name}.app/Contents/Resources/assets_compiled")
elseif(WIN32 AND HG_GRAPHIC_API STREQUAL "DX11")
    set(asset_platform windows)
    set(asset_dir "${output_dir}/assets_compiled")
else()
    message(FATAL_ERROR "Use a macOS Metal or Windows Direct3D 11 HARFANG SDK.")
endif()

include(cmake/Assets.cmake)
add_library(viewer_core STATIC src/capture.cpp src/capture.h)
target_include_directories(viewer_core PUBLIC src)
target_link_libraries(viewer_core PUBLIC hg::engine)
add_executable(${viewer} MACOSX_BUNDLE src/main.cpp src/ui.cpp src/ui.h)
target_link_libraries(${viewer} PRIVATE viewer_core)
set_target_properties(${viewer} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${output_dir}")
add_dependencies(${viewer} viewer_assets)

if(APPLE)
    set_target_properties(${viewer} PROPERTIES
        OUTPUT_NAME "${app_name}"
        MACOSX_BUNDLE_BUNDLE_NAME "${app_name}"
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.astrofra.harfang-splat-viewer"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        INSTALL_RPATH "@executable_path/../Frameworks")
    set(license_dir "${app_name}.app/Contents/Resources")
    install(TARGETS ${viewer} BUNDLE DESTINATION . COMPONENT viewer)
    install_cppsdk_dependencies("${app_name}.app/Contents/Frameworks" viewer)
else()
    if(MSVC)
        target_compile_options(${viewer} PRIVATE /utf-8)
    endif()
    set(license_dir ".")
    install(TARGETS ${viewer} RUNTIME DESTINATION . COMPONENT viewer)
    install_cppsdk_dependencies(. viewer)
    install(DIRECTORY "${asset_dir}" DESTINATION . COMPONENT viewer)
endif()
install(FILES LICENSE DESTINATION "${license_dir}" COMPONENT viewer)
install(FILES "${HG_CORE_PACKAGE_PATH}/LICENSE" DESTINATION "${license_dir}"
        RENAME HARFANG-LICENSE.txt COMPONENT viewer OPTIONAL)

# Make the SDK's shared libraries available to build-tree executables on Windows.
function(stage_runtime target)
    if(WIN32)
        foreach(dependency hg::glfw hg::libluadll)
            if(TARGET ${dependency})
                get_target_property(kind ${dependency} TYPE)
                if(kind STREQUAL "SHARED_LIBRARY")
                    add_custom_command(TARGET ${target} POST_BUILD
                        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                            "$<TARGET_FILE:${dependency}>" "$<TARGET_FILE_DIR:${target}>" VERBATIM)
                endif()
            endif()
        endforeach()
    endif()
endfunction()
stage_runtime(${viewer})

include(CTest)
if(BUILD_TESTING)
    add_executable(viewer_tests tests/viewer_tests.cpp)
    target_link_libraries(viewer_tests PRIVATE viewer_core)
    stage_runtime(viewer_tests)
    add_dependencies(viewer_tests viewer_assets)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/truncated.hgs" "HGS2")
    add_test(NAME sdk_and_camera COMMAND viewer_tests "${asset_dir}/samples/plant.hgs"
        "${CMAKE_CURRENT_BINARY_DIR}/truncated.hgs")
    option(VIEWER_GPU_TESTS "Run the windowed Forward smoke test" OFF)
    if(VIEWER_GPU_TESTS)
        add_test(NAME forward_smoke COMMAND ${viewer} --smoke)
        set_tests_properties(forward_smoke PROPERTIES TIMEOUT 45)
    endif()
endif()
