#include "TypedParser.h"
#include "TypedSyntax.h"
#include <Me/include/MeParser.h>
#include <Me/include/MeContainer.h>
#include <Me/include/MeGlobals.h>
#include <mutex>
#include <Me/include/MeBase.h>
#include <algorithm>
#include <cwctype>
#include <map>
#include <set>
#include <span>
#include <stdexcept>

namespace TryAlgebraCore::Trs
{
	namespace TypedSyntax
	{
		using Term = TypedTerm;
		using Kind = Term::Kind;
		using Types = std::map<std::wstring, Type>;

		std::vector<Node> read(const MeBase& container, std::wstring_view source)
		{
			std::vector<Node> nodes;
			for (auto& child : container.getChildren())
			{
				auto start = child->getChFrom();
				auto end = child->getChTo();
				if (start >= end || end > source.size())
					throw std::invalid_argument("Invalid MeParser source range");
				Node node{ std::wstring(source.substr(start, end - start)) };
				for (auto& field : child->getChildren())
					node.fields.push_back(read(*field, source));
				nodes.push_back(std::move(node));
			}
			return nodes;
		}

		bool space(const Node& node)
		{
			return node.text.size() == 1 && std::iswspace(node.text[0]);
		}

		std::wstring join(Nodes nodes)
		{
			std::wstring result;
			for (auto& node : nodes)
				if (!space(node))
					result += node.text;
			return result;
		}

		std::wstring variable(const Node& node)
		{
			if (node.tag() != L"\\vr\\uni" || node.fields.size() != 1 || join(node.fields[0]).empty())
				throw std::invalid_argument("Expected a single-term pattern variable");
			return join(node.fields[0]);
		}

		void stripSpaces(std::vector<Node>& nodes)
		{
			std::erase_if(nodes, space);
			for (auto& node : nodes)
				for (size_t i = 0; i < node.fields.size(); ++i)
					if (i != 0 || node.tag() != L"\\tp")
						stripSpaces(node.fields[i]);
		}

		// A word can itself be a structured Me node or a parenthesized type.
		std::vector<Nodes> words(Nodes line)
		{
			std::vector<Nodes> result;
			int depth = 0;
			size_t start = 0;
			for (size_t i = 0; i < line.size(); ++i)
			{
				if (line[i].text == L"(") ++depth;
				if (line[i].text == L")" && --depth < 0)
					throw std::invalid_argument("Unmatched type parenthesis");
				if (!depth && space(line[i]))
				{
					if (i > start) result.push_back(line.subspan(start, i - start));
					start = i + 1;
				}
			}
			if (depth) throw std::invalid_argument("Unclosed type parenthesis");
			if (start < line.size()) result.push_back(line.subspan(start));
			return result;
		}

		using Words = std::span<const Nodes>;

		Type parseType(Words parts)
		{
			if (parts.empty()) throw std::invalid_argument("Missing type");
			auto first = parts.front();
			if (first.front().text == L"(" || first[0].tag() == L"\\tp")
			{
				if (parts.size() != 1) throw std::invalid_argument("Expected a type constructor");
				if (first.size() >= 2 && first.back().text == L")")
					return parseType(words(first.subspan(1, first.size() - 2)));
				if (first.size() == 1 && first[0].fields.size() == 2)
					return parseType(words(first[0].fields[1]));
				throw std::invalid_argument("Invalid type parameter");
			}
			if (first.size() == 1 && first[0].tag() == L"\\vr\\uni")
			{
				if (parts.size() != 1) throw std::invalid_argument("Applied type variable");
				return { variable(first[0]), {}, true };
			}
			Type type{ join(first) };
			for (size_t i = 1; i < parts.size(); ++i)
				type.arguments.push_back(parseType(parts.subspan(i, 1)));
			return type;
		}

		Tree makeNode(std::wstring label)
		{
			auto tree = std::make_unique<TermIntermediate>();
			tree->label = std::move(label);
			return tree;
		}

		void append(TermIntermediate& parent, Tree child)
		{
			child->parent = &parent;
			parent.children.push_back(std::move(child));
		}

		Tree capture(std::wstring name)
		{
			auto tree = makeNode(std::move(name));
			tree->isVariable = true;
			tree->variableMeta = std::make_shared<VariableMeta>();
			tree->variableMeta->type = VariableMeta::Type::Uni;
			return tree;
		}

		// Types are matcher subtrees. Keeping type and value captures in separate
		// namespaces lets a declaration use the same spelling for both.
		Tree typeTree(const Type& type)
		{
			if (type.variable) return capture(L"type:" + type.name);
			auto tree = makeNode(type.name);
			for (auto& arg : type.arguments) append(*tree, typeTree(arg));
			return tree;
		}

