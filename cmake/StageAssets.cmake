# Stage only runtime products. A missing compiler output must fail the build.
foreach(product IN LISTS products)
    get_filename_component(folder "${product}" DIRECTORY)
    file(MAKE_DIRECTORY "${destination}/${folder}")
    set(source "${product}")
    if(product MATCHES "^core/debug_[a-z]+/(.*)$" AND NOT product MATCHES "/project.sc$")
        # Only the projection kernel differs between diagnostic renderers.
        string(REGEX REPLACE "^core/debug_[a-z]+/" "core/gaussian_splatting/" source "${product}")
    endif()
    file(COPY_FILE "${compiled}/${source}" "${destination}/${product}")
endforeach()
