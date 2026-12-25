cmake_minimum_required (VERSION 3.10)

add_executable(TryAlgebraTest 
    TryAlgebraTest.cpp 
    Navigation.h
    MathDocumentTest.h
    DocumentsModelTest.h
    TestHelpers.h
    SelectionTest.h
    TextBufferTest.h
    ParseTest.h
    StepTest.h
    TestGlobals.h
    TextPosToMePathTest.h
    TestFramework.h
    IsLastLineTest.h
    ConvertMeToTermsTest.h
    VariatorTest.h
    Prints.h
    PatternMatchingTest.h
    DiophantineSolver.h
    MeParserGenericTest.h
    MeSimpleToStrTest.h
)

target_link_libraries(TryAlgebraTest 
    PRIVATE 
    TryAlgebraCore
    Application
    Qt6::Core
)

add_executable(TrsTest TrsTest.cpp)
target_link_libraries(TrsTest PRIVATE TryAlgebraCore)
add_test(NAME Trs COMMAND TrsTest)

add_executable(TypedParserTest TypedParserTest.cpp)
target_link_libraries(TypedParserTest PRIVATE TryAlgebraCore)
add_test(NAME TypedParser COMMAND TypedParserTest "${CMAKE_CURRENT_SOURCE_DIR}/typed")

add_executable(TypeAnnotationTest TypeAnnotationTest.cpp)
target_link_libraries(TypeAnnotationTest PRIVATE Applicationplugin Application Qt6::Quick)
add_test(NAME TypeAnnotation COMMAND TypeAnnotationTest -platform offscreen)
if(WIN32)
    set_tests_properties(TypeAnnotation PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endif()
