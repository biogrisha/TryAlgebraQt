#include <TRS/Trs.h>
#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace
{
	using namespace NewTrs;

	Term* t(const char* label, std::initializer_list<Term*> children = {})
	{
		auto* term = new Term;
		term->label = label;
		term->isVariable = term->label == "X" || term->label == "Y";
		term->children = children;
		term->eRep = term;
		term->eReps.push_back(term);
		return term;
	}

	void branching(bool reverse)
	{
		// Adding Y must extend both X alternatives. Only the later h(X)
		// argument determines which of those alternatives is valid.
		Trs engine;
		std::vector<Identity> rules{
			{ {}, t("s"), t("f", {t("a")}) },
			{ {}, t("s"), t("f", {t("b")}) }
		};
		if (reverse) std::reverse(rules.begin(), rules.end());
		rules.push_back({ {}, t("p", {t("f", {t("X")}), t("g", {t("Y")}), t("h", {t("X")})}), t("Y") });
		engine.setIds(std::move(rules));
		engine.setSubj(t("p", {t("s"), t("g", {t("c")}), t("h", {t("a")})}));
		engine.saturate();
		auto best = engine.extractSmallest();
		if (best.at(Trs::find(engine.m_subj))->label != "c")
			throw std::runtime_error("Missed a substitution during saturation");
	}

	void extract()
	{
		// The cheaper representation is only available after expanding, and
		// the two child reductions never materialize together as a stored tree.
		Trs engine;
		engine.setIds({
			{ {}, t("big", {t("u", {t("a")}), t("v", {t("b")})}),
				t("pair", {t("long", {t("u", {t("a")})}), t("long", {t("v", {t("b")})})}) },
			{ {}, t("long", {t("u", {t("X")})}), t("X") },
			{ {}, t("long", {t("v", {t("X")})}), t("X") }
		});
		engine.setSubj(t("big", {t("u", {t("a")}), t("v", {t("b")})}));
		engine.saturate();
		auto best = engine.extractSmallest();
		auto* root = best.at(Trs::find(engine.m_subj));
		if (root->label != "pair" || best.at(Trs::find(root->children[0]))->label != "a" ||
			best.at(Trs::find(root->children[1]))->label != "b")
			throw std::runtime_error("Failed to combine cheapest children");
	}
}

int main()
try
{
	branching(false);
	branching(true);
	extract();
	return 0;
}
catch (const std::exception& e)
{
	std::cerr << e.what() << '\n';
	return 1;
}
