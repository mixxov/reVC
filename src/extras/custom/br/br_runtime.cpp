// br_runtime.cpp — engine-side glue for the Black Russia asset loader.
//
// This is the only part of the BR module that needs RenderWare: the catalog
// and the format layer (zip/mod/btx) stay engine-free so they can be built
// into the standalone offline test (br_selftest.cpp).
//
// RpClumpStreamRead touches RenderWare state, so this must run only after
// rsRWINITIALIZE — never from InitFromStorage(), which runs earlier.
#include "br_bridge.h"
#include "br_catalog.h"

namespace br {

void DebugLoadModelAfterRw()
{
	GetCatalog().DumpStats();
	GetCatalog().SelfTestArrow();
	br::DebugLoadFirstModel();
}

} // namespace br
