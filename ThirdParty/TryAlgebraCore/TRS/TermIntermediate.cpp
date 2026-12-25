#include "TermIntermediate.h"
#include "MeParserGeneric.h"
#include <Me/include/MeGlobals.h>
#include <utility>

namespace TryAlgebraCore::Trs
{
	void markVariables(std::vector<std::unique_ptr<TermIntermediate>>& pat)
	{
		for (auto& t : pat)
		{
			if (t->label == MeNames::variable + L'_' + MeNames::varZeroMulti)
			{
				t->isVariable = true;
				t->variableMeta = std::make_shared<VariableMeta>();
				t->variableMeta->type = VariableMeta::Type::ZeroMulti;
			}
			else if (t->label == MeNames::variable + L'_' + MeNames::varOneMulti)
			{
				t->isVariable = true;
				t->variableMeta = std::make_shared<VariableMeta>();
				t->variableMeta->type = VariableMeta::Type::OneMulti;
			}
			else if (t->label == MeNames::variable + L'_' + MeNames::varUni)
			{
				t->isVariable = true;
				t->variableMeta = std::make_shared<VariableMeta>();
				t->variableMeta->type = VariableMeta::Type::Uni;
			}
			else
			{
				markVariables(t->children);
			}
		}
	}

	void termIntermediateToStr(const std::vector<std::unique_ptr<TermIntermediate>>& terms, std::wstring& res)
	{
		for (const auto& term : terms)
		{
			if (term->label.size() == 1)
			{
				res += term->label;
				continue;
			}
			const auto pos = term->label.find(L'_');

			std::wstring first;
			std::wstring second;

			if (pos != std::wstring::npos) {
				first = term->label.substr(0, pos);
				second = term->label.substr(pos + 1);
				res += L'\\';
				res += first;
				res += L'\\';
				res += second;
			}
			else
			{
				res += L'\\';
				res += term->label;
			}
			if (!term->children.empty())
			{
				res += L"\\{";
				for (const auto& ch : term->children)
				{
					termIntermediateToStr(ch->children, res);
					if (ch != term->children.back())
					{
						res += L"\\,";
					}
				}
				res += L"\\}";
			}
		}
	}

	std::vector<std::unique_ptr<TermIntermediate>> parseToTermIntermediate(const std::wstring_view& str)
	{
		Trs::MeParserGeneric parser(str);
		std::vector<std::unique_ptr<TermIntermediate>> res;
		auto* termsPtr = &res;
		TermIntermediate* parent = nullptr;
		TermIntermediate* lastTerm = nullptr;
		parser.createMe = [&termsPtr, &parent, &lastTerm](const std::wstring_view& str)
			{
				auto t = std::make_unique<TermIntermediate>();
				t->label = str;
				t->parent = parent;
				lastTerm = t.get();
				termsPtr->push_back(std::move(t));
			};
		parser.addMeta = [&lastTerm](const std::wstring_view& str)
			{
				lastTerm->label += L'_';
				lastTerm->label += str;
			};
		parser.addGlyph = [&termsPtr, &parent, &lastTerm](wchar_t g)
			{
				auto t = std::make_unique<TermIntermediate>();
				t->label = std::wstring(1, g);
				t->parent = parent;
				lastTerm = t.get();
				termsPtr->push_back(std::move(t));
			};
		parser.startChildren = [&termsPtr, &parent, &lastTerm]()
			{
				auto t = std::make_unique<TermIntermediate>();
				t->label = MeNames::cont;
				t->parent = lastTerm;
				termsPtr = &t->children;
				parent = t.get();
				lastTerm->children.push_back(std::move(t));
				lastTerm = nullptr;
			};
		parser.endChildren = [&termsPtr, &parent, &lastTerm, &terms = res]()
			{
				lastTerm = nullptr;
				parent = parent->parent->parent;

				termsPtr = parent ? &parent->children : &terms;
			};
		parser.nextChild = [&termsPtr, &parent, &lastTerm]()
			{
				auto t = std::make_unique<TermIntermediate>();
				t->label = MeNames::cont;
				t->parent = parent->parent;
				termsPtr = &t->children;
				parent = t.get();
				parent->parent->children.push_back(std::move(t));
				lastTerm = nullptr;
			};
		parser.parse();
		return res;
	}

	void copyTermIntermediate(const std::span<const std::unique_ptr<TermIntermediate>>& from
		, std::vector<std::unique_ptr<TermIntermediate>>& to
		, TermIntermediate* parent)
	{
		for (const auto& term : from)
		{
			auto& newItem = to.emplace_back(std::make_unique<TermIntermediate>());
			newItem->label = term->label;
			newItem->isPattern = term->isPattern;
			newItem->isVariable = term->isVariable;
			newItem->variableMeta = term->variableMeta;
			newItem->parent = parent;
			copyTermIntermediate(term->children, newItem->children, newItem.get());
		}
	}

	std::vector<std::unique_ptr<TermIntermediate>> copyTermIntermediate(const std::span<const std::unique_ptr<TermIntermediate>>& from)
	{
		std::vector<std::unique_ptr<TermIntermediate>> res;
		copyTermIntermediate(from, res);
		return res;
	}

	std::unique_ptr<TermIntermediate> copyTermIntermediate(const std::unique_ptr<TermIntermediate>& from)
	{
		auto res = std::make_unique<TermIntermediate>();
		res->label = from->label;
		res->isPattern = from->isPattern;
		res->isVariable = from->isVariable;
		res->variableMeta = from->variableMeta;
		copyTermIntermediate(from->children, res->children, res.get());
		return res;
	}
}