		Type readType(const TermIntermediate& tree)
		{
			Type type{ tree.label };
			for (auto& child : tree.children) type.arguments.push_back(readType(*child));
			return type;
		}

		Tree typed(const Type& type, Tree value)
		{
			auto tree = makeNode(MeNames::typeAnnotation);
			append(*tree, typeTree(type));
			append(*tree, std::move(value));
			return tree;
		}

		Tree atom(const std::wstring& name, const Type& type)
		{
			auto value = makeNode(L"atom");
			append(*value, makeNode(name));
			return typed(type, std::move(value));
		}

		// Keep the entire reduction in TermIntermediate form. Only the public
		// result needs conversion back to a TypedTerm.
		Term readTerm(const TermIntermediate& tree, std::wstring_view binders = {})
		{
			auto& value = *tree.children[1];
			auto type = readType(*tree.children[0]);
			if (value.label == L"abs")
			{
				auto binder = readTerm(*value.children[0]);
				auto inner = std::wstring(binders) + binder.name;
				return { Kind::Abstraction, binder.name, std::move(type), { readTerm(*value.children[1], inner) } };
			}
			if (value.label == L"patternVariable")
				return { Kind::PatternVariable, value.children[0]->label, std::move(type) };
			auto kind = value.label == L"atom" ? Kind::Atom : Kind::Application;
			Term result{ kind, value.children[0]->label, std::move(type) };
			// ContextParser accepts one-letter binders.
			result.bound = kind == Kind::Atom && result.name.size() == 1 && binders.find(result.name) != binders.npos;
			for (size_t i = 1; i < value.children.size(); ++i)
				result.arguments.push_back(readTerm(*value.children[i], binders));
			return result;
		}

		void collectVariables(const Type& type, std::set<std::wstring>& names)
		{
			if (type.variable) names.insert(type.name);
			for (auto& arg : type.arguments) collectVariables(arg, names);
		}

		bool ground(const Type& type)
		{
			return !type.variable && std::ranges::all_of(type.arguments, ground);
		}

		Forest compile(Nodes nodes, FunctionDefinition& rule, std::set<std::wstring>& variables)
		{
			Forest pattern;
			for (auto& part : nodes)
			{
				if (space(part)) continue;
				if (part.tag() == L"\\tp")
				{
					if (part.fields.size() != 2 || part.fields[1].size() != 1)
						throw std::invalid_argument("Expected a typed parameter");
					Parameter param{ variable(part.fields[1][0]), parseType(words(part.fields[0])) };
					collectVariables(param.type, variables);
					auto first = std::ranges::find(rule.parameters, param.name, &Parameter::name);
					if (first == rule.parameters.end())
						rule.parameters.push_back(param);
					else if (first->type != param.type)
						rule.repeatedTypes.emplace_back(first->type, param.type);
					pattern.push_back(param.pattern());
				}
				else
				{
					auto literal = makeNode(std::wstring(part.tag()));
					for (auto& field : part.fields)
					{
						auto container = makeNode(MeNames::cont);
						for (auto& child : compile(field, rule, variables))
							append(*container, std::move(child));
						append(*literal, std::move(container));
					}
					pattern.push_back(std::move(literal));
				}
			}
			return pattern;
		}

	}

	using namespace TypedSyntax;

	namespace
	{
		std::wstring typeText(const TermType& type)
		{
			if (type.name == L"Abs" && type.arguments.size() == 2)
				return L"[" + typeText(type.arguments[0]) + L"]" + typeText(type.arguments[1]);
			std::wstring result = type.name;
			for (auto& arg : type.arguments)
				result += arg.arguments.empty() ? L" " + arg.name : L" (" + typeText(arg) + L")";
			return result;
		}

		void appendMdoc(std::wstring& result, const TypedTerm& term)
		{
			result += L"\\tp\\{" + typeText(term.type) + L"\\,";
			switch (term.kind)
			{
			case TypedTerm::Kind::Atom:
				result += term.name;
				break;
			case TypedTerm::Kind::PatternVariable:
				result += L"\\vr\\uni\\{" + term.name + L"\\}";
				break;
			case TypedTerm::Kind::Application:
				result += L"\\trm\\" + std::to_wstring(term.arguments.size()) + L"\\{" + term.name;
				for (auto& arg : term.arguments)
				{
					result += L"\\,";
					appendMdoc(result, arg);
				}
				result += L"\\}";
				break;
			case TypedTerm::Kind::Abstraction:
				result += L"[" + term.name + L"]";
				appendMdoc(result, term.arguments.at(0));
				break;
			}
			result += L"\\}";
		}
	}

	std::wstring TermType::toString() const
	{
		return typeText(*this);
	}

	std::wstring TypedTerm::toMdoc() const
	{
		std::wstring result;
		appendMdoc(result, *this);
		return result;
	}

	struct TypedParser::Grammar
	{
		ParserList parsers;
		std::vector<ContextParser*> contextParsers;
		Types atoms;
		// Parser copies share compiled patterns, whose capture slots are mutable.
		mutable std::mutex parseMutex;

		explicit Grammar(Nodes lines)
		{
			std::vector<FunctionDefinition> definitions;
			bool canBind = false;
			while (!lines.empty())
			{
				auto end = std::ranges::find(lines, L"\n", &Node::text);
				auto line = lines.first(end - lines.begin());
				lines = lines.subspan(line.size() + (end != lines.end()));
				while (!line.empty() && space(line.front())) line = line.subspan(1);
				if (line.empty()) continue;
				if (line.front().text == L"\u2192")
				{
					if (!canBind) throw std::invalid_argument("No binder to lower");
					definitions.back().lowering = join(line);
					canBind = false;
					continue;
				}

				auto colon = std::ranges::find(line, L":", &Node::text);
				if (colon == line.end()) throw std::invalid_argument("Missing declaration colon");
				auto lhs = line.first(colon - line.begin());
				auto rhs = words(line.subspan(lhs.size() + 1));
				if (join(lhs).empty() || rhs.empty()) throw std::invalid_argument("Empty declaration");
				FunctionDefinition rule;
				std::set<std::wstring> variables;
				auto pattern = compile(lhs, rule, variables);
				if (rule.parameters.empty())
				{
					auto type = parseType(rhs);
					if (!ground(type) || !atoms.emplace(join(lhs), type).second)
						throw std::invalid_argument("Expected a unique atom with a ground type");
					canBind = false;
					continue;
				}
				// Every replacement must consume literal notation or at least two pieces.
				if (pattern.size() == 1 && pattern.front()->label == MeNames::typeAnnotation)
					throw std::invalid_argument("A bare hole can reduce forever");
				if (join(rhs.back()) == L"right" || join(rhs.back()) == L"left")
				{
					rule.associativity = join(rhs.back()) == L"right" ? Associativity::Right : Associativity::Left;
					rhs.pop_back();
				}
				if (rhs.empty()) throw std::invalid_argument("Missing signature");
				auto last = join(rhs.back());
				if (last.find_first_not_of(L"0123456789") == std::wstring::npos)
				{
					try { rule.precedence = std::stoi(last); }
					catch (const std::out_of_range&) { throw std::invalid_argument("Precedence too large"); }
					rhs.pop_back();
				}
				if (rhs.size() < 2) throw std::invalid_argument("Missing return type or function name");
				rule.name = join(rhs.back());
				rhs.pop_back();
				rule.result = parseType(rhs);
				std::set<std::wstring> required;
				collectVariables(rule.result, required);
				if (!std::ranges::includes(variables, required))
					throw std::invalid_argument("Unbound variable in return type");
				rule.pattern = std::move(pattern);
				rule.notation.assign(lhs.begin(), lhs.end());
				stripSpaces(rule.notation);
				// A fixed fraction before '(' is the name of a function. Match
				// its complete spelling just as callPrefix does, without trying
				// to type its numerator and denominator as expressions.
				const auto& head = rule.notation.front();
				if (rule.notation.size() > 1 && rule.notation[1].text == L"(" &&
					head.tag() == L"\\fr" && head.fields.size() == 2 &&
					std::ranges::all_of(head.fields, [](const auto& field) {
						return !field.empty() && std::ranges::all_of(field, [](const Node& n) {
							return n.fields.empty();
						});
					}))
					rule.pattern.front() = makeNode(head.text);
				definitions.push_back(std::move(rule));
				canBind = true;
			}
			std::ranges::stable_sort(definitions, {}, &FunctionDefinition::precedence);
			for (auto& definition : definitions)
			{
				auto& parser = parsers.emplace_back(makeParser(std::move(definition)));
				if (auto context = parser->context()) contextParsers.push_back(context);
			}
		}

