cmake_minimum_required(VERSION 3.24)

# CMake 在启用编译器时读取这些变量，因此在 project() 之前设定。
if(CMAKE_HOST_APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS plugin architectures")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()

project(WawaPanda VERSION 0.7.1 LANGUAGES C CXX)

include(FetchContent)

# JUCE 8.0.17-security 对应的提交和归档校验值。
FetchContent_Declare(
    JUCE
    URL "https://codeload.github.com/juce-framework/JUCE/tar.gz/dabd5ad13cd869cba41046947fffc8e5ce5cd662"
    URL_HASH SHA256=302949ee39f8fce798ee2bbd30445f8f31a4ecf4643463c68c54882020e16c13
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(JUCE)

set(wawa_formats VST3)
set(wawa_camera_permission "WAWA PANDA uses your camera to control the wah effect with mouth movements. Video is processed locally and is never saved or uploaded.")
if(APPLE)
    list(APPEND wawa_formats AU)
endif()

juce_add_plugin(WawaPanda
    PRODUCT_NAME "WAWA PANDA"
    COMPANY_NAME "WAWA PANDA"
    BUNDLE_ID "com.wawapanda.audio.wah"
    PLUGIN_MANUFACTURER_CODE Wawa
    PLUGIN_CODE Wapd
    FORMATS ${wawa_formats}
    IS_SYNTH FALSE
    IS_MIDI_EFFECT FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Filter
    AU_MAIN_TYPE kAudioUnitType_Effect
    CAMERA_PERMISSION_ENABLED TRUE
    CAMERA_PERMISSION_TEXT "${wawa_camera_permission}"
    COPY_PLUGIN_AFTER_BUILD FALSE
)

juce_add_binary_data(WawaPandaArt NAMESPACE WawaArt SOURCES
    Assets/PanelSans.otf
    Assets/DMSansBold.ttf
    Assets/Models/FaceDetector.onnx
    Assets/Models/FaceLandmarks.onnx
    Assets/Prototype/Calibration.png
    Assets/Prototype/CameraOff.png
    Assets/Prototype/CameraOn.png
    Assets/Prototype/DialLarge.png
    Assets/Prototype/DialSmall.png
    Assets/Prototype/Face.png
    Assets/Prototype/FaceActive.png
    Assets/Prototype/FaceSleep.png
    Assets/Prototype/Ink1.png
    Assets/Prototype/Ink2.png
    Assets/Prototype/Ink3.png
    Assets/Prototype/ManualOff.png
    Assets/Prototype/ManualOn.png
    Assets/Prototype/Mouth.png
    Assets/Prototype/Panel.png
    Assets/Prototype/Sun.png
)

target_sources(WawaPanda PRIVATE
    Source/CameraBridge.cpp
    Source/CameraBridge.h
    Source/CameraControl.h
    Source/CameraFeed.h
    Source/CameraPermission.h
    Source/CameraTracker.cpp
    Source/CameraTracker.h
    Source/FaceLandmarker.cpp
    Source/FaceLandmarker.h
    Source/MouthCalibration.cpp
    Source/MouthCalibration.h
    Source/PandaPortrait.cpp
    Source/PandaPortrait.h
    Source/PanelLookAndFeel.cpp
    Source/PanelLookAndFeel.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/PrototypeLayout.h
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/WahFilter.h
    Source/WahFilter.cpp
)

target_compile_features(WawaPanda PRIVATE cxx_std_17)
if(MSVC)
    target_compile_options(WawaPanda PRIVATE /utf-8)
endif()
target_compile_definitions(WawaPanda PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)
target_link_libraries(WawaPanda PRIVATE
    WawaPandaArt
    juce::juce_audio_processors
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

include(cmake/WawaCameraRuntime.cmake)

option(WAWA_BUILD_TOOLS "Build the headless preview renderer" OFF)
if(WAWA_BUILD_TOOLS)
    # 复用插件共享代码目标，编译定义与模块随之继承。
    juce_add_console_app(WawaPandaShots PRODUCT_NAME "WawaPandaShots")
    target_sources(WawaPandaShots PRIVATE tools/shots.cpp)
    target_compile_features(WawaPandaShots PRIVATE cxx_std_17)
    target_compile_definitions(WawaPandaShots PRIVATE $<TARGET_PROPERTY:WawaPanda,COMPILE_DEFINITIONS>)
    target_include_directories(WawaPandaShots PRIVATE $<TARGET_PROPERTY:WawaPanda,INCLUDE_DIRECTORIES>)
    target_link_libraries(WawaPandaShots PRIVATE WawaPanda)
endif()
