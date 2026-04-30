\mainpage C++ Game Engine

Welcome! This site is generated from the engine’s public headers.

---

## 🧭 Quick Start

### Build & Run
- The engine is organized into three modules: `engine_core`, `engine_platform`, and `engine_runtime`.
- Public API lives under `engine/*/inc/`.

### Where to begin
1. **Types & Config**: `engine_core/types.h`, `engine_core/config.h`
2. **Memory**: `engine_core/memory.h`, allocators (`arena.h`, `pool_allocator.h`, etc.)
3. **Platform**: window/input in `engine_platform/platform.h` and `engine_platform/input.h`
4. **Runtime**: app lifecycle in `engine_runtime/runtime.h` and `engine_runtime/entry.h`

---

## 📦 Modules

- \ref module_engine_core "Engine Core"  
  Types, logging, error handling, time, memory, containers, shutdown ordering.
- \ref module_engine_platform "Engine Platform"  
  Window + input + debug console (Win32 implementation behind the interface).
- \ref module_engine_runtime "Engine Runtime"  
  Startup/teardown and engine entry points.

---

## 📜 Conventions

### Threading
- Unless explicitly stated, APIs are **not thread-safe**.
- Thread-safety is documented with: **Thread-safety:** lines in docs.

### Ownership & Lifetime
- Ownership rules are stated explicitly for pointers and returned memory:
  - “caller owns”
  - “borrowed view”
  - “lifetime tied to X”

### Error Handling
- APIs either:
  - return `bool` / error code, or
  - assert in Debug builds (documented in **Errors:**)

---

## 🔎 Glossary  

- **Arena**: bump allocator for fast transient allocations; frees via reset.
- **Pool**: fixed-size blocks; fast alloc/free for uniform objects.
- **Span/StringView**: non-owning views; lifetime depends on source buffer.

---

## 🗺️ Roadmap Notes
latform implementations live under `engine/platform/src/win32/`