#include "Trs.h"
#include <iostream>
#include <algorithm>
#include <limits>
#include <queue>
namespace NewTrs
{
	// A small DAG can denote an exponentially large spelling. Count the already
	// interned children by their cached size before constructing a new string key.
	static bool fitsRewrite(const Term* term, size_t& remaining)
	{
		auto cost = term->stored ? term->termString.size() : term->label.size() + term->children.size() + 24;
		if (cost > remaining) return false;
		remaining -= cost;
		if (!term->stored)
			for (auto* child : term->children)
				if (!fitsRewrite(child, remaining)) return false;
		return true;
	}

	std::vector<std::unordered_map<Term*, Term*>> Trs::run(Term* pat)
	{
		std::unordered_set<Term*> variables;
		markPatternNodes(pat);
		generateTermStr(pat);
		compact(pat, StorageType::Pattern);
		initCompOrder(pat);
		collectVariables(pat, variables);
		const auto order = setupVariablesOrder(pat);

		for (;;)
		{
			std::unordered_set<Term*> fails;
			Matcher query(order, fails);
			if (query.match(pat, m_subj))
			{
				std::vector<std::unordered_map<Term*, Term*>> results;
				query.genSub([&] {
					auto& solution = results.emplace_back();
					for (auto* variable : variables) solution.emplace(variable, variable->capture);
				});
				if (!results.empty()) return results;
			}
			if (!saturateRound()) return {};
		}
	}

	void Trs::saturate()
	{
		while (saturateRound()) {}
	}

	bool Trs::saturateRound()
	{
		constexpr size_t maxTerms = 5000;
		constexpr size_t maxRounds = 64;
		std::unordered_set<Term*> fails;
		if (m_ids.empty() || m_saturated || m_rounds >= maxRounds || storageSize() >= maxTerms) return false;
		++m_rounds;

		// Explore subject subterms too: even a ground pattern can differ only
		// below the root. Collect rewrites before mutating any equivalence class.
		std::vector<Term*> pending{ m_subj };
		std::unordered_set<Term*> visited;
		std::vector<std::pair<Term*, Term*>> rewrites;
		while (!pending.empty() && rewrites.size() < maxTerms)
		{
			auto* subject = find(pending.back());
			pending.pop_back();
			if (!visited.insert(subject).second) continue;
			for (auto* rep : subject->eReps)
				pending.insert(pending.end(), rep->children.begin(), rep->children.end());
			for (auto& id : m_ids)
			{
				Matcher matcher(id.variablesOrder, fails);
				if (!matcher.match(id.lhs, subject)) continue;
				matcher.genSub([&] {
					if (rewrites.size() >= maxTerms) return;
					Term* rhs = nullptr;
					rewrite(id.rhs, rhs);
					rewrites.emplace_back(subject, rhs);
				});
			}
		}
		bool changed = false;
		for (auto& [lhs, rhs] : rewrites)
		{
			size_t remaining = 16384;
			if (storageSize() >= maxTerms || !fitsRewrite(rhs, remaining))
			{
				deleteRec(rhs);
				continue;
			}
			generateTermStr(rhs);
			updateCongruence(rhs, StorageType::Saturation);
			setupParent(rhs);
			if (find(lhs) != find(rhs))
			{
				merge(lhs, rhs);
				changed = true;
			}
		}
		if (!changed)
		{
			m_saturated = true;
			return false;
		}
		return true;
	}

	Trs::Extraction Trs::extractSmallest() const
	{
		// Give original nodes priority on equal costs, including when a child
		// simplifies but the parent also has a commuted representation.
		std::vector<Term*> nodes;
		std::unordered_set<Term*> seen, classes;
		auto appendTree = [&](Term* root) {
			if (!seen.insert(root).second) return;
			size_t start = nodes.size();
			nodes.push_back(root);
			for (size_t i = start; i < nodes.size(); ++i)
				for (auto* child : nodes[i]->children)
					if (seen.insert(child).second) nodes.push_back(child);
		};
		appendTree(m_subj);
		for (size_t i = 0; i < nodes.size(); ++i)
		{
			auto* group = find(nodes[i]);
			if (classes.insert(group).second)
				for (auto* rep : group->eReps) appendTree(rep);
		}

		// Count occurrences, not distinct children: f(x,x) pays for x twice.
		using Candidate = std::pair<size_t, size_t>; // tree size, node index
		std::priority_queue<Candidate, std::vector<Candidate>, std::greater<>> ready;
		std::unordered_map<Term*, std::vector<size_t>> parents;
		std::vector<size_t> pending(nodes.size()), cost(nodes.size(), 1);
		for (size_t i = 0; i < nodes.size(); ++i)
		{
			pending[i] = nodes[i]->children.size();
			if (!pending[i]) ready.emplace(1, i);
			for (auto* child : nodes[i]->children) parents[find(child)].push_back(i);
		}

		// Each parent costs strictly more than each child. The first ready
		// node popped for a class is optimal and cannot depend on itself.
		Extraction best;
		while (!ready.empty())
		{
			auto [size, i] = ready.top();
			ready.pop();
			auto* group = find(nodes[i]);
			if (!best.emplace(group, nodes[i]).second) continue;
			for (auto parent : parents[group])
			{
				if (size > std::numeric_limits<size_t>::max() - cost[parent]) continue;
				cost[parent] += size;
				if (--pending[parent] == 0) ready.emplace(cost[parent], parent);
			}
		}
		return best;
	}

