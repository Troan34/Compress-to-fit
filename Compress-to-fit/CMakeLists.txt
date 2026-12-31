add_library(project_logic SHARED)

set(CLANG_TIDY_OPT
        clang-tidy
        --use-color
        "--header-filter=${CMAKE_CURRENT_SOURCE_DIR}/src/.*"
)

set_target_properties(project_logic PROPERTIES
        CXX_CLANG_TIDY ""
        CXX_SCAN_FOR_MODULES ON
        CXX_MODULE_STD ON
)



target_sources(
    project_logic
    PUBLIC FILE_SET CXX_MODULES FILES
        "src/parser/cli_parser.cppm"
        "src/util/utils.cppm"
        "src/util/containers/tzf_file.cppm"
        "src/util/containers/ring_buffer.cppm"
        "src/util/containers/ordered_list.cppm"
        "src/util/core_utils.cppm"
        "src/util/containers/containers.cppm"
        "src/util/containers/thread_pool.cppm"
        "src/models/models.cppm"
        "src/models/LZ77/lz77.cppm"
        "src/models/deflate/deflate.cppm"
        "src/util/text_style.cppm"
        "src/util/fixed_string.cppm"
        "src/models/concurrent_model.cppm"
        "src/util/serialization/serializable.cppm"
        "src/util/memory/fixed_pool.cppm"
        "src/util/serialization/bitreader.cppm"
    PRIVATE
)

target_sources(
    project_logic
    PUBLIC
        "src/parser/cli_parser.cpp"
        "src/common/comp_options.hpp"
        "src/common/error_warn_print.hpp"
        "src/common/sink.hpp"
        "src/common/parser_options_type.hpp"
)

#set_target_properties(project_logic PROPERTIES CXX_CLANG_TIDY ${CLANG_TIDY_OPT})



FetchContent_GetProperties(mio SOURCE_DIR mio_SOURCE_DIR)
target_include_directories(project_logic SYSTEM PUBLIC "${mio_SOURCE_DIR}/include")
target_compile_definitions(project_logic PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(project_logic PRIVATE hwy)



#add the main executable
add_executable(Compress-to-fit)
set_target_properties(Compress-to-fit PROPERTIES 
    OUTPUT_NAME "ctf"
    CXX_SCAN_FOR_MODULES ON
    CXX_MODULE_STD ON
    CXX_CLANG_TIDY ""
)
target_link_libraries(Compress-to-fit PRIVATE project_logic)

target_sources(Compress-to-fit PRIVATE "Compress-to-fit.cpp")

target_sources(
    Compress-to-fit
    PRIVATE FILE_SET CXX_MODULES FILES
        "src/cli/sink.cppm"
)

target_compile_features(Compress-to-fit PRIVATE cxx_std_23)
set_target_properties(Compress-to-fit PROPERTIES CXX_CLANG_TIDY ${CLANG_TIDY_OPT})


#add the gui executable
add_executable(Compress-to-fit-gui)
set_target_properties(Compress-to-fit-gui PROPERTIES
        OUTPUT_NAME "ctf_gui"
        CXX_SCAN_FOR_MODULES ON
        CXX_MODULE_STD ON
        CXX_CLANG_TIDY ""
)
target_link_libraries(Compress-to-fit-gui PRIVATE project_logic)

target_link_libraries(
        Compress-to-fit-gui
        PRIVATE
        Qt6::Quick
        Qt6::Qml
        Qt6::Widgets
)

target_sources(Compress-to-fit-gui PRIVATE "Compress-to-fit-gui.cpp")
target_compile_options(Compress-to-fit-gui PRIVATE -Wno-c++98-compat -Wno-c++98-compat-pedantic)
target_compile_features(Compress-to-fit-gui PRIVATE cxx_std_23)
set_target_properties(Compress-to-fit-gui PROPERTIES CXX_CLANG_TIDY ${CLANG_TIDY_OPT})

set_source_files_properties(qml/common/Style.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(Compress-to-fit-gui
        URI CompressToFit
        VERSION 1.0

        SOURCES
            src/gui/common.hpp

        QML_FILES
            qml/Main.qml
            qml/common/FileEntry.qml
            qml/common/InteractiveDropArea.qml
            qml/common/SettingsPanel.qml
            qml/common/Style.qml
            qml/common/InformationPopup.qml

        RESOURCES
            qml/icons/docs_24dp_E3E3E3_FILL1_wght400_GRAD0_opsz24.svg
            qml/icons/folder_24dp_E3E3E3_FILL1_wght400_GRAD0_opsz24.svg
            qml/icons/photo_24dp_E3E3E3_FILL1_wght400_GRAD0_opsz24.svg
            qml/icons/files_24dp_E3E3E3_FILL0_wght400_GRAD0_opsz24.svg
            qml/icons/folder_open_24dp_E3E3E3_FILL0_wght400_GRAD0_opsz24.svg
)

set(QML_INCLUDES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
)
target_include_directories(Compress-to-fit-gui PRIVATE
    ${QML_INCLUDES}#What is this bullshit Qt????
)

target_compile_definitions(Compress-to-fit-gui PRIVATE
    $<$<CONFIG:Debug>:QT_QML_DEBUG>
)

target_sources(
    Compress-to-fit-gui
    PRIVATE
        "src/gui/interface.hpp"
        "src/gui/interface.cpp"
        "src/gui/fs_helper.hpp"
        "src/gui/fs_helper.cpp"
        "src/gui/common.hpp"
        "src/gui/sink.hpp"
        "src/gui/sink.cpp"
)

#add the tests executable
add_executable(tests)
set_target_properties(tests PROPERTIES
        CXX_SCAN_FOR_MODULES ON
        CXX_MODULE_STD ON
        CXX_CLANG_TIDY ""
)
target_link_libraries(tests PRIVATE
        project_logic
        Catch2::Catch2WithMain
        mio
)
target_compile_options(tests PRIVATE $<$<CXX_COMPILER_ID:Clang,GNU>:-Wno-everything>)

target_sources(
    tests
    PRIVATE
        "test/util/utils.cpp"
)

add_test(NAME validate_output COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test/scripts/validate_output.py $<TARGET_FILE:Compress-to-fit>)

set_target_properties(tests PROPERTIES CXX_CLANG_TIDY "")


#platform dependent flags
if(MSVC)
    target_link_options(project_logic PUBLIC "/STACK:10485760")
    target_compile_options(project_logic PUBLIC "/utf-8")
elseif(APPLE)
    target_link_options(project_logic PUBLIC "LINKER:-stack_size,0x1000000")
elseif(WIN32 AND NOT MSVC) # MinGW
    target_link_options(project_logic PUBLIC "-Wl,--stack,10485760")
else() # Linux
    target_link_options(project_logic PUBLIC "LINKER:-z,stack-size=10485760")
endif()

include(Catch)
catch_discover_tests(tests)

if(TARGET __cmake_cxx_std_23)
    set_property(
            TARGET __cmake_cxx_std_23
            PROPERTY CXX_CLANG_TIDY ""
    )
endif()