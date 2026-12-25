#include "PatternMatcherInternal.h"
#include <unordered_map>

namespace TryAlgebraCore::Trs::PatternDetail
{
	void buildLengthEquations(Bundle& bundle)
	{
		std::unordered_set<VariableMeta*> variables;
		LengthEquation* equation = &bundle.equation;
		for (int i = 0; i < bundle.blocks.size(); ++i)
		{
			auto* block = bundle.blocks[i];
			std::unordered_map<VariableMeta*, int> newVariables;
			std::unordered_map<VariableMeta*, int> knownVariables;
			for (auto& var : block->variables)
			{
				if (variables.contains(var->variableMeta.get()))
				{
					knownVariables[var->variableMeta.get()]++;
				}
				else
				{
					newVariables[var->variableMeta.get()]++;
				}
			}
			for (auto& var : block->variables)
			{
				variables.insert(var->variableMeta.get());
			}

			for (auto& initVar : newVariables)
			{
				equation->newVariables.emplace_back(initVar.first, initVar.second);
			}
			for (auto& prevVar : knownVariables)
			{
				equation->knownVariables.emplace_back(prevVar.first, prevVar.second);
			}
			if (i < bundle.blocks.size() - 1)
			{
				equation->next = std::make_unique<LengthEquation>();
				equation = equation->next.get();
			}
		}
	}

	void setRemainingLengths(Bundle& bundle)
	{
		LengthEquation* equation = &bundle.equation;
		for (auto* block : bundle.blocks)
		{
			equation->rhs = static_cast<int>(block->subject.size());
			for (const auto& term : block->pattern)
			{
				if (!term->isVariable)
				{
					--equation->rhs;
				}
				else if (const auto& captured = term->variableMeta->captured)
				{
					equation->rhs -= static_cast<int>(captured->size());
				}
			}
			equation = equation->next.get();
		}
	}

	// Enumerate lengths until a complete assignment passes the structural match.
	SolveStatus solveLengths(int pos, LengthEquation& equation, int remainder, std::function<bool()> callback)
	{
		if (pos == equation.newVariables.size())
		{
			if (remainder == 0)
			{
				if (equation.next)
				{
					int sum = 0;
					for (auto& var : equation.next->knownVariables)
					{
						sum += var.variable->captureSizeNondet * var.coefficient;
					}
					auto res = solveLengths(0, *equation.next.get(), equation.next->rhs - sum, callback);
					if (res == SolveStatus::matched)
					{
						return res;
					}
				}
				else if (callback())
				{
					return SolveStatus::matched;
				}
				return SolveStatus::continueSearch;
			}
			else if (remainder > 0)
			{
				return SolveStatus::continueSearch;
			}
		}

		if (remainder < 0 || remainder == 0 && equation.newVariables[pos].variable->type != VariableMeta::Type::ZeroMulti)
		{
			return SolveStatus::overshot;
		}

		for (int i = equation.newVariables[pos].variable->type == VariableMeta::Type::ZeroMulti ? 0 : 1;
			equation.newVariables[pos].variable->type != VariableMeta::Type::Uni || i < 2; ++i)
		{
			equation.newVariables[pos].variable->captureSizeNondet = i;
			auto status = solveLengths(pos + 1, equation, remainder - (i * equation.newVariables[pos].coefficient), callback);
			if (status == SolveStatus::overshot)
			{
				break;
			}
			else if (status == SolveStatus::matched)
			{
				return SolveStatus::matched;
			}
		}
		return SolveStatus::continueSearch;
	}
}
