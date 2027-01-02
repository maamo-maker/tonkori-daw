cmake_minimum_required(VERSION 3.22)

# macOS 13 (Ventura) is the oldest system this app must run on.
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum macOS version")

project(TonkoriDAW VERSION 0.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(TE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/tracktion_engine)
if (NOT EXISTS ${TE_DIR}/modules/juce/CMakeLists.txt)
    message(FATAL_ERROR "Dependencies missing: run scripts/fetch-deps.sh (CI does this automatically)")
endif()

add_subdirectory(${TE_DIR}/modules/juce   ${CMAKE_BINARY_DIR}/juce)
add_subdirectory(${TE_DIR}/modules        ${CMAKE_BINARY_DIR}/tracktion)

# ARA SDK (Celemony, Apache 2.0), pinned in deps.lock: hosting Melodyne & co. on audio clips.
juce_set_ara_sdk_path(${CMAKE_CURRENT_SOURCE_DIR}/libs/ara_sdk)

# The trademark owner (docs/TRADEMARKS.md): one constant. The About window shows it in the trademark notice and the
# macOS bundle's copyright carries it. A placeholder until the applicant for the trademark filings is confirmed.
set(TONKORI_TRADEMARK_OWNER "Tonkori Recording Studio")
string(TIMESTAMP TONKORI_COPYRIGHT_YEAR "%Y")
set(TONKORI_BUNDLE_COPYRIGHT "© ${TONKORI_COPYRIGHT_YEAR} ${TONKORI_TRADEMARK_OWNER}. TONKORI is a trademark of ${TONKORI_TRADEMARK_OWNER}.")
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/src/ui/Brand.h.in ${CMAKE_BINARY_DIR}/generated/TonkoriBrand.h @ONLY)

juce_add_gui_app(TonkoriDAW
    PRODUCT_NAME                   "Tonkori DAW"
    COMPANY_NAME                   "Tonkori Recording Studio"
    BUNDLE_ID                      "studio.tonkori.daw"
    ICON_BIG                       "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png"
    VERSION                        ${PROJECT_VERSION}
    MICROPHONE_PERMISSION_ENABLED  TRUE
    MICROPHONE_PERMISSION_TEXT     "Tonkori DAW needs audio input access to record."
    NEEDS_CURL                     FALSE
    NEEDS_WEB_BROWSER              FALSE
    PLUGINHOST_AU                  TRUE
    DOCUMENT_EXTENSIONS            tki
    PLIST_TO_MERGE                 "<plist><dict><key>NSHumanReadableCopyright</key><string>${TONKORI_BUNDLE_COPYRIGHT}</string></dict></plist>")

juce_generate_juce_header(TonkoriDAW)

# Build number and commit (CI passes them; a local build says "local"). Only BuildInfo.cpp
# includes the generated header, so a new number recompiles one small file.
set(TONKORI_BUILD_NUMBER "local" CACHE STRING "Build number (the build the release notes are for, with the CI run number)")
set(TONKORI_COMMIT "" CACHE STRING "Commit the build was made from")
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/src/safety/BuildInfo.h.in ${CMAKE_BINARY_DIR}/generated/TonkoriBuildInfo.h @ONLY)

set(TONKORI_ENGINE_SOURCES
    src/safety/BuildInfo.cpp
    src/dsd/DsdDecoder.cpp
    src/dsd/DsdExport.cpp
    src/model/FadeSpec.cpp
    src/engine/Loudness.cpp
    src/engine/Ddp.cpp
    src/exchange/AafImport.cpp
    src/exchange/AafWriter.cpp
    src/exchange/AafExport.cpp
    src/exchange/Bento.cpp
    src/exchange/Omf.cpp
    src/exchange/OmfImport.cpp
    src/exchange/TimelineSession.cpp
    src/exchange/Edl.cpp
    src/exchange/FcpXml.cpp
    src/exchange/Adl.cpp
    src/exchange/Mxf.cpp
    src/sync/SyncController.cpp
    src/stems/Separator.cpp
    src/speech/Recognizer.cpp
    src/hw/TotalMix.cpp
    src/video/Video.cpp
    src/video/BroadcastMxf.cpp
    src/fx/FxRegistry.cpp
    src/fx/FxFigures.cpp
    src/fx/FxPresets.cpp
    src/fx/FxEq.cpp
    src/fx/FxDynamics.cpp
    src/fx/FxStrip.cpp
    src/fx/FxEffects.cpp
    src/fx/FxSpatial.cpp
    src/fx/FxMaster.cpp
    src/fx/FxMeters.cpp
    src/fx/FxLoudness.cpp
    src/fx/FxGenerators.cpp
    src/fx/FxUtility.cpp
    src/fx/FxSpace.cpp
    src/fx/FxModern.cpp
    src/fx/FxVintage.cpp
    src/fx/FxSuite.cpp
    src/fx/FxSuite2.cpp
    src/fx/FxSquilla.cpp
    src/fx/FxMilnesium.cpp
    src/fx/FxPallium.cpp
    src/fx/FxSepia.cpp
    src/fx/FxPompilius.cpp
    src/fx/FxEledone.cpp
    src/fx/FxBenthos.cpp
    src/fx/FxMesonych.cpp
    src/fx/FxMatch.cpp
    src/fx/FxKelvin.cpp
    src/fx/FxLapidary.cpp
    src/fx/FxPreamps.cpp
    src/fx/FxEarthshine.cpp
    src/fx/FxPermeance.cpp
    src/fx/FxSpringtide.cpp
    src/fx/FxEscapement.cpp
    src/fx/FxNoctiluca.cpp
    src/fx/FxPalimpsest.cpp
    src/fx/FxQuintile.cpp
    src/fx/FxNodaline.cpp
    src/fx/FxDrumlin.cpp
    src/fx/FxLevanter.cpp
    src/fx/FxCantoria.cpp
    src/fx/FxVolery.cpp
    src/fx/FxEphemeris.cpp
    src/fx/FxNomos.cpp
    src/fx/NomosPanel.cpp
    src/fx/FxYenisei.cpp
    src/fx/FxChelys.cpp
    src/fx/ChelysPanel.cpp
    src/fx/chelys/ChelysLibrary.cpp
    src/fx/FxDonax.cpp
    src/fx/DonaxPanel.cpp
    src/fx/FxCharonia.cpp
    src/fx/CharoniaPanel.cpp
    src/fx/FxPraya.cpp
    src/fx/PrayaPanel.cpp
    src/fx/winds/WindLibrary.cpp
    src/ai/AiPlatform.cpp
    src/llm/Awake.cpp
    src/llm/DriveUnder.cpp
    src/llm/LlmMachine.cpp
    src/llm/LlmSocket.cpp
    src/llm/LlmHelper.cpp
    src/llm/LlmService.cpp
    src/llm/LlmLocal.cpp
    src/llm/LlmCheck.cpp
    src/llm/LlmBeginning.cpp
    src/llm/Upgrades.cpp
    src/llm/exam/Exam.cpp
    src/llm/exam/Sitting.cpp
    src/llm/library/Reader.cpp
    src/llm/library/Reading.cpp
    src/llm/library/Shelves.cpp
    src/llm/library/Books.cpp
    src/llm/library/Notebook.cpp
    src/llm/library/Meaning.cpp
    src/llm/library/Librarian.cpp
    src/llm/library/Conversations.cpp
    src/net/Gate.cpp
    src/shared/SharedProject.cpp
    src/spectral/SpectralEdit.cpp
    src/stems/LayerModel.cpp
    src/net/Fetch.cpp
    src/engine/AudioCodec.cpp)
