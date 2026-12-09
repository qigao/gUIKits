cmake_minimum_required(VERSION 3.24)

execute_process(
    COMMAND "${CMAKE_COMMAND}"
        -S "${CMAKE_CURRENT_LIST_DIR}"
        -B "${NED_LSP_BUILD_ROOT}/build"
        -G Ninja
        "-DCMAKE_C_COMPILER=$ENV{CC}"
        "-DCMAKE_CXX_COMPILER=$ENV{CXX}"
        -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_INSTALL_LIBDIR=lib
        "-DCMAKE_INSTALL_PREFIX=${NED_LSP_BUILD_ROOT}/sdk"
    COMMAND_ERROR_IS_FATAL ANY
)

execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${NED_LSP_BUILD_ROOT}/build" --target install
    COMMAND_ERROR_IS_FATAL ANY
)
