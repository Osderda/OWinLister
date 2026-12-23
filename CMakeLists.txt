cmake_minimum_required(VERSION 3.25)
project(OWinLister LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(WINAPP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.winapp")
if(NOT EXISTS "${WINAPP_ROOT}/include/winrt/Microsoft.UI.Xaml.h")
    message(FATAL_ERROR "Windows App SDK headers missing. Run 'winapp restore' from the project folder.")
endif()

file(GLOB WINSDK_INCLUDE_CANDIDATES "C:/Program Files (x86)/Windows Kits/10/Include/*")
list(SORT WINSDK_INCLUDE_CANDIDATES COMPARE NATURAL ORDER DESCENDING)
foreach(candidate IN LISTS WINSDK_INCLUDE_CANDIDATES)
    if(EXISTS "${candidate}/um/Windows.h" AND EXISTS "${candidate}/winrt/Windows.Foundation.h")
        set(WINSDK_INCLUDE_ROOT "${candidate}")
        get_filename_component(WINSDK_VERSION "${candidate}" NAME)
        break()
    endif()
endforeach()
if(NOT WINSDK_INCLUDE_ROOT)
    message(FATAL_ERROR "Windows SDK headers not found. Install the Windows 10/11 SDK in Visual Studio Installer.")
endif()

get_filename_component(WINVC_BIN_ARCH "${CMAKE_CXX_COMPILER}" DIRECTORY)
get_filename_component(WINVC_HOST_ARCH "${WINVC_BIN_ARCH}" DIRECTORY)
get_filename_component(WINVC_BIN "${WINVC_HOST_ARCH}" DIRECTORY)
get_filename_component(WINVC_ROOT "${WINVC_BIN}" DIRECTORY)
if(NOT EXISTS "${WINVC_ROOT}/include/vcruntime.h")
    message(FATAL_ERROR "MSVC headers were not found next to ${CMAKE_CXX_COMPILER}.")
endif()

add_executable(OWinLister src/main.cpp)
target_compile_definitions(OWinLister PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00
    "$<$<CONFIG:Debug>:OWINLISTER_DEBUG>")
target_include_directories(OWinLister PRIVATE
    "${WINAPP_ROOT}/include" "${WINVC_ROOT}/include"
    "${WINSDK_INCLUDE_ROOT}/shared" "${WINSDK_INCLUDE_ROOT}/um"
    "${WINSDK_INCLUDE_ROOT}/ucrt" "${WINSDK_INCLUDE_ROOT}/winrt" "${WINSDK_INCLUDE_ROOT}/cppwinrt")
target_compile_options(OWinLister PRIVATE /W4 /permissive- /EHsc /bigobj /utf-8)

if(CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64")
    set(WINAPP_ARCH arm64)
    target_compile_definitions(OWinLister PRIVATE OWINLISTER_ARCH_ARM64)
else()
    set(WINAPP_ARCH x64)
endif()
target_link_directories(OWinLister PRIVATE
    "${WINAPP_ROOT}/lib/${WINAPP_ARCH}"
    "${WINVC_ROOT}/lib/${WINAPP_ARCH}"
    "C:/Program Files (x86)/Windows Kits/10/Lib/${WINSDK_VERSION}/um/${WINAPP_ARCH}"
    "C:/Program Files (x86)/Windows Kits/10/Lib/${WINSDK_VERSION}/ucrt/${WINAPP_ARCH}")


target_link_libraries(OWinLister PRIVATE WindowsApp.lib OneCoreUap.lib
    Microsoft.WindowsAppRuntime.Bootstrap.lib Dwmapi.lib Shell32.lib Ole32.lib Gdiplus.lib)


target_link_options(OWinLister PRIVATE "$<$<NOT:$<CONFIG:Debug>>:/SUBSYSTEM:WINDOWS>")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/app.manifest")
    target_sources(OWinLister PRIVATE app.manifest)
endif()
set(WINAPP_BIN "${WINAPP_ROOT}/bin/${WINAPP_ARCH}")
if(EXISTS "${WINAPP_BIN}")
    add_custom_command(TARGET OWinLister POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:OWinLister>/runtimes/${WINAPP_ARCH}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${WINAPP_BIN}" "$<TARGET_FILE_DIR:OWinLister>/runtimes/${WINAPP_ARCH}"
        COMMENT "Copying native runtime dependencies into runtimes/${WINAPP_ARCH}")
endif()

# Additional app-local runtime dependencies can be supplied by packaging jobs.
set(OWINLISTER_RUNTIME_PAYLOAD_DIR "" CACHE PATH
    "Additional native runtime files to copy into runtimes/<architecture>")
if(OWINLISTER_RUNTIME_PAYLOAD_DIR)
    if(NOT IS_DIRECTORY "${OWINLISTER_RUNTIME_PAYLOAD_DIR}")
        message(FATAL_ERROR "OWINLISTER_RUNTIME_PAYLOAD_DIR is not a directory")
    endif()
    add_custom_command(TARGET OWinLister POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${OWINLISTER_RUNTIME_PAYLOAD_DIR}" "$<TARGET_FILE_DIR:OWinLister>/runtimes/${WINAPP_ARCH}"
        COMMENT "Copying additional local runtime dependencies")
endif()

install(TARGETS OWinLister RUNTIME DESTINATION .)
install(DIRECTORY "$<TARGET_FILE_DIR:OWinLister>/runtimes/${WINAPP_ARCH}" DESTINATION runtimes)
