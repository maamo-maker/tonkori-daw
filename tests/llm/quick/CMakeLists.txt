# Groups 214 and 215 (Tonkori LLM) on their own, without the app around them: minutes instead of the best part of an
# hour. The same test files the engine self-test includes. Used by .github/workflows/llm-engine.yml and by hand:
#   cmake -S tests/llm/quick -B build-llm && cmake --build build-llm && find build-llm -name TonkoriLlmTest -type f
cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum macOS version")
project(TonkoriLlmTest VERSION 0.5.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../.. ABSOLUTE)
add_subdirectory(${ROOT}/libs/tracktion_engine/modules/juce ${CMAKE_BINARY_DIR}/juce)
juce_add_binary_data(TonkoriLlmFiles NAMESPACE TonkoriLlmData HEADER_NAME TonkoriLlmData.h
    SOURCES ${ROOT}/resources/llm/models.json ${ROOT}/resources/llm/Apache-2.0.txt)
juce_add_console_app(TonkoriLlmTest PRODUCT_NAME "TonkoriLlmTest")
juce_generate_juce_header(TonkoriLlmTest)
target_sources(TonkoriLlmTest PRIVATE main.cpp
    ${ROOT}/src/llm/DriveUnder.cpp ${ROOT}/src/llm/LlmMachine.cpp ${ROOT}/src/llm/LlmSocket.cpp ${ROOT}/src/llm/LlmHelper.cpp
    ${ROOT}/src/llm/LlmService.cpp ${ROOT}/src/llm/LlmLocal.cpp ${ROOT}/src/llm/LlmCheck.cpp
    ${ROOT}/src/net/Gate.cpp ${ROOT}/src/net/Fetch.cpp)
target_include_directories(TonkoriLlmTest PRIVATE ${ROOT}/src ${ROOT}/tests)
target_compile_definitions(TonkoriLlmTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 TONKORI_SOURCE_DIR="${ROOT}")
# juce_graphics is here for its names, not its use: what clashes with Apple's headers in the app then clashes here too
target_link_libraries(TonkoriLlmTest PRIVATE TonkoriLlmFiles juce::juce_core juce::juce_graphics juce::juce_events juce::juce_data_structures
    juce::juce_cryptography juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
if (APPLE)
    target_link_libraries(TonkoriLlmTest PRIVATE "-framework CoreFoundation" "-framework IOKit")
endif()
