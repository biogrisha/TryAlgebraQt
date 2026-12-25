#pragma once
#include <span>
#include <memory>
#include <optional>
#include <vector>
#include <string_view>
#include <string>

namespace TryAlgebraCore::Trs
{
	struct TermIntermediate;
	struct VariableMeta
	{
		// An engaged, empty span is a successful ZeroMulti binding.
		std::optional<std::span<const std::unique_ptr<TermIntermediate>>> captured;
		// Used only when compiling levels and dependencies between patterns.
		bool isCaptured = false;
		int captureSizeNondet = 0;
		enum class Type
		{
			ZeroMulti,
			OneMulti,
			Uni,
		} type = Type::OneMulti;
	};

	struct TermIntermediate
	{
		std::wstring label;
		std::vector<std::unique_ptr<TermIntermediate>> children;
		TermIntermediate* parent = nullptr;
		TermIntermediate* subj = nullptr;
		bool isVariable = false;
		bool isPattern = false;
		std::shared_ptr<VariableMeta> variableMeta;
		bool isPureVar()
		{
			return isVariable
				&& variableMeta.get() != nullptr
				&& !variableMeta->isCaptured;
		}
	};

	void markVariables(std::vector<std::unique_ptr<TermIntermediate>>& pat);

	void termIntermediateToStr(const std::vector<std::unique_ptr<TermIntermediate>>& terms, std::wstring& res);
	std::vector<std::unique_ptr<TermIntermediate>> parseToTermIntermediate(const std::wstring_view& str);

	void copyTermIntermediate(const std::span<const std::unique_ptr<TermIntermediate>>& from
		, std::vector<std::unique_ptr<TermIntermediate>>& to, TermIntermediate* parent = nullptr);

	std::vector<std::unique_ptr<TermIntermediate>> copyTermIntermediate(const std::span<const std::unique_ptr<TermIntermediate>>& from);

	std::unique_ptr<TermIntermediate> copyTermIntermediate(const std::unique_ptr<TermIntermediate>& from);
}
