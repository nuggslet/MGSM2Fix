#include "sq_dispatch_gate.h"
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <utility>

static void Require(bool condition, const char *message)
{
	if (!condition) throw std::runtime_error(message);
}

static void TestSharedStateAndReentry()
{
	SQDispatchGate gate;
	int state = 0, otherState = 0;
	struct VM { const void *sharedState; } first{&state}, sibling{&state}, other{&otherState};
	int cleanupCount = 0;

	Require(gate.CanDispatch(first.sharedState), "Live state should dispatch");
	Require(gate.CanDispatch(sibling.sharedState), "Live sibling should dispatch");
	gate.BeginShutdown(first.sharedState, [&] {
		++cleanupCount;
		Require(!gate.CanDispatch(first.sharedState), "Shutdown must precede cleanup");
		Require(!gate.CanDispatch(sibling.sharedState), "Sibling VM must share shutdown state");
		Require(gate.CanDispatch(other.sharedState), "Unrelated shared state must remain active");
		gate.BeginShutdown(sibling.sharedState, [&] { ++cleanupCount; });
	});
	gate.BeginShutdown(first.sharedState, [&] { ++cleanupCount; });
	Require(cleanupCount == 1, "Repeated/reentrant shutdown must not repeat cleanup");
	Require(!gate.CanDispatch(first.sharedState), "Cleanup must not reopen dispatch");
}

static void TestTailCallReturns()
{
	SQReturnGate returns, sibling;
	Require(returns.ShouldDispatch(2, 2), "First tail return must dispatch");
	Require(returns.ShouldDispatch(4, 3), "Nested physical return must dispatch");
	Require(sibling.ShouldDispatch(2, 2), "Sibling VM must own independent return state");
	Require(!returns.ShouldDispatch(4, 3) && !returns.ShouldDispatch(4, 3),
		"Nested tail returns must not duplicate callbacks");
	Require(!returns.ShouldDispatch(2, 2) && !sibling.ShouldDispatch(2, 2),
		"Tail return repeated for the same closure must not finish capture twice");
	Require(returns.ShouldDispatch(2, 1) && returns.ShouldDispatch(2, 1),
		"Reused physical frames must dispatch subsequent ordinary calls");
	Require(returns.ShouldDispatch(2, 2) && !returns.ShouldDispatch(2, 2),
		"Reused tail-call frame must start a fresh return sequence");
	bool rejected = false;
	try { returns.ShouldDispatch(2, 0); }
	catch (const std::invalid_argument &) { rejected = true; }
	Require(rejected, "Invalid native return metadata must fail explicitly");
}

static void TestNoLazyCreationAfterShutdown()
{
	SQDispatchGate gate;
	int state = 0;
	int ensureDataCalls = 0, resourceCreations = 0, dispatchCalls = 0;
	const auto dispatch = [&] {
		if (!gate.CanDispatch(&state)) return;
		++ensureDataCalls;
		++resourceCreations;
		++dispatchCalls;
	};
	gate.BeginShutdown(&state, [&] {
		// No resource exists; even callbacks during empty cleanup are blocked.
		dispatch();
	});
	dispatch();
	Require(ensureDataCalls == 0 && resourceCreations == 0 && dispatchCalls == 0,
		"Closed state must not initialize data, lazily create a resource, or dispatch");
}

static void TestDispatchRecheck()
{
	SQDispatchGate gate;
	int state = 0;
	bool polled = false, dispatched = false;
	const auto fixScript = [&] {
		const void *sharedState = &state;
		if (!gate.CanDispatch(sharedState)) return;
		polled = true;
		gate.BeginShutdown(sharedState, [] {});
		if (!gate.CanDispatch(sharedState)) return;
		dispatched = true;
	};
	fixScript();
	Require(polled && !dispatched, "Closed-state recheck must stop later dispatch");
}

static void TestInvalidStateAndCleanupFailure()
{
	SQDispatchGate gate;
	int cleanupCount = 0, state = 0;
	gate.BeginShutdown(nullptr, [&] { ++cleanupCount; });
	Require(!gate.CanDispatch(nullptr) && cleanupCount == 0, "Null state must do no work");
	bool threw = false;
	try {
		gate.BeginShutdown(&state, [&] {
			++cleanupCount;
			throw std::runtime_error("cleanup failed");
		});
	} catch (const std::runtime_error &) {
		threw = true;
	}
	gate.BeginShutdown(&state, [&] { ++cleanupCount; });
	Require(threw && !gate.CanDispatch(&state) && cleanupCount == 1,
		"Cleanup errors must propagate without reopening dispatch or repeating cleanup");
}

static void TestOwnedResourceDestruction()
{
	struct Resource {
		explicit Resource(std::function<void()> release) : release(std::move(release)) {}
		~Resource() { release(); }
		std::function<void()> release;
	};

	SQDispatchGate gate;
	int state = 0, otherState = 0, unusedState = 0;
	int creations = 0, destructions = 0, otherDestructions = 0;
	bool vmAlive = true, otherVMAlive = true;
	bool destroyedWhileAlive = true, detachedBeforeDestruction = true;
	bool dispatchBlocked = true;
	{
		std::map<const void *, std::unique_ptr<Resource>> resources;
		const auto shutdown = [&](const void *sharedState) {
			gate.BeginShutdown(sharedState, [&] {
				auto resource = resources.extract(sharedState);
				if (!resource.empty()) resource.mapped().reset();
			});
		};
		const auto acquire = [&](const void *sharedState) -> Resource * {
			if (!gate.CanDispatch(sharedState)) return nullptr;
			auto it = resources.find(sharedState);
			if (it == resources.end()) {
				++creations;
				it = resources.emplace(sharedState, std::make_unique<Resource>([&, sharedState] {
					if (sharedState == &state) {
						++destructions;
						destroyedWhileAlive &= vmAlive;
					} else {
						++otherDestructions;
						destroyedWhileAlive &= otherVMAlive;
					}
					detachedBeforeDestruction &= !resources.contains(sharedState);
					dispatchBlocked &= !gate.CanDispatch(sharedState);
					shutdown(sharedState);
				})).first;
			}
			return it->second.get();
		};

		shutdown(&unusedState);
		Require(!acquire(&unusedState) && resources.empty() && creations == 0,
			"Shutting down an unused state must not construct a resource");
		Resource *first = acquire(&state);
		Require(first && acquire(&state) == first && creations == 1,
			"Sibling VMs must reuse the owner for their shared state");
		Require(acquire(&otherState) != first && creations == 2,
			"Independent shared states must have independent owners");

		shutdown(&state);
		Require(destructions == 1 && otherDestructions == 0 && resources.size() == 1,
			"Shutdown must destroy only the matching resource exactly once");
		vmAlive = false;
		shutdown(&state);
		Require(!acquire(&state) && creations == 2,
			"Teardown callbacks must not recreate the destroyed resource");
		shutdown(&otherState);
		otherVMAlive = false;
		Require(resources.empty(), "No owners should remain for late static destruction");
	}
	Require(destructions == 1 && otherDestructions == 1 && destroyedWhileAlive,
		"Resources must be destroyed before VM teardown, never deferred until owner-table destruction");
	Require(detachedBeforeDestruction && dispatchBlocked,
		"Destructors must run after ownership removal and dispatch closure");
}

int main()
{
	TestTailCallReturns();
	TestSharedStateAndReentry();
	TestNoLazyCreationAfterShutdown();
	TestDispatchRecheck();
	TestInvalidStateAndCleanupFailure();
	TestOwnedResourceDestruction();
	std::cout << "Squirrel dispatch and ownership tests passed\n";
}
