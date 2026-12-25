#include "PatternMatcher.h"
#include "PatternMatcherInternal.h"
#include <iterator>
#include <utility>

namespace TryAlgebraCore::Trs::PatternDetail
{
	bool termsEqual(TermIntermediate* lhs, TermIntermediate* rhs)
	{
		if (lhs->label != rhs->label)
		{
			return false;
		}
		if (lhs->children.size() != rhs->children.size())
		{
			return false;
		}
		for (int i = 0; i < lhs->children.size(); ++i)
		{
			if (!termsEqual(lhs->children[i].get(), rhs->children[i].get()))
			{
				return false;
			}
		}
		return true;
	}

	Block* Bundle::findBlock(const std::vector<Bundle*>& siblings, const TermIntermediate* parent)
	{
		for (auto* bundle : siblings)
		{
			for (auto* block : bundle->blocks)
			{
				if (block->pattern.back()->parent == parent)
				{
					return block;
				}
			}
		}
		return nullptr;
	}
}

namespace TryAlgebraCore::Trs
{
	struct PatternMatcher::Impl
	{
		std::vector<TermIntermediate*> variables;
		std::vector<std::unique_ptr<PatternDetail::CompiledPattern>> patterns;
		std::vector<std::vector<std::unique_ptr<TermIntermediate>>> instances;
	};

	namespace
	{
		using namespace PatternDetail;

		void expandCaptures(std::vector<std::unique_ptr<TermIntermediate>>& term)
		{
			for (int i = term.size() - 1; i >= 0; --i)
			{
				if (term[i]->isVariable)
				{
					std::vector<std::unique_ptr<TermIntermediate>> copy;
					if (const auto& captured = term[i]->variableMeta->captured)
					{
						copyTermIntermediate(*captured, copy, term[i]->parent);
					}
					term.erase(term.begin() + i);
					term.insert(term.begin() + i
						, std::make_move_iterator(copy.begin())
						, std::make_move_iterator(copy.end()));
				}
				else
				{
					expandCaptures(term[i]->children);
				}
			}
		}

		bool hasCompatibleLength(
			const std::vector<std::unique_ptr<TermIntermediate>>& pattern,
			std::size_t subjectSize)
		{
			int zeroOrMoreCount = 0;
			int oneOrMoreCount = 0;
			int singleCount = 0;
			int fixedLength = 0;

			for (const auto& p : pattern)
			{
				if (p->isVariable)
				{
					if (!p->variableMeta->captured)
					{
						switch (p->variableMeta->type)
						{
						case VariableMeta::Type::OneMulti:
							++oneOrMoreCount;
							break;

						case VariableMeta::Type::ZeroMulti:
							++zeroOrMoreCount;
							break;

						case VariableMeta::Type::Uni:
							++singleCount;
							break;

						default:
							break;
						}
					}
					else
					{
						fixedLength += p->variableMeta->captured->size();
					}
				}
				else
				{
					++fixedLength;
				}
			}

			int minimumSubjectSize = fixedLength + oneOrMoreCount + singleCount;
			if (subjectSize < minimumSubjectSize ||
				(subjectSize > minimumSubjectSize && oneOrMoreCount == 0 && zeroOrMoreCount == 0))
			{
				return false;
			}
			return true;
		}

		// Compare the fixed prefix and suffix, then assign the remaining span to its block.
		bool matchBorders(
			std::vector<Bundle*>& childBundles,
			std::vector<std::unique_ptr<TermIntermediate>>& pattern,
			const std::span<const std::unique_ptr<TermIntermediate>>& subject)
		{
			if (!hasCompatibleLength(pattern, subject.size()))
			{
				return false;
			}

			int subjectStart = -1;
			int subjectEnd = -1;

			{
				int subjectIndex = 0;
				for (int patternIndex = 0; patternIndex < pattern.size(); ++patternIndex)
				{
					if (pattern[patternIndex]->isPattern)
					{
						if (pattern[patternIndex]->label != subject[subjectIndex]->label)
						{
							return false;
						}

						if (!matchBorders(
							childBundles,
							pattern[patternIndex]->children,
							subject[subjectIndex]->children))
						{
							return false;
						}
					}
					else if (pattern[patternIndex]->isVariable)
					{
						if (const auto& captured = pattern[patternIndex]->variableMeta->captured)
						{
							for (auto& cap : *captured)
							{
								if (!termsEqual(cap.get(), subject[subjectIndex].get()))
								{
									return false;
								}
								++subjectIndex;
							}

							continue;
						}
						else
						{
							subjectStart = subjectIndex;
							break;
						}
					}
					else if (!termsEqual(pattern[patternIndex].get(), subject[subjectIndex].get()))
					{
						return false;
					}
					++subjectIndex;
				}
				if (subjectStart == -1)
				{
					return true;
				}
			}
			{
				int subjectIndex = subject.size() - 1;
				for (int patternIndex = pattern.size() - 1; patternIndex >= 0; --patternIndex)
				{
					if (pattern[patternIndex]->isPattern)
					{
						if (pattern[patternIndex]->label != subject[subjectIndex]->label)
						{
							return false;
						}
						if (!matchBorders(childBundles, pattern[patternIndex]->children, subject[subjectIndex]->children))
						{
							return false;
						}
					}
					else if (pattern[patternIndex]->isVariable)
					{
						const auto& captured = pattern[patternIndex]->variableMeta->captured;
						if (captured)
						{
							for (auto it = captured->rbegin(); it != captured->rend(); ++it)
							{
								if (!termsEqual(it->get(), subject[subjectIndex].get()))
								{
									return false;
								}
								--subjectIndex;
							}
							continue;
						}
						else
						{
							subjectEnd = subjectIndex + 1;
							break;
						}
					}
					else if (!termsEqual(pattern[patternIndex].get(), subject[subjectIndex].get()))
					{
						return false;
					}
					--subjectIndex;
				}
			}
			Block* block = Bundle::findBlock(childBundles, pattern.back()->parent);
			if (!block || block->minimumLength > subjectEnd - subjectStart)
			{
				return false;
			}
			block->subject = std::span(subject).subspan(subjectStart, subjectEnd - subjectStart);
			return true;
		}

