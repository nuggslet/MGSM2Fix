#include "sq_lifetime_trace.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <cstdint>
#include <cstdio>

namespace SQLifetimeTrace
{
	namespace
	{
		struct TraceState
		{
			SRWLOCK lock = SRWLOCK_INIT;
			HANDLE file = INVALID_HANDLE_VALUE;
			unsigned long long sequence = 0;
			bool failed = false;

			TraceState() noexcept
			{
				wchar_t path[32768];
				const DWORD length = GetEnvironmentVariableW(L"MGSM2FIX_SQ_LIFETIME_LOG", path, 32768);
				if (length == 0) return;
				if (length >= 32768) {
					OutputDebugStringA("MGSM2Fix: Squirrel lifetime log path is too long.\n");
					return;
				}
				file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
					CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
				OutputDebugStringA(file == INVALID_HANDLE_VALUE
					? "MGSM2Fix: cannot open Squirrel lifetime log.\n"
					: "MGSM2Fix: Squirrel lifetime tracing enabled.\n");
			}

			// Keep the handle until process exit so late static destructors can still log.
			void Write(const char *text, int length) noexcept
			{
				if (failed || length <= 0) return;
				DWORD remaining = static_cast<DWORD>(length);
				while (remaining) {
					DWORD written = 0;
					if (!WriteFile(file, text, remaining, &written, nullptr) || written == 0) {
						failed = true;
						OutputDebugStringA("MGSM2Fix: Squirrel lifetime log write failed.\n");
						return;
					}
					text += written;
					remaining -= written;
				}
			}
		};

		struct LastErrorGuard
		{
			DWORD value = GetLastError();
			~LastErrorGuard() { SetLastError(value); }
		};
	}

	__declspec(noinline) void Event(const char *name, int quirks, const void *object,
		const void *context, const void *handle, long long refs,
		const void *instanceClass, const void *userPointer) noexcept
	{
		LastErrorGuard lastError;
		static TraceState state;
		if (state.file == INVALID_HANDLE_VALUE) return;
		static thread_local bool tracing = false;
		if (tracing) return;
		tracing = true;

		void *frames[32];
		const USHORT count = CaptureStackBackTrace(1, 32, frames, nullptr);
		AcquireSRWLockExclusive(&state.lock);
		char line[2048];
		int length = sprintf_s(line,
			"#%llu tick=%llu pid=%lu tid=%lu event=%s Q=%d object=%p context=%p handle=%p refs=%lld class=%p user=%p\r\n",
			++state.sequence, GetTickCount64(), GetCurrentProcessId(), GetCurrentThreadId(),
			name, quirks, object, context, handle, refs, instanceClass, userPointer);
		state.Write(line, length);
		for (USHORT i = 0; i < count; ++i) {
			MEMORY_BASIC_INFORMATION info{};
			char module[1024] = "<unknown>";
			void *base = nullptr;
			if (VirtualQuery(frames[i], &info, sizeof(info)) && info.Type == MEM_IMAGE) {
				base = info.AllocationBase;
				if (!GetModuleFileNameA(static_cast<HMODULE>(base), module, sizeof(module))) {
					sprintf_s(module, "<unknown>");
				}
				module[sizeof(module) - 1] = '\0';
			}
			const uintptr_t offset = base
				? reinterpret_cast<uintptr_t>(frames[i]) - reinterpret_cast<uintptr_t>(base) : 0;
			length = sprintf_s(line, "  [%u] pc=%p base=%p rva=0x%llX module=%s\r\n",
				static_cast<unsigned>(i), frames[i], base,
				static_cast<unsigned long long>(offset), module);
			state.Write(line, length);
		}
		if (!state.failed && !FlushFileBuffers(state.file)) {
			state.failed = true;
			OutputDebugStringA("MGSM2Fix: Squirrel lifetime log flush failed.\n");
		}
		ReleaseSRWLockExclusive(&state.lock);
		tracing = false;
	}
}
