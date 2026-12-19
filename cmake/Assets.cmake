# Only the installed toolchain and the published shader package are inputs.
get_filename_component(assetc_dir "${HG_ASSETC_PATH}" DIRECTORY)
set(tools "${assetc_dir}/toolchains/host-${HG_HOST_PREFIX}-target-${HG_TARGET_PREFIX}")
set(compilers "${HG_ASSETC_PATH}" "${tools}/shaderc${CMAKE_EXECUTABLE_SUFFIX}" "${tools}/gsplatc${CMAKE_EXECUTABLE_SUFFIX}")
foreach(executable IN LISTS compilers)
    if(NOT EXISTS "${executable}")
        message(FATAL_ERROR "Missing ${executable}. Set HG_ASSETC_PATH to assetc in a complete tool distribution.")
    endif()
endforeach()

set(core "${HG_CORE_PACKAGE_PATH}/core")
set(stage "${CMAKE_CURRENT_BINARY_DIR}/asset_input")
file(GLOB shader_files CONFIGURE_DEPENDS
    "${core}/gaussian_splatting/*" "${core}/shader/*.sh" "${core}/shader/imgui_*")
foreach(file gaussian_splatting/project.sc shader/imgui_vs.sc shader/imgui_image_fs.sc)
    if(NOT EXISTS "${core}/${file}")
        message(FATAL_ERROR "Missing ${core}/${file}. Check HG_CORE_PACKAGE_PATH.")
    endif()
endforeach()
foreach(file IN LISTS shader_files)
    file(RELATIVE_PATH rel "${HG_CORE_PACKAGE_PATH}" "${file}")
    configure_file("${file}" "${stage}/${rel}" COPYONLY)
endforeach()
file(GLOB_RECURSE app_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/*")
foreach(file IN LISTS app_files)
    file(RELATIVE_PATH rel "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${file}")
    configure_file("${file}" "${stage}/${rel}" COPYONLY)
endforeach()

# Keep assetc's incremental database and metadata out of the application bundle.
set(compiled "${CMAKE_CURRENT_BINARY_DIR}/compiled/$<CONFIG>")
set(products samples/plant.hgs fonts/Roboto-Regular.ttf fonts/Roboto-LICENSE.txt NOTICE.txt
    core/shader/imgui.vsb core/shader/imgui.fsb core/shader/imgui_image.vsb core/shader/imgui_image.fsb
    core/gaussian_splatting/splat.vsb core/gaussian_splatting/splat.fsb
    core/gaussian_splatting/points.vsb core/gaussian_splatting/points.fsb)
foreach(name clear project radix_histogram radix_prefix radix_scatter sort_local gather)
    list(APPEND products "core/gaussian_splatting/${name}.sc")
endforeach()
include("${CMAKE_CURRENT_LIST_DIR}/DiagnosticShaders.cmake")
list(TRANSFORM products PREPEND "${asset_dir}/" OUTPUT_VARIABLE outputs)
set(stage_script "${CMAKE_CURRENT_LIST_DIR}/StageAssets.cmake")
add_custom_command(OUTPUT ${outputs}
    COMMAND "${HG_ASSETC_PATH}" -api "${HG_GRAPHIC_API}" -platform "${asset_platform}" "${stage}" "${compiled}"
    COMMAND "${CMAKE_COMMAND}" "-Dcompiled=${compiled}" "-Ddestination=${asset_dir}"
        "-Dproducts=${products}" -P "${stage_script}"
    DEPENDS ${compilers} ${shader_files} ${app_files} "${CMAKE_CURRENT_LIST_FILE}" "${stage_script}"
    COMMENT "Compiling HARFANG shaders, UI assets and Houseplant" VERBATIM)
add_custom_target(viewer_assets DEPENDS ${outputs})
