#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include "sq_lifetime_trace.h"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

int main(int argc, char **argv)
{
	assert(argc == 2);
	const bool enabled = std::strcmp(argv[1], "enabled") == 0;
	assert(enabled || std::strcmp(argv[1], "disabled") == 0);
	const wchar_t *path = L"x64\\tests\\sq-lifetime-smoke.log";
	DeleteFileW(path);
	assert(SetEnvironmentVariableW(L"MGSM2FIX_SQ_LIFETIME_LOG", enabled ? path : nullptr));

	const auto emit = [] {
		SetLastError(7331);
		SQLifetimeTrace::Event("smoke.begin", 0, reinterpret_cast<void *>(1),
			reinterpret_cast<void *>(2), reinterpret_cast<void *>(3));
		assert(GetLastError() == 7331);
		SQLifetimeTrace::Event("smoke.end", 0, reinterpret_cast<void *>(1),
			reinterpret_cast<void *>(2));
		assert(GetLastError() == 7331);
	};
	std::thread first(emit);
	std::thread second(emit);
	first.join();
	second.join();

	if (!enabled) {
		assert(GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES);
		return 0;
	}
	std::ifstream stream("x64/tests/sq-lifetime-smoke.log");
	assert(stream.is_open());
	std::string log((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
	assert(log.find("#4 ") != std::string::npos);
	assert(log.find("#5 ") == std::string::npos);
	assert(log.find("event=smoke.begin") != std::string::npos);
	assert(log.find("event=smoke.end") != std::string::npos);
	assert(log.find("refs=-1") != std::string::npos);
	assert(log.find("[0] pc=") != std::string::npos);
	assert(log.find("rva=0x") != std::string::npos);
	assert(log.find("sq_lifetime_trace_smoke.exe") != std::string::npos);
	return 0;
}
