# OpenSplat's Metal code loads default.metallib via NSBundle. Give the worker
# its own bundle so its resources and OpenMP runtime stay independent of HARFANG.
if((CMAKE_OSX_ARCHITECTURES AND NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
        OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
    message(FATAL_ERROR "The full macOS build requires native Apple Silicon (arm64).")
endif()
find_program(trainer_xcrun xcrun REQUIRED)
execute_process(COMMAND "${trainer_xcrun}" -sdk macosx metal --version RESULT_VARIABLE metal
    OUTPUT_QUIET ERROR_QUIET)
if(NOT metal EQUAL 0)
    message(FATAL_ERROR "OpenSplat needs Xcode's Metal compiler. Select Xcode and run xcodebuild -downloadComponent MetalToolchain.")
endif()
find_program(trainer_codesign codesign REQUIRED)
find_program(trainer_otool otool REQUIRED)
find_program(trainer_install_name_tool install_name_tool REQUIRED)
message(STATUS "Bundling OpenSplat with Metal (MPS) for macOS arm64")

trainer_download(OpenMP-LICENSE.txt
    "https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-20.1.8/openmp/LICENSE.TXT"
    fdad1758a9e1f9d5a81e18879b3406772115edc92c24bfa36b70c654f325e8e4)
set(torch "${deps}/libtorch-2.10.0-arm64/libtorch")
if(NOT EXISTS "${torch}/share/cmake/Torch/TorchConfig.cmake")
    trainer_download(libtorch-macos-arm64-2.10.0.zip
        "https://download.pytorch.org/libtorch/cpu/libtorch-macos-arm64-2.10.0.zip"
        13061d97e561235d9e43c132f6dc9b08a60f487a833da53a951614a96d3e7d32)
    file(ARCHIVE_EXTRACT INPUT "${VIEWER_OPENSPLAT_DOWNLOAD_DIR}/libtorch-macos-arm64-2.10.0.zip"
        DESTINATION "${deps}/libtorch-2.10.0-arm64")
endif()
set(cv "${deps}/opencv-4.11.0")
if(NOT EXISTS "${cv}/CMakeLists.txt")
    trainer_download(opencv-4.11.0.tar.gz
        "https://codeload.github.com/opencv/opencv/tar.gz/refs/tags/4.11.0"
        9a7c11f924eff5f8d8070e297b322ee68b9227e003fd600d4b8122198091665f)
    file(ARCHIVE_EXTRACT INPUT "${VIEWER_OPENSPLAT_DOWNLOAD_DIR}/opencv-4.11.0.tar.gz"
        DESTINATION "${deps}")
endif()

# The libomp in the arm64 LibTorch archive targets macOS 14.
set(mac_args "-DCMAKE_MAKE_PROGRAM=${opensplat_ninja}" -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF
    -DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew)
set(cv_prefix "${deps}/opencv-static")
# Static OpenCV keeps optional Homebrew backends out of the signed app.
ExternalProject_Add(opensplat_opencv
    SOURCE_DIR "${cv}" BINARY_DIR "${deps}/opencv-build"
    CMAKE_GENERATOR Ninja
    CMAKE_ARGS ${mac_args} "-DCMAKE_INSTALL_PREFIX=${cv_prefix}"
        -DBUILD_SHARED_LIBS=OFF -DBUILD_LIST=core,imgproc,imgcodecs,highgui
        -DBUILD_TESTS=OFF -DBUILD_PERF_TESTS=OFF -DBUILD_EXAMPLES=OFF
        -DBUILD_opencv_apps=OFF -DBUILD_opencv_videoio=OFF -DBUILD_JAVA=OFF
        -DBUILD_ZLIB=ON -DBUILD_JPEG=ON -DBUILD_PNG=ON -DBUILD_WEBP=ON
        -DWITH_TIFF=OFF -DWITH_OPENEXR=OFF -DWITH_OPENJPEG=OFF -DWITH_JASPER=OFF
        -DWITH_FFMPEG=OFF -DWITH_GSTREAMER=OFF -DWITH_AVFOUNDATION=OFF
        -DWITH_ITT=OFF -DWITH_IPP=OFF -DWITH_EIGEN=OFF -DWITH_OPENCL=OFF
        -DWITH_LAPACK=OFF -DWITH_CAROTENE=OFF -DWITH_KLEIDICV=OFF -DWITH_ADE=OFF
    BUILD_COMMAND "${CMAKE_COMMAND}" --build . --parallel "${VIEWER_OPENSPLAT_JOBS}"
    INSTALL_COMMAND "${CMAKE_COMMAND}" --install .)

ExternalProject_Add(opensplat_build
    ${fetch} DEPENDS opensplat_opencv
    SOURCE_DIR "${source}" BINARY_DIR "${binary}"
    CMAKE_GENERATOR Ninja
    CMAKE_ARGS ${mac_args} "-DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>"
        -DGPU_RUNTIME=MPS "-DCMAKE_PREFIX_PATH=${torch}" "-DTorch_DIR=${torch}/share/cmake/Torch"
        "-DOpenCV_DIR=${cv_prefix}/lib/cmake/opencv4"
        -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON "-DCMAKE_INSTALL_RPATH=@executable_path/../Frameworks"
    # Named targets make an upstream CPU fallback a build error.
    BUILD_COMMAND "${CMAKE_COMMAND}" --build . --parallel "${VIEWER_OPENSPLAT_JOBS}"
        --target opensplat gsplat_metal
    BUILD_ALWAYS TRUE BUILD_BYPRODUCTS "${binary}/opensplat" "${binary}/default.metallib"
    INSTALL_COMMAND "")

set(worker "${reducer_dir}/OpenSplat.app")
set(notices "${notice_dir}/OpenSplat")
set(stager "${CMAKE_CURRENT_LIST_DIR}/StageOpenSplatMac.cmake")
add_custom_command(OUTPUT "${worker}/Contents/_CodeSignature/CodeResources"
    COMMAND "${CMAKE_COMMAND}" "-Dbinary=${binary}" "-Dsource=${source}" "-Dworker=${worker}"
        "-Dnotices=${notices}" "-Dcv=${cv}" "-Dtorch=${torch}"
        "-Ddownloads=${VIEWER_OPENSPLAT_DOWNLOAD_DIR}" "-Dcodesign=${trainer_codesign}"
        "-Dotool=${trainer_otool}" "-Dinstall_name_tool=${trainer_install_name_tool}" -P "${stager}"
    DEPENDS opensplat_build "${binary}/opensplat" "${binary}/default.metallib"
        "${stager}" "${CMAKE_CURRENT_LIST_DIR}/StageOpenSplat.cmake"
        "${CMAKE_CURRENT_LIST_DIR}/OpenSplat.plist" "${CMAKE_CURRENT_LIST_DIR}/../specifications/OPENSPLAT.md"
    COMMENT "Embedding and signing the OpenSplat Metal helper" VERBATIM)
add_custom_target(viewer_opensplat DEPENDS "${worker}/Contents/_CodeSignature/CodeResources")
# install(TARGETS ... BUNDLE) already copies the complete .app tree.
