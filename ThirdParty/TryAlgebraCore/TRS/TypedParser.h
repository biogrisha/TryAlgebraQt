#pragma once

#include <memory>
#include <map>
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
		std::wstring toString() const;
		bool operator==(const TermType&) const = default;
	};

	struct TypedTerm
	{
		enum class Kind { Atom, PatternVariable, Application, Abstraction };
		Kind kind;
		std::wstring name; // For an abstraction, the atom bound in its only child.
		TermType type;
		std::vector<TypedTerm> arguments;
		// An occurrence bound by an enclosing abstraction is distinct from a
		// free atom with the same spelling and type.
		bool bound = false;
		bool operator==(const TypedTerm&) const = default;
		std::wstring toMdoc() const;
	};

	class TypedParser
	{
	public:
		enum class ParserKind
		{
			InfixLeftAssoc, InfixRightAssoc, Function, Prefix, Postfix, Structured, Context
		};
		struct ParserInfo
		{
			std::wstring name;
			ParserKind kind;
			int precedence;
			bool operator==(const ParserInfo&) const = default;
		};

		// In the order tried after each successful reduction.
		std::vector<ParserInfo> parsers() const;
		using Variables = std::map<std::wstring, TermType>;
		const Variables& atoms() const;
		// Equations use explicit typed variables and literals, with no document scope.
		std::optional<TypedTerm> parsePattern(const std::wstring& text) const;
		std::optional<TypedTerm> parse(const std::wstring& text, const Variables& locals) const;
		std::wstring format(const TypedTerm& term, const Variables& locals = {}) const;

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
