// crashlog.cpp — crash diagnostics for the desktop builds.
//
// Without a debugger attached the game dies silently: a modal Windows
// error box flashes and vanishes, and the exit code alone ("0xC0000409")
// does not say anything about the cause. This file installs two handlers
// that print the reason to stderr before the process dies:
//
//   * std::set_terminate  - catches an unhandled C++ exception and prints
//                           its type and message;
//   * SetUnhandledExceptionFilter - catches a hardware exception (access
//                           violation, stack overrun, ...) and prints the
//                           faulting address.
//
// Both print a short stack trace. Symbol names are not resolved (that
// would need dbghelp), but every frame is reported as "module+offset",
// which is enough to tell whether the crash happened in the game, in a
// DLL or in the driver.
#ifdef _WIN32
#define WITHWINDOWS
#endif

#include "common.h"

#include <cstdio>
#include <cstring>
#include <exception>
#include <typeinfo>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

// Resolves an instruction address to "module.dll+0x1234".
void PrintAddress(const char *label, void *address)
{
#ifdef _WIN32
	HMODULE module = nil;
	char path[MAX_PATH] = {0};

	if (address && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
	                                 GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                                 (LPCSTR)address, &module)) {
		GetModuleFileNameA(module, path, MAX_PATH - 1);
		const char *slash = strrchr(path, '\\');
		const char *name = slash ? slash + 1 : path;
		uintptr_t base = (uintptr_t)module;
		fprintf(stderr, "  %s %p  %s+0x%llx\n", label, address, name,
		        (unsigned long long)((uintptr_t)address - base));
	} else {
		fprintf(stderr, "  %s %p  <unknown module>\n", label, address);
	}
#else
	fprintf(stderr, "  %s %p\n", label, address);
#endif
}

void PrintStack(const char *what)
{
	fprintf(stderr, "[CRASH] %s\n", what);
	fprintf(stderr, "[CRASH] stack:\n");

#ifdef _WIN32
	void *frames[24];
	const WORD count = CaptureStackBackTrace(1, 24, frames, nil);
	fprintf(stderr, "[CRASH]   %u frames\n", (unsigned)count);
	for (WORD i = 0; i < count; ++i) {
		char label[32];
		snprintf(label, sizeof(label), "#%02u", (unsigned)i);
		PrintAddress(label, frames[i]);
	}
#else
	fprintf(stderr, "[CRASH]   (no backtrace on this platform)\n");
#endif
	fflush(stderr);
}

#ifdef _WIN32
LONG WINAPI CrashFilter(EXCEPTION_POINTERS *info)
{
	if (info && info->ExceptionRecord) {
		char buf[256];
		snprintf(buf, sizeof(buf), "SEH exception 0x%08lx at %p",
		         (unsigned long)info->ExceptionRecord->ExceptionCode,
		         info->ExceptionRecord->ExceptionAddress);
		PrintStack(buf);
	}
	return EXCEPTION_EXECUTE_HANDLER;
}
#endif

void OnTerminate()
{
	// std::current_exception() is the exception that could not be handled.
	std::exception_ptr ptr = std::current_exception();
	if (ptr) {
		try {
			std::rethrow_exception(ptr);
		} catch (const std::exception &e) {
			char buf[512];
			snprintf(buf, sizeof(buf), "unhandled C++ exception: %s (%s)",
			         e.what(), typeid(e).name());
			PrintStack(buf);
			return;
		} catch (...) {
			PrintStack("unhandled C++ exception of unknown type");
			return;
		}
	}
	PrintStack("terminate called without an active exception");
}

struct Installer {
	Installer()
	{
		std::set_terminate(OnTerminate);
#ifdef _WIN32
		SetUnhandledExceptionFilter(CrashFilter);
#endif
	}
};

Installer gInstaller;

} // namespace
