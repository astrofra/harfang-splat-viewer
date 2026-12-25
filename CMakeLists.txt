cmake_minimum_required(VERSION 3.26)
project(splat_workbench VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build configuration" FORCE)
endif()

set(HG_DIST "${CMAKE_CURRENT_SOURCE_DIR}/../install" CACHE PATH "HARFANG distribution root")
set(HG_CPPSDK_PATH "" CACHE PATH "Override the installed HARFANG C++ SDK")
set(HG_CORE_PACKAGE_PATH "" CACHE PATH "Override the matching HARFANG core package")
set(HG_ASSETC_PATH "" CACHE FILEPATH "Override the installed assetc executable")
if(NOT HG_CPPSDK_PATH)
    set(HG_CPPSDK_PATH "${HG_DIST}/cppsdk")
endif()
if(NOT HG_CORE_PACKAGE_PATH)
    set(HG_CORE_PACKAGE_PATH "${HG_DIST}/core-package")
endif()
if(NOT HG_ASSETC_PATH)
    set(HG_ASSETC_PATH "${HG_DIST}/assetc/assetc${CMAKE_EXECUTABLE_SUFFIX}")
endif()

foreach(file cmake/harfangConfig.cmake cmake/cppsdkTargets.cmake
             include/engine/scene_gaussian_splat.h include/extern/imgui/imgui.h include/extern/json/json.hpp)
    if(NOT EXISTS "${HG_CPPSDK_PATH}/${file}")
        message(FATAL_ERROR "Missing ${file} in ${HG_CPPSDK_PATH}. Set HG_CPPSDK_PATH to a complete installed SDK.")
    endif()
endforeach()
find_package(Threads REQUIRED)
# Avoid reusing a cached package from a different SDK installation.
set(harfang_DIR "${HG_CPPSDK_PATH}/cmake")
find_package(harfang 3.5.0 CONFIG REQUIRED COMPONENTS cppsdk PATHS "${HG_CPPSDK_PATH}" NO_DEFAULT_PATH)
message(STATUS "HARFANG ${HG_VERSION} (${HG_GRAPHIC_API}) from ${harfang_DIR}")

set(viewer splat-workbench)
set(output_dir "${CMAKE_CURRENT_BINARY_DIR}/bin/$<CONFIG>")
set(app_name "Splat Workbench")
if(APPLE AND HG_GRAPHIC_API STREQUAL "MTL")
    set(asset_platform osx)
    set(asset_dir "${output_dir}/${app_name}.app/Contents/Resources/assets_compiled")
elseif(WIN32 AND HG_GRAPHIC_API STREQUAL "DX11")
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT HG_TARGET_PREFIX STREQUAL "windows-x64")
        message(FATAL_ERROR "The Windows viewer needs a Windows x64 DX11 SDK and a 64-bit toolchain.")
    endif()
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
    if(MSVC)
        add_compile_options(/utf-8)
    endif()
    set(asset_platform windows)
    set(asset_dir "${output_dir}/assets_compiled")
else()
    message(FATAL_ERROR "Use a macOS Metal or Windows Direct3D 11 HARFANG SDK.")
endif()

include(cmake/Assets.cmake)
include(cmake/Reducer.cmake)
option(VIEWER_BUNDLE_OPENSPLAT "Build and install OpenSplat with CUDA on Windows or Metal on Apple Silicon" OFF)
if(VIEWER_BUNDLE_OPENSPLAT)
    include(cmake/OpenSplat.cmake)
endif()
add_library(viewer_core STATIC src/capture.cpp src/capture.h src/navigation.cpp src/navigation.h
    src/opensplat.cpp src/opensplat.h src/trainer_process.cpp src/trainer_process.h
    src/training_files.cpp src/training_files.h src/training_project.cpp
    src/document.cpp src/document.h src/reducer.cpp src/reducer.h src/splat_io.cpp src/splat_io.h
    src/work_directory.cpp src/work_directory.h src/display.cpp src/display.h
    src/render_job.cpp src/render_job.h)
