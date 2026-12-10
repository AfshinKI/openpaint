cmake_minimum_required(VERSION 3.28)
project(OpenPaint VERSION 3.1.0 LANGUAGES CXX)
if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
endif()

set(OPENPAINT_VERSION_SUFFIX "" CACHE STRING "SemVer prerelease suffix; empty for stable")
set(OPENPAINT_INSTALL_KIND "source" CACHE STRING "source, portable, appimage, flatpak, system, macos, or windows")
set_property(CACHE OPENPAINT_INSTALL_KIND PROPERTY STRINGS source portable appimage flatpak system macos windows)
if(NOT OPENPAINT_INSTALL_KIND MATCHES "^(source|portable|appimage|flatpak|system|macos|windows)$")
    message(FATAL_ERROR "Invalid OPENPAINT_INSTALL_KIND")
endif()
set(OPENPAINT_VERSION "${PROJECT_VERSION}")
set(OPENPAINT_CHANNEL "stable")
if(NOT OPENPAINT_VERSION_SUFFIX STREQUAL "")
    if(NOT OPENPAINT_VERSION_SUFFIX MATCHES "^[0-9A-Za-z]+([.-][0-9A-Za-z]+)*$")
        message(FATAL_ERROR "Invalid OPENPAINT_VERSION_SUFFIX")
    endif()
    string(APPEND OPENPAINT_VERSION "-${OPENPAINT_VERSION_SUFFIX}")
    set(OPENPAINT_CHANNEL "prerelease")
    if(OPENPAINT_VERSION_SUFFIX STREQUAL "dev")
        set(OPENPAINT_CHANNEL "development")
    endif()
endif()
configure_file(src/platform/BuildConfig.h.in generated/BuildConfig.h @ONLY)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/utf-8 /experimental:deterministic "/pathmap:${CMAKE_SOURCE_DIR}=.")
    add_link_options("/PDBALTPATH:%_PDB%")
endif()
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}=."
        "-fdebug-prefix-map=${CMAKE_BINARY_DIR}=./build")
endif()