if (APPLE)
    list(APPEND TONKORI_ENGINE_SOURCES src/platform/Keychain.cpp)      # the AI key's one home (no JUCE in that file)
    list(APPEND TONKORI_ENGINE_SOURCES src/llm/library/ReadPdf.mm)     # a book's pages: the system's PDF reader and text recognition
    set_source_files_properties(src/llm/library/ReadPdf.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
endif()

# LibAAF (GPL-2.0-or-later, pinned in deps.lock): AAF reading for File > Import > AAF.
set(LIBAAF_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/libaaf)
if (NOT EXISTS ${LIBAAF_DIR}/src/AAFIface/AAFIface.c)
    message(FATAL_ERROR "LibAAF missing: run scripts/fetch-deps.sh (CI does this automatically)")
endif()
set(LIBAAF_VERSION "v-tonkori-pinned")
configure_file(${LIBAAF_DIR}/src/version.h.in ${CMAKE_BINARY_DIR}/libaaf-include/libaaf/version.h @ONLY)
add_library(tonkori_libaaf STATIC
    ${LIBAAF_DIR}/src/LibCFB/LibCFB.c
    ${LIBAAF_DIR}/src/LibCFB/CFBDump.c
    ${LIBAAF_DIR}/src/AAFCore/AAFCore.c
    ${LIBAAF_DIR}/src/AAFCore/AAFClass.c
    ${LIBAAF_DIR}/src/AAFCore/AAFToText.c
    ${LIBAAF_DIR}/src/AAFCore/AAFDump.c
    ${LIBAAF_DIR}/src/AAFIface/AAFIface.c
    ${LIBAAF_DIR}/src/AAFIface/AAFIParser.c
    ${LIBAAF_DIR}/src/AAFIface/AAFIEssenceFile.c
    ${LIBAAF_DIR}/src/AAFIface/RIFFParser.c
    ${LIBAAF_DIR}/src/AAFIface/URIParser.c
    ${LIBAAF_DIR}/src/AAFIface/ProTools.c
    ${LIBAAF_DIR}/src/AAFIface/Resolve.c
    ${LIBAAF_DIR}/src/AAFIface/MediaComposer.c
    ${LIBAAF_DIR}/src/common/utils.c
    ${LIBAAF_DIR}/src/common/log.c)
target_include_directories(tonkori_libaaf PUBLIC ${LIBAAF_DIR}/include ${CMAKE_BINARY_DIR}/libaaf-include)
set_target_properties(tonkori_libaaf PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)
target_compile_options(tonkori_libaaf PRIVATE -w)

# SOFA (AES69) HRTF files for the binaural monitor: libmysofa (BSD-3-Clause), pinned in deps.lock, built from its
# sources with the zlib the app already links. Its two generated headers are written here.
set(MYSOFA_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/libmysofa)
if (NOT EXISTS ${MYSOFA_DIR}/src/hrtf/mysofa.h)
    message(FATAL_ERROR "libmysofa missing: run scripts/fetch-deps.sh (CI does this automatically)")
endif()
file(WRITE ${CMAKE_BINARY_DIR}/mysofa-include/config.h
    "#define CMAKE_INSTALL_PREFIX \"/usr/local\"\n#define CPACK_PACKAGE_VERSION_MAJOR 1\n#define CPACK_PACKAGE_VERSION_MINOR 3\n#define CPACK_PACKAGE_VERSION_PATCH 5\n")
file(WRITE ${CMAKE_BINARY_DIR}/mysofa-include/mysofa_export.h "#define MYSOFA_EXPORT\n")
add_library(tonkori_mysofa STATIC
    ${MYSOFA_DIR}/src/hrtf/reader.c ${MYSOFA_DIR}/src/hdf/superblock.c ${MYSOFA_DIR}/src/hdf/dataobject.c
    ${MYSOFA_DIR}/src/hdf/btree.c ${MYSOFA_DIR}/src/hdf/fractalhead.c ${MYSOFA_DIR}/src/hdf/gunzip.c
    ${MYSOFA_DIR}/src/hdf/gcol.c ${MYSOFA_DIR}/src/hrtf/check.c ${MYSOFA_DIR}/src/hrtf/spherical.c
    ${MYSOFA_DIR}/src/hrtf/lookup.c ${MYSOFA_DIR}/src/hrtf/tools.c ${MYSOFA_DIR}/src/hrtf/kdtree.c
    ${MYSOFA_DIR}/src/hrtf/neighbors.c ${MYSOFA_DIR}/src/hrtf/interpolate.c ${MYSOFA_DIR}/src/hrtf/resample.c
    ${MYSOFA_DIR}/src/hrtf/loudness.c ${MYSOFA_DIR}/src/hrtf/minphase.c ${MYSOFA_DIR}/src/hrtf/easy.c
    ${MYSOFA_DIR}/src/hrtf/cache.c ${MYSOFA_DIR}/src/resampler/speex_resampler.c)
target_include_directories(tonkori_mysofa PUBLIC ${MYSOFA_DIR}/src/hrtf ${CMAKE_BINARY_DIR}/mysofa-include)
set_target_properties(tonkori_mysofa PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)
target_compile_options(tonkori_mysofa PRIVATE -w)
# the shipped HRTF set (resources/hrtf/README.md: TH Koeln's Neumann KU100, CC BY-SA 3.0)
juce_add_binary_data(TonkoriHrtf NAMESPACE TonkoriHrtf HEADER_NAME TonkoriHrtf.h
    SOURCES resources/hrtf/TH-Koeln-KU100-L2354.sofa)
set_target_properties(TonkoriHrtf PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Build 57: every built-in plug-in's factory presets, one file each (docs/PRESETS.md)
file(GLOB TONKORI_PRESET_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/presets/*.json ${CMAKE_CURRENT_SOURCE_DIR}/resources/chains/*.json)
juce_add_binary_data(TonkoriPresets NAMESPACE TonkoriPresets HEADER_NAME TonkoriPresets.h SOURCES ${TONKORI_PRESET_FILES})
set_target_properties(TonkoriPresets PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Chelys: a small set of each string instrument's recordings, and their pictures (docs/CHELYS.md)
file(GLOB TONKORI_CHELYS_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/chelys/*.chelys ${CMAKE_CURRENT_SOURCE_DIR}/resources/chelys/*.jpg ${CMAKE_CURRENT_SOURCE_DIR}/resources/chelys/*.png)
juce_add_binary_data(TonkoriChelys NAMESPACE TonkoriChelys HEADER_NAME TonkoriChelys.h SOURCES ${TONKORI_CHELYS_FILES})
set_target_properties(TonkoriChelys PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Donax: a small set of each woodwind's recordings, and the nine instruments' pictures (docs/DONAX.md)
file(GLOB TONKORI_DONAX_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/donax/*.donax ${CMAKE_CURRENT_SOURCE_DIR}/resources/donax/*.jpg ${CMAKE_CURRENT_SOURCE_DIR}/resources/donax/*.png)
juce_add_binary_data(TonkoriDonax NAMESPACE TonkoriDonax HEADER_NAME TonkoriDonax.h SOURCES ${TONKORI_DONAX_FILES})
set_target_properties(TonkoriDonax PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Charonia: the same of the brass (docs/CHARONIA.md)
file(GLOB TONKORI_CHARONIA_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/charonia/*.charonia ${CMAKE_CURRENT_SOURCE_DIR}/resources/charonia/*.jpg ${CMAKE_CURRENT_SOURCE_DIR}/resources/charonia/*.png)
juce_add_binary_data(TonkoriCharonia NAMESPACE TonkoriCharonia HEADER_NAME TonkoriCharonia.h SOURCES ${TONKORI_CHARONIA_FILES})
set_target_properties(TonkoriCharonia PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Tonkori LLM (docs/PLAN-TONKORI-LLM.md): the list of models and their licence. The engine is not here: it is a program
# of its own (src/llm/helper, built by scripts/build-llm-helper.sh), because its tensor library and the speech library's
# are two copies of the same one and cannot share a program.
juce_add_binary_data(TonkoriLlmFiles NAMESPACE TonkoriLlmData HEADER_NAME TonkoriLlmData.h
    SOURCES resources/llm/models.json resources/llm/shelves.json resources/llm/manuals.json resources/llm/names.json
            resources/llm/Apache-2.0.txt
            tests/llm-exam/world.json tests/llm-exam/software.json tests/llm-exam/desk.json tests/llm-exam/ear.json)
set_target_properties(TonkoriLlmFiles PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Convert to MIDI's two networks (src/midi/nets; how they were trained: tools/midi-training) on Eigen, with their weights.
# A library of its own, so that it is built optimised even in debug builds, and once for the app, the tests and Tonkori Notes.
juce_add_binary_data(TonkoriMidiNets NAMESPACE TonkoriMidiNets HEADER_NAME TonkoriMidiNets.h
    SOURCES resources/midi-nets/notes.tkn resources/midi-nets/drums.tkn)
set_target_properties(TonkoriMidiNets PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library(tonkori_midinets STATIC src/midi/nets/Nets.cpp)
target_include_directories(tonkori_midinets PRIVATE src)
target_include_directories(tonkori_midinets SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/libs/eigen)
set_target_properties(tonkori_midinets PROPERTIES CXX_STANDARD 20 POSITION_INDEPENDENT_CODE ON)
target_compile_options(tonkori_midinets PRIVATE -O3)
target_compile_definitions(tonkori_midinets PRIVATE TONKORI_MIDI_NETS_INSIDE=1 EIGEN_DONT_PARALLELIZE)
target_link_libraries(tonkori_midinets PRIVATE TonkoriMidiNets)

# Stem separation: demucs.cpp (MIT) on Eigen (MPL-2.0), pinned in deps.lock. Built optimised even in
# debug builds (the network is unusably slow otherwise). On the Mac, Eigen's matrix products go to
# Accelerate's BLAS (the M1's matrix units); threads come from Tonkori's own chunking, not OpenMP.
set(DEMUCS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/demucs.cpp)
if (NOT EXISTS ${DEMUCS_DIR}/src/model_inference.cpp OR NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/libs/eigen/Eigen/Dense)
    message(FATAL_ERROR "demucs.cpp or Eigen missing: run scripts/fetch-deps.sh (CI does this automatically)")
endif()
add_library(tonkori_demucs STATIC
    ${DEMUCS_DIR}/src/model_load.cpp
    ${DEMUCS_DIR}/src/model_inference.cpp
    ${DEMUCS_DIR}/src/model_apply.cpp
    ${DEMUCS_DIR}/src/dsp.cpp
    ${DEMUCS_DIR}/src/encdec.cpp
    ${DEMUCS_DIR}/src/layers.cpp
    ${DEMUCS_DIR}/src/crosstransformer.cpp
    ${DEMUCS_DIR}/src/lstm.cpp
    src/stems/StemNet.cpp)                          # the network itself as one graph, for ggml (below)
target_link_libraries(tonkori_demucs PUBLIC ggml)
target_include_directories(tonkori_demucs SYSTEM PUBLIC ${DEMUCS_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/libs/eigen
                                                         ${CMAKE_CURRENT_SOURCE_DIR}/libs/eigen/unsupported)
set_target_properties(tonkori_demucs PROPERTIES CXX_STANDARD 17 POSITION_INDEPENDENT_CODE ON)
target_compile_options(tonkori_demucs PRIVATE -O3 -w)
target_compile_definitions(tonkori_demucs PUBLIC EIGEN_DONT_PARALLELIZE)
if (APPLE)
    target_compile_definitions(tonkori_demucs PRIVATE EIGEN_USE_BLAS)
    target_link_libraries(tonkori_demucs PUBLIC "-framework Accelerate")
endif()

# Speech-to-Text: whisper.cpp (MIT) and its ggml (MIT), pinned in deps.lock, built static. On the Mac Whisper's
# encoder runs on Core ML when its Core ML model is beside the weights, and falls back to the CPU otherwise; no Metal.
# (ggml has its Metal side all the same: the network of the stems runs on it, src/stems/StemNet.cpp.)
set(WHISPER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/whisper.cpp)
if (NOT EXISTS ${WHISPER_DIR}/include/whisper.h)
    message(FATAL_ERROR "whisper.cpp missing: run scripts/fetch-deps.sh (CI does this automatically)")
endif()
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)              # whisper.cpp's options take the values set here
set(BUILD_SHARED_LIBS OFF)
set(WHISPER_BUILD_TESTS OFF)
set(WHISPER_BUILD_EXAMPLES OFF)
set(WHISPER_BUILD_SERVER OFF)
set(WHISPER_ALL_WARNINGS OFF)
if (APPLE)
    set(GGML_METAL ON)
    set(GGML_METAL_EMBED_LIBRARY ON)               # the shaders are inside the app
    set(GGML_METAL_NDEBUG ON)
else()
    set(GGML_METAL OFF)
endif()
set(GGML_NATIVE OFF)
set(GGML_OPENMP OFF)
if (APPLE)
    set(WHISPER_COREML ON)
    set(WHISPER_COREML_ALLOW_FALLBACK ON)
endif()
set(CMAKE_POSITION_INDEPENDENT_CODE ON)           # the note editor's plug-in has the network in it too
add_subdirectory(${WHISPER_DIR} ${CMAKE_BINARY_DIR}/whisper EXCLUDE_FROM_ALL)
unset(CMAKE_POSITION_INDEPENDENT_CODE)
unset(BUILD_SHARED_LIBS)
if (APPLE)
    target_compile_definitions(whisper INTERFACE TONKORI_WHISPER_COREML=1)     # Tonkori's code knows Core ML is there
endif()

# Static FFmpeg (scripts/build-ffmpeg.sh), Rubber Band built from source by Tracktion.
set(FFMPEG_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/ffmpeg-install)
if (NOT EXISTS ${FFMPEG_DIR}/lib/libavformat.a)
    message(FATAL_ERROR "FFmpeg missing: run scripts/build-ffmpeg.sh (CI does this automatically)")
endif()

# Ableton Link (GPL-2.0-or-later, with standalone Asio, Boost Software License 1.0), pinned in deps.lock: the
# engine's Link binding is switched on in the one engine file that implements it (the class is laid out the same
# either way on the Mac and Linux), so nothing else rebuilds.
set(LINK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/link)
if (NOT EXISTS ${LINK_DIR}/include/ableton/Link.hpp)
    message(FATAL_ERROR "Ableton Link missing: run scripts/fetch-deps.sh (CI does this automatically)")
endif()
function(tonkori_enable_link target)
    set_source_files_properties(${TE_DIR}/modules/tracktion_engine/tracktion_engine_playback.cpp
        TARGET_DIRECTORY ${target}
        PROPERTIES COMPILE_DEFINITIONS "TRACKTION_ENABLE_ABLETON_LINK=1"
                   INCLUDE_DIRECTORIES "${LINK_DIR}/include;${LINK_DIR}/modules/asio-standalone/asio/include")
endfunction()

# the self-test runs a Link peer of its own (tests/LinkPeer.h): Link's headers for that one file
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/tests/EngineSelfTest.cpp
    PROPERTIES INCLUDE_DIRECTORIES "${LINK_DIR}/include;${LINK_DIR}/modules/asio-standalone/asio/include")

function(tonkori_configure target)
    target_include_directories(${target} PRIVATE src ${FFMPEG_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR}/libs ${CMAKE_BINARY_DIR}/generated)
    tonkori_enable_link(${target})
    target_compile_definitions(${target} PRIVATE
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH=1
        TRACKTION_ENABLE_TIMESTRETCH_SIGNALSMITH=1
        TRACKTION_ENABLE_TIMESTRETCH_RUBBERBAND=1
        TRACKTION_BUILD_RUBBERBAND=1)
    target_link_libraries(${target} PRIVATE
        tracktion::tracktion_core
        tracktion::tracktion_engine
        tracktion::tracktion_graph
        juce::juce_audio_devices
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_cryptography
        juce::juce_javascript          # scripts and extensions: QuickJS (MIT), shipped inside JUCE
        juce::juce_recommended_config_flags
        ${FFMPEG_DIR}/lib/libavformat.a
        ${FFMPEG_DIR}/lib/libavcodec.a
        ${FFMPEG_DIR}/lib/libswscale.a
        ${FFMPEG_DIR}/lib/libswresample.a
        ${FFMPEG_DIR}/lib/libavutil.a
        ${CMAKE_CURRENT_SOURCE_DIR}/libs/codec-deps/lib/libmp3lame.a
        ${CMAKE_CURRENT_SOURCE_DIR}/libs/codec-deps/lib/libopus.a
        tonkori_libaaf
        tonkori_demucs
        tonkori_midinets
        tonkori_mysofa
        TonkoriHrtf
        TonkoriPresets
        TonkoriChelys
        TonkoriDonax
        TonkoriCharonia
        TonkoriLlmFiles
        whisper
        z)
    if (APPLE)
        target_compile_options(${target} PRIVATE "-fno-aligned-allocation")
        target_link_libraries(${target} PRIVATE
            "-framework VideoToolbox" "-framework CoreMedia" "-framework CoreVideo"
            "-framework CoreFoundation" "-framework CoreServices" "-framework AudioToolbox"
            "-framework Security" "-framework Accelerate" "-framework IOKit" "-framework PDFKit" "-framework Vision" "-framework CoreGraphics")
    endif()
    if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_link_libraries(${target} PRIVATE "-latomic" m pthread)
    endif()
    if (CMAKE_CXX_COMPILER_ID MATCHES "GNU")
        target_compile_options(${target} PRIVATE -Wno-unknown-pragmas)
    endif()
    # the jazz solos of Tonkori LLM's library are a SQLite database: the system's own library reads it
    find_package(SQLite3 REQUIRED)
    target_link_libraries(${target} PRIVATE SQLite::SQLite3)
    target_compile_definitions(${target} PRIVATE TONKORI_SQLITE=1)
endfunction()

target_sources(TonkoriDAW PRIVATE
    src/Main.cpp              # includes MainComponent.cpp (single TU)
    ${TONKORI_ENGINE_SOURCES}
    src/ui/ArrangeView.cpp
    src/ui/Inspector.cpp
    src/ui/Mixer.cpp)

# Audio CD-R burning: macOS DiscRecording (Objective-C++, ARC)
if (APPLE)
    target_sources(TonkoriDAW PRIVATE src/platform/CdBurner.mm src/platform/MacFiles.mm)
    set_source_files_properties(src/platform/CdBurner.mm src/platform/MacFiles.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc;-Wno-deprecated-declarations")
    target_link_libraries(TonkoriDAW PRIVATE "-framework DiscRecording" "-framework DiscRecordingUI" "-framework Security")
endif()

# Music font for the score view: Bravura (Steinberg, SIL Open Font License, see resources/fonts)
# Interface faces: Instrument Sans and Geist Mono (SIL Open Font License, see resources/fonts)
juce_add_binary_data(TonkoriFonts SOURCES resources/fonts/Bravura.otf
    resources/fonts/InstrumentSans-Regular.ttf resources/fonts/InstrumentSans-Medium.ttf resources/fonts/InstrumentSans-SemiBold.ttf
    resources/fonts/InstrumentSansSemiCondensed-Medium.ttf resources/fonts/GeistMono-Regular.ttf resources/fonts/GeistMono-Medium.ttf)
set_target_properties(TonkoriFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)
# the loading image's art (src/ui/Splash.h; made by tools/splash/gen_splash.py)
juce_add_binary_data(TonkoriSplash NAMESPACE TonkoriSplash HEADER_NAME TonkoriSplash.h SOURCES resources/splash.svg)
# Lapidary (Build 65): each microphone's portrait, rendered from its original Tonkori body (tools/mics/render/portraits.py)
file(GLOB TONKORI_MIC_PORTRAITS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/mics/portraits/*.jpg)
juce_add_binary_data(TonkoriMics NAMESPACE TonkoriMics HEADER_NAME TonkoriMics.h SOURCES ${TONKORI_MIC_PORTRAITS})
set_target_properties(TonkoriSplash PROPERTIES POSITION_INDEPENDENT_CODE ON)
set_target_properties(TonkoriMics PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Help > User's Manual (src/help/UserManual.h): docs/manual packed into one HTML file that needs no connection, made again
# when a chapter or a picture changes, and put in the Mac app's Resources (beside the program elsewhere). Python's own
# library is enough; without Python the app is built without it, and the menu item opens the chapters on GitHub.
find_package(Python3 COMPONENTS Interpreter)
set(TONKORI_MANUAL_FILE "${CMAKE_BINARY_DIR}/manual/Tonkori DAW Users Manual.html")
if (Python3_FOUND)
    file(GLOB_RECURSE TONKORI_MANUAL_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/docs/manual/*)
    add_custom_command(OUTPUT "${TONKORI_MANUAL_FILE}"
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/docs/manual/tools/pack.py
                ${CMAKE_CURRENT_SOURCE_DIR}/docs/manual ${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts "${TONKORI_MANUAL_FILE}"
        DEPENDS ${TONKORI_MANUAL_SOURCES}
        COMMENT "Packing the user's manual into one file" VERBATIM)
    add_custom_target(TonkoriManual DEPENDS "${TONKORI_MANUAL_FILE}")
    add_dependencies(TonkoriDAW TonkoriManual)
    set_property(TARGET TonkoriDAW APPEND PROPERTY LINK_DEPENDS "${TONKORI_MANUAL_FILE}")
    if (APPLE)
        set(TONKORI_MANUAL_PLACE "$<TARGET_BUNDLE_CONTENT_DIR:TonkoriDAW>/Resources")
    else()
        set(TONKORI_MANUAL_PLACE "$<TARGET_FILE_DIR:TonkoriDAW>")
    endif()
    add_custom_command(TARGET TonkoriDAW POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${TONKORI_MANUAL_PLACE}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${TONKORI_MANUAL_FILE}" "${TONKORI_MANUAL_PLACE}" VERBATIM)
endif()

# The extensions inside the app: the example, Session Tools (resources/extensions; docs/EXTENSIONS.md)
juce_add_binary_data(TonkoriExtensions NAMESPACE TonkoriExtensions HEADER_NAME TonkoriExtensions.h
    SOURCES resources/extensions/session-tools.tkext/extension.json resources/extensions/session-tools.tkext/main.js)
set_target_properties(TonkoriExtensions PROPERTIES POSITION_INDEPENDENT_CODE ON)

tonkori_configure(TonkoriDAW)
target_link_libraries(TonkoriDAW PRIVATE TonkoriFonts TonkoriExtensions TonkoriSplash TonkoriMics)
target_include_directories(TonkoriDAW PRIVATE src/vendor/tracktion_examples)
# a Mac's window paints each area that changed by itself (JUCE's Metal layer), not one rectangle around them all: on the build
# Mac a clip dragged over forty tracks went from 29..46 frames a second to 59..84 (OFF is as it was)
option(TONKORI_SEPARATE_PAINTS "Each changed area of a window painted by itself (macOS)" ON)
if(TONKORI_SEPARATE_PAINTS)
    target_compile_definitions(TonkoriDAW PRIVATE JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS=1)
endif()
target_compile_definitions(TonkoriDAW PRIVATE TONKORI_APP=1 JUCE_PLUGINHOST_AU=1 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_ARA=1 TRACKTION_ENABLE_ARA=1
    TONKORI_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")   # the test robot reads fixtures from the source tree
target_include_directories(TonkoriDAW PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/ara_sdk
    ${TE_DIR}/modules/juce/modules/juce_audio_processors_headless/format_types/VST3_SDK)

set_target_properties(TonkoriDAW PROPERTIES
    C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden)

#==============================================================================
# Headless engine self-test. Runs in CI on macOS; the release only ships if it passes.
option(TONKORI_BUILD_TESTS "Build the engine self-test" ON)

if (TONKORI_BUILD_TESTS)
    juce_add_console_app(TonkoriSelfTest PRODUCT_NAME "TonkoriSelfTest")
    juce_generate_juce_header(TonkoriSelfTest)
    target_sources(TonkoriSelfTest PRIVATE tests/EngineSelfTest.cpp tests/StemNetTests.cpp ${TONKORI_ENGINE_SOURCES})
    tonkori_configure(TonkoriSelfTest)
    target_link_libraries(TonkoriSelfTest PRIVATE TonkoriFonts TonkoriSplash TonkoriMics)
    # On the Mac the test also scans Apple's Audio Units through the plug-in scan helper code.
    # It also hosts the Tonkori Notes VST3 (live mode, and ARA through the engine, as the app does).
    if (APPLE)
        target_link_libraries(TonkoriSelfTest PRIVATE "-framework Security")
        target_compile_definitions(TonkoriSelfTest PRIVATE JUCE_PLUGINHOST_AU=1)
    else()
        target_compile_definitions(TonkoriSelfTest PRIVATE JUCE_PLUGINHOST_AU=0)
    endif()
    target_compile_definitions(TonkoriSelfTest PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_ARA=1 TRACKTION_ENABLE_ARA=1
        TONKORI_NOTES_VST3_PATH="${CMAKE_BINARY_DIR}/TonkoriNotes_artefacts/$<CONFIG>/VST3/Tonkori Notes.vst3"
        TONKORI_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    # the packed manual (group 208); given to the one file that reads it, so nothing else is compiled again for it
    set_property(SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/tests/EngineSelfTest.cpp APPEND PROPERTY COMPILE_DEFINITIONS "TONKORI_MANUAL_FILE=\"${TONKORI_MANUAL_FILE}\"")
    if (TARGET TonkoriManual)
        add_dependencies(TonkoriSelfTest TonkoriManual)
    endif()
    target_include_directories(TonkoriSelfTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/libs/ara_sdk
        ${TE_DIR}/modules/juce/modules/juce_audio_processors_headless/format_types/VST3_SDK)
endif()

#==============================================================================
# Tonkori Notes: note-based pitch and timing editor, ARA 2 plug-in (AU + VST3; VST3 on Linux).
if (APPLE)
    set(TONKORI_NOTES_FORMATS AU VST3)
else()
    set(TONKORI_NOTES_FORMATS VST3)
endif()
juce_add_plugin(TonkoriNotes
    PRODUCT_NAME "Tonkori Notes"
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Tonkori"
    BUNDLE_ID "com.tonkori.notes"
    PLUGIN_MANUFACTURER_CODE Tkor
    PLUGIN_CODE Tknt
    FORMATS ${TONKORI_NOTES_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    IS_ARA_EFFECT TRUE
    ARA_ANALYSIS_TYPES kARAContentTypeNotes
    ARA_PLAYBACK_TRANSFORMATIONS kARAPlaybackTransformationNoChanges
    VST3_CATEGORIES Fx Pitch Shift
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(TonkoriNotes PRIVATE src/notes/NotesPlugin.cpp src/notes/RubberBandBuild.cpp src/stems/Separator.cpp)
target_include_directories(TonkoriNotes PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/libs)
target_compile_definitions(TonkoriNotes PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(TonkoriNotes PRIVATE
    tonkori_demucs
    tonkori_midinets
    juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra
    juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if (TONKORI_BUILD_TESTS)
    add_dependencies(TonkoriSelfTest TonkoriNotes_VST3)
endif()
