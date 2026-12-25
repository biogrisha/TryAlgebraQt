//#include <gtest/gtest.h>
//#include <gmock/gmock.h>
#include "Prints.h"
#include "TestFramework.h"
//#include "Navigation.h"
#include "MathDocumentTest.h"
//#include "SelectionTest.h"
//#include "TextBufferTest.h"
//#include "ParseTest.h"
//#include "TextPosToMePathTest.h"
//#include "StepTest.h"
//#include "IsLastLineTest.h"
//#include "ConvertMeToTermsTest.h"
//#include "VariatorTest.h"
//#include "DiophantineSolver.h"
//#include "MeParserGenericTest.h"
//#include "MeSimpleToStrTest.h"
#include "PatternMatchingTest.h"
#include "DocumentsModelTest.h"

int main(int argc, char* argv[])
{
	TestFramework::runAllTests();
	//testing::InitGoogleTest(&argc, argv);
	//return RUN_ALL_TESTS();
	return 0;
}
