#ifndef ENGINE_ENTRY_H_
#define ENGINE_ENTRY_H_

#include <engine_core/types.h>

namespace ENGINE {

	using MainFunc = int(*)(void* nativeInstance);

	int RunEngine(void* nativeInstance, MainFunc e_Main);

}

#endif