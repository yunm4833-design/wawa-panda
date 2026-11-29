# Use the official CPU distribution. The plug-in opens the bundled library only
# on demand, so the DAW can still load it in Manual mode if the runtime is absent.
FetchContent_Declare(
    wawa_ort
    URL "https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.23.2/microsoft.ml.onnxruntime.1.23.2.nupkg"
    URL_HASH SHA256=25fe172f7fcdf34f2b5b02c8b997f6b88abc282956849d4af4335af23d0c4e4a
    DOWNLOAD_NAME onnxruntime.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR build/native
)
FetchContent_MakeAvailable(wawa_ort)
target_include_directories(WawaPanda SYSTEM PRIVATE "${wawa_ort_SOURCE_DIR}/build/native/include")

if(APPLE)
    enable_language(OBJCXX)
    set_target_properties(WawaPanda PROPERTIES OBJCXX_STANDARD 17 OBJCXX_STANDARD_REQUIRED TRUE)
    target_sources(WawaPanda PRIVATE Source/CameraPermission_mac.mm Source/CameraFeed_mac.mm)
    set_source_files_properties(Source/CameraPermission_mac.mm Source/CameraFeed_mac.mm
        PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    find_library(wawa_security Security REQUIRED)
    find_library(wawa_avfoundation AVFoundation REQUIRED)
    find_library(wawa_coremedia CoreMedia REQUIRED)
    find_library(wawa_corevideo CoreVideo REQUIRED)
    target_link_libraries(WawaPanda PRIVATE
        "${wawa_security}" "${wawa_avfoundation}" "${wawa_coremedia}" "${wawa_corevideo}")

    set(wawa_mac_runtime "${CMAKE_CURRENT_BINARY_DIR}/camera-runtime/libonnxruntime.dylib")
    set(wawa_arm_runtime "${wawa_ort_SOURCE_DIR}/runtimes/osx-arm64/native/libonnxruntime.dylib")
    set(wawa_intel_runtime "${wawa_ort_SOURCE_DIR}/runtimes/osx-x64/native/libonnxruntime.dylib")
    add_custom_command(OUTPUT "${wawa_mac_runtime}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/camera-runtime"
        COMMAND xcrun lipo -create "${wawa_arm_runtime}" "${wawa_intel_runtime}" -output "${wawa_mac_runtime}"
        COMMAND xcrun lipo "${wawa_mac_runtime}" -verify_arch arm64 x86_64
        DEPENDS "${wawa_arm_runtime}" "${wawa_intel_runtime}"
        VERBATIM)
    add_custom_target(WawaCameraRuntime DEPENDS "${wawa_mac_runtime}")
else()
    target_sources(WawaPanda PRIVATE Source/CameraPermission.cpp Source/CameraFeed.cpp)
    if(WIN32)
        target_compile_definitions(WawaPanda PRIVATE JUCE_USE_CAMERA=1)
        target_link_libraries(WawaPanda PRIVATE ole32 juce::juce_video)
        set(wawa_runtime_directory "${wawa_ort_SOURCE_DIR}/runtimes/win-x64/native")
        set(wawa_runtime_name "onnxruntime.dll")
        set(wawa_provider_name "onnxruntime_providers_shared.dll")
    else()
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
            set(wawa_ort_arch "arm64")
        else()
            set(wawa_ort_arch "x64")
        endif()
        set(wawa_runtime_directory "${wawa_ort_SOURCE_DIR}/runtimes/linux-${wawa_ort_arch}/native")
        set(wawa_runtime_name "libonnxruntime.so")
        set(wawa_provider_name "libonnxruntime_providers_shared.so")
    endif()
endif()

function(wawa_stage_camera_runtime wrapper)
    if(APPLE)
        set(frameworks "$<TARGET_BUNDLE_DIR:${wrapper}>/Contents/Frameworks")
        set(notices "$<TARGET_BUNDLE_DIR:${wrapper}>/Contents/Resources/WawaCameraLicenses")
        add_dependencies(${wrapper} WawaCameraRuntime)
        add_custom_command(TARGET ${wrapper} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${frameworks}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${wawa_mac_runtime}" "${frameworks}/libonnxruntime.dylib"
            COMMAND /usr/bin/codesign --force --sign - "${frameworks}/libonnxruntime.dylib"
            VERBATIM)
    else()
        set(notices "$<TARGET_FILE_DIR:${wrapper}>/WawaCameraLicenses")
        add_custom_command(TARGET ${wrapper} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${wawa_runtime_directory}/${wawa_runtime_name}"
                "${wawa_runtime_directory}/${wawa_provider_name}"
                "$<TARGET_FILE_DIR:${wrapper}>"
            VERBATIM)
    endif()

    add_custom_command(TARGET ${wrapper} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${notices}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${wawa_ort_SOURCE_DIR}/LICENSE" "${notices}/ONNXRuntime.txt"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${wawa_ort_SOURCE_DIR}/ThirdPartyNotices.txt" "${notices}/ONNXRuntime-ThirdParty.txt"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Licenses/MediaPipe.txt" "${notices}/MediaPipe.txt"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Licenses/DM-Sans.txt"
            "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Licenses/Noto-Sans-CJK.txt"
            "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Licenses/Permanent-Marker.txt"
            "${notices}"
        VERBATIM)
endfunction()

wawa_stage_camera_runtime(WawaPanda_VST3)
if(APPLE)
    wawa_stage_camera_runtime(WawaPanda_AU)
endif()
