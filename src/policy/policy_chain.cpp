// src/policy/policy_chain.cpp
// a policy made of other policies (composite pattern)

#include "policy/policy_chain.h"

#include <utility>
using namespace std;

bool PolicyChain::add(unique_ptr<Policy> child)
{
	// nothing to add
	if (child == nullptr)
	{
		return false;
	}

	// unique_ptr cannot be copied, moved in
	children_.push_back(move(child));

	return true;
}

size_t PolicyChain::size() const noexcept { return children_.size(); }

Decision PolicyChain::evaluate(const CommandRequest &req)
{
	Decision result;	   // decision of each child
	Decision firstAsk;	   // first ask decision
	bool foundAsk = false; // if ask was found

	// no policies so deny by default
	if (children_.empty())
	{
		return Decision::deny("the chain has no policies, denied by default", name());
	}

	// ask every child in order
	for (size_t i = 0; i < children_.size(); i++)
	{
		result = children_[i]->evaluate(req);

		// first deny stops the chain right away
		if (result.kind == Decision::Kind::Deny)
		{
			return result;
		}

		// only keep the first ask
		if (result.kind == Decision::Kind::Ask && !foundAsk)
		{
			firstAsk = result;
			foundAsk = true;
		}
	}

	if (foundAsk)
	{
		return firstAsk;
	}

	// every child said allow
	return Decision::allow("every policy in the chain allowed it", name());
}
