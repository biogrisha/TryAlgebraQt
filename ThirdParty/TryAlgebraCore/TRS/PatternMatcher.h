#pragma once
#include "TermIntermediate.h"
#include <cstdint>

namespace TryAlgebraCore::Trs
{
	class PatternMatcher
	{
	public:
		using Id = std::uint16_t;
		PatternMatcher();
		~PatternMatcher();
		Id addPat(std::vector<std::unique_ptr<TermIntermediate>>&& pat);
		Id addInst(std::vector<std::unique_ptr<TermIntermediate>>&& inst);

		// Successful bindings borrow terms from the subject until clear() is called.
		bool match(Id pat, const std::span<const std::unique_ptr<TermIntermediate>>& subject);
		std::vector<std::unique_ptr<TermIntermediate>> instantiate(Id instId) const;
		const std::vector<std::unique_ptr<TermIntermediate>>& pat(Id patId) const;
		void clear();

	private:
		struct Impl;
		std::unique_ptr<Impl> m_impl;
	};
}
