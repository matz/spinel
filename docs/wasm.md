# WebAssembly (`--target=wasm32-wasi`)

```sh
spinel --target=wasm32-wasi app.rb        # -> app.wasm
wasmtime run app.wasm
```

`--target=wasm32-wasi` builds the program as a WebAssembly module for a
WASI (preview 1) host: wasmtime, Node's `node:wasi`, a browser with a WASI
shim. The compiler runs on the host as usual; the C it emits is compiled by
the [wasi-sdk](https://github.com/WebAssembly/wasi-sdk)'s clang against a
runtime archive built for the target, and the module is written to
`<name>.wasm` (or `-o`).

## What you need

- The wasi-sdk (34 or later). Point `WASI_SDK` at it, or its own
  `WASI_SDK_PATH`; the default is `/opt/wasi-sdk`, where its installer puts
  it. `--cc` overrides the compiler as on any target.
- The runtime archive for the target, `lib/wasm32-wasi/libspinel_rt.a`, and
  the bundled packages' `packages/*/sp_*_wasi.o`: `make wasm-rt` builds
  them with the same sdk. They are not built by default.
- An engine that implements the exception-handling proposal in its
  standardized (`exnref`) form: wasmtime 48 runs the modules as they are
  (`-W exceptions=y` is its switch), and the current Chrome, Firefox,
  Safari and Node implement it too. Ruby's `raise`/`rescue` is C
  `setjmp`/`longjmp`, which the wasi-sdk lowers onto those instructions
  (`-mllvm -wasm-enable-sjlj -mllvm -wasm-use-legacy-eh=false`; the driver
  passes them).

## A host without exception handling (`--exceptions=abort`)

Some hosts load only modules without the exception-handling instructions
(wasmtime with `-W exceptions=n`, or an embedder that turns the proposal
off). `spinel --target=wasm32-wasi --exceptions=abort` builds for them: the
program and the runtime are compiled without the sjlj lowering and without
`setjmp`/`longjmp` (`lib/sp_setjmp.h`), against
`lib/wasm32-wasi/libspinel_rt_noexc.a` and the packages'
`sp_*_wasi_noexc.o`, which `make wasm-rt` builds too.

- A `raise` prints `Class: message` on stderr and the module traps
  (`unreachable`); no exception object, backtrace or `at_exit` hook is
  made or run, so the code for them is left out. An `ensure` around it
  does not run. The flag is not wasm's alone: see
  [baremetal-exceptions.md](baremetal-exceptions.md), which also says how a
  host build's `--debug` keeps the full report.
- What needs a frame to catch an exception is refused at compile time,
  naming the flag: `rescue` (and its modifier form), `retry`,
  `catch`/`throw`, a `break` out of a block that is not inlined into its
  method, a `return` out of a proc, and `Fiber`.
- `exit` ends the program with its status, after the `at_exit` hooks; an
  `ensure` around it does not run either. A program that neither raises
  nor exits from inside an `ensure` behaves as without the flag.

## What is different on this target

- **`Integer` is 32-bit.** `sp_int` is the pointer width
  ([int-overflow.md](int-overflow.md)), and wasm32 has 32-bit pointers, so
  the Integer range is `-2**31 .. 2**31 - 1`, `2**40` is a `RangeError`
  under the default `--int-overflow=raise`, and an integer literal past that
  is a Bignum. The same program builds for a 64-bit host with a 64-bit
  Integer; a test that assumes 64 bits says `# spinel: int64` in its first
  line.
- **No `Fiber`, `Enumerator#next`, `Thread`.** Core wasm has no stack
  switching, so `Fiber.new` raises `FiberError` (failed to allocate fiber
  stack), and everything built on it (external enumerators, `Enumerator.new`
  with a `Yielder`, `loop` over `#next`) fails the same way. A program that
  uses `Thread`, `Mutex`, `Queue` or `ConditionVariable` is refused at
  compile time: wasm threads need SharedArrayBuffer and a threaded runtime
  archive, and neither is provided.
- **No processes, signals, name resolution or user database.** WASI has
  none: `fork`, `spawn`, backticks, `system`, `Process.kill`, `trap`,
  `Socket.getaddrinfo`, `Etc`, `Process.uid` answer as an unsupported call
  does on any POSIX system (`Errno::ENOSYS`, `Errno::ENOTSUP`,
  `SocketError`), never as a link error. Sockets cannot be opened in
  preview 1 (`Errno::ENOTSUP`). Files work within the directories the host
  grants (`wasmtime run --dir=.`).
- **FFI binds only what is linked in.** There is no `dlopen` on WASI, so
  an `ffi_lib` names nothing; a C function the program declares has to be
  in the module (a package's carried C, or `--link` of an object built by
  the same sdk), and its declared types have to be the ones wasi-libc
  gives it.
- **`Random.urandom` and `SecureRandom`** read the host's entropy through
  WASI's `random_get`.
- **The stack.** The main thread's stack is 8 MB of linear memory, the
  native default. wasmtime also caps the *native* stack a module's frames
  may use at 512 KB, which a deeply recursive program reaches long before
  its own 8 MB; raise it with `wasmtime run -W max-wasm-stack=16777216`.
- **The GC.** The runtime's slab allocator takes 64 MB of linear memory
  once and gives none of it back (wasm memory only grows); past that every
  block is a `malloc`. `SPINEL_GC_SLAB_MB=N` in the module's environment
  takes N MB instead, rounded down to a multiple of 4; below 4, or a value
  that is not a number, the slab is off, as with `SPINEL_GC_SLAB=0`. The
  size matters where a host counts the whole memory against a limit,
  touched or not: the slab's size is added to the memory the module needs
  with the slab off, so a module of 13 MB with the slab off is 77 MB with
  the default and 21 MB with `SPINEL_GC_SLAB_MB=8`. The cost shows when the
  live heap outgrows the slab: an allocation then tries the slab before its
  `malloc`, and a program allocating 150 MB ran 1.5 times as long with 8 or
  16 MB as with 64, and about as long with the slab off as with 64. Size it
  to the heap, or turn it off.
- **Function size.** wasm engines cap a single function's body (wasmtime:
  7.6 MB). The `setjmp` lowering keeps every live local in memory around
  every call in a function that contains a `rescue`, so a very large
  top-level program with many `begin`/`rescue` blocks and hundreds of
  locals can exceed the cap in `main` (the engine says
  `function body size count exceeds limit`). A method is a function of
  its own: moving such code into methods is the fix. A `begin`/`rescue`/`ensure`
  or rescue modifier whose body provably cannot raise or non-locally unwind
  elides its `setjmp` frame and `volatile` local qualifiers (`analyze_raise.c`).
  For the same reason a
  method of the program that yields and has a `rescue`, an `ensure` or a
  rescue modifier takes its block as a proc on this target (`&blk`,
  `blk.call`), where elsewhere it is copied into each caller with the
  block: copied, the `setjmp` went into every caller, and a caller with a
  long block grew with its calls times its live values. A method that
  asks `block_given?`, or reads its block through a block-less `proc`,
  `lambda` or `binding`, or forwards it with `...` or `&`, keeps the
  copied form. And a method of the program that a function holding a
  `setjmp` calls is not inlined into it (`SP_NOINLINE`) when it makes two
  or more calls of its own: the C compiler inlines a static function with
  one call site whatever its size, and inlined there each of its calls
  pays the stores. Its other call sites are not inlined either. A short
  method (no more than one call) is left to the C compiler, and so is a
  call the compiler cannot resolve to one method (a dynamic dispatch). An
  `--incremental` build is unchanged.

