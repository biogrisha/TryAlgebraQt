#include "PatternMatchingHelpers.h"
#include <utility>

namespace TryAlgebraCore::Trs
{
	void rewriteLeftRightOneTime(
		std::vector<std::unique_ptr<TermIntermediate>>& subj,
		PatternMatcher& matcher,
		PatternMatcher::Id patId,
		PatternMatcher::Id instId)
	{
		int patSize = matcher.pat(patId).size();
		if (subj.size() < patSize)
		{
			return;
		}
		std::vector<std::unique_ptr<TermIntermediate>> res;
		for (int i = 0; i < subj.size(); ++i)
		{
			if (i < subj.size() - patSize + 1 && matcher.match(patId, std::span(subj).subspan(i, patSize)))
			{
				auto inst = matcher.instantiate(instId);
				matcher.clear();
				for (auto& t : inst)
				{
					t->parent = subj[i]->parent;
					res.push_back(std::move(t));
				}
				i += patSize - 1;
			}
			else
			{
				res.push_back(std::move(subj[i]));
			}
		}
		subj = std::move(res);
	}

	bool matchesLeftRightDepthFirst(
		const std::vector<std::unique_ptr<TermIntermediate>>& subj,
		PatternMatcher& matcher,
		PatternMatcher::Id pat)
	{
		for (auto& t : subj)
		{
			if (matchesLeftRightDepthFirst(t->children, matcher, pat))
			{
				return true;
			}
		}
		auto span = std::span(subj);
		return matcher.match(pat, span);
	}
}
