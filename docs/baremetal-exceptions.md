# `--exceptions=abort`

`--exceptions=abort` builds a program without exception handling: no
handler stacks, no `setjmp`/`longjmp` (`lib/sp_setjmp.h`), and a raise
that nothing can rescue. It was made for wasm32-wasi hosts without the
exception-handling proposal ([wasm.md](wasm.md)), and it is not limited
to them: a host build (`-o`) and the C that `-S` writes for a bare-metal
toolchain take it too.

## What a raise does

A raise prints `Class: message` on stderr (the class alone for a raise
with no message) and traps, after what the program wrote to stdout. It
makes no exception object, captures no backtrace and runs no `at_exit`
hook, and the linker leaves out what only those used. On a small MCU
that is a large part of the budget: on rv32imac (`-Os`, newlib-nano), a
program whose only exception is `raise ArgumentError, "bad value #{x}"`
goes from 31.6 KB of flash to 21.5 KB.

A host build with `--debug` or `-g` gives the full uncaught report
instead (the exception's own `#message`, the backtrace with `--debug`,
then the `at_exit` hooks) before it traps. It links the report form of
the runtime, `lib/libspinel_rt_noexc_report.a`, where the default is
`lib/libspinel_rt_noexc.a`. Plain `make` does not build them: in a
source tree run `make noexc-runtimes` (spinel names it when one is
missing); `make install` builds and installs both.
The wasm32-wasi build keeps the short form either way.

What needs a frame to catch an exception is refused at compile time,
naming the flag: `rescue` (and its modifier form), `retry`,
`catch`/`throw`, a `break` out of a block that is not inlined into its
method, a `return` out of a proc, and `Fiber`.

## Bare metal

A bare-metal build compiles the C itself with a cross toolchain: it asks
for the C with `-S --exceptions=abort` and compiles that C and the
runtime's sources with `-DSP_EXC_ABORT` (and `-DSP_EXC_ABORT_REPORT` as
well for the full report).

A console whose stdout stays the console -- a UART, a semihosting stream:
never `O_NONBLOCK`, never reopened onto a pipe of the program's own, and
never answering a write with EAGAIN -- builds with `SP_NO_NONBLOCK_STDOUT`,
which lib/sp_io.h defines by itself for a toolchain with no OS (none of
`__unix__`, `__APPLE__`, `_WIN32` or `__wasi__`); `-DSP_NO_NONBLOCK_STDOUT`,
for the program's C and the runtime's sources alike, asks for it on any
other. `puts`, `print` and `p` then stay on stdio: the cooperative write
for such a STDOUT and its retry of a short write (EAGAIN) are left out of
what they reach. That path waits in `poll` and the thread scheduler, which
a newlib toolchain does not have or a small part has no room for. The
saving needs the link to drop unused sections (`-ffunction-sections
-fdata-sections` and `-Wl,--gc-sections`, as a bare-metal link does):
`lib/sp_io.c` still holds the path for its other users. A program that
makes STDOUT non-blocking or reopens it onto its own pipe raises
`NotImplementedError` there instead of blocking.

## Not yet

On the host, `--exceptions=abort` takes neither `Thread` nor the GC-less
runtime (`--gc=none`): there is no runtime archive of those forms
without exception handling yet.