		Tree annotated(const Node& node, const Types& scope, bool pattern) const
		{
			if (node.fields.size() != 2 || node.fields[1].empty()) return {};
			Type type;
			try { type = parseType(words(node.fields[0])); }
			catch (const std::invalid_argument&) { return {}; }
			if (!ground(type)) return {};
			auto& value = node.fields[1];
			if (pattern && value.size() == 1 && value.front().tag() == L"\\vr\\uni")
			{
				// Preserve the marker through reduction. A literal with this same
				// spelling must never become a substitution site.
				auto hole = makeNode(L"patternVariable");
				append(*hole, makeNode(variable(value.front())));
				return typed(type, std::move(hole));
			}
			if (std::ranges::all_of(value, [](const Node& n) {
				return n.fields.empty() && (std::iswalnum(n.text.front()) || n.text == L"_");
			}))
			{
				auto name = join(value);
				if (auto it = scope.find(name); it != scope.end() && it->second != type) return {};
				return atom(name, type);
			}
			auto term = reduce(value, scope, pattern);
			if (!term || readType(*term->children[0]) != type) return {};
			return term;
		}

		// In twice(t) the leading t belongs to the function name, even when t
		// is a declared atom. Keep the whole call prefix literal until reduction.
		size_t callPrefix(Nodes nodes) const
		{
			for (auto& parser : parsers)
			{
				if (parser->info.kind != TypedParser::ParserKind::Function) continue;
				auto& notation = parser->notation;
				for (size_t i = 0; i < notation.size() && i < nodes.size(); ++i)
				{
					if (notation[i].text != nodes[i].text) break;
					if (nodes[i].text == L"(") return i + 1;
				}
			}
			return 0;
		}

		Tree reduce(Nodes nodes, const Types& scope, bool pattern = false) const
		{
			auto groups = groupContexts(nodes, contextParsers);
			if (!groups) return {};
			const auto size = nodes.size();
			Forest input;
			while (!nodes.empty())
			{
				if (auto group = groups->find(size - nodes.size()); group != groups->end())
				{
					const auto& range = group->second;
					auto term = makeNode(range.label);
					for (auto argument : range.arguments)
					{
						auto value = reduce(argument, scope, pattern);
						if (!value) return {};
						append(*term, std::move(value));
					}
					auto local = scope;
					local[range.atom] = range.atomType;
					auto body = reduce(range.body, local, pattern);
					if (!body) return {};
					append(*term, std::move(body));
					append(*term, atom(range.atom, range.atomType));
					input.push_back(std::move(term));
					nodes = nodes.subspan(range.width);
					continue;
				}
				// Finish parenthesized arguments before considering the operators
				// outside them. In (a+b)/c/d, c/d must not reduce first.
				auto prefix = callPrefix(nodes);
				if (prefix || nodes.front().text == L"(")
				{
					if (!prefix) prefix = 1;
					Forest call;
					for (auto& part : nodes.first(prefix)) call.push_back(makeNode(part.text));
					size_t start = prefix;
					int depth = 1;
					for (size_t i = prefix; i < nodes.size(); ++i)
					{
						if (nodes[i].text == L"(") ++depth;
						if (nodes[i].text == L")") --depth;
						if (depth && !(depth == 1 && nodes[i].text == L",")) continue;
						auto argument = reduce(nodes.subspan(start, i - start), scope, pattern);
						if (!argument) return {};
						call.push_back(std::move(argument));
						call.push_back(makeNode(nodes[i].text));
						start = i + 1;
						if (!depth) break;
					}
					if (depth) return {};
					for (auto& parser : parsers)
						if (parser->info.kind == TypedParser::ParserKind::Function && parser->applyOnce(call))
							break;
					if (call.size() == 1) input.push_back(std::move(call.front()));
					else if (call.size() == 3 && prefix == 1) input.push_back(std::move(call[1]));
					else return {};
					nodes = nodes.subspan(start);
					continue;
				}
				const auto& node = nodes.front();
				size_t consumed = 1;
				Tree piece;
				if (node.tag() == L"\\tp")
				{
					piece = annotated(node, scope, pattern);
					if (!piece) return {};
					input.push_back(std::move(piece));
					nodes = nodes.subspan(1);
					continue;
				}
				// Prefer a declared decorated atom such as V_1 over V followed by a script.
				std::wstring spelling;
				for (size_t i = 0; i < nodes.size(); ++i)
				{
					spelling += nodes[i].text;
					auto it = scope.lower_bound(spelling);
					if (it == scope.end() || !it->first.starts_with(spelling)) break;
					if (it->first == spelling)
					{
						piece = atom(spelling, it->second);
						consumed = i + 1;
					}
				}

				if (!piece)
				{
					piece = makeNode(std::wstring(node.tag()));
					for (auto& field : node.fields)
					{
						auto value = reduce(field, scope, pattern);
						if (!value) return {};
						auto container = makeNode(MeNames::cont);
						append(*container, std::move(value));
						append(*piece, std::move(container));
					}
				}
				input.push_back(std::move(piece));
				nodes = nodes.subspan(consumed);
			}

			for (size_t i = 0; i < parsers.size();)
			{
				if (parsers[i]->applyOnce(input)) i = 0;
				else ++i;
			}
			if (input.size() != 1 || input.front()->label != MeNames::typeAnnotation) return {};
			return std::move(input.front());
		}
	};