	void Trs::setIds(std::vector<Identity>&& ids)
	{
		m_saturated = false;
		m_rounds = 0;
		m_ids = std::move(ids);
		for (auto& id : m_ids)
		{
			{
				markPatternNodes(id.lhs);
				generateTermStr(id.lhs);
				compact(id.lhs, StorageType::Rules);
				initCompOrder(id.lhs);
				id.variablesOrder = setupVariablesOrder(id.lhs);
			}

			{
				markPatternNodes(id.rhs);
				generateTermStr(id.rhs);
				compact(id.rhs, StorageType::Rules);
			}
		}
	}

	void Trs::setSubj(Term* subj)
	{
		m_saturated = false;
		m_rounds = 0;
		generateTermStr(subj);
		compact(subj, StorageType::Saturation);
		m_subj = subj;
		setupParent(m_subj);
	}

	bool Trs::cong(Term* t1, Term* t2)
	{
		if (t1->label != t2->label || t1->sort != t2->sort || t1->children.size() != t2->children.size())
		{
			return false;
		}
		for (int i = 0; i < t1->children.size(); ++i)
		{
			if (find(t1->children[i]) != find(t2->children[i]))
			{
				return false;
			}
		}
		return true;
	}
	void Trs::unionTerms(Term* t1, Term* t2)
	{
		//move t1 into t2
		auto* topT1 = find(t1);
		auto* topT2 = find(t2);
		topT1->eRep = topT2;
		topT2->eReps.insert(topT2->eReps.end(), topT1->eReps.begin(), topT1->eReps.end());
		topT2->parents.merge(topT1->parents);
		topT1->parents.clear();
		topT1->eReps.clear();

	}

	void Trs::mergeCong(Term* t1, Term* t2)
	{
		//collect congruent
		if (t1->congProtect && !t2->congProtect)
		{
			t2->cong = true;
		}
		else if (t2->congProtect && !t1->congProtect)
		{
			t1->cong = true;
		}
		else if (t2->congProtect && t1->congProtect)
		{
			t1->congProtect = false;
			t1->cong = true;
		}
		else
		{
			t1->congProtect = true;
			t2->cong = true;
		}


		//if they are congruent but in the same e-class
		//all their parents already were congruent at this point
		if (find(t1) == find(t2))
		{
			return;
		}
		auto parents1 = find(t1)->parents;
		auto parents2 = find(t2)->parents;
		unionTerms(t1, t2);
		for (auto* parent1 : parents1)
		{
			for (auto* parent2 : parents2)
			{
				if (parent1 != parent2 && cong(parent1, parent2))
				{
					mergeCong(parent1, parent2);
				}
			}
		}
	}

	void Trs::merge(Term* t1, Term* t2)
	{
		auto parents1 = find(t1)->parents;
		auto parents2 = find(t2)->parents;
		//t1.eReps !cong t2.eReps
		unionTerms(t1, t2);

		for (auto* parent1 : parents1)
		{
			for (auto* parent2 : parents2)
			{
				if (parent1 != parent2 && cong(parent1, parent2))
				{
					mergeCong(parent1, parent2);
				}
			}
		}
	}

	void Trs::compact(Term*& t, StorageType storageType)
	{
		if (t->stored)
		{
			return;
		}
		// A ground query can arrive after a previous query merged its children.
		// Intern it modulo congruence, including ground fragments of open patterns.
		if (!t->isPat && storageType == StorageType::Pattern)
		{
			updateCongruence(t, storageType);
			setupParent(t);
			return;
		}
		auto [storedTerm, inserted] = addToStorage(t, storageType);
		if (!inserted)
		{
			storedTerm->parents.merge(t->parents);
			deleteRec(t);
			t = storedTerm;
			//element already in the map, therefore its children are as well
			return;
		}
		else
		{
			storedTerm->stored = true;
			for (auto*& ch : t->children)
			{
				compact(ch, storageType);
			}
		}
	}

