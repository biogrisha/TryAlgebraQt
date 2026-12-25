#include "TypedParser.h"
#include "PatternMatcher.h"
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
	namespace
	{
		using Type = TermType;
		using Term = TypedTerm;
		using Kind = Term::Kind;
		using Types = std::map<std::wstring, Type>;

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

		using Tree = std::unique_ptr<TermIntermediate>;
		using Forest = std::vector<Tree>;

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
		Term readTerm(const TermIntermediate& tree)
		{
			auto& value = *tree.children[1];
			auto type = readType(*tree.children[0]);
			if (value.label == L"abs")
			{
				auto binder = readTerm(*value.children[0]);
				return { Kind::Abstraction, binder.name, std::move(type), { readTerm(*value.children[1]) } };
			}
			auto kind = value.label == L"atom" ? Kind::Atom : Kind::Application;
			Term result{ kind, value.children[0]->label, std::move(type) };
			for (size_t i = 1; i < value.children.size(); ++i)
				result.arguments.push_back(readTerm(*value.children[i]));
			return result;
		}

		struct Parameter
		{
			std::wstring name;
			Type type;

			Tree pattern() const { return typed(type, capture(L"value:" + name)); }
		};

		struct Rule
		{
			std::wstring name;
			Type result;
			int precedence = 0;
			bool right = false;
			bool binder = false;
			std::vector<Parameter> parameters;
			std::vector<std::pair<Type, Type>> repeatedTypes;

			// Patterns registered on one matcher share bindings. Each function
			// declaration instead has its own independent set of parameters.
			std::unique_ptr<PatternMatcher> matcher;
			PatternMatcher::Id patternId{};
			PatternMatcher::Id instanceId{};

			const Forest& pattern() const { return matcher->pat(patternId); }

			void compileResult()
			{
				auto call = makeNode(MeNames::term);
				append(*call, makeNode(name));
				const auto regular = parameters.size() - (binder ? 2 : 0);
				for (size_t i = 0; i < regular; ++i)
					append(*call, parameters[i].pattern());
				if (binder)
				{
					auto& body = parameters[regular];
					auto& bound = parameters.back();
					auto abstraction = makeNode(L"abs");
					append(*abstraction, bound.pattern());
					append(*abstraction, body.pattern());
					append(*call, typed({ L"Abs", { bound.type, body.type } }, std::move(abstraction)));
				}
				Forest replacement;
				replacement.push_back(typed(result, std::move(call)));
				// A repeated value capture checks the payload. If its annotations
				// differ syntactically, compare their instantiated types as well.
				for (auto& [first, repeated] : repeatedTypes)
				{
					replacement.push_back(typeTree(first));
					replacement.push_back(typeTree(repeated));
				}
				instanceId = matcher->addInst(std::move(replacement));
			}

			Tree apply(std::span<const Tree> input) const
			{
				if (!matcher->match(patternId, input)) return {};
				// Captures borrow the input. Release them before replacing any nodes.
				struct Reset
				{
					PatternMatcher& matcher;
					~Reset() { matcher.clear(); }
				} reset{ *matcher };
				auto output = matcher->instantiate(instanceId);
				for (size_t i = 1; i < output.size(); i += 2)
					if (readType(*output[i]) != readType(*output[i + 1])) return {};
				return std::move(output.front());
			}
		};

		void collectVariables(const Type& type, std::set<std::wstring>& names)
		{
			if (type.variable) names.insert(type.name);
			for (auto& arg : type.arguments) collectVariables(arg, names);
		}

		bool ground(const Type& type)
		{
			return !type.variable && std::ranges::all_of(type.arguments, ground);
		}

		Forest compile(Nodes nodes, Rule& rule, std::set<std::wstring>& variables)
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

		// A delimited binder has a structured header, body, separator and atom.
		void bindRule(Rule& rule, Nodes line)
		{
			auto& p = rule.pattern();
			auto& params = rule.parameters;
			if (p.size() != 4 || p[0]->children.empty() || p[0]->label == MeNames::typeAnnotation ||
				p[1]->label != MeNames::typeAnnotation || !p[2]->children.empty() ||
				p[3]->label != MeNames::typeAnnotation || params.size() < 2 ||
				!ground(params.back().type) ||
				p[3]->children[1]->label != L"value:" + params.back().name ||
				p[1]->children[1]->label != L"value:" + params[params.size()-2].name)
				throw std::invalid_argument("Invalid delimited binder pattern");
			auto expected = L"\u2192" + rule.name + L"(";
			for (size_t i = 0; i + 2 < params.size(); ++i)
				expected += params[i].name + L",";
			expected += L"[" + params.back().name + L"]" + params[params.size()-2].name + L")";
			if (join(line) != expected)
				throw std::invalid_argument("Expected a lowering ending in [atom]body");
			rule.binder = true;
		}

		bool reduceOnce(Forest& input, const Rule& rule)
		{
			const auto width = rule.pattern().size();
			if (rule.binder || width > input.size()) return false;
			const auto last = input.size() - width;
			for (size_t offset = 0; offset <= last; ++offset)
			{
				const auto start = rule.right ? last - offset : offset;
				auto replacement = rule.apply(std::span(input).subspan(start, width));
				if (!replacement) continue;
				input[start] = std::move(replacement);
				input.erase(input.begin() + start + 1, input.begin() + start + width);
				return true;
			}
			return false;
		}
	}

	struct TypedParser::Grammar
	{
		std::vector<Rule> rules;
		Types atoms;
		// Parser copies share compiled patterns, whose capture slots are mutable.
		mutable std::mutex parseMutex;

		explicit Grammar(Nodes lines)
		{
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
					bindRule(rules.back(), line);
					canBind = false;
					continue;
				}

				auto colon = std::ranges::find(line, L":", &Node::text);
				if (colon == line.end()) throw std::invalid_argument("Missing declaration colon");
				auto lhs = line.first(colon - line.begin());
				auto rhs = words(line.subspan(lhs.size() + 1));
				if (join(lhs).empty() || rhs.empty()) throw std::invalid_argument("Empty declaration");
				Rule rule;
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
					rule.right = join(rhs.back()) == L"right";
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
				rule.matcher = std::make_unique<PatternMatcher>();
				rule.patternId = rule.matcher->addPat(std::move(pattern));
				rules.push_back(std::move(rule));
				canBind = true;
			}
			for (auto& rule : rules) rule.compileResult();
			std::ranges::stable_sort(rules, {}, &Rule::precedence);
		}

		// Locate the differential before resolving names. Nested headers consume
		// their own differentials, and each recursive call gets a separate scope.
		std::optional<size_t> differential(Nodes nodes, const Rule& rule) const
		{
			size_t depth = 0;
			for (size_t i = 1; i + 1 < nodes.size(); ++i)
			{
				if (nodes[i].tag() == rule.pattern()[0]->label) ++depth;
				if (nodes[i].text == rule.pattern()[2]->label)
				{
					if (!depth) return i;
					--depth;
					++i;
				}
			}
			return {};
		}

		Tree annotated(const Node& node, const Types& scope) const
		{
			if (node.fields.size() != 2 || node.fields[1].empty()) return {};
			Type type;
			try { type = parseType(words(node.fields[0])); }
			catch (const std::invalid_argument&) { return {}; }
			if (!ground(type)) return {};
			auto& value = node.fields[1];
			if (value.size() == 1 && !scope.contains(value[0].text) && value[0].fields.empty()
				&& std::iswalnum(value[0].text.front()))
				return atom(value[0].text, type);
			auto term = reduce(value, scope);
			if (!term || readType(*term->children[0]) != type) return {};
			return term;
		}

		Tree reduce(Nodes nodes, const Types& scope) const
		{
			Forest input;
			while (!nodes.empty())
			{
				const auto& node = nodes.front();
				size_t consumed = 1;
				Tree piece;
				if (node.tag() == L"\\tp")
				{
					piece = annotated(node, scope);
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
						auto value = reduce(field, scope);
						if (!value) return {};
						auto container = makeNode(MeNames::cont);
						append(*container, std::move(value));
						append(*piece, std::move(container));
					}
					for (auto& rule : rules)
					{
						if (!rule.binder || rule.pattern()[0]->label != piece->label) continue;
						auto d = differential(nodes, rule);
						if (!d || *d < 2) return {};
						auto& name = nodes[*d + 1].text;
						if (name.size() != 1 || !std::iswalpha(name[0])) return {};
						auto& type = rule.parameters.back().type;
						auto local = scope;
						local[name] = type;
						auto body = reduce(nodes.subspan(1, *d - 1), local);
						if (!body) return {};
						Tree parts[] = { std::move(piece), std::move(body), makeNode(nodes[*d].text), atom(name, type) };
						piece = rule.apply(parts);
						if (!piece) return {};
						consumed = *d + 2;
						break;
					}
				}
				input.push_back(std::move(piece));
				nodes = nodes.subspan(consumed);
			}

			// A successful reduction can expose a match for any earlier rule.
			for (auto it = rules.begin(); it != rules.end();)
			{
				if (reduceOnce(input, *it))
					it = rules.begin();
				else
					++it;
			}
			if (input.size() != 1 || input.front()->label != MeNames::typeAnnotation) return {};
			return std::move(input.front());
		}
	};

	TypedParser::TypedParser(const MeBase& declarations, std::wstring_view source)
		: m_grammar(std::make_shared<Grammar>(read(declarations, source)))
	{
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
