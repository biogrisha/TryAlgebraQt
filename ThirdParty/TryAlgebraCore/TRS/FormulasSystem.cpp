#include "FormulasSystem.h"
#include "Trs.h"
#include <Me/include/MeParser.h>
#include <Me/include/MeContainer.h>
#include <algorithm>
#include <stdexcept>

namespace TryAlgebraCore::Trs
{
	namespace
	{
		using Variables = TypedParser::Variables;
		using Kind = TypedTerm::Kind;

		TypedParser declarations(const std::wstring& text)
		{
			return TypedParser(*MeParser::parseDocument(text), text);
		}

		void collectVariables(const TypedTerm& term, Variables& variables)
		{
			if (term.kind == Kind::PatternVariable)
			{
				auto [it, inserted] = variables.emplace(term.name, term.type);
				if (!inserted && it->second != term.type)
					throw std::invalid_argument("Inconsistent variable types in equation");
			}
			for (auto& child : term.arguments) collectVariables(child, variables);
		}

		using Substitution = std::map<std::wstring, TypedTerm>;

		// A matched side may omit a parameter used on another side. Preserve
		// the hole so the editor can request its value when changing forms.
		TypedTerm substitute(const TypedTerm& term, const Substitution& values)
		{
			if (term.kind == Kind::PatternVariable)
			{
				auto match = values.find(term.name);
				return match == values.end() ? term : match->second;
			}
			TypedTerm result{ term.kind, term.name, term.type, {}, term.bound };
			for (auto& child : term.arguments)
				result.arguments.push_back(substitute(child, values));
			return result;
		}

		std::optional<std::wstring> render(const TypedParser& parser, const TypedTerm& term, const Variables& locals)
		{
			auto text = parser.format(term, locals);
			// Reject notation changes and accidental capture under binders.
			if (parser.parse(text, locals) != term) return {};
			return text;
		}

		// Compact IDs keep Unicode names and punctuation out of the TRS string keys.
		// The engine takes ownership of all trees passed to setIds/setSubj/run.
		class Matching
		{
			struct Symbol
			{
				Kind kind;
				std::wstring name;
				size_t sort;
				size_t arity;
				bool bound;
				bool operator==(const Symbol&) const = default;
			};
			std::vector<Symbol> symbols;
			std::vector<TermType> types;

			template<class T>
			static size_t intern(std::vector<T>& table, const T& value)
			{
				auto it = std::ranges::find(table, value);
				if (it != table.end()) return it - table.begin();
				table.push_back(value);
				return table.size() - 1;
			}

			const Symbol& symbol(const NewTrs::Term* t) const { return symbols.at(std::stoul(t->label)); }

			TypedTerm decode(NewTrs::Term* term, const NewTrs::Trs::Extraction* best = nullptr) const
			{
				if (best) term = best->at(NewTrs::Trs::find(term));
				auto& s = symbol(term);
				TypedTerm result{ s.kind, s.name, types.at(s.sort - 1), {}, s.bound };
				for (auto* child : term->children) result.arguments.push_back(decode(child, best));
				return result;
			}

			NewTrs::Trs engine;

			NewTrs::Term* encode(const TypedTerm& term)
			{
				auto* node = new NewTrs::Term;
				node->sort = 1 + intern(types, term.type);
				node->isVariable = term.kind == Kind::PatternVariable;
				node->label = std::to_string(intern(symbols,
					Symbol{ term.kind, term.name, node->sort, term.arguments.size(), term.bound }));
				node->eRep = node;
				node->eReps.push_back(node);
				for (auto& arg : term.arguments) node->children.push_back(encode(arg));
				return node;
			}

		public:
			Matching(const TypedTerm& subject, const auto& equations)
			{
				std::vector<NewTrs::Identity> rules;
				for (auto& rule : equations)
					rules.push_back({ {}, encode(rule.forms[0]), encode(rule.forms[1]) });
				engine.setIds(std::move(rules));
				engine.setSubj(encode(subject));
			}

			TypedTerm simplify()
			{
				engine.saturate();
				auto best = engine.extractSmallest();
				return decode(engine.m_subj, &best);
			}

			std::vector<Substitution> match(const TypedTerm& form)
			{
				std::vector<Substitution> results;
				for (auto& match : engine.run(encode(form)))
				{
					auto& values = results.emplace_back();
					for (auto& [key, value] : match) values.emplace(symbol(key).name, decode(value));
				}
				return results;
			}
		};
	}

	void FormulasSystem::clear()
	{
		*this = FormulasSystem{};
	}

	void FormulasSystem::addFile(const std::wstring& document, const std::wstring& filePath)
	{
		m_compilingFile = filePath;
		auto file = FileParser().parse(document, filePath);
		if (!std::holds_alternative<std::monostate>(file))
			m_files.insert_or_assign(filePath, std::move(file));
	}