	void Trs::setupParent(Term* t, Term* parent)
	{
		if (parent)
		{
			if (!find(t)->parents.insert(parent).second) return;
		}
		for (Term* ch : t->children)
		{
			setupParent(ch, t);
		}
	}

	Term* Trs::find(Term* t)
	{
		while (t->eRep != t)
		{
			t = t->eRep;
		}
		return t;
	}

	std::map<std::vector<int>, int> Trs::setupVariablesOrder(Term* t)
	{
		std::map<std::vector<int>, int> res;
		std::vector<int> path = { 0 };
		int id = 0;
		setupVariablesOrder(t, path, id, res);
		return res;
	}

	void Trs::setupVariablesOrder(Term* t, std::vector<int>& pos, int& id, std::map<std::vector<int>, int>& res)
	{
		if (t->isVariable)
		{
			res[pos] = id;
			++id;
			return;
		}
		for (int i = 0; i < t->compOrder.size(); ++i)
		{
			pos.push_back(t->compOrder[i]);
			setupVariablesOrder(t->children[t->compOrder[i]], pos, id, res);
			pos.pop_back();
		}
	}

	void Trs::printVars(Term* t)
	{
		if (t->isVariable)
		{
			std::cout << t->termString << " = " << t->capture->termString << "\n";
			return;
		}
		for (auto* ch : t->children)
		{
			printVars(ch);
		}
	}

	void Trs::rewrite(Term* t, Term*& res)
	{
		if (t->isVariable)
		{
			res = t->capture;
			return;
		}
		res = new Term;
		res->label = t->label;
		res->sort = t->sort;
		res->eRep = res;
		res->eReps.push_back(res);

		for (Term* ch : t->children)
		{
			Term*& newCh = res->children.emplace_back();
			rewrite(ch, newCh);
		}
	}

	void Trs::markPatternNodes(Term* t)
	{
		bool pat_temp = false;
		for (auto ch : t->children)
		{
			markPatternNodes(ch);
			pat_temp |= ch->isPat;
		}
		if (pat_temp)
		{
			t->isPat = true;
			return;
		}
		if (t->isVariable)
		{
			t->isPat = true;
		}
	}

	void Trs::deleteRec(Term* t)
	{
		if (t->stored)
		{
			return;
		}
		for (auto* ch : t->children)
		{
			deleteRec(ch);
		}
		delete t;
	}

	void Trs::collectVariables(Term* t, std::unordered_set<Term*>& vars)
	{
		if (t->isVariable)
		{
			vars.insert(t);
			return;
		}
		for (Term* ch : t->children)
		{
			collectVariables(ch, vars);
		}
	}

	bool Trs::updateCongruence(Term*& t, StorageType storageType)
	{
		if (t->stored)
		{
			return false;
		}
		for (Term*& ch : t->children)
			updateCongruence(ch, storageType);

		auto found = findInStorage(t->termString);
		if (found)
		{
			delete t;
			t = found;
			//element already in the map, therefore its children are as well
			return false;
		}
		if (t->children.empty())
		{
			t->stored = true;
			addToStorage(t, storageType);
			return true;
		}
		auto* ch = t->children.back();
		auto& siblings = find(ch)->parents;
		for (Term* sib : siblings)
		{
			if (cong(sib, t))
			{
				delete t;
				t = sib;
				return false;
			}
		}
		t->stored = true;
		addToStorage(t, storageType);
		return true;
	}

	void Trs::generateTermStr(Term* t)
	{
		if (!t->termString.empty())
		{
			return;
		}
		t->termString = t->sort ? (std::to_string(t->sort) + ":" + t->label) : t->label;
		if (t->children.empty())
		{
			return;
		}
		t->termString += "(";
		for (int i = 0; i < t->children.size(); ++i)
		{
			auto* ch = t->children[i];
			generateTermStr(ch);
			t->termString += ch->termString;
			if (i != t->children.size() - 1)
			{
				t->termString += ',';
			}
		}
		t->termString += ")";
	}

	void Trs::initCompOrder(Term* t)
	{
		for (Term* ch : t->children)
		{
			initCompOrder(ch);
		}

		t->compOrder.clear();

		for (int i = 0; i < t->children.size(); ++i)
		{
			if (!t->children[i]->isPat)
			{
				t->compOrder.push_back(i);
			}
		}
		for (int i = 0; i < t->children.size(); ++i)
		{
			if (t->children[i]->isVariable)
			{
				t->compOrder.push_back(i);
			}
		}
		for (int i = 0; i < t->children.size(); ++i)
		{
			if (t->children[i]->isPat && !t->children[i]->isVariable)
			{
				t->compOrder.push_back(i);
			}
		}
	}

