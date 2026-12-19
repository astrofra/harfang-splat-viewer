# The C++17/OpenMP helper remains a separate executable. Use only its installed distribution.
set(reducer_name "gauss_simplify${CMAKE_EXECUTABLE_SUFFIX}")
set(reducer_files "${tools}/${reducer_name}")
if(APPLE)
    set(reducer_dir "${output_dir}/${app_name}.app/Contents/Helpers")
    set(notice_dir "${output_dir}/${app_name}.app/Contents/Resources/licenses")
    list(APPEND reducer_files "${tools}/libomp.dylib")
else()
    set(reducer_dir "${output_dir}/tools")
    set(notice_dir "${output_dir}/licenses")
    file(GLOB openmp CONFIGURE_DEPENDS "${tools}/vcomp*.dll")
    if(NOT openmp)
        message(FATAL_ERROR "Missing the MSVC OpenMP runtime in ${tools}. Install assetc with GaussSimplify enabled.")
    endif()
    list(APPEND reducer_files ${openmp})
    install(FILES ${reducer_files} DESTINATION tools COMPONENT viewer)
    install(DIRECTORY "${tools}/licenses" DESTINATION . COMPONENT viewer)
endif()
foreach(input IN ITEMS ${reducer_files} "${tools}/licenses/GaussSimplify-LICENSE")
    if(NOT EXISTS "${input}")
        message(FATAL_ERROR "Missing ${input}. Install assetc with HG_BUILD_GAUSS_SIMPLIFY=ON.")
    endif()
endforeach()
add_custom_target(viewer_reducer
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${reducer_dir}" "${notice_dir}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${reducer_files} "${reducer_dir}"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory_if_different "${tools}/licenses" "${notice_dir}"
    COMMENT "Staging GaussSimplify, OpenMP and notices" VERBATIM)
