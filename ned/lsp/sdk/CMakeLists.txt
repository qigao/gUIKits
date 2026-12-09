cmake_minimum_required(VERSION 3.24)
project(ned_lsp_sdk LANGUAGES CXX)

set(BUILD_SHARED_LIBS OFF)
set(LSP_BUILD_EXAMPLES OFF)
set(LSP_INSTALL ON)

include(FetchContent)
FetchContent_Declare(lsp_framework
    URL https://codeload.github.com/leon-bckl/lsp-framework/tar.gz/ded23a93682f7d6085dd428beee7021a8b0e2f40
    URL_HASH SHA512=9713a55e02b8df2b7e362a63edd7bdf85e4fa5810f419d0c3b00ea2496d1bbadec17ebe5d688854be75f4d82fe0b5d9027b24c90824a838656d7cb9715b85c41
    TLS_VERIFY TRUE
)
FetchContent_MakeAvailable(lsp_framework)
