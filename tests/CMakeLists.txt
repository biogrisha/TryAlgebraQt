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

# Keep the experimental reducer independent of the application and its plugins.
add_library(TypedParser STATIC
    ../ThirdParty/TryAlgebraCore/TRS/TypedParser.cpp
    ../ThirdParty/TryAlgebraCore/TRS/TypedParser.h
)
target_link_libraries(TypedParser PUBLIC TryAlgebraCore)

add_executable(TypedParserTest TypedParserTest.cpp)
target_link_libraries(TypedParserTest PRIVATE TypedParser)
add_test(NAME TypedParser COMMAND TypedParserTest "${CMAKE_CURRENT_SOURCE_DIR}/typed")
