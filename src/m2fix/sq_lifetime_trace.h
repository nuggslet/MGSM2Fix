#pragma once

namespace SQLifetimeTrace
{
	void Event(const char *name, int quirks, const void *object, const void *context,
		const void *handle = nullptr, long long refs = -1,
		const void *instanceClass = nullptr, const void *userPointer = nullptr) noexcept;
}
