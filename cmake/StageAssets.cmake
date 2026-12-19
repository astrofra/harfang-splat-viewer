# Stage only runtime products. A missing compiler output must fail the build.
foreach(product IN LISTS products)
    get_filename_component(folder "${product}" DIRECTORY)
    file(MAKE_DIRECTORY "${destination}/${folder}")
    file(COPY_FILE "${compiled}/${product}" "${destination}/${product}")
endforeach()
