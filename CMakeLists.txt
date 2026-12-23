cmake_minimum_required(VERSION 3.22)
project(HDExtreme VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Windows: runtime estático (no hace falta instalar Visual C++ Redistributable) y fuentes en UTF-8
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---------------------------------------------------------------------------
# Dependencias
#   libs/JUCE                    -> framework de audio/UI (AGPLv3)
#   libs/NeuralAmpModelerCore    -> motor NAM (MIT)
#   EIGEN_DIR                    -> Eigen (headers). Por defecto, el submódulo de NAM.
#   ASIO_SDK_DIR (solo Windows)  -> SDK de ASIO de Steinberg (GPLv3), carpeta raíz
# ---------------------------------------------------------------------------
add_subdirectory(libs/JUCE)

set(NAM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/NeuralAmpModelerCore)
set(EIGEN_DIR "${NAM_DIR}/Dependencies/eigen" CACHE PATH "Carpeta de Eigen")
if(NOT EXISTS "${EIGEN_DIR}/Eigen/Core")
  find_path(EIGEN_SYSTEM_DIR Eigen/Core PATH_SUFFIXES eigen3)
  if(EIGEN_SYSTEM_DIR)
    set(EIGEN_DIR ${EIGEN_SYSTEM_DIR})
  else()
    message(FATAL_ERROR "No encuentro Eigen. Pasá -DEIGEN_DIR=...")
  endif()
endif()

file(GLOB NAM_SOURCES ${NAM_DIR}/NAM/*.cpp ${NAM_DIR}/NAM/wavenet/*.cpp)
add_library(nam_core OBJECT ${NAM_SOURCES})
target_include_directories(nam_core PUBLIC ${NAM_DIR} ${NAM_DIR}/NAM ${NAM_DIR}/Dependencies/nlohmann)
target_include_directories(nam_core SYSTEM PUBLIC ${EIGEN_DIR} ${NAM_DIR}/Dependencies)
target_compile_definitions(nam_core PUBLIC NAM_ENABLE_A2_FAST)
if(WIN32)
  target_compile_definitions(nam_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
if(MSVC)
  target_compile_options(nam_core PRIVATE /O2 /fp:fast /bigobj)
else()
  target_compile_options(nam_core PRIVATE -O3 -ffast-math -w)
endif()
set_target_properties(nam_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Fuentes del motor (sin interfaz), compartidas por la app y por las pruebas
set(ENGINE_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/Source/Engine.cpp ${CMAKE_CURRENT_SOURCE_DIR}/Source/Library.cpp)
set(COMMON_DEFS JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0)

# TONE3000 dentro de la app (ventana integrada con WebView2). Solo Windows.
option(HDX_EMBEDDED_WEBVIEW "Catálogo de TONE3000 dentro de la app (WebView2)" ON)
set(HDX_WEBVIEW 0)
if(WIN32 AND HDX_EMBEDDED_WEBVIEW)
  set(HDX_WEBVIEW 1)
  set(HDX_WEBVIEW2_VERSION "1.0.1901.177")
  set(_wv2_root "${CMAKE_BINARY_DIR}/webview2")
  set(_wv2_pkg  "${_wv2_root}/Microsoft.Web.WebView2.${HDX_WEBVIEW2_VERSION}")
  if(NOT EXISTS "${_wv2_pkg}/build/native/include/WebView2.h")
    message(STATUS "Bajando Microsoft.Web.WebView2 ${HDX_WEBVIEW2_VERSION}")
    file(DOWNLOAD "https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/${HDX_WEBVIEW2_VERSION}"
         "${_wv2_root}/webview2.nupkg" STATUS _wv2_status)
    list(GET _wv2_status 0 _wv2_code)
    if(NOT _wv2_code EQUAL 0)
      message(FATAL_ERROR "No se pudo bajar el SDK de WebView2 (${_wv2_status}). Usá -DHDX_EMBEDDED_WEBVIEW=OFF")
    endif()
    file(ARCHIVE_EXTRACT INPUT "${_wv2_root}/webview2.nupkg" DESTINATION "${_wv2_pkg}")
  endif()
  if(NOT JUCE_WEBVIEW2_PACKAGE_LOCATION)
    set(JUCE_WEBVIEW2_PACKAGE_LOCATION "${_wv2_root}")
  endif()
endif()

# ---------------------------------------------------------------------------
# HD Extreme: programa independiente (Standalone) + plugin VST3 (Reaper, Cubase...)
# ---------------------------------------------------------------------------
juce_add_plugin(HDExtreme
  PRODUCT_NAME "HD Extreme"
  COMPANY_NAME "HD Extreme"
  BUNDLE_ID "ar.hdextreme.app"
  VERSION ${PROJECT_VERSION}
  PLUGIN_MANUFACTURER_CODE Hdxt
  PLUGIN_CODE Hdx1
  FORMATS Standalone VST3
  NEEDS_WEBVIEW2 ${HDX_WEBVIEW}
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  COPY_PLUGIN_AFTER_BUILD FALSE
  VST3_CATEGORIES Fx Distortion
  ICON_BIG ${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "HD Extreme necesita la entrada de audio para procesar tu guitarra.")

target_sources(HDExtreme PRIVATE
  ${ENGINE_SOURCES}
  Source/Switches.cpp
  Source/AudioSetup.cpp
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp
  Source/StandaloneApp.cpp
  Source/Wizard.cpp
  Source/Tone3000.cpp
  Source/T3K/Types.cpp
  Source/T3K/Http.cpp
  Source/T3K/OAuth.cpp
  Source/T3K/SecureStore.cpp
  Source/T3K/Client.cpp
  Source/T3K/LoopbackServer.cpp
  Source/T3K/AuthFlow.cpp)
if(HDX_WEBVIEW)
  target_sources(HDExtreme PRIVATE Source/T3K/WebViewAuthFlow.cpp)
endif()

# TONE3000: clave pública de la app (t3k_pub_...). Es segura para incluir en el programa.
set(T3K_PUBLISHABLE_KEY "$ENV{T3K_PUBLISHABLE_KEY}" CACHE STRING "Clave pública de TONE3000 (t3k_pub_...)")
if(NOT T3K_PUBLISHABLE_KEY)
  message(STATUS "TONE3000: sin clave pública; se podrá cargar desde la app.")
endif()

set(HDX_ASIO 0)
if(WIN32)
  set(ASIO_SDK_DIR "" CACHE PATH "Carpeta raíz del SDK de ASIO (contiene common/iasiodrv.h)")
  if(ASIO_SDK_DIR AND EXISTS "${ASIO_SDK_DIR}/common/iasiodrv.h")
    target_include_directories(HDExtreme PRIVATE "${ASIO_SDK_DIR}/common")
    set(HDX_ASIO 1)
    message(STATUS "ASIO activado: ${ASIO_SDK_DIR}")
  else()
    message(WARNING "Compilando SIN ASIO (no se encontró ASIO_SDK_DIR). La latencia será alta.")
  endif()
endif()

target_include_directories(HDExtreme PRIVATE Source Source/T3K)
target_compile_definitions(HDExtreme PUBLIC
  HDX_T3K_KEY="${T3K_PUBLISHABLE_KEY}"
  T3K_EMBEDDED_WEBVIEW=${HDX_WEBVIEW}
  JUCE_WEB_BROWSER=${HDX_WEBVIEW}
  $<$<BOOL:${HDX_WEBVIEW}>:JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1>
  ${COMMON_DEFS}
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1
  JUCE_ASIO=${HDX_ASIO}
  JUCE_WASAPI=1
  JUCE_DIRECTSOUND=0
  JUCE_JACK=0)

target_link_libraries(HDExtreme
  PRIVATE
    nam_core
    juce::juce_dsp
    juce::juce_audio_utils
    juce::juce_audio_plugin_client
    juce::juce_cryptography
    $<$<PLATFORM_ID:Windows>:crypt32>
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Prueba offline del motor (no necesita placa de audio)
# ---------------------------------------------------------------------------
option(HDX_TESTS "Compilar pruebas" ON)
if(HDX_TESTS)
  juce_add_console_app(EngineTest PRODUCT_NAME "EngineTest")
  target_sources(EngineTest PRIVATE Tests/EngineTest.cpp ${ENGINE_SOURCES} Source/Switches.cpp)
  target_include_directories(EngineTest PRIVATE Source)
  target_compile_definitions(EngineTest PRIVATE ${COMMON_DEFS} JUCE_WEB_BROWSER=0)
  target_link_libraries(EngineTest PRIVATE nam_core juce::juce_dsp juce::juce_audio_formats juce::juce_gui_basics
    juce::juce_recommended_config_flags)
endif()

if(HDX_TESTS AND NOT APPLE)
  juce_add_console_app(PluginHostTest PRODUCT_NAME "PluginHostTest")
  target_sources(PluginHostTest PRIVATE Tests/PluginHostTest.cpp)
  target_compile_definitions(PluginHostTest PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 ${COMMON_DEFS})
  target_link_libraries(PluginHostTest PRIVATE juce::juce_audio_processors juce::juce_gui_basics
    juce::juce_recommended_config_flags)
endif()
