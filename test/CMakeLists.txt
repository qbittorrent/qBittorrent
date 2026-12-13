find_package(Qt6 REQUIRED COMPONENTS Test)

enable_testing(true)
add_custom_target(check COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure)

include_directories("../src")

set(testFiles
    testalgorithm.cpp
    testbittorrentpeeraddress.cpp
    testbittorrenttorrentdescriptor.cpp
    testbittorrenttrackerentry.cpp
    testconceptsexplicitlyconvertibleto.cpp
    testconceptsstringable.cpp
    testglobal.cpp
    testhttprequestparser.cpp
    testorderedset.cpp
    testpath.cpp
    testrssautodownloadrule.cpp
    testutilsbytearray.cpp
    testutilscompare.cpp
    testutilsdatetime.cpp
    testutilsdict.cpp
    testutilsfs.cpp
    testutilsgzip.cpp
    testutilshashvalue.cpp
    testutilsio.cpp
    testutilsmisc.cpp
    testutilsnet.cpp
    testutilsnumber.cpp
    testutilsstring.cpp
    testutilsversion.cpp
)

set(webUITestFiles
    testwebuirequestorigin.cpp
    testwebuitranslationutils.cpp
)

if (WEBUI)
    list(APPEND testFiles ${webUITestFiles})
endif()

if (GUI)
    list(APPEND testFiles testsearchjobwidget.cpp)
endif()

foreach(testFile ${testFiles})
    get_filename_component(testFilename "${testFile}" NAME_WLE)

    add_executable("${testFilename}" "${testFile}")
    target_link_libraries("${testFilename}" PRIVATE Qt::Test qbt_base)
    if (testFile IN_LIST webUITestFiles)
        target_link_libraries("${testFilename}" PRIVATE qbt_webui)
    endif()

    add_test(NAME "${testFilename}" COMMAND "${testFilename}")

    add_dependencies(check "${testFilename}")
endforeach()

if (GUI)
    target_link_libraries(testsearchjobwidget PRIVATE qbt_gui $<TARGET_NAME_IF_EXISTS:qbt_webui>)
    target_sources(testsearchjobwidget PRIVATE ../src/searchengine/searchengine.qrc)
    set_tests_properties(testsearchjobwidget PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
