#include "TypedSyntax.h"
#include <Me/include/MeGlobals.h>
#include <algorithm>
#include <stdexcept>

namespace TryAlgebraCore::Trs::TypedSyntax
{
	using Kind = TypedParser::ParserKind;

	Parser::Parser(const FunctionDefinition& definition, Kind kind)
		: info{ definition.name, kind, definition.precedence }
	{
	}

	void Parser::compile(FunctionDefinition&& definition)
	{
		// Declarations have independent capture sets, even when they use identical names.
		patternId = matcher.addPat(std::move(definition.pattern));
		auto call = makeNode(MeNames::term);
		append(*call, makeNode(info.name));
		auto& params = definition.parameters;
		const bool binder = info.kind == Kind::Context;
		const auto regular = params.size() - (binder ? 2 : 0);
		for (size_t i = 0; i < regular; ++i)
			append(*call, params[i].pattern());
		if (binder)
		{
			auto& body = params[regular];
			auto& bound = params.back();
			auto abstraction = makeNode(L"abs");
			append(*abstraction, bound.pattern());
			append(*abstraction, body.pattern());
			append(*call, typed({ L"Abs", { bound.type, body.type } }, std::move(abstraction)));
		}
		Forest replacement;
		replacement.push_back(typed(definition.result, std::move(call)));
		// If a repeated value has two different annotations, also check its types.
		for (auto& [first, repeated] : definition.repeatedTypes)
		{
			replacement.push_back(typeTree(first));
			replacement.push_back(typeTree(repeated));
		}
		instanceId = matcher.addInst(std::move(replacement));
		notation = std::move(definition.notation);
		parameters = std::move(definition.parameters);
	}

	Tree Parser::match(std::span<const Tree> input)
	{
		if (!matcher.match(patternId, input)) return {};
		struct Reset
		{
			PatternMatcher& matcher;
			~Reset() { matcher.clear(); }
		} reset{ matcher };
		auto output = matcher.instantiate(instanceId);
		for (size_t i = 1; i < output.size(); i += 2)
			if (readType(*output[i]) != readType(*output[i + 1])) return {};
		return std::move(output.front());
	}

	bool Parser::applyOnce(Forest& input)
	{
		const auto width = matcher.pat(patternId).size();
		if (width > input.size()) return false;
		const auto last = input.size() - width;
		for (size_t offset = 0; offset <= last; ++offset)
		{
			const auto start = info.kind == Kind::InfixRightAssoc ? last - offset : offset;
			auto replacement = match(std::span(input).subspan(start, width));
			if (!replacement) continue;
			input[start] = std::move(replacement);
			input.erase(input.begin() + start + 1, input.begin() + start + width);
			return true;
		}
		return false;
	}

	namespace
	{
		bool hole(const Tree& term) { return term->label == MeNames::typeAnnotation; }

		bool literal(const Tree& term)
		{
			return term->children.empty() && term->label != L"(" &&
				term->label != L")" && term->label != L",";
		}

		// A field is parsed bottom up to exactly one argument.
		bool structured(const Tree& term)
		{
			if (hole(term) || term->children.empty()) return false;
			if (term->label == L"\\fr" && term->children.size() != 2) return false;
			if ((term->label == L"\\sup" || term->label == L"\\sub") && term->children.size() != 1)
				return false;
			return std::ranges::all_of(term->children, [](auto& field) {
				return field->children.size() == 1 && hole(field->children[0]);
			});
		}

		template<Kind K>
		struct NotationParser : Parser
		{
			explicit NotationParser(FunctionDefinition&& definition) : Parser(definition, K)
			{
				compile(std::move(definition));
			}
		};

		template<Kind K>
		struct InfixParser : NotationParser<K>
		{
			using NotationParser<K>::NotationParser;
			static bool accepts(const FunctionDefinition& definition)
			{
				if ((definition.associativity == Associativity::Right) != (K == Kind::InfixRightAssoc))
					return false;
				const auto& p = definition.pattern;
				// An empty operator between two arguments denotes juxtaposition.
				return p.size() >= 2 && hole(p.front()) && hole(p.back()) &&
					std::all_of(p.begin() + 1, p.end() - 1, literal);
			}
		};

		using InfixLeftAssocParser = InfixParser<Kind::InfixLeftAssoc>;
		using InfixRightAssocParser = InfixParser<Kind::InfixRightAssoc>;

		struct FunctionParser : NotationParser<Kind::Function>
		{
			using NotationParser::NotationParser;
			static bool accepts(const FunctionDefinition& definition)
			{
				const auto& p = definition.pattern;
				if (definition.associativity != Associativity::Unspecified || p.back()->label != L")")
					return false;
				auto open = std::ranges::find(p, L"(", &TermIntermediate::label);
				if (open == p.end() || !std::all_of(p.begin(), open, literal)) return false;
				// Both sin(x) and (x,y) have comma-separated argument slots.
				bool expectArgument = true;
				for (auto it = open + 1; it != p.end() - 1; ++it)
				{
					if (expectArgument ? !hole(*it) : (*it)->label != L",") return false;
					expectArgument = !expectArgument;
				}
				return !expectArgument;
			}
		};

		struct StructuredParser : NotationParser<Kind::Structured>
		{
			using NotationParser::NotationParser;
			static bool accepts(const FunctionDefinition& definition)
			{
				return definition.associativity == Associativity::Unspecified &&
					definition.pattern.size() == 1 && structured(definition.pattern.front());
			}
		};

		template<Kind K>
		struct UnaryParser : NotationParser<K>
		{
			using NotationParser<K>::NotationParser;
			static bool accepts(const FunctionDefinition& definition)
			{
				const auto& p = definition.pattern;
				if (definition.associativity != Associativity::Unspecified || p.size() < 2) return false;
				if constexpr (K == Kind::Prefix)
					return hole(p.back()) && std::all_of(p.begin(), p.end() - 1, literal);
				// A script supplies an additional argument in its own container.
				return hole(p.front()) && (std::all_of(p.begin() + 1, p.end(), literal) ||
					(p.size() == 2 && structured(p.back())));
			}
		};

		using PrefixParser = UnaryParser<Kind::Prefix>;
		using PostfixParser = UnaryParser<Kind::Postfix>;
	}

	std::unique_ptr<Parser> makeParser(FunctionDefinition&& definition)
	{
		if (auto context = tryContextParser(definition)) return context;
		if (InfixLeftAssocParser::accepts(definition))
			return std::make_unique<InfixLeftAssocParser>(std::move(definition));
		if (InfixRightAssocParser::accepts(definition))
			return std::make_unique<InfixRightAssocParser>(std::move(definition));
		if (FunctionParser::accepts(definition))
			return std::make_unique<FunctionParser>(std::move(definition));
		if (PostfixParser::accepts(definition))
			return std::make_unique<PostfixParser>(std::move(definition));
		if (PrefixParser::accepts(definition))
			return std::make_unique<PrefixParser>(std::move(definition));
		if (StructuredParser::accepts(definition))
			return std::make_unique<StructuredParser>(std::move(definition));
		throw std::invalid_argument("Unsupported function pattern or associativity");
	}
}
