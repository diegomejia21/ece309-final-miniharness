// src/policy/policies.cpp
// the four command policies

#include "policy/policies.h"

#include <utility>
using namespace std;

AllowlistPolicy::AllowlistPolicy(const vector<string> &programs)
{
	// add every program name to the set
	for (size_t i = 0; i < programs.size(); i++)
	{
		programs_.insert(programs[i]);
	}
}

Decision AllowlistPolicy::evaluate(const CommandRequest &req)
{
	// program is on the list
	if (programs_.find(req.program) != programs_.end())
	{
		return Decision::allow("'" + req.program + "' is on the allowlist", name());
	}

	// program is not on the list
	return Decision::deny("'" + req.program + "' is not on the allowlist", name());
}

ArgumentPatternPolicy::ArgumentPatternPolicy(vector<string> patterns)
	: patterns_(move(patterns)) {}

Decision ArgumentPatternPolicy::evaluate(const CommandRequest &req)
{
	string line = req.command_line(); // variable to hold the whole command

	// check the command for every pattern
	for (size_t i = 0; i < patterns_.size(); i++)
	{
		// skip empty patterns since every string has them
		if (patterns_[i].empty())
		{
			continue;
		}

		// found a forbidden pattern
		if (line.find(patterns_[i]) != string::npos)
		{
			return Decision::deny("command contains forbidden pattern \"" + patterns_[i] + "\"", name());
		}
	}

	return Decision::allow("no forbidden patterns", name());
}

ConfirmPolicy::ConfirmPolicy(const vector<string> &programs)
{
	// add every program name to the set
	for (size_t i = 0; i < programs.size(); i++)
	{
		programs_.insert(programs[i]);
	}
}

Decision ConfirmPolicy::evaluate(const CommandRequest &req)
{
	// program needs the user to say yes
	if (programs_.find(req.program) != programs_.end())
	{
		return Decision::ask("'" + req.program + "' needs confirmation", name());
	}

	return Decision::allow("'" + req.program + "' does not need confirmation", name());
}

RateLimitPolicy::RateLimitPolicy(size_t max_commands, double window_seconds, const Clock &clock)
	: max_(max_commands), window_(window_seconds), clock_(clock) {}

Decision RateLimitPolicy::evaluate(const CommandRequest &)
{
	double now = clock_.now_seconds(); // variable to hold the current time

	// remove the times that are out of the window
	while (!times_.empty() && now - times_.front() >= window_)
	{
		times_.pop();
	}

	// already at the max
	if (times_.size() >= max_)
	{
		return Decision::deny("rate limit: " + to_string(max_) + " commands per " + to_string(window_) + " s", name());
	}

	// record this time and allow it
	times_.push(now);

	return Decision::allow("under the rate limit", name());
}

size_t RateLimitPolicy::tracked() const noexcept { return times_.size(); }
