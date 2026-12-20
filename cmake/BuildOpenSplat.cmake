cmake_minimum_required(VERSION 3.26)
# This process inherits the x64 MSVC developer environment from the viewer build.
# nvcc may need an older host toolset than the HARFANG SDK.
if(msvc)
    file(TO_NATIVE_PATH "${msvc}" vc)
    set(ENV{PATH} "${vc}\\bin\\Hostx64\\x64;$ENV{PATH}")
    set(ENV{INCLUDE} "${vc}\\include;$ENV{INCLUDE}")
    set(ENV{LIB} "${vc}\\lib\\x64;$ENV{LIB}")
    set(ENV{VCToolsInstallDir} "${vc}\\")
endif()
set(ENV{CL} "$ENV{CL} /bigobj /Zc:__cplusplus /utf-8 /D_CRT_SECURE_NO_WARNINGS")
set(ENV{NVCC_PREPEND_FLAGS} "--use-local-env $ENV{NVCC_PREPEND_FLAGS}")
string(REGEX REPLACE "^([0-9]+)([0-9])$" "\\1.\\2" capability "${arch}")
set(ENV{TORCH_CUDA_ARCH_LIST} "${capability}")
if(configure)
    execute_process(COMMAND "${CMAKE_COMMAND}" -S "${source}" -B . -G Ninja
        "-DCMAKE_MAKE_PROGRAM=${ninja}" -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5
        -DGPU_RUNTIME=CUDA "-DCUDAToolkit_ROOT=${cuda}" "-DCMAKE_CUDA_ARCHITECTURES=${arch}"
        "-DCMAKE_PREFIX_PATH=${torch}" "-DOPENCV_DIR=${cv}" "-DOpenCV_DIR=${cv}/x64/vc16/lib"
        COMMAND_ERROR_IS_FATAL ANY)
else()
    execute_process(COMMAND "${CMAKE_COMMAND}" --build . --target opensplat --parallel "${jobs}"
        COMMAND_ERROR_IS_FATAL ANY)
endif()
