#pragma once

#include <cstddef>
#include <map>
#include <set>
#include <stdexcept>

class SQReturnGate
{
public:
	bool ShouldDispatch(size_t frame, int calls)
	{
		if (calls < 1) throw std::invalid_argument("Invalid Squirrel return call count");
		const auto repeated = m_remaining.find(frame);
		if (repeated != m_remaining.end()) {
			if (--repeated->second == 0) m_remaining.erase(repeated);
			return false;
		}
		if (calls > 1) m_remaining.emplace(frame, calls - 1);
		return true;
	}

private:
	std::map<size_t, int> m_remaining;
};

class SQDispatchGate
{
public:
	bool CanDispatch(const void *sharedState) const
	{
		return sharedState && !m_shuttingDown.contains(sharedState);
	}

	template<typename Cleanup>
	void BeginShutdown(const void *sharedState, Cleanup &&cleanup)
	{
		// Block reentrant dispatch before cleanup can run any callbacks.
		if (!sharedState || !m_shuttingDown.insert(sharedState).second) return;
		cleanup();
	}

private:
	std::set<const void *> m_shuttingDown;
};
