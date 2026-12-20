cmake_minimum_required(VERSION 3.26)

# Use an empty, movable install tree. The working directory contains no SDK DLLs or shaders.
string(RANDOM LENGTH 10 suffix)
set(scratch "${build}/install-test-${suffix}")
set(package "${scratch}/Viewer installé")
execute_process(COMMAND "${CMAKE_COMMAND}" --install "${build}" --config "${config}"
    --component viewer --prefix "${scratch}/stage" COMMAND_ERROR_IS_FATAL ANY)
file(RENAME "${scratch}/stage" "${package}")
if(APPLE)
    set(exe "${package}/${name}.app/Contents/MacOS/${name}")
    set(resources "${package}/${name}.app/Contents/Resources")
    set(helper "${package}/${name}.app/Contents/Helpers/gauss_simplify")
    set(openmp "${package}/${name}.app/Contents/Helpers/libomp.dylib")
    execute_process(COMMAND /usr/bin/plutil -extract CFBundleIconFile raw
        "${package}/${name}.app/Contents/Info.plist"
        OUTPUT_VARIABLE icon OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND /usr/bin/iconutil --convert iconset --output "${scratch}/test.iconset"
        "${resources}/${icon}" COMMAND_ERROR_IS_FATAL ANY)
    foreach(size 16 32 128 256 512)
        foreach(suffix "" "@2x")
            if(NOT EXISTS "${scratch}/test.iconset/icon_${size}x${size}${suffix}.png")
                message(FATAL_ERROR "Missing app icon size: ${size}x${size}${suffix}")
            endif()
        endforeach()
    endforeach()
else()
    set(exe "${package}/${name}")
    set(resources "${package}")
    set(helper "${package}/tools/gauss_simplify.exe")
    file(GLOB openmp "${package}/tools/vcomp*.dll")
    if(trainer)
        foreach(required tools/opensplat/opensplat.exe tools/opensplat/torch_cuda.dll
                tools/opensplat/opencv_world4110.dll tools/opensplat/cudart64_13.dll
                licenses/OpenSplat/OpenSplat-LICENSE.txt licenses/OpenSplat/LibTorch-LICENSE.txt
                licenses/OpenSplat/OpenCV-LICENSE.txt licenses/OpenSplat/CUDA-EULA.txt)
            if(NOT EXISTS "${package}/${required}")
                message(FATAL_ERROR "Missing installed trainer file: ${required}")
            endif()
        endforeach()
        # Exercise the viewer's resolver from the relocated app, with no developer paths.
        file(COPY_FILE "${probe}" "${package}/probe.exe")
        execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=VIEWER_OPENSPLAT
            "PATH=$ENV{SystemRoot}/System32" "${package}/probe.exe" --check-bundled
            WORKING_DIRECTORY "${scratch}" TIMEOUT 75 COMMAND_ERROR_IS_FATAL ANY)
    endif()
    foreach(dll IN LISTS dlls)
        if(NOT EXISTS "${package}/${dll}")
            message(FATAL_ERROR "Missing installed SDK dependency: ${dll}")
        endif()
    endforeach()
endif()
if(NOT EXISTS "${helper}" OR NOT openmp OR NOT EXISTS "${resources}/licenses/GaussSimplify-LICENSE")
    message(FATAL_ERROR "Missing packaged GaussSimplify executable, runtime or license.")
endif()
foreach(library IN LISTS openmp)
    if(NOT EXISTS "${library}")
        message(FATAL_ERROR "Missing OpenMP runtime: ${library}")
    endif()
endforeach()
foreach(product IN LISTS products)
    if(NOT EXISTS "${resources}/assets_compiled/${product}")
        message(FATAL_ERROR "Missing installed asset: ${product}")
    endif()
endforeach()
if(gpu)
    set(sample "${scratch}/Plante en été.HGS")
    file(COPY_FILE "${resources}/assets_compiled/samples/plant.hgs" "${sample}")
    set(arguments --smoke-reduce "${sample}")
else()
    set(arguments --help)
endif()
execute_process(COMMAND "${exe}" ${arguments} WORKING_DIRECTORY "${scratch}"
    TIMEOUT 45 COMMAND_ERROR_IS_FATAL ANY)
if(gpu)
    file(WRITE "${scratch}/snapshot.json" [=[
        {"input":"Plante en été.HGS","output_dir":"Rendu installé","width":320,"height":240,
         "shots":[{"name":"range","mode":"depth"}]}
    ]=])
    execute_process(COMMAND "${exe}" --render "${scratch}/snapshot.json" WORKING_DIRECTORY "${package}"
        OUTPUT_VARIABLE report ENCODING UTF-8 TIMEOUT 45 COMMAND_ERROR_IS_FATAL ANY)
    string(JSON manifest GET "${report}" manifest)
    file(READ "${manifest}" details)
    string(JSON visible GET "${details}" frames range 0 foreground_pixels)
    if(visible LESS 100 OR NOT EXISTS "${scratch}/Rendu installé/range.png")
        message(FATAL_ERROR "Installed viewer did not render the depth pass.")
    endif()
endif()
file(REMOVE_RECURSE "${scratch}")
