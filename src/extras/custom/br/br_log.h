// br_log.h — logging for the Black Russia asset loader.
//
// The format layer (br_zip / br_mod / br_btx) must stay independent of the
// engine: it is also built into the standalone offline test (br_selftest.cpp),
// which links no game code. So the BR module logs on its own instead of
// pulling in core/common.h.
//
// On Android the messages go to logcat under the tag "BRCACHE"; elsewhere they
// go to stderr.
#pragma once

#if defined(ANDROID)
#include <android/log.h>
#define BRLOG(...) __android_log_print(ANDROID_LOG_INFO, "BRCACHE", __VA_ARGS__)
#else
#include <cstdio>
#define BRLOG(...)                    \
	do {                              \
		std::fprintf(stderr, "[BRCACHE] "); \
		std::fprintf(stderr, __VA_ARGS__);  \
		std::fprintf(stderr, "\n");         \
		std::fflush(stderr);               \
	} while (0)
#endif
