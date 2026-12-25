#pragma once
#include "PatternMatcher.h"

namespace TryAlgebraCore::Trs
{
	void rewriteLeftRightOneTime(
		std::vector<std::unique_ptr<TermIntermediate>>& subj,
		PatternMatcher& matcher,
		PatternMatcher::Id pat,
		PatternMatcher::Id inst);

	bool matchesLeftRightDepthFirst(
		const std::vector<std::unique_ptr<TermIntermediate>>& subj,
		PatternMatcher& matcher,
		PatternMatcher::Id pat);
}
