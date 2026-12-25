#pragma once
#include "FileParser.h"
#include "TermElaborator.h"
#include "TypedParser.h"

namespace TryAlgebraCore::Trs
{
	struct FormulaRes
	{
		std::wstring formulaName;
		std::vector<TypedTerm> forms;
		int matchedPart = 1;
		std::wstring functionsPath;
		TypedParser::Variables parameters;
	};

	struct FileRes
	{
		std::wstring filePath;
		std::vector<FormulaRes> formulas;
	};

	class FormulasSystem
	{
	public:
		using Variables = TypedParser::Variables;
		void clear();
		void addFile(const std::wstring& document, const std::wstring& filePath);
		void compile();
		const std::wstring& compilingFile() const { return m_compilingFile; }
		const auto& functions() const { return m_functions; }
		const auto& termElaborators() const { return m_termElaborators; }
		struct RuleSet
		{
			std::wstring functionsPath;
			std::wstring trsPath;
			auto operator<=>(const RuleSet&) const = default;
		};
		std::vector<RuleSet> simplifiers() const;
		std::optional<std::wstring> simplify(const std::wstring& selection,
			const Variables& locals, const RuleSet& rules) const;
		std::vector<FileRes> findFormulas(const std::wstring& selection, const Variables& locals) const;
		std::optional<std::wstring> instantiate(const FormulaRes& formula, int part,
			const Variables& locals, const std::map<std::wstring, std::wstring>& inputs) const;

	private:
		struct Equation
		{
			std::wstring name;
			std::vector<TypedTerm> forms;
		};
		struct Bundle
		{
			std::wstring path;
			RuleSet rules;
			std::vector<Equation> formulas;
		};
		std::wstring m_compilingFile;
		std::map<std::wstring, ProjectFile> m_files;
		std::map<std::wstring, TypedParser> m_functions;
		std::map<RuleSet, std::vector<Equation>> m_rules;
		std::map<std::wstring, std::unique_ptr<TermElaborator>> m_termElaborators;
		std::vector<Bundle> m_bundles;
	};
}
