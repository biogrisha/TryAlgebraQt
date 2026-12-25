#include "PatternMatcherInternal.h"
#include <utility>

namespace TryAlgebraCore::Trs::PatternDetail
{
	void shareVariableMetadata(
		std::vector<std::unique_ptr<TermIntermediate>>& terms,
		std::vector<TermIntermediate*>& variables)
	{
		for (auto& tr : terms)
		{
			if (tr->isVariable)
			{
				bool found = false;
				for (auto vr : variables)
				{
					if (termsEqual(tr.get(), vr))
					{
						tr->variableMeta = vr->variableMeta;
						found = true;
						break;
					}
				}
				if (!found)
				{
					variables.push_back(tr.get());
				}
			}
			else
			{
				shareVariableMetadata(tr->children, variables);
			}
		}
	}

	namespace
	{
		void markInputVariables(
			std::vector<std::unique_ptr<TermIntermediate>>& pattern,
			const std::vector<TermIntermediate*>& capturedVariables,
			std::vector<VariableMeta*>& inputs)
		{
			for (auto& tr : pattern)
			{
				if (tr->isVariable)
				{
					for (auto vr : capturedVariables)
					{
						if (tr->variableMeta == vr->variableMeta)
						{
							tr->variableMeta->isCaptured = true;
							inputs.push_back(tr->variableMeta.get());
							break;
						}
					}
				}
				else
				{
					markInputVariables(tr->children, capturedVariables, inputs);
				}
			}
		}

		bool markPatternNodes(std::vector<std::unique_ptr<TermIntermediate>>& t)
		{
			bool res = false;
			for (const auto& el : t)
			{
				if (el->isVariable)
				{
					res = true;
				}
				else if (markPatternNodes(el->children))
				{
					res = true;
					el->isPattern = true;
				}
			}
			return res;
		}

		void collectBlocks(std::vector<std::unique_ptr<TermIntermediate>>& pattern, std::vector<Block>& blocks)
		{
			// Defer nested patterns inside the block until its variables have lengths.
			int varStart = -1;
			int varEnd = -1;

			for (int i = 0; i < pattern.size(); ++i)
			{
				if (pattern[i]->isPureVar())
				{
					varStart = i;
					break;
				}
			}

			if (varStart == -1)
			{
				for (auto& el : pattern)
				{
					if (el->isPattern)
					{
						collectBlocks(el->children, blocks);
					}
				}
				return;
			}

			for (int i = pattern.size() - 1; i >= varStart; --i)
			{
				if (pattern[i]->isPureVar())
				{
					varEnd = i + 1;
					break;
				}
			}

			Block block;
			block.pattern = std::span(pattern).subspan(varStart, varEnd - varStart);
			for (auto& var : block.pattern)
			{
				if (var->isVariable && var->variableMeta->type == VariableMeta::Type::ZeroMulti)
				{
					continue;
				}
				++block.minimumLength;
			}
			blocks.push_back(block);

			for (int i = 0; i < varStart; ++i)
			{
				if (pattern[i]->isPattern)
				{
					collectBlocks(pattern[i]->children, blocks);
				}
			}
			for (int i = varEnd; i < pattern.size(); ++i)
			{
				if (pattern[i]->isPattern)
				{
					collectBlocks(pattern[i]->children, blocks);
				}
			}
		}

		void collectBlockVariables(Block& block)
		{
			for (auto& t : block.pattern)
			{
				if (t->isPureVar())
				{
					block.variables.push_back(t.get());
				}
			}
		}

		void collectSubtreeVariables(const std::span<std::unique_ptr<TermIntermediate>>& block, std::unordered_set<VariableMeta*>& variables)
		{
			for (const auto& t : block)
			{
				if (t->isPattern)
				{
					collectSubtreeVariables(t->children, variables);
				}
				else if (t->isPureVar())
				{
					variables.insert(t->variableMeta.get());
				}
			}
		}

