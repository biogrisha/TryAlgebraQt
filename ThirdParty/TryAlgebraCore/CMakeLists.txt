find_package(glm REQUIRED)
find_package(Boost REQUIRED COMPONENTS signals2)
# Create a library target
add_library(TryAlgebraCore STATIC 
	Actions/MatrixScaling.cpp
	Actions/MatrixScaling.h
	Actions/SimpleTree.cpp
	Actions/SimpleTree.h

	MathEditor/include/MathDocument.h
	MathEditor/include/TextBuffer.h
	MathEditor/include/DocumentNavigation.h
	MathEditor/include/Structs.h
	MathEditor/include/TreeDisplay.h
	MathEditor/include/DocumentHistory.h
	MathEditor/include/KeyBinding.h

	MathEditor/src/MathDocument.cpp
	MathEditor/src/TextBuffer.cpp
	MathEditor/src/DocumentNavigation.cpp
	MathEditor/src/TreeDisplay.cpp
	MathEditor/src/DocumentHistory.cpp
	MathEditor/src/KeyBinding.cpp


	Me/include/MeBase.h
	Me/include/MeCharacter.h
	Me/include/MeParser.h
	Me/include/MeNewLine.h
	Me/include/MeContainer.h
	Me/include/MeBlock.h
	Me/include/MeGlobals.h
	Me/include/MeFromTo.h
	Me/include/MeAtlas.h
	Me/include/MeVariable.h
	Me/include/MeTerm.h
	Me/include/MeScript.h
	Me/include/MeFraction.h
	Me/include/MeSprite.h	
	Me/include/MeBracket.h
	Me/include/MeMatrix.h
	Me/include/MeOverset.h

	Me/src/MeBase.cpp
	Me/src/MeCharacter.cpp
	Me/src/MeParser.cpp
	Me/src/MeNewLine.cpp
	Me/src/MeContainer.cpp
	Me/src/MeBlock.cpp
	Me/src/MeFromTo.cpp
	Me/src/MeAtlas.cpp
	Me/src/MeVariable.cpp
	Me/src/MeTerm.cpp
	Me/src/MeScript.cpp
	Me/src/MeFraction.cpp
	Me/src/MeSprite.cpp
	Me/src/MeBracket.cpp
	Me/src/MeMatrix.cpp
	Me/src/MeOverset.cpp

	Helpers/include/MeHelpers.h
	Helpers/include/EnumFlags.h
	Helpers/src/MeHelpers.cpp 

	TRS/Trs.h
	TRS/Trs.cpp
	TRS/TermIntermediate.h
	TRS/TermIntermediate.cpp
	TRS/PatternMatcher.h
	TRS/PatternMatcherInternal.h
	TRS/PatternCompiler.cpp
	TRS/CaptureLengthSolver.cpp
	TRS/PatternMatcher.cpp
	TRS/PatternMatchingHelpers.h
	TRS/PatternMatchingHelpers.cpp
	TRS/MeParserGeneric.h
	TRS/MeParserGeneric.cpp
	TRS/TermElaborator.h
	TRS/TermElaborator.cpp
	TRS/TokenMatcher.h
	TRS/TokenMatcher.cpp
	TRS/ElaborationUtils.h
	TRS/ElaborationUtils.cpp
	TRS/FormulasSystem.h
	TRS/FormulasSystem.cpp
	TRS/FileParser.h
	TRS/FileParser.cpp
	TRS/OperatorElaborator.h
	TRS/OperatorElaborator.cpp
	TRS/TypedSyntax.h
	TRS/TypedFunctionParsers.cpp
	TRS/TypedContextParser.cpp
	TRS/TypedParser.cpp
	TRS/TypedParser.h
)

# Set include directories
target_include_directories(TryAlgebraCore
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(TryAlgebraCore
		PUBLIC
		MyRTTI
		glm::glm
		MathDocumentRendering
)
