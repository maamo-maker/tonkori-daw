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
    SOURCES ${ROOT}/resources/llm/models.json ${ROOT}/resources/llm/shelves.json ${ROOT}/resources/llm/manuals.json
        ${ROOT}/resources/llm/names.json ${ROOT}/resources/llm/Apache-2.0.txt
        ${ROOT}/tests/llm-exam/world.json ${ROOT}/tests/llm-exam/software.json ${ROOT}/tests/llm-exam/desk.json ${ROOT}/tests/llm-exam/ear.json)
juce_add_console_app(TonkoriLlmTest PRODUCT_NAME "TonkoriLlmTest")
juce_generate_juce_header(TonkoriLlmTest)
set(LLM_SOURCES
    ${ROOT}/src/llm/Awake.cpp ${ROOT}/src/llm/DriveUnder.cpp ${ROOT}/src/llm/LlmMachine.cpp ${ROOT}/src/llm/LlmSocket.cpp ${ROOT}/src/llm/LlmHelper.cpp
    ${ROOT}/src/llm/LlmService.cpp ${ROOT}/src/llm/LlmLocal.cpp ${ROOT}/src/llm/LlmCheck.cpp ${ROOT}/src/llm/LlmBeginning.cpp ${ROOT}/src/llm/Upgrades.cpp
    ${ROOT}/src/llm/library/Reader.cpp ${ROOT}/src/llm/library/Reading.cpp ${ROOT}/src/llm/library/Shelves.cpp
    ${ROOT}/src/llm/library/Books.cpp ${ROOT}/src/llm/library/Notebook.cpp
    ${ROOT}/src/llm/library/Meaning.cpp ${ROOT}/src/llm/library/Librarian.cpp ${ROOT}/src/llm/library/Conversations.cpp
    ${ROOT}/src/llm/exam/Exam.cpp ${ROOT}/src/llm/exam/Sitting.cpp
    ${ROOT}/src/net/Gate.cpp ${ROOT}/src/net/Fetch.cpp)
target_sources(TonkoriLlmTest PRIVATE main.cpp ${LLM_SOURCES})
target_include_directories(TonkoriLlmTest PRIVATE ${ROOT}/src ${ROOT}/tests)
target_compile_definitions(TonkoriLlmTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 TONKORI_SOURCE_DIR="${ROOT}")
# what stops the test on a Mac (an empty optional read, an index past the end) stops it here too, and does not pass by luck
if (NOT APPLE)
    target_compile_definitions(TonkoriLlmTest PRIVATE _GLIBCXX_ASSERTIONS=1)
endif()
# juce_graphics is here for its names, not its use: what clashes with Apple's headers in the app then clashes here too
target_link_libraries(TonkoriLlmTest PRIVATE TonkoriLlmFiles juce::juce_core juce::juce_graphics juce::juce_events juce::juce_data_structures
    juce::juce_cryptography juce::juce_audio_basics juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
if (APPLE)
    enable_language(OBJCXX)
    target_sources(TonkoriLlmTest PRIVATE ${ROOT}/src/llm/library/ReadPdf.mm)
    set_source_files_properties(${ROOT}/src/llm/library/ReadPdf.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(TonkoriLlmTest PRIVATE "-framework CoreFoundation" "-framework IOKit" "-framework PDFKit" "-framework Vision" "-framework CoreGraphics")
endif()
find_package(SQLite3 REQUIRED)               # the system's own, for the jazz solos' database
target_link_libraries(TonkoriLlmTest PRIVATE SQLite::SQLite3)
target_compile_definitions(TonkoriLlmTest PRIVATE TONKORI_SQLITE=1)

# the same code asked real questions with the real models and shelves (ask.cpp); built only when asked for
juce_add_console_app(TonkoriLlmAsk PRODUCT_NAME "TonkoriLlmAsk")
juce_generate_juce_header(TonkoriLlmAsk)
set_target_properties(TonkoriLlmAsk PROPERTIES EXCLUDE_FROM_ALL ON)
target_sources(TonkoriLlmAsk PRIVATE ask.cpp ${LLM_SOURCES})
target_include_directories(TonkoriLlmAsk PRIVATE ${ROOT}/src)
target_compile_definitions(TonkoriLlmAsk PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 TONKORI_SQLITE=1)
target_link_libraries(TonkoriLlmAsk PRIVATE TonkoriLlmFiles juce::juce_core juce::juce_graphics juce::juce_events juce::juce_data_structures
    juce::juce_cryptography juce::juce_audio_basics juce::juce_recommended_config_flags SQLite::SQLite3)
if (APPLE)
    target_sources(TonkoriLlmAsk PRIVATE ${ROOT}/src/llm/library/ReadPdf.mm)
    target_link_libraries(TonkoriLlmAsk PRIVATE "-framework CoreFoundation" "-framework IOKit" "-framework PDFKit" "-framework Vision" "-framework CoreGraphics")
endif()
