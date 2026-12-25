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
#include <dbghelp.h>
#endif

namespace {

#ifdef _WIN32
// The name of the function a frame belongs to makes the report readable:
// the offsets alone only tell that the game crashed somewhere in itself.
//
// The debug helpers are taken from dbghelp.dll at run time instead of
// through the header: the header declares them in a way that does not
// agree with the library on every toolchain.
class Symbols
{
public:
	Symbols()
	{
		m_lib = LoadLibraryA("dbghelp.dll");
		if(!m_lib) return;
		Initialize = (InitFn)GetProcAddress(m_lib, "SymInitialize");
		Cleanup = (CleanupFn)GetProcAddress(m_lib, "SymCleanup");
		LoadModule = (LoadModuleFn)GetProcAddress(m_lib, "SymLoadModuleEx");
		FromAddr = (FromAddrFn)GetProcAddress(m_lib, "SymFromAddr");
		if(!Initialize || !Cleanup || !LoadModule || !FromAddr) return;
		if(!Initialize(GetCurrentProcess(), nullptr, TRUE)) return;

		char exe[MAX_PATH] = {0};
		GetModuleFileNameA(nullptr, exe, MAX_PATH - 1);
		DWORD64 base = LoadModule(nullptr, exe, nullptr, nullptr, 0, nullptr, 0);
		if(!base) return;
		// The debug information sits next to the executable.
		char pdb[MAX_PATH] = {0};
		strncpy(pdb, exe, MAX_PATH - 1);
		char *dot = strrchr(pdb, '.');
		if(dot){
			strcpy(dot, ".pdb");
			LoadModule(nullptr, nullptr, pdb, (PVOID)base, 0, nullptr, 0);
		}
		m_ready = true;
	}
	~Symbols()
	{
		if(m_ready && Cleanup)
			Cleanup();
		if(m_lib)
			FreeLibrary(m_lib);
	}
	// The name is written into the buffer the caller owns, and the buffer
	// has to be big enough for the symbol header as well.
	bool Name(void *address, char *out, size_t size)
	{
		if(!m_ready || !address || size < sizeof(SYMBOL_INFO)) return false;
		memset(out, 0, size);
		SYMBOL_INFO *info = (SYMBOL_INFO *)out;
		info->SizeOfStruct = sizeof(SYMBOL_INFO);
		info->MaxNameLen = (DWORD)(size - sizeof(SYMBOL_INFO));
		DWORD64 displacement = 0;
		if(!FromAddr(GetCurrentProcess(), (DWORD64)address, &displacement, info))
			return false;
		return true;
	}
private:
	typedef BOOL (WINAPI *InitFn)(HANDLE, PCSTR, BOOL);
	typedef BOOL (WINAPI *CleanupFn)(void);
	typedef DWORD64 (WINAPI *LoadModuleFn)(HANDLE, PCSTR, PCHAR, PVOID, DWORD, PCSTR, PVOID);
	typedef BOOL (WINAPI *FromAddrFn)(HANDLE, DWORD64, PDWORD64, PSYMBOL_INFO);
	HMODULE m_lib = nullptr;
	InitFn Initialize = nullptr;
	CleanupFn Cleanup = nullptr;
	LoadModuleFn LoadModule = nullptr;
	FromAddrFn FromAddr = nullptr;
	bool m_ready = false;
};
#endif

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
	Symbols symbols;
	for (WORD i = 0; i < count; ++i) {
		char label[32];
		snprintf(label, sizeof(label), "#%02u", (unsigned)i);
		PrintAddress(label, frames[i]);
#ifdef _WIN32
		char name[512];
		if (symbols.Name(frames[i], name, sizeof(name)))
			fprintf(stderr, "        %s\n", name);
#endif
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