	std::tuple<Term*, bool> Trs::addToStorage(Term* t, StorageType storageType)
	{

		if (auto* found = findInStorage(t->termString))
		{
			return { found, false };
		}

		if (storageType == StorageType::Rules)
		{
			m_rulesStorage.emplace(t->termString, t);
		}
		if (storageType == StorageType::Saturation)
		{
			m_saturationStorage.emplace(t->termString, t);
		}
		else if (storageType == StorageType::Pattern)
		{
			if (t->isPat)
			{
				m_patStorage.emplace(t->termString, t);
			}
			else
			{
				m_saturationStorage.emplace(t->termString, t);
			}
		}
		return { t, true };
	}

	Term* Trs::findInStorage(const std::string& termString)
	{
		{
			auto found = m_rulesStorage.find(termString);
			if (found != m_rulesStorage.end())
			{
				return found->second.get();
			}
		}
		{
			auto found = m_patStorage.find(termString);
			if (found != m_patStorage.end())
			{
				return found->second.get();
			}
		}
		{
			auto found = m_saturationStorage.find(termString);
			if (found != m_saturationStorage.end())
			{
				return found->second.get();
			}
		}
		return nullptr;
	}

	int Trs::storageSize() const
	{
		return m_patStorage.size() + m_rulesStorage.size() + m_saturationStorage.size();
	}

	bool Matcher::match(Term* pat, Term* subj, int pos)
	{
		if (pat->sort != subj->sort) return false;
		m_path.posPath.push_back(pos);
		m_path.repPath.push_back(0);
		if (!pat->isPat)
		{
			bool res = Trs::find(pat) == Trs::find(subj);
			if (!res)
			{
				m_fails.insert(pat);
				m_fails.insert(subj);
			}
			m_path.posPath.pop_back();
			m_path.repPath.pop_back();
			return res;
		}
		if (pat->isVariable)
		{
			bool res = addSub(&m_subRoot, m_path, pat, subj, getVarId(m_path.posPath));
			m_path.posPath.pop_back();
			m_path.repPath.pop_back();
			return res;
		}

		auto& reps = Trs::find(subj)->eReps;
		bool repSucceded = false;
		for (auto* rep : reps)
		{
			if (rep->cong || pat->label != rep->label || pat->children.size() != rep->children.size())
			{
				continue;
			}
			bool result = true;
			auto& compOrder = pat->compOrder;
			for (int i = 0; i < compOrder.size(); ++i)
			{
				if (!match(pat->children[compOrder[i]], rep->children[compOrder[i]], compOrder[i]))
				{
					result = false;
					break;
				}
			}
			repSucceded |= result;
			m_path.repPath.back()++;
		}
		if (!repSucceded)
		{
			m_fails.insert(pat);
			m_fails.insert(subj);
		}
		m_path.posPath.pop_back();
		m_path.repPath.pop_back();
		return repSucceded;
	}

	bool Matcher::addSub(Sub* sub, const Path& path, Term* var, Term* subj, int id)
	{
		if (id == 0)
		{
			auto& newSub = sub->next.emplace_back();
			newSub.path = path;
			newSub.subj = subj;
			newSub.var = var;
			return true;
		}
		// A later occurrence can constrain any of the compatible branches.
		bool added = false;
		for (auto& next : sub->next)
		{
			if (!pathsCompatible(next.path, path))
			{
				continue;
			}
			if (next.var == var && Trs::find(next.subj) != Trs::find(subj))
			{
				m_fails.insert(next.subj);
				m_fails.insert(subj);
				continue;
			}
			added |= addSub(&next, path, var, subj, id - 1);
		}
		return added;
	}

	bool Matcher::pathsCompatible(const Path& p1, const Path& p2)
	{
		for (int i = 0; i < std::min(p1.posPath.size(), p2.posPath.size()); ++i)
		{
			if (p1.posPath[i] == p2.posPath[i])
			{
				if (p1.repPath[i] != p2.repPath[i])
				{
					return false;
				}
			}
			else
			{
				return true;
			}
		}
		return true;
	}

	int Matcher::getVarId(const std::vector<int>& posPath)
	{
		return m_variablesOrder.find(posPath)->second;
	}

	void Matcher::genSub(Sub* sub, const std::function<void()>& callback, int depth)
	{
		for (auto& next : sub->next)
		{
			next.var->capture = next.subj;
			if (depth == m_variablesOrder.size() - 1)
			{
				callback();
			}
			else
			{
				genSub(&next, callback, depth + 1);
			}
		}
	}

	void Matcher::genSub(const std::function<void()>& callback)
	{
		if (m_variablesOrder.empty()) callback();
		else genSub(&m_subRoot, callback);
	}

}
