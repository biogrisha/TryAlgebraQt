#pragma once
#include "PatternMatchingHelpers.h"
#include <MathEditor/include/TextBuffer.h>
#include <string_view>
#include "OperatorElaborator.h"
#include <variant>

namespace TryAlgebraCore::Trs
{
	struct FunctionsFile
	{
		std::wstring filePath;
		std::wstring declarations;
	};

	struct Formula
	{
		std::wstring name;
		std::vector<std::wstring> equality;
	};

	struct FormulasFile
	{
		std::wstring filePath;
		std::wstring parserFilePath;
		std::wstring trsFilePath;
		std::vector<Formula> formulas;
	};

	struct ParserFile
	{
		std::wstring filePath;
		std::unique_ptr<OperatorElaborator> operatorElaborator;
	};

	struct TrsFile
	{
		std::wstring filePath;
		std::vector<std::pair<std::wstring, std::wstring>> rules;
	};

	using ProjectFile = std::variant<FunctionsFile, FormulasFile, ParserFile, TrsFile, std::monostate>;

	class FileParser
	{
	public:
		ProjectFile parse(const std::wstring& string, const std::wstring& filePath);
	private:
		std::optional<ParserFile> handleParserFile();
		bool waitToken(const std::wstring& token);
		std::wstring_view m_str;
		int m_pos = 0;
	};

}