target_include_directories(viewer_core PUBLIC src)
target_link_libraries(viewer_core PUBLIC hg::engine Threads::Threads)
set(VIEWER_OPENSPLAT_DEFAULT "" CACHE FILEPATH "Optional local trainer fallback after VIEWER_OPENSPLAT and PATH")
if(VIEWER_OPENSPLAT_DEFAULT AND NOT VIEWER_BUNDLE_OPENSPLAT)
    target_compile_definitions(viewer_core PRIVATE VIEWER_OPENSPLAT_DEFAULT="${VIEWER_OPENSPLAT_DEFAULT}")
endif()
add_executable(${viewer} MACOSX_BUNDLE src/main.cpp src/ui.cpp src/ui.h src/batch.cpp src/video.cpp src/video.h
    src/train_job.cpp src/train_job.h src/train_quality.cpp)
target_link_libraries(${viewer} PRIVATE viewer_core)
set_target_properties(${viewer} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${output_dir}")
add_dependencies(${viewer} viewer_assets viewer_reducer)
set(training_files
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/sfm.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/documentation/Splat-Workbench.md"
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/train.schema.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/train-images.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/train-project.json")
if(APPLE)
    set_source_files_properties(${training_files} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/training)
    target_sources(${viewer} PRIVATE ${training_files})
else()
    add_custom_target(viewer_training_files
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${output_dir}/training"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${training_files} "${output_dir}/training"
        VERBATIM)
    add_dependencies(${viewer} viewer_training_files)
    install(FILES ${training_files} DESTINATION training COMPONENT viewer)
endif()
if(VIEWER_BUNDLE_OPENSPLAT)
    add_dependencies(${viewer} viewer_opensplat)
endif()

if(APPLE)
    set(icon "${CMAKE_CURRENT_BINARY_DIR}/splat-workbench.icns")
    set(artwork "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icon/splat-workbench-v4-1024.png")
    add_custom_command(OUTPUT "${icon}"
        COMMAND "${CMAKE_COMMAND}" "-Dsource=${artwork}" "-Doutput=${icon}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/MakeMacIcon.cmake"
        DEPENDS "${artwork}" cmake/MakeMacIcon.cmake
        COMMENT "Building the macOS app icon" VERBATIM)
    set_source_files_properties("${icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(${viewer} PRIVATE "${icon}")
    set_target_properties(${viewer} PROPERTIES
        OUTPUT_NAME "${app_name}"
        MACOSX_BUNDLE_BUNDLE_NAME "${app_name}"
        MACOSX_BUNDLE_ICON_FILE "splat-workbench.icns"
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.astrofra.harfang-splat-viewer"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        INSTALL_RPATH "@executable_path/../Frameworks")
    set(license_dir "${app_name}.app/Contents/Resources")
    install(TARGETS ${viewer} BUNDLE DESTINATION . COMPONENT viewer)
    install_cppsdk_dependencies("${app_name}.app/Contents/Frameworks" viewer)
else()
    enable_language(RC)
    target_sources(${viewer} PRIVATE packaging/windows/viewer.rc)
    target_include_directories(${viewer} PRIVATE packaging/icon)
    set_property(SOURCE packaging/windows/viewer.rc PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icon/splat-workbench.ico")
    set_target_properties(${viewer} PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_libraries(${viewer} PRIVATE shell32 user32)
    if(MSVC)
        target_sources(${viewer} PRIVATE packaging/windows/viewer.manifest)
    elseif(MINGW)
        target_link_options(${viewer} PRIVATE -municode)
    endif()
    set(license_dir ".")
    install(TARGETS ${viewer} RUNTIME DESTINATION . COMPONENT viewer)
    install_cppsdk_dependencies(. viewer)
    install(DIRECTORY "${asset_dir}" DESTINATION . COMPONENT viewer)
endif()
install(FILES LICENSE DESTINATION "${license_dir}" COMPONENT viewer)
install(FILES "${HG_CORE_PACKAGE_PATH}/LICENSE" DESTINATION "${license_dir}"
        RENAME HARFANG-LICENSE.txt COMPONENT viewer OPTIONAL)

# Stage each SDK DLL once, including when tests and the viewer build in parallel.
set(runtime_files)
if(WIN32)
    set(runtime_commands)
    foreach(dependency hg::glfw hg::libluadll)
        if(TARGET ${dependency})
            get_target_property(kind ${dependency} TYPE)
            if(kind STREQUAL "SHARED_LIBRARY")
                list(APPEND runtime_files "$<TARGET_FILE_NAME:${dependency}>")
                list(APPEND runtime_commands COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "$<TARGET_FILE:${dependency}>" "${output_dir}")
            endif()
        endif()
    endforeach()
    add_custom_target(viewer_runtime
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${output_dir}" ${runtime_commands} VERBATIM)
    add_dependencies(viewer_core viewer_runtime)
    include(packaging/windows/Installer.cmake)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(train_smoke EXCLUDE_FROM_ALL tests/train_smoke.cpp)
    target_link_libraries(train_smoke PRIVATE viewer_core)
    if(VIEWER_BUNDLE_OPENSPLAT)
        add_dependencies(train_smoke viewer_opensplat)
    endif()
    set_target_properties(train_smoke PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${output_dir}")
    add_executable(training_tests tests/training_tests.cpp)
    target_link_libraries(training_tests PRIVATE viewer_core)
    add_dependencies(training_tests viewer_assets)
    set_target_properties(training_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${output_dir}")
    add_test(NAME training COMMAND training_tests "${asset_dir}/samples/plant.hgs")
    set_tests_properties(training PROPERTIES TIMEOUT 60)
    add_executable(viewer_tests tests/viewer_tests.cpp)
    target_link_libraries(viewer_tests PRIVATE viewer_core)
    add_dependencies(viewer_tests viewer_assets)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/truncated.hgs" "HGS2")
    add_test(NAME sdk_and_camera COMMAND viewer_tests "${asset_dir}/samples/plant.hgs"
        "${CMAKE_CURRENT_BINARY_DIR}/truncated.hgs")
    add_executable(navigation_tests tests/navigation_tests.cpp)
    target_link_libraries(navigation_tests PRIVATE viewer_core)
    add_executable(optimization_tests tests/optimization_tests.cpp)
    target_link_libraries(optimization_tests PRIVATE viewer_core)
    add_dependencies(optimization_tests viewer_assets viewer_reducer)
    add_test(NAME optimization COMMAND optimization_tests "${reducer_dir}/${reducer_name}"
        "${asset_dir}/samples/plant.hgs" "${CMAKE_CURRENT_SOURCE_DIR}/assets/samples/plant.splat"
        "${CMAKE_CURRENT_BINARY_DIR}/truncated.hgs" "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(optimization PROPERTIES TIMEOUT 90)
    set_target_properties(viewer_tests navigation_tests optimization_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${output_dir}")
    add_test(NAME navigation COMMAND navigation_tests)
    option(VIEWER_GPU_TESTS "Run the windowed Forward smoke test" OFF)
    if(VIEWER_GPU_TESTS)
        add_test(NAME forward_smoke COMMAND ${viewer} --smoke)
        set_tests_properties(forward_smoke PROPERTIES TIMEOUT 45)
    endif()
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(APPLE AND VIEWER_BUNDLE_OPENSPLAT AND NOT Python3_Interpreter_FOUND)
        message(FATAL_ERROR "The installed Metal training test requires Python 3.")
    endif()
    if(Python3_Interpreter_FOUND)
        add_test(NAME render_jobs COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/render_jobs.py"
            "$<TARGET_FILE:${viewer}>" "$<$<BOOL:${VIEWER_GPU_TESTS}>:--gpu>")
        set_tests_properties(render_jobs PROPERTIES TIMEOUT 150 RUN_SERIAL TRUE)
        add_test(NAME train_jobs COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/train_jobs.py"
            "$<TARGET_FILE:${viewer}>" "$<$<BOOL:${VIEWER_BUNDLE_OPENSPLAT}>:--bundled>" "$<$<BOOL:${VIEWER_GPU_TESTS}>:--gpu>")
        set_tests_properties(train_jobs PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
    endif()
    add_test(NAME installed_viewer COMMAND "${CMAKE_COMMAND}"
        "-Dbuild=${CMAKE_CURRENT_BINARY_DIR}" "-Dconfig=$<CONFIG>"
        "-Dname=$<TARGET_FILE_NAME:${viewer}>" "-Dgpu=${VIEWER_GPU_TESTS}"
        "-Ddlls=${runtime_files}" "-Dproducts=${products}"
        "-Dtrainer=${VIEWER_BUNDLE_OPENSPLAT}" "-Dpython=${Python3_EXECUTABLE}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckInstalled.cmake")
    set_tests_properties(installed_viewer PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
endif()
