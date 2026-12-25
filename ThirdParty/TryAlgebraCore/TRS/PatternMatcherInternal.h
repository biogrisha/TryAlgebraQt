#pragma once
#include "TermIntermediate.h"
#include <functional>
#include <unordered_set>

namespace TryAlgebraCore::Trs::PatternDetail
{
	struct LengthVariable
	{
		VariableMeta* variable = nullptr;
		int coefficient = 0;
	};

	struct LengthEquation
	{
		std::vector<LengthVariable> knownVariables;
		std::vector<LengthVariable> newVariables;
		int rhs = 0;

		std::unique_ptr<LengthEquation> next;
	};

	enum class SolveStatus
	{
		overshot,
		continueSearch,
		matched
	};

	// A sibling sequence from its first unbound variable to its last.
	struct Block
	{
		int minimumLength = 0;
		std::span<std::unique_ptr<TermIntermediate>> pattern;
		std::unordered_set<VariableMeta*> subtreeVariables;
		std::vector<TermIntermediate*> variables;
		std::span<const std::unique_ptr<TermIntermediate>> subject;
	};

	// Blocks connected by shared variables are solved together.
	struct Bundle
	{
		static Block* findBlock(const std::vector<Bundle*>& siblings, const TermIntermediate* parent);
		std::vector<Block*> blocks;
		LengthEquation equation;
		std::vector<Bundle*> children;
	};

	struct Level
	{
		std::vector<Block> blocks;
		std::vector<Bundle> bundles;
	};

	// Levels own the blocks and bundles referenced by the matching traversal.
	struct CompiledPattern
	{
		std::vector<VariableMeta*> inputs; // Bindings required from earlier patterns.
		std::vector<Level> levels;
		std::vector<Bundle*> rootBundles;
		std::vector<std::unique_ptr<TermIntermediate>> terms;
	};

	bool termsEqual(TermIntermediate* lhs, TermIntermediate* rhs);
	void shareVariableMetadata(
		std::vector<std::unique_ptr<TermIntermediate>>& terms,
		std::vector<TermIntermediate*>& variables);
	std::unique_ptr<CompiledPattern> compilePattern(
		std::vector<std::unique_ptr<TermIntermediate>>&& pattern,
		std::vector<TermIntermediate*>& variables);

	void buildLengthEquations(Bundle& bundle);
	void setRemainingLengths(Bundle& bundle);
	SolveStatus solveLengths(int pos, LengthEquation& equation, int remainder, std::function<bool()> callback);
}
