install(FILES documentation/Splat-Workbench.pdf documentation/Splat-Workbench.md
    DESTINATION documentation COMPONENT viewer)

# Each executable needs its own local runtime on PCs without Visual Studio.
if(MSVC)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
    include(InstallRequiredSystemLibraries)
    set(runtime_dirs . tools)
    if(VIEWER_BUNDLE_OPENSPLAT)
        list(APPEND runtime_dirs tools/opensplat)
    endif()
    foreach(dir IN LISTS runtime_dirs)
        install(FILES ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} DESTINATION "${dir}" COMPONENT viewer)
    endforeach()
endif()

configure_file("${CMAKE_CURRENT_LIST_DIR}/install.iss.in" install.iss @ONLY)
add_custom_target(installer
    COMMAND python "${CMAKE_CURRENT_LIST_DIR}/make_installer.py" "${CMAKE_COMMAND}"
        "${CMAKE_CURRENT_BINARY_DIR}" "$<CONFIG>" "$<BOOL:${VIEWER_BUNDLE_OPENSPLAT}>"
    DEPENDS ${viewer}
    COMMENT "Packaging Splat Workbench with Inno Setup" VERBATIM)
