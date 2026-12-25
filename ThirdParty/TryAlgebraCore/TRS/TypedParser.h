#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace TryAlgebraCore
{
	class MeBase;
}

namespace TryAlgebraCore::Trs
{
	struct TermType
	{
		std::wstring name;
		std::vector<TermType> arguments;
		bool variable = false;
		bool operator==(const TermType&) const = default;
	};

	struct TypedTerm
	{
		enum class Kind { Atom, Application, Abstraction };
		Kind kind;
		std::wstring name; // For an abstraction, the atom bound in its only child.
		TermType type;
		std::vector<TypedTerm> arguments;
		bool operator==(const TypedTerm&) const = default;
	};

	class TypedParser
	{
	public:
		// Pass MeParser containers and the original text indexed by their source ranges.
		// One declaration per line. Invalid declarations throw std::invalid_argument.
		TypedParser(const MeBase& declarations, std::wstring_view source);

		// Greedy, no backtracking. A selection must reduce to exactly one typed term.
		std::optional<TypedTerm> parse(const MeBase& selection, std::wstring_view source) const;

	private:
		struct Grammar;
		std::shared_ptr<const Grammar> m_grammar;
	};
}
