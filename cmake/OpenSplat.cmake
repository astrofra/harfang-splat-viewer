# Keep Torch, OpenCV, GPU dependencies and the trainer's C++ standard out of viewer_core.
include(ExternalProject)
find_program(opensplat_ninja ninja REQUIRED)
set(VIEWER_OPENSPLAT_SOURCE_DIR "" CACHE PATH "Local OpenSplat sources instead of the pinned Git checkout")
set(VIEWER_OPENSPLAT_DOWNLOAD_DIR "${CMAKE_BINARY_DIR}/downloads" CACHE PATH "Cache for trainer dependency archives")
set(VIEWER_OPENSPLAT_JOBS 3 CACHE STRING "Maximum parallel OpenSplat compiler jobs")
set(deps "${CMAKE_BINARY_DIR}/_deps")
set(source "${VIEWER_OPENSPLAT_SOURCE_DIR}")
set(fetch)
if(NOT source)
    set(source "${deps}/opensplat-src")
    set(fetch GIT_REPOSITORY https://github.com/WebODM/OpenSplat.git
        GIT_TAG 2b90bb46088b9a7e3ca298e5ea64193f9b48c1a4
        GIT_SUBMODULES "" UPDATE_DISCONNECTED TRUE)
endif()
set(binary "${deps}/opensplat-build")
file(MAKE_DIRECTORY "${VIEWER_OPENSPLAT_DOWNLOAD_DIR}")
function(trainer_download file url sha)
    file(DOWNLOAD "${url}" "${VIEWER_OPENSPLAT_DOWNLOAD_DIR}/${file}"
        EXPECTED_HASH SHA256=${sha} TLS_VERIFY ON SHOW_PROGRESS)
endfunction()
trainer_download(libtorch-2.10.0-LICENSE.txt
    "https://raw.githubusercontent.com/pytorch/pytorch/449b1768410104d3ed79d3bcfe4ba1d65c7f22c0/LICENSE"
    bd018feef8825e88181c84eb7e3aa4eafb8f08a20d9fd6ef948569610c4a3e43)
if(APPLE)
    include("${CMAKE_CURRENT_LIST_DIR}/OpenSplatMac.cmake")
    return()
endif()
if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "The bundled CUDA trainer requires Windows x64 and MSVC.")
endif()
find_package(CUDAToolkit 13.0 REQUIRED)
get_filename_component(cuda_dir "${CUDAToolkit_BIN_DIR}" DIRECTORY)
set(VIEWER_OPENSPLAT_ARCH "" CACHE STRING "CUDA compute capability without a dot (default: first NVIDIA GPU)")
set(VIEWER_OPENSPLAT_MSVC_DIR "" CACHE PATH "Optional CUDA-compatible VC/Tools/MSVC/<version> directory")
if(VIEWER_OPENSPLAT_MSVC_DIR AND NOT EXISTS "${VIEWER_OPENSPLAT_MSVC_DIR}/bin/Hostx64/x64/cl.exe")
    message(FATAL_ERROR "Invalid VIEWER_OPENSPLAT_MSVC_DIR: ${VIEWER_OPENSPLAT_MSVC_DIR}")
endif()
set(arch "${VIEWER_OPENSPLAT_ARCH}")
if(NOT arch)
    execute_process(COMMAND nvidia-smi --query-gpu=compute_cap --format=csv,noheader
        OUTPUT_VARIABLE cards ERROR_QUIET)
    string(REGEX MATCH "^[0-9]+\\.[0-9]" arch "${cards}")
    string(REPLACE "." "" arch "${arch}")
endif()
if(NOT arch MATCHES "^[0-9][0-9][0-9]?$")
    message(FATAL_ERROR "Set VIEWER_OPENSPLAT_ARCH to the target compute capability, for example 89.")
endif()
message(STATUS "Bundling OpenSplat with CUDA sm_${arch}")