	TypedParser::TypedParser(const MeBase& declarations, std::wstring_view source)
		: m_grammar(std::make_shared<Grammar>(read(declarations, source)))
	{
	}

	std::vector<TypedParser::ParserInfo> TypedParser::parsers() const
	{
		std::vector<ParserInfo> list;
		for (auto& parser : m_grammar->parsers) list.push_back(parser->info);
		return list;
	}

	const TypedParser::Variables& TypedParser::atoms() const
	{
		return m_grammar->atoms;
	}

	std::optional<TypedTerm> TypedParser::parsePattern(const std::wstring& text) const
	{
		auto nodes = read(*MeParser::parseDocument(text), text);
		stripSpaces(nodes);
		std::lock_guard lock(m_grammar->parseMutex);
		auto tree = m_grammar->reduce(nodes, {}, true);
		if (!tree) return {};
		return readTerm(*tree);
	}

	std::optional<TypedTerm> TypedParser::parse(const std::wstring& text, const Variables& locals) const
	{
		auto nodes = read(*MeParser::parseDocument(text), text);
		stripSpaces(nodes);
		auto scope = m_grammar->atoms;
		for (auto& [name, type] : locals) scope[name] = type;
		std::lock_guard lock(m_grammar->parseMutex);
		auto tree = m_grammar->reduce(nodes, scope);
		if (!tree) return {};
		return readTerm(*tree);
	}

	// Reuse the defining notation, including editor fields, for ordinary formula output.
	std::wstring TypedParser::format(const TypedTerm& term, const Variables& locals) const
	{
		using K = ParserKind;
		auto render = [&](auto&& self, const TypedTerm& t, const ParserInfo* parent, bool first) -> std::wstring
		{
			if (t.kind == Kind::PatternVariable) return t.toMdoc();
			if (t.kind == Kind::Atom)
			{
				if (t.bound || locals.contains(t.name) || m_grammar->atoms.contains(t.name)) return t.name;
				return t.toMdoc();
			}
			auto it = std::ranges::find_if(m_grammar->parsers, [&](auto& p) {
				return p->info.name == t.name &&
					p->parameters.size() == t.arguments.size() + (p->info.kind == K::Context);
			});
			if (it == m_grammar->parsers.end()) throw std::invalid_argument("No notation for term");
			auto& parser = **it;
			auto& info = parser.info;
			auto emitNodes = [&](auto&& emit, Nodes nodes, bool nested) -> std::wstring
			{
				std::wstring result;
				for (auto& node : nodes)
				{
					if (node.tag() == L"\\tp")
					{
						auto name = variable(node.fields[1][0]);
						auto pos = std::ranges::find(parser.parameters, name, &Parameter::name);
						auto index = static_cast<size_t>(pos - parser.parameters.begin());
						if (info.kind == K::Context && index == t.arguments.size())
							result += t.arguments.back().name;
						else
						{
							auto& arg = t.arguments.at(index);
							bool grouped = nested || info.kind == K::Function || info.kind == K::Context;
							result += self(self, arg.kind == Kind::Abstraction ? arg.arguments.at(0) : arg,
								grouped ? nullptr : &info, &node == &nodes.front());
						}
					}
					else if (node.fields.empty()) result += node.text;
					else
					{
						result += std::wstring(node.tag()) + L"\\{";
						for (size_t i = 0; i < node.fields.size(); ++i)
						{
							if (i) result += L"\\,";
							result += emit(emit, node.fields[i], true);
						}
						result += L"\\}";
					}
				}
				return result;
			};
			auto text = emitNodes(emitNodes, parser.notation, false);
			if (parent && info.kind != K::Function && info.kind != K::Structured && info.kind != K::Context &&
				(info.precedence > parent->precedence || (info.precedence == parent->precedence &&
				(info.name != parent->name || first == (parent->kind == K::InfixRightAssoc)))))
				return L"(" + text + L")";
			return text;
		};
		return render(render, term, nullptr, false);
	}

	std::optional<TypedTerm> TypedParser::parse(const MeBase& selection, std::wstring_view source) const
	{
		auto nodes = read(selection, source);
		stripSpaces(nodes);
		std::lock_guard lock(m_grammar->parseMutex);
		auto tree = m_grammar->reduce(nodes, m_grammar->atoms);
		if (!tree) return {};
		return readTerm(*tree);
	}
}