option(OPENPAINT_SANITIZERS "Enable address and undefined-behavior sanitizers" OFF)
if(OPENPAINT_SANITIZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "Sanitizer preset requires GCC or Clang")
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Concurrent Network Svg PrintSupport Widgets)
qt_standard_project_setup(REQUIRES 6.8)
include(CTest)
add_library(openpaint_document STATIC src/document/Document.cpp src/tools/Gradient.cpp src/tools/BackgroundRemoval.cpp src/tools/Fill.cpp src/tools/ColorSelect.cpp src/tools/Brush.cpp src/tools/Shape.cpp src/tools/Text.cpp src/tools/Transform.cpp)
target_include_directories(openpaint_document PUBLIC src)
target_link_libraries(openpaint_document PUBLIC Qt6::Gui)
target_compile_options(openpaint_document PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/W4;/utf-8>" "$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall;-Wextra;-Wpedantic>")
find_package(ZLIB REQUIRED)
find_package(LibArchive REQUIRED)
add_library(openpaint_io STATIC src/io/PngIo.cpp src/io/ImageIo.cpp src/io/OraIo.cpp)
target_link_libraries(openpaint_io PUBLIC openpaint_document PRIVATE ZLIB::ZLIB LibArchive::LibArchive Qt6::Svg)
target_compile_options(openpaint_io PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/W4;/utf-8>" "$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall;-Wextra;-Wpedantic>")
if(APPLE)
    add_library(openpaint_mac_update_state STATIC src/updates/MacUpdateState.mm)
    target_include_directories(openpaint_mac_update_state PUBLIC src)
    target_compile_options(openpaint_mac_update_state PRIVATE -fobjc-arc)
    target_link_libraries(openpaint_mac_update_state PRIVATE "-framework Foundation")
endif()
add_subdirectory(qml)

qt_add_executable(openpaint src/app/main.cpp)
if(WIN32)
    set_target_properties(openpaint PROPERTIES WIN32_EXECUTABLE TRUE)
    add_executable(openpaint_launcher WIN32 src/platform/WindowsLauncher.cpp)
    target_link_libraries(openpaint_launcher PRIVATE shell32 user32 bcrypt)
    target_compile_definitions(openpaint_launcher PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00)
    set_target_properties(openpaint_launcher PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(APPLE)
    add_executable(openpaint_mac_launcher src/platform/MacLauncher.mm)
    target_include_directories(openpaint_mac_launcher PRIVATE src)
    target_compile_options(openpaint_mac_launcher PRIVATE -fobjc-arc)
    target_link_libraries(openpaint_mac_launcher PRIVATE openpaint_mac_update_state "-framework AppKit")
    qt_add_executable(openpaint_icon_tool tools/macos_icon.cpp)
    target_link_libraries(openpaint_icon_tool PRIVATE Qt6::Gui)
    set_target_properties(openpaint PROPERTIES
        MACOSX_BUNDLE TRUE OUTPUT_NAME OpenPaint
        MACOSX_BUNDLE_GUI_IDENTIFIER io.github.AfshinKI.OpenPaint
        MACOSX_BUNDLE_BUNDLE_NAME OpenPaint
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in")
endif()
target_link_libraries(openpaint PRIVATE openpaint_ui openpaint_uiplugin Qt6::QuickControls2)
target_compile_options(openpaint PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/W4;/utf-8>" "$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall;-Wextra;-Wpedantic>")

if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    function(add_openpaint_qtest name target)
        if(WIN32)
            # Qt's GUI executable default can route QtTest output to the debugger.
            # Keep test processes on the console and retain a first-run file log.
            set_target_properties(${target} PROPERTIES WIN32_EXECUTABLE FALSE)
            file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-logs")
            add_test(NAME "${name}" COMMAND ${target} ${ARGN}
                -o "${CMAKE_CURRENT_BINARY_DIR}/test-logs/${name}.txt,txt" -o -,txt)
        else()
            add_test(NAME "${name}" COMMAND ${target} ${ARGN})
        endif()
    endfunction()
    if(APPLE)
        qt_add_executable(openpaint_macglass_tests tests/unit/tst_macglass.mm)
        target_link_libraries(openpaint_macglass_tests PRIVATE openpaint_ui Qt6::Test "-framework AppKit")
        set_source_files_properties(tests/unit/tst_macglass.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        add_openpaint_qtest(macos-native-glass openpaint_macglass_tests)
        set_tests_properties(macos-native-glass PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=cocoa;QT_QUICK_BACKEND=rhi;QSG_RHI_BACKEND=metal")
    endif()
    qt_add_executable(openpaint_drawingtools_tests tests/unit/tst_drawingtools.cpp)
    target_link_libraries(openpaint_drawingtools_tests PRIVATE openpaint_document Qt6::Test)
    add_openpaint_qtest(drawing-tools openpaint_drawingtools_tests)
    qt_add_executable(openpaint_screencapture_tests tests/unit/tst_screencapture.cpp)
    target_link_libraries(openpaint_screencapture_tests PRIVATE openpaint_ui openpaint_uiplugin Qt6::Test)
    add_openpaint_qtest(screen-capture openpaint_screencapture_tests)
    qt_add_executable(openpaint_screenshot_tests tests/unit/tst_screenshot.cpp)
    target_link_libraries(openpaint_screenshot_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(screenshot-delivery openpaint_screenshot_tests)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_package(Qt6 REQUIRED COMPONENTS DBus)
        target_link_libraries(openpaint_screencapture_tests PRIVATE PkgConfig::XCB)
        qt_add_executable(openpaint_linuxscreencapture_tests tests/unit/tst_linuxscreencapture.cpp)
        target_link_libraries(openpaint_linuxscreencapture_tests PRIVATE openpaint_ui Qt6::Test Qt6::DBus PkgConfig::PIPEWIRE)
        add_openpaint_qtest(screenshot-portal openpaint_linuxscreencapture_tests)
    endif()
    qt_add_executable(openpaint_print_tests tests/unit/tst_print.cpp)
    target_link_libraries(openpaint_print_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(printing openpaint_print_tests)
    set_tests_properties(printing PROPERTIES TIMEOUT 30)
    qt_add_executable(openpaint_portableupdates_tests tests/unit/tst_portableupdates.cpp)
    target_link_libraries(openpaint_portableupdates_tests PRIVATE openpaint_ui Qt6::Test LibArchive::LibArchive)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_openpaint_qtest(portable-updates openpaint_portableupdates_tests)
    endif()
    qt_add_executable(openpaint_windowsupdates_tests tests/unit/tst_windowsupdates.cpp)
    target_link_libraries(openpaint_windowsupdates_tests PRIVATE openpaint_ui Qt6::Test LibArchive::LibArchive)
    add_openpaint_qtest(windows-updates openpaint_windowsupdates_tests)
    qt_add_executable(openpaint_macupdates_tests tests/unit/tst_macupdates.cpp)
    target_link_libraries(openpaint_macupdates_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(macos-update-assets openpaint_macupdates_tests)
    add_executable(openpaint_windowslauncher_tests tests/unit/tst_windowslauncher.cpp)
    target_include_directories(openpaint_windowslauncher_tests PRIVATE src)
    if(WIN32)
        target_link_libraries(openpaint_windowslauncher_tests PRIVATE shell32)
    endif()
    add_test(NAME windows-launcher-arguments COMMAND openpaint_windowslauncher_tests)
    qt_add_executable(openpaint_layers_tests tests/unit/tst_layers.cpp)
    target_link_libraries(openpaint_layers_tests PRIVATE openpaint_ui Qt6::Test LibArchive::LibArchive)
    add_openpaint_qtest(layers openpaint_layers_tests)
    qt_add_executable(openpaint_blur_tests tests/unit/tst_blur.cpp)
    target_link_libraries(openpaint_blur_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(blur-support openpaint_blur_tests)
    qt_add_executable(openpaint_update_tests tests/unit/tst_updates.cpp)
    target_link_libraries(openpaint_update_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(updates openpaint_update_tests)
    qt_add_executable(openpaint_appinfo_tests tests/unit/tst_appinfo.cpp)
    target_link_libraries(openpaint_appinfo_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(app-info openpaint_appinfo_tests)
    qt_add_executable(openpaint_imageio_tests tests/unit/tst_imageio.cpp)
    target_link_libraries(openpaint_imageio_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(image-io openpaint_imageio_tests)
    qt_add_executable(openpaint_transform_tests tests/unit/tst_transform.cpp)
    target_link_libraries(openpaint_transform_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(transform openpaint_transform_tests)
    qt_add_executable(openpaint_clipboard_tests tests/unit/tst_clipboard.cpp)
    target_link_libraries(openpaint_clipboard_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(clipboard openpaint_clipboard_tests)
    if(WIN32)
        add_openpaint_qtest(windows-screen-capture openpaint_screencapture_tests isolatedWindowsGrab)
        set_tests_properties(windows-screen-capture PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=windows")
        qt_add_executable(openpaint_nativeclipboard_tests tests/windows/tst_nativeclipboard.cpp)
        target_link_libraries(openpaint_nativeclipboard_tests PRIVATE openpaint_ui Qt6::Test user32)
        add_openpaint_qtest(windows-native-clipboard openpaint_nativeclipboard_tests)
        set_tests_properties(windows-native-clipboard PROPERTIES TIMEOUT 30
            ENVIRONMENT "QT_QPA_PLATFORM=windows")
    endif()
    qt_add_executable(openpaint_text_tests tests/unit/tst_text.cpp)
    target_link_libraries(openpaint_text_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(text openpaint_text_tests)
    qt_add_executable(openpaint_canvas_tests tests/unit/tst_canvas.cpp)
    target_link_libraries(openpaint_canvas_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(canvas openpaint_canvas_tests)
    qt_add_executable(openpaint_colors_tests tests/unit/tst_colors.cpp)
    target_link_libraries(openpaint_colors_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(colors openpaint_colors_tests)
    qt_add_executable(openpaint_editor_tests tests/unit/tst_editor.cpp)
    target_link_libraries(openpaint_editor_tests PRIVATE openpaint_ui Qt6::Test)
    add_openpaint_qtest(editor openpaint_editor_tests)
    qt_add_executable(openpaint_io_tests tests/unit/tst_pngio.cpp)
    target_link_libraries(openpaint_io_tests PRIVATE openpaint_io Qt6::Test ZLIB::ZLIB)
    add_openpaint_qtest(png-io openpaint_io_tests)
    qt_add_executable(openpaint_document_tests tests/unit/tst_document.cpp)
    target_link_libraries(openpaint_document_tests PRIVATE openpaint_document Qt6::Test)
    add_openpaint_qtest(document openpaint_document_tests)
    qt_add_executable(openpaint_shell_tests tests/ui/tst_shell.cpp)
    target_link_libraries(openpaint_shell_tests PRIVATE
        openpaint_ui openpaint_uiplugin Qt6::QuickControls2 Qt6::Test)
    target_compile_options(openpaint_shell_tests PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/W4;/utf-8>" "$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall;-Wextra;-Wpedantic>")
    if(WIN32)
        target_link_libraries(openpaint_shell_tests PRIVATE Psapi)
    endif()
    # Keep each bounded shell shard below 30 seconds as coverage grows.
    # Cocoa's window/animation lifecycle is slower than the offscreen backend.
    # Keep the same 30-second bound for each behavior instead of timing out
    # an entire multi-behavior group before its later cases can execute.
    function(add_shell_tests name)
        if(APPLE)
            foreach(behavior IN LISTS ARGN)
                add_openpaint_qtest("${name}-${behavior}" openpaint_shell_tests "${behavior}" -v2)
                set_tests_properties("${name}-${behavior}" PROPERTIES TIMEOUT 30
                    ENVIRONMENT "QT_QPA_PLATFORM=cocoa;QT_QUICK_BACKEND=rhi;QSG_RHI_BACKEND=metal")
            endforeach()
        else()
            add_openpaint_qtest("${name}" openpaint_shell_tests ${ARGN})
            set_tests_properties("${name}" PROPERTIES TIMEOUT 30)
        endif()
    endfunction()
    add_shell_tests(shell
        launchAndResize
        toolCursorsAndIndicators
        fillModeMenu
        eraserModeMenu
        themedApplicationIcon
        splineKeyboardWorkflow
        selectAllKeyboard
        floatingToolControls
        quickActionPlacement
        themeActions
        keyboardAboutAndEscape
        drawingAndTransforms
        interruptedStrokeAndRightPan
        welcomeWorkflow
        glassSetupWorkflow
        updatesWorkflow)
    add_shell_tests(shell-editing
        gridAndNavigatorWorkflow
        fitAndMinimumWidthClearControls
        floatingShapeToolbar
        smartGuidesWorkflow
        layersWorkflow
        invertColorsWorkflow
        coloredRibbonWorkflow
        regionZoomToolWorkflow
        rulersWorkflow
        zoomSliderWorkflow
        saveAsFormatChoices
        extensionlessSaveDialog
        exportDialogWorkflow
        resizeDialogWorkflow
        ribbonActionMemory
        imageTransformWorkflow
        freeFormSelectionWorkflow
        colorSelectionWorkflow
        clipboardMoveWorkflow
        rectangularSelectionWorkflow)
    add_shell_tests(shell-text
        fontPickerWorkflow
        inlineTextWorkflow
        textRangeFormattingWorkflow
        textInsertionFormatsWorkflow
        transparentBackgroundChoice
        canvasCornerResize
        cornerResizeHandles)
    add_shell_tests(shell-more
        textToolbarOutsideClickCommit
        chordAndPanLifecycle
        unsavedCancelAndSaveClose
        failedSavePreventsClose
        fileDialogCancel
        saveDialogsPreserveAuthorizedFilename
        nativePortalWorkflow
        keyboardFileWorkflow
        topRightControls
        roundedClientCorners
        frostedToolSelection
        glassAppearanceSettings
        glassBackdropRendering
        actualFloatingPanelBlur
        fileMenuBackdropBlur)
    add_shell_tests(shell-controls
        screenshotToolbarWorkflow
        screenshotWindowLifecycle
        brushSettingsWorkflow
        shapeRotationHandle
        selectionAngleKeyboard
        dashedOutlineMenu
        brushMainActivation
        ribbonShapeKeyboard
        shapeStyleMenus
        shapeOptionsKeyboard
        brushMenuKeyboardAndLayout)
    add_shell_tests(shell-colors
        fillOptionsLayout
        toolIconCursors
        keyboardToolsAndAccessibility
        keyboardControlsAndAccessibility
        customColorEditor
        toolbarSlotAndRoleWorkflow
        renderTiming
        quitClosesWindow)
    add_test(NAME cli-version COMMAND openpaint --version)
    set_tests_properties(cli-version PROPERTIES
        PASS_REGULAR_EXPRESSION "OpenPaint ${OPENPAINT_VERSION}" TIMEOUT 10)
endif()

if(BUILD_TESTING)
    find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
    if(APPLE)
        add_executable(openpaint_mac_update_probe tests/macos/LauncherProbe.cpp)
        target_link_libraries(openpaint_mac_update_probe PRIVATE openpaint_mac_update_state)
        add_executable(openpaint_mac_stage_probe tests/macos/StageProbe.cpp)
        target_link_libraries(openpaint_mac_stage_probe PRIVATE openpaint_ui)
        add_test(NAME macos-update-lifecycle COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_SOURCE_DIR}/tests/macos/test_updates.py"
            --launcher $<TARGET_FILE:openpaint_mac_launcher>
            --probe $<TARGET_FILE:openpaint_mac_update_probe>
            --stage $<TARGET_FILE:openpaint_mac_stage_probe>)
        set_tests_properties(macos-update-lifecycle PROPERTIES TIMEOUT 180)
    endif()
    if(WIN32)
        add_executable(openpaint_launcher_probe tests/windows/LauncherProbe.cpp)
        target_compile_definitions(openpaint_launcher_probe PRIVATE UNICODE _UNICODE)
        set_target_properties(openpaint_launcher_probe PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        add_test(NAME windows-launcher-lifecycle COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_SOURCE_DIR}/tests/windows/test_launcher.py"
            --launcher $<TARGET_FILE:openpaint_launcher> --probe $<TARGET_FILE:openpaint_launcher_probe>)
        set_tests_properties(windows-launcher-lifecycle PROPERTIES TIMEOUT 60)
    endif()
    find_program(CLANG_FORMAT NAMES clang-format-18 clang-format REQUIRED)
    add_custom_target(format-check
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/check_format.py"
            --clang-format "${CLANG_FORMAT}" --qmlformat "$<TARGET_FILE:Qt6::qmlformat>"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        VERBATIM)

    file(GLOB OPENPAINT_QML_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/qml/*.qml")

    # Unlike the generated all_qmllint target, this explicitly fails on warnings.
    add_custom_target(qml-lint
        COMMAND Qt6::qmllint --max-warnings 0 -I "${CMAKE_BINARY_DIR}/qml"
            --resource "${CMAKE_BINARY_DIR}/qml/.qt/rcc/qmake_OpenPaint.qrc"
            --resource "${CMAKE_BINARY_DIR}/qml/.qt/rcc/openpaint_ui_raw_qml_0.qrc"
            ${OPENPAINT_QML_FILES}
        DEPENDS openpaint_ui
        VERBATIM)

endif()

include(GNUInstallDirs)
install(TARGETS openpaint BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(NOT APPLE AND NOT WIN32)
install(FILES packaging/io.github.AfshinKI.OpenPaint.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/io.github.AfshinKI.OpenPaint.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES qml/icons/app.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps RENAME io.github.AfshinKI.OpenPaint.svg)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/io.github.AfshinKI.OpenPaint)
install(FILES README.md CHANGELOG.md DESTINATION ${CMAKE_INSTALL_DOCDIR})

endif()