set(torch "${deps}/libtorch-2.10.0-cu130/libtorch")
if(NOT EXISTS "${torch}/share/cmake/Torch/TorchConfig.cmake")
    message(STATUS "Preparing LibTorch 2.10.0 for CUDA 13.0")
    trainer_download(libtorch-cu130.zip
        "https://download.pytorch.org/libtorch/cu130/libtorch-win-shared-with-deps-2.10.0%2Bcu130.zip"
        6b7c7a2301556764f1681e764993490b42bda2624ecb1e1f464e0507ad4a21f2)
    file(ARCHIVE_EXTRACT INPUT "${VIEWER_OPENSPLAT_DOWNLOAD_DIR}/libtorch-cu130.zip"
        DESTINATION "${deps}/libtorch-2.10.0-cu130")
endif()
set(cv "${deps}/opencv-4.11.0/opencv/build")
if(NOT EXISTS "${cv}/x64/vc16/lib/OpenCVConfig.cmake")
    message(STATUS "Preparing OpenCV 4.11.0")
    trainer_download(opencv-4.11.0-windows.exe
        "https://github.com/opencv/opencv/releases/download/4.11.0/opencv-4.11.0-windows.exe"
        7c9d1c0b70db1b1952cc815252fced9a07f51267563cf3eaa1674d734c49b8e4)
    file(ARCHIVE_EXTRACT INPUT "${VIEWER_OPENSPLAT_DOWNLOAD_DIR}/opencv-4.11.0-windows.exe"
        DESTINATION "${deps}/opencv-4.11.0" PATTERNS "opencv/build/*")
endif()

set(launcher "${CMAKE_COMMAND}" "-Dmsvc=${VIEWER_OPENSPLAT_MSVC_DIR}"
    "-Darch=${arch}" "-Dninja=${opensplat_ninja}" "-Dcuda=${cuda_dir}"
    "-Dtorch=${torch}" "-Dcv=${cv}" "-Djobs=${VIEWER_OPENSPLAT_JOBS}" "-Dsource=${source}")
ExternalProject_Add(opensplat_build
    ${fetch}
    SOURCE_DIR "${source}" BINARY_DIR "${binary}"
    CONFIGURE_COMMAND ${launcher} -Dconfigure=ON -P "${CMAKE_CURRENT_LIST_DIR}/BuildOpenSplat.cmake"
    BUILD_COMMAND ${launcher} -P "${CMAKE_CURRENT_LIST_DIR}/BuildOpenSplat.cmake"
    BUILD_ALWAYS TRUE BUILD_BYPRODUCTS "${binary}/opensplat.exe"
    INSTALL_COMMAND "")

set(runtime "${output_dir}/tools/opensplat")
# Include dynamically loaded CUDA kernels. Skip the NVPerf profiling host.
file(GLOB trainer_libs RELATIVE "${torch}/lib" "${torch}/lib/*.dll")
list(REMOVE_ITEM trainer_libs nvperf_host.dll)
list(APPEND trainer_libs opencv_world4110.dll opensplat.exe)
list(TRANSFORM trainer_libs PREPEND "${runtime}/")
set(notices "${output_dir}/licenses/OpenSplat")
add_custom_target(viewer_opensplat
    COMMAND "${CMAKE_COMMAND}" "-Dbinary=${binary}" "-Dsource=${source}"
        "-Druntime=${runtime}" "-Dnotices=${notices}" "-Dcv=${cv}" "-Dtorch=${torch}"
        "-Dcuda=${cuda_dir}" "-Ddownloads=${VIEWER_OPENSPLAT_DOWNLOAD_DIR}"
        -P "${CMAKE_CURRENT_LIST_DIR}/StageOpenSplat.cmake"
    COMMENT "Staging the OpenSplat executable, CUDA runtime and notices" VERBATIM)
add_dependencies(viewer_opensplat opensplat_build)
install(FILES ${trainer_libs} DESTINATION tools/opensplat COMPONENT viewer)
install(DIRECTORY "${notices}" DESTINATION licenses COMPONENT viewer)