## The pieces

- `lib/wasi/` is the shim: stand-ins for the POSIX headers wasi-libc leaves
  out (`sys/wait.h`, `netdb.h`, `pwd.h`, `ucontext.h`, and additions to
  `signal.h`, `unistd.h`, `sys/socket.h`, `sys/resource.h`, `sys/ioctl.h`,
  `time.h`, `stdio.h` through `#include_next`) and `sp_wasi.c`, which
  defines the calls to fail with `errno`. Only a wasi build sees the
  directory (`-Ilib/wasi`).
- `src/main.c` picks the compiler, the archive, the include path, the
  emulation defines (`_WASI_EMULATED_SIGNAL`, `_WASI_EMULATED_MMAN`,
  `_WASI_EMULATED_PROCESS_CLOCKS`, `_WASI_EMULATED_GETPID`), the sjlj
  flags, the stack size and the emulation libraries, and records them all
  in `--print-build`. The Makefile's `wasm-rt` target compiles the runtime
  with the same list (`WASI_CFLAGS`).
- `spinel -c --target=wasm32-wasi` (or `--cc=<wasi clang>`) classifies
  integer literals for a 32-bit target even when it only emits C.

## In a browser (`--target=wasm32-emscripten`)

```sh
spinel --target=wasm32-emscripten app.rb              # -> app.js + app.wasm
node app.js
spinel --target=wasm32-emscripten app.rb -o app.html  # a page that runs it
```

`--target=wasm32-emscripten` builds the same program, the same language as
wasm32-wasi (32-bit Integer, no Fiber, Thread, processes or sockets), with
[Emscripten](https://emscripten.org/)'s `emcc` instead of the wasi-sdk.
What it adds is Emscripten's libraries: WebGL, keyboard and mouse input,
audio and the browser's main loop, which a game library built for the web
links against. raylib's `PLATFORM_WEB` and SDL are the usual ones, called
through `ffi_func` as on any target.

What you need:

- emcc on `PATH`, or `EMCC` naming it; `--cc` overrides it as on any target.
- The runtime archives, `lib/wasm32-emscripten/libspinel_rt*.a`, and the
  bundled packages' `packages/*/sp_*_em.o`: `make emscripten-rt` builds them
  with that emcc. They are not built by default.

What is different from wasm32-wasi:

- **No engine flag.** `raise`/`rescue` use Emscripten's JS-based
  setjmp/longjmp (`-sSUPPORT_LONGJMP=emscripten`, which the driver passes),
  so any browser or Node runs the module. `--exceptions=abort` builds without
  them, as on wasm32-wasi.
- **The link is emcc's.** The driver passes an 8 MB main stack
  (`-sSTACK_SIZE`), a growing memory (`-sALLOW_MEMORY_GROWTH`) and
  `-sEXIT_RUNTIME=1`; anything a library needs, such as `-sUSE_GLFW=3` and
  `-sASYNCIFY` for raylib, goes in through `--link`. A library built for the
  web (raylib's `libraylib.web.a` from `make PLATFORM=PLATFORM_WEB`) is linked
  as an archive: `--link path/to/libraylib.web.a` (or `libraylib.a`) covers the
  `ffi_lib "raylib"` the program declares.
- **FFI binds only what is linked in**, as on wasm32-wasi: a browser has no
  `dlopen`.
- **A game's loop.** A browser does not let a page block, so a program that
  loops until its window closes (`until WindowShouldClose()`) is linked with
  `-sASYNCIFY`, which lets the library hand control back to the browser each
  frame.

```sh
spinel --target=wasm32-emscripten game.rb -o game.html \
  --link ~/src/raylib/src/libraylib.web.a --link -sUSE_GLFW=3 --link -sASYNCIFY
```

`make emscripten-test` builds the `# spinel: wasm` programs for this target
and runs them under Node (skipped where emcc or node is missing).
