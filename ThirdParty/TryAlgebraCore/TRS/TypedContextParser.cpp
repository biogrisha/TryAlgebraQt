#include "TypedSyntax.h"
#include <Me/include/MeGlobals.h>
#include <algorithm>
#include <cwctype>
#include <stdexcept>

namespace TryAlgebraCore::Trs::TypedSyntax
{
	namespace
	{
		// Boundary patterns match the unresolved editor structure. Keep the source
		// nodes so a captured limit can later be parsed in the outer scope.
		struct Source
		{
			std::map<const TermIntermediate*, const Node*> originals;
			Forest terms;

			Tree convert(const Node& source)
			{
				auto tree = makeNode(std::wstring(source.tag()));
				originals.emplace(tree.get(), &source);
				for (auto& field : source.fields)
				{
					auto container = makeNode(MeNames::cont);
					for (auto& child : field) append(*container, convert(child));
					append(*tree, std::move(container));
				}
				return tree;
			}

			explicit Source(Nodes nodes)
			{
				for (auto& node : nodes) terms.push_back(convert(node));
			}

			Nodes original(const TermIntermediate& variable) const
			{
				auto span = variable.variableMeta->captured.value();
				return { originals.at(span.front().get()), span.size() };
			}
		};

		bool contains(const TermIntermediate& tree, const Parameter& param)
		{
			if (tree.label == MeNames::typeAnnotation)
				return tree.children[1]->label == L"value:" + param.name;
			return std::ranges::any_of(tree.children, [&](auto& child) { return contains(*child, param); });
		}

		struct Binding
		{
			size_t bodyIndex;
			Parameter body;
			Parameter atom;
		};
	}

	class ContextParser final : public Parser
	{
	public:
		// Detect open(x) F close(x). An explicit [x]F also permits a binder
		// supplied by the closing pattern alone, as in an ordinary definite integral.
		static std::optional<Binding> accepts(const FunctionDefinition& def)
		{
			const auto& p = def.pattern;
			if (def.associativity != Associativity::Unspecified || p.size() < 3 ||
				p.front()->label == MeNames::typeAnnotation) return {};
			for (size_t i = 1; i + 1 < p.size(); ++i)
			{
				if (p[i]->label != MeNames::typeAnnotation ||
					p[i+1]->label == MeNames::typeAnnotation || p[i+1]->label == L",") continue;
				auto body = std::ranges::find_if(def.parameters, [&](auto& param) {
					return contains(*p[i], param);
				});
				if (body == def.parameters.end()) continue;
				auto occurs = [](auto begin, auto end, const Parameter& param) {
					return std::any_of(begin, end, [&](auto& t) { return contains(*t, param); });
				};
				if (occurs(p.begin(), p.begin()+i, *body) || occurs(p.begin()+i+1, p.end(), *body))
					continue;
				for (auto& atom : def.parameters)
				{
					if (!ground(atom.type) || !occurs(p.begin()+i+1, p.end(), atom)) continue;
					if (def.lowering.empty())
					{
						if (!occurs(p.begin(), p.begin()+i, atom)) continue;
					}
					else
					{
						auto expected = L"\u2192" + def.name + L"(";
						for (auto& param : def.parameters)
							if (param.name != atom.name && param.name != body->name)
								expected += param.name + L",";
						expected += L"[" + atom.name + L"]" + body->name + L")";
						if (def.lowering != expected) continue;
					}
					return Binding{ i, *body, atom };
				}
			}
			return {};
		}

		ContextParser(FunctionDefinition&& def, const Binding& binding)
			: Parser(def, TypedParser::ParserKind::Context), bound(binding.atom)
		{
			// addPat shares variable metadata across both boundaries. The closing
			// pattern must reuse any name already captured by the opener.
			auto pattern = std::span(def.pattern);
			openId = delimiters.addPat(boundary(pattern.first(binding.bodyIndex)));
			closeId = delimiters.addPat(boundary(pattern.subspan(binding.bodyIndex + 1)));

			std::erase_if(def.parameters, [&](auto& p) {
				return p.name == binding.body.name || p.name == bound.name;
			});
			for (auto& param : def.parameters)
				arguments.push_back(variables.at(param.name));
			def.parameters.push_back(binding.body);
			def.parameters.push_back(bound);

			// The scope pass groups the parts but does not reduce the function.
			// Its typed application participates in the ordinary priority loop.
			auto group = makeNode(L"context:" + info.name);
			for (auto& param : def.parameters) append(*group, param.pattern());
			def.pattern.clear();
			def.pattern.push_back(std::move(group));
			compile(std::move(def));
		}