		void groupConnectedBlocks(std::vector<Level>& levels)
		{
			for (auto& level : levels)
			{
				std::vector<Block*> remainingBlocks;
				for (auto& block : level.blocks)
				{
					remainingBlocks.push_back(&block);
				}
				while (!remainingBlocks.empty())
				{
					auto& bundle = level.bundles.emplace_back();
					bundle.blocks.push_back(std::move(remainingBlocks.back()));
					remainingBlocks.pop_back();

					for (int candidateIndex = remainingBlocks.size() - 1; candidateIndex >= 0; --candidateIndex)
					{
						bool sharesVariable = false;

						for (const auto* bundleBlock : bundle.blocks)
						{
							for (const auto& bundleVar : bundleBlock->subtreeVariables)
							{
								for (const auto& candidateVar : remainingBlocks[candidateIndex]->subtreeVariables)
								{
									if (bundleVar == candidateVar)
									{
										sharesVariable = true;
										break;
									}
								}
								if (sharesVariable)
								{
									break;
								}
							}
							if (sharesVariable)
							{
								break;
							}
						}
						if (sharesVariable)
						{
							bundle.blocks.push_back(std::move(remainingBlocks[candidateIndex]));
							std::swap(remainingBlocks.back(), remainingBlocks[candidateIndex]);
							remainingBlocks.pop_back();

							// A new block may connect a previously skipped candidate.
							candidateIndex = remainingBlocks.size();
						}
					}
				}
			}
		}

		bool shareVariables(Bundle& b1, Bundle& b2)
		{
			for (auto* bl1 : b1.blocks)
			{
				for (auto* v1 : bl1->subtreeVariables)
				{
					for (auto* bl2 : b2.blocks)
					{
						for (auto* v2 : bl2->subtreeVariables)
						{
							if (v1 == v2)
							{
								return true;
							}
						}
					}
				}
			}

			return false;
		}

		void linkBundleLevels(std::vector<Level>& levels)
		{
			for (int levelIndex = 0; levelIndex < levels.size() - 1; ++levelIndex)
			{
				for (int bundleIndex = 0; bundleIndex < levels[levelIndex].bundles.size(); ++bundleIndex)
				{
					for (int childIndex = 0; childIndex < levels[levelIndex + 1].bundles.size(); ++childIndex)
					{
						if (shareVariables(levels[levelIndex].bundles[bundleIndex], levels[levelIndex + 1].bundles[childIndex]))
						{
							levels[levelIndex].bundles[bundleIndex].children.push_back(&levels[levelIndex + 1].bundles[childIndex]);
						}
					}
				}
			}
		}

		void prepareLevelVariables(std::vector<Block>& blocks)
		{
			// Collect every occurrence before marking variables as bound for deeper levels.
			for (auto& block : blocks)
			{
				collectBlockVariables(block);
				collectSubtreeVariables(block.pattern, block.subtreeVariables);
			}
			for (auto& block : blocks)
			{
				for (auto& el : block.pattern)
				{
					if (el->isVariable)
					{
						el->variableMeta->isCaptured = true;
					}
				}
			}
		}

		std::vector<Level> buildLevels(std::vector<std::unique_ptr<TermIntermediate>>& pattern)
		{
			std::vector<Level> levels;
			{
				std::vector<Block> blocks;
				collectBlocks(pattern, blocks);
				prepareLevelVariables(blocks);
				levels.emplace_back(std::move(blocks));
			}

			while (true)
			{
				std::vector<Block> blocks;
				for (auto& block : levels.back().blocks)
				{
					for (auto& el : block.pattern)
					{
						if (el->isPattern)
						{
							collectBlocks(el->children, blocks);
						}
					}
				}
				prepareLevelVariables(blocks);
				if (blocks.empty())
				{
					break;
				}
				levels.emplace_back(std::move(blocks));
			}

			groupConnectedBlocks(levels);
			linkBundleLevels(levels);
			for (auto& level : levels)
			{
				for (auto& bundle : level.bundles)
				{
					buildLengthEquations(bundle);
				}
			}
			return levels;
		}
	}

	std::unique_ptr<CompiledPattern> compilePattern(
		std::vector<std::unique_ptr<TermIntermediate>>&& pattern,
		std::vector<TermIntermediate*>& variables)
	{
		auto compiled = std::make_unique<CompiledPattern>();
		compiled->terms = std::move(pattern);
		std::vector<TermIntermediate*> previousVariables = variables;
		shareVariableMetadata(compiled->terms, variables);
		markPatternNodes(compiled->terms);
		markInputVariables(compiled->terms, previousVariables, compiled->inputs);
		compiled->levels = buildLevels(compiled->terms);
		if (!compiled->levels.empty())
		{
			for (auto& b : compiled->levels.front().bundles)
			{
				compiled->rootBundles.push_back(&b);
			}
		}
		return compiled;
	}
}