		bool bindCandidate(Bundle& bundle, std::vector<VariableMeta*>& bindings)
		{
			for (auto& block : bundle.blocks)
			{
				auto& pattern = block->pattern;
				auto& subject = block->subject;
				int subjectIndex = 0;
				for (int patternIndex = 0; patternIndex < block->pattern.size(); ++patternIndex)
				{
					if (pattern[patternIndex]->isPattern)
					{
						if (pattern[patternIndex]->label == subject[subjectIndex]->label)
						{
							pattern[patternIndex]->subj = subject[subjectIndex].get();
						}
						else
						{
							return false;
						}
						++subjectIndex;
					}
					else if (pattern[patternIndex]->isVariable)
					{
						auto& var = *pattern[patternIndex]->variableMeta;
						if (!var.captured)
						{
							int varSize = var.captureSizeNondet;
							bindings.push_back(&var);
							var.captured = subject.subspan(subjectIndex, varSize);
							subjectIndex += varSize;
						}
						else
						{
							const auto& captured = *var.captured;
							for (int captureIndex = 0; captureIndex < captured.size(); ++captureIndex)
							{
								if (!termsEqual(captured[captureIndex].get(), subject[subjectIndex].get()))
								{
									return false;
								}
								++subjectIndex;
							}
						}
					}
					else
					{
						if (!termsEqual(pattern[patternIndex].get(), subject[subjectIndex].get()))
						{
							return false;
						}
						++subjectIndex;
					}
				}
			}
			return true;
		}

		bool matchBundles(std::vector<Bundle*>& childBundles, std::vector<VariableMeta*>& bindings)
		{
			// A failed candidate must also undo successful siblings and descendants.
			const auto levelStart = bindings.size();
			auto rollback = [&](size_t checkpoint)
			{
				while (bindings.size() > checkpoint)
				{
					bindings.back()->captured.reset();
					bindings.pop_back();
				}
			};

			for (auto* bundle : childBundles)
			{
				// Bundles bind atomically. On a repeat match, matchBorders already
				// checked all bound terms, so there is no new subject span to solve.
				if (bundle->equation.newVariables.front().variable->captured)
				{
					continue;
				}
				setRemainingLengths(*bundle);
				const auto bundleStart = bindings.size();
				auto res = solveLengths(0, bundle->equation, bundle->equation.rhs, [&]()
					{
						rollback(bundleStart);
						if (!bindCandidate(*bundle, bindings))
						{
							return false;
						}
						for (auto* block : bundle->blocks)
						{
							for (auto& t : block->pattern)
							{
								if (t->isPattern && !matchBorders(bundle->children, t->children, t->subj->children))
								{
									return false;
								}
							}
						}
						return matchBundles(bundle->children, bindings);
					});
				if (res != SolveStatus::matched)
				{
					rollback(levelStart);
					return false;
				}
			}
			return true;
		}

		bool tryMatch(
			std::vector<Bundle*>& childBundles,
			std::vector<std::unique_ptr<TermIntermediate>>& pattern,
			const std::span<const std::unique_ptr<TermIntermediate>>& subject)
		{
			if (!matchBorders(childBundles, pattern, subject))
			{
				return false;
			}
			std::vector<VariableMeta*> bindings;
			return matchBundles(childBundles, bindings);
		}
	}

	PatternMatcher::PatternMatcher()
		: m_impl(std::make_unique<Impl>())
	{
	}

	PatternMatcher::~PatternMatcher() = default;

	PatternMatcher::Id PatternMatcher::addPat(std::vector<std::unique_ptr<TermIntermediate>>&& pat)
	{
		auto compiled = PatternDetail::compilePattern(std::move(pat), m_impl->variables);
		m_impl->patterns.push_back(std::move(compiled));
		return m_impl->patterns.size() - 1;
	}

	PatternMatcher::Id PatternMatcher::addInst(std::vector<std::unique_ptr<TermIntermediate>>&& inst)
	{
		PatternDetail::shareVariableMetadata(inst, m_impl->variables);
		m_impl->instances.push_back(std::move(inst));
		return m_impl->instances.size() - 1;
	}

	bool PatternMatcher::match(Id pat, const std::span<const std::unique_ptr<TermIntermediate>>& subject)
	{
		auto& pattern = *m_impl->patterns[pat];
		// The compiled equations exclude variables supplied by earlier patterns.
		for (const auto* input : pattern.inputs)
		{
			if (!input->captured)
			{
				return false;
			}
		}
		return tryMatch(pattern.rootBundles, pattern.terms, subject);
	}

	std::vector<std::unique_ptr<TermIntermediate>> PatternMatcher::instantiate(Id instId) const
	{
		auto copy = copyTermIntermediate(m_impl->instances[instId]);
		expandCaptures(copy);
		return copy;
	}

	const std::vector<std::unique_ptr<TermIntermediate>>& PatternMatcher::pat(Id patId) const
	{
		return m_impl->patterns[patId]->terms;
	}

	void PatternMatcher::clear()
	{
		for (auto* var : m_impl->variables)
		{
			var->variableMeta->captured = {};
		}
	}
}
