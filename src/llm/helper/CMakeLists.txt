# Tonkori LLM, the helper program: built by scripts/build-llm-helper.sh, apart from the app's own build. The app never
# links the engine (its tensor library is a second copy of the one the speech library carries).
cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum macOS version")
project(TonkoriLLM LANGUAGES C CXX)

set(LLAMA_DIR "" CACHE PATH "llama.cpp at the commit pinned in deps.lock")
if (NOT EXISTS ${LLAMA_DIR}/tools/server/server.cpp)
    message(FATAL_ERROR "The engine's source is not in LLAMA_DIR (${LLAMA_DIR}): scripts/build-llm-helper.sh fetches it")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(BUILD_SHARED_LIBS OFF)
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# the engine with its server, and without: its tests and examples, its chat page (built or fetched), its peer-to-peer
# tunnel, HTTPS (so nothing can be downloaded), and starting other programs (its tools, its MCP servers, router mode)
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
set(LLAMA_BUILD_IS_DEV OFF)
set(LLAMA_BUILD_COMMON ON)
set(LLAMA_BUILD_TOOLS ON)
set(LLAMA_BUILD_SERVER ON)
set(LLAMA_BUILD_TESTS OFF)
set(LLAMA_BUILD_EXAMPLES OFF)
set(LLAMA_BUILD_APP OFF)
set(LLAMA_BUILD_UI OFF)
set(LLAMA_USE_PREBUILT_UI OFF)
set(LLAMA_CONNECT OFF)
set(LLAMA_OPENSSL OFF)
set(LLAMA_SUBPROCESS OFF)
set(LLAMA_TOOLS_INSTALL OFF)
set(LLAMA_ALL_WARNINGS OFF)
# the tensor library: for any Apple Silicon Mac (not only the one it is built on), the graphics processor's code inside
# the program, no threads library from outside
set(GGML_NATIVE OFF)
set(GGML_OPENMP OFF)
if (APPLE)
    set(GGML_METAL ON)
    set(GGML_METAL_EMBED_LIBRARY ON)
    set(GGML_ACCELERATE ON)
endif()
add_subdirectory(${LLAMA_DIR} ${CMAKE_BINARY_DIR}/engine EXCLUDE_FROM_ALL)

add_executable(tonkori_llm main.cpp)
set_target_properties(tonkori_llm PROPERTIES OUTPUT_NAME "Tonkori LLM" RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/out)
target_link_libraries(tonkori_llm PRIVATE llama-server-impl)
