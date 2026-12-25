#pragma once

#include "TypedParser.h"
#include "PatternMatcher.h"
#include <map>

namespace TryAlgebraCore::Trs::TypedSyntax
{
	using Type = TermType;
	using Tree = std::unique_ptr<TermIntermediate>;
	using Forest = std::vector<Tree>;

	// MeParser supplies the structure. Keep the original spelling too, since
	// MeOverset represents both an overset and a type annotation.
	struct Node
	{
		std::wstring text;
		std::vector<std::vector<Node>> fields;

		std::wstring_view tag() const
		{
			return std::wstring_view(text).substr(0, text.find(L"\\{"));
		}
	};
	using Nodes = std::span<const Node>;

	Tree makeNode(std::wstring label);
	void append(TermIntermediate& parent, Tree child);
	Tree capture(std::wstring name);
	Tree typeTree(const Type& type);
	Type readType(const TermIntermediate& tree);
	Tree typed(const Type& type, Tree value);
	bool ground(const Type& type);

	struct Parameter
	{
		std::wstring name;
		Type type;

		Tree pattern() const { return typed(type, capture(L"value:" + name)); }
	};

	enum class Associativity { Unspecified, Left, Right };

	struct FunctionDefinition
	{
		std::wstring name;
		Type result;
		int precedence = 0;
		Associativity associativity = Associativity::Unspecified;
		std::vector<Parameter> parameters;
		std::vector<std::pair<Type, Type>> repeatedTypes;
		Forest pattern;
		std::vector<Node> notation;
		std::wstring lowering;
	};

	class ContextParser;

	class Parser
	{
	public:
		virtual ~Parser() = default;
		bool applyOnce(Forest& input);
		virtual ContextParser* context() { return nullptr; }
		const TypedParser::ParserInfo info;
		std::vector<Node> notation;
		std::vector<Parameter> parameters;

	protected:
		Parser(const FunctionDefinition& definition, TypedParser::ParserKind kind);
		void compile(FunctionDefinition&& definition);

	private:
		Tree match(std::span<const Tree> input);
		PatternMatcher matcher;
		PatternMatcher::Id patternId{};
		PatternMatcher::Id instanceId{};
	};

	using ParserList = std::vector<std::unique_ptr<Parser>>;
	std::unique_ptr<Parser> makeParser(FunctionDefinition&& definition);
	std::unique_ptr<Parser> tryContextParser(FunctionDefinition& definition);

	// Spans refer to the original Me nodes, never to the matcher's borrowed captures.
	struct ContextRange
	{
		size_t width;
		std::wstring label;
		std::vector<Nodes> arguments;
		Nodes body;
		std::wstring atom;
		Type atomType;
	};

	using Contexts = std::map<size_t, ContextRange>;
	std::optional<Contexts> groupContexts(Nodes nodes, const std::vector<ContextParser*>& parsers);
}