		ContextParser* context() override { return this; }

		bool starts(std::wstring_view label) const
		{
			return delimiters.pat(openId).front()->label == label;
		}

		bool opens(std::span<const Tree> input)
		{
			if (!starts(input.front()->label)) return false;
			const bool matched = matchBoundary(openId, input);
			delimiters.clear();
			return matched;
		}

		std::optional<ContextRange> close(const Source& source, Nodes nodes, size_t start, size_t end)
		{
			if (delimiters.pat(closeId).front()->label != nodes[end].tag()) return {};
			const auto bodyStart = start + delimiters.pat(openId).size();
			if (end <= bodyStart) return {};
			// Replay the specific opener after any nested frames have finished.
			// Borrowed captures are live only while matching this pair.
			struct Reset
			{
				PatternMatcher& matcher;
				~Reset() { matcher.clear(); }
			} reset{ delimiters };
			auto terms = std::span(source.terms);
			if (!matchBoundary(openId, terms.subspan(start)) || !matchBoundary(closeId, terms.subspan(end)))
				return {};
			auto& name = source.original(*variables.at(bound.name)).front().text;
			if (name.size() != 1 || !std::iswalpha(name[0])) return {};
			ContextRange range;
			range.width = end + delimiters.pat(closeId).size() - start;
			range.label = L"context:" + info.name;
			range.body = nodes.subspan(bodyStart, end - bodyStart);
			range.atom = name;
			range.atomType = bound.type;
			for (auto* variable : arguments) range.arguments.push_back(source.original(*variable));
			return range;
		}

		size_t openingWidth() const { return delimiters.pat(openId).size(); }

	private:
		Parameter bound;
		PatternMatcher delimiters;
		PatternMatcher::Id openId, closeId;
		std::map<std::wstring, TermIntermediate*> variables;
		std::vector<const TermIntermediate*> arguments;

		Tree boundaryTerm(const TermIntermediate& part, bool insideField)
		{
			if (part.label == MeNames::typeAnnotation)
			{
				auto name = part.children[1]->label.substr(std::wstring_view(L"value:").size());
				auto variable = capture(name);
				if (insideField && name != bound.name)
					variable->variableMeta->type = VariableMeta::Type::OneMulti;
				variables.try_emplace(name, variable.get());
				return variable;
			}
			auto tree = makeNode(part.label);
			for (auto& child : part.children) append(*tree, boundaryTerm(*child, true));
			return tree;
		}

		Forest boundary(std::span<const Tree> parts)
		{
			Forest result;
			for (auto& part : parts) result.push_back(boundaryTerm(*part, false));
			return result;
		}

		bool matchBoundary(PatternMatcher::Id id, std::span<const Tree> input)
		{
			auto width = delimiters.pat(id).size();
			return input.size() >= width && delimiters.match(id, input.first(width));
		}
	};

	std::unique_ptr<Parser> tryContextParser(FunctionDefinition& definition)
	{
		if (auto binding = ContextParser::accepts(definition))
			return std::make_unique<ContextParser>(std::move(definition), *binding);
		if (!definition.lowering.empty()) throw std::invalid_argument("Invalid context declaration");
		return {};
	}

	std::optional<Contexts> groupContexts(Nodes nodes, const std::vector<ContextParser*>& parsers)
	{
		Contexts groups;
		if (std::ranges::none_of(nodes, [&](auto& node) {
			return std::ranges::any_of(parsers, [&](auto* parser) { return parser->starts(node.tag()); });
		})) return groups;

		Source source(nodes);
		struct Frame { ContextParser* parser; size_t start; };
		std::vector<Frame> stack;
		for (size_t pos = 0; pos < nodes.size();)
		{
			if (!stack.empty())
			{
				auto [parser, start] = stack.back();
				if (auto range = parser->close(source, nodes, start, pos))
				{
					stack.pop_back();
					pos = start + range->width;
					// Inner scopes are elaborated when the outer atom is in scope.
					if (stack.empty()) groups.emplace(start, std::move(*range));
					continue;
				}
			}
			auto opener = std::ranges::find_if(parsers, [&](auto* parser) {
				return parser->opens(std::span(source.terms).subspan(pos));
			});
			if (opener == parsers.end()) ++pos;
			else
			{
				stack.push_back({ *opener, pos });
				pos += (*opener)->openingWidth();
			}
		}
		if (!stack.empty()) return {};
		return groups;
	}
}