	void FormulasSystem::compile()
	{
		for (auto& [path, file] : m_files)
		{
			m_compilingFile = path;
			if (auto* functions = std::get_if<FunctionsFile>(&file))
			{
				auto parser = declarations(functions->declarations);
				if (!parser.atoms().empty())
					throw std::invalid_argument("Standalone declarations belong in working documents. Annotate function parameters inline.");
				m_functions.emplace(path, std::move(parser));
			}
			if (auto* legacy = std::get_if<ParserFile>(&file))
				m_termElaborators.emplace(path, std::make_unique<TermElaborator>(std::move(legacy->operatorElaborator)));
		}
		for (auto& [path, file] : m_files)
		{
			auto* formulas = std::get_if<FormulasFile>(&file);
			if (!formulas) continue;
			m_compilingFile = path;
			auto functions = m_functions.find(formulas->parserFilePath);
			if (functions == m_functions.end())
			{
				m_compilingFile += L" (" + formulas->parserFilePath + L")";
				throw std::invalid_argument("Functions file not found");
			}
			auto tr = m_files.find(formulas->trsFilePath);
			if (tr == m_files.end() || !std::holds_alternative<TrsFile>(tr->second))
			{
				m_compilingFile += L" (" + formulas->trsFilePath + L")";
				throw std::invalid_argument("TRS file not found");
			}
			auto& parser = functions->second;
			auto& trs = std::get<TrsFile>(tr->second);
			Bundle bundle{ path, { functions->first, trs.filePath } };

			auto equation = [&](std::wstring name, const std::vector<std::wstring>& sides) {
				Equation result{ std::move(name) };
				Variables variables;
				for (auto& side : sides)
				{
					auto parsed = parser.parsePattern(side);
					if (!parsed)
						throw std::invalid_argument("Cannot parse equation. Annotate each variable and literal inline using the imported functions.");
					collectVariables(*parsed, variables);
					if (!result.forms.empty() && result.forms.front().type != parsed->type)
						throw std::invalid_argument("Equation sides have different types");
					result.forms.push_back(std::move(*parsed));
				}
				return result;
			};

			m_compilingFile = trs.filePath;
			// Several formula files can share the same grammar and TRS.
			if (auto [rules, fresh] = m_rules.try_emplace(bundle.rules); fresh)
			{
				for (auto& [lhs, rhs] : trs.rules)
				{
					auto rule = equation({}, { lhs, rhs });
					Variables left, right;
					collectVariables(rule.forms[0], left);
					collectVariables(rule.forms[1], right);
					for (auto& [name, type] : right)
						if (!left.contains(name)) throw std::invalid_argument("Unbound variable in TRS result");
					rules->second.push_back(std::move(rule));
				}
			}
			m_compilingFile = path;
			for (auto& formula : formulas->formulas)
			{
				m_compilingFile = path + L" (" + formula.name + L")";
				bundle.formulas.push_back(equation(formula.name, formula.equality));
			}
			m_bundles.push_back(std::move(bundle));
		}
		m_files.clear();
		m_compilingFile.clear();
	}

	std::vector<FormulasSystem::RuleSet> FormulasSystem::simplifiers() const
	{
		std::vector<RuleSet> result;
		for (auto& [key, rules] : m_rules)
			if (!rules.empty()) result.push_back(key);
		return result;
	}

	std::optional<std::wstring> FormulasSystem::simplify(const std::wstring& selection,
		const Variables& locals, const RuleSet& rules) const
	{
		auto it = m_rules.find(rules);
		if (it == m_rules.end()) return {};
		auto& parser = m_functions.at(rules.functionsPath);
		auto subject = parser.parse(selection, locals);
		if (!subject) return {};
		auto result = Matching(*subject, it->second).simplify();
		// Preserve the original spelling, grouping and order on ties.
		auto size = [](auto&& self, const TypedTerm& term) -> size_t {
			size_t total = 1;
			for (auto& child : term.arguments) total += self(self, child);
			return total;
		};
		if (size(size, result) >= size(size, *subject)) return selection;
		auto text = parser.format(result, locals);
		if (result.type != subject->type || parser.parse(text, locals) != result) return {};
		return text;
	}

	std::vector<FileRes> FormulasSystem::findFormulas(const std::wstring& selection, const Variables& locals) const
	{
		std::vector<FileRes> results;
		std::map<std::wstring, std::optional<TypedTerm>> subjects;
		for (auto& bundle : m_bundles)
		{
			auto& parser = m_functions.at(bundle.rules.functionsPath);
			auto [it, fresh] = subjects.try_emplace(bundle.rules.functionsPath);
			if (fresh) it->second = parser.parse(selection, locals);
			if (!it->second) continue;
			Matching matching(*it->second, m_rules.at(bundle.rules));
			FileRes file{ bundle.path };
			for (auto& formula : bundle.formulas)
			{
				if (formula.forms.front().type != it->second->type) continue;
				for (size_t i = 0; i < formula.forms.size(); ++i)
				{
					bool found = false;
					for (auto& values : matching.match(formula.forms[i]))
					{
						FormulaRes result{ formula.name, {}, static_cast<int>(i + 1), bundle.rules.functionsPath };
						for (auto& form : formula.forms)
						{
							auto term = substitute(form, values);
							Variables missing;
							collectVariables(term, missing);
							if (missing.empty() && !render(parser, term, locals)) break;
							result.parameters.merge(missing);
							result.forms.push_back(std::move(term));
						}
						if (result.forms.size() != formula.forms.size()) continue;
						file.formulas.push_back(std::move(result));
						found = true;
						break;
					}
					if (found) break;
				}
			}
			if (!file.formulas.empty()) results.push_back(std::move(file));
		}
		return results;
	}

	std::optional<std::wstring> FormulasSystem::instantiate(const FormulaRes& formula, int part,
		const Variables& locals, const std::map<std::wstring, std::wstring>& inputs) const
	{
		auto it = m_functions.find(formula.functionsPath);
		if (it == m_functions.end() || part < 1 || part > formula.forms.size()) return {};
		const auto& parser = it->second;
		const auto& form = formula.forms[part - 1];
		Variables required;
		collectVariables(form, required);
		Substitution values;
		for (auto& [name, type] : required)
		{
			auto input = inputs.find(name);
			if (input == inputs.end()) return {};
			auto term = parser.parse(input->second, locals);
			if (!term || term->type != type) return {};
			values.emplace(name, std::move(*term));
		}
		return render(parser, values.empty() ? form : substitute(form, values), locals);
	}
}
