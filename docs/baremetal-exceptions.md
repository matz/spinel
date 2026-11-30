# `--exceptions=abort` on bare metal, and `SP_EXC_TERSE`

`--exceptions=abort` was made for wasm32-wasi hosts without exception
handling (docs/wasm.md). A bare-metal MCU build has the same need and a
second one, flash: on a 32 KB part (a CH32V203G6: 32 KB flash, 10 KB RAM)
the handler stacks, exception objects, backtraces and the builtin class
and errno tables are a third of the budget.

Such a build compiles the generated C itself with a cross toolchain, so it
asks spinel for C with `-S`. `--exceptions=abort` is now accepted with
`-S` as well as with `--target=wasm32-wasi`; the runtime archive and the
program are then compiled with `-DSP_EXC_ABORT`, as the wasm build does.

## `SP_EXC_TERSE` (opt-in, with `SP_EXC_ABORT`)

Under `--exceptions=abort` nothing can rescue a raise, but `sp_raise_cls`
still builds the exception object, captures a backtrace, runs `at_exit`
hooks and formats the full uncaught report before it traps. With
`-DSP_EXC_TERSE` as well, a raise prints `Class: message` on stderr and
traps at once (`sp_raise_cls`, and `sp_raise_cls_handle` for a raise with a
built message string), and the linker drops what only the full path used.

Measured on rv32imac (`-Os`, newlib-nano): a program whose only exception
is `raise ArgumentError, "bad value #{x}"` goes from 31.6 KB to 21.5 KB.

What a program loses under `SP_EXC_TERSE`, compared with plain
`--exceptions=abort`: `at_exit` hooks do not run on an uncaught raise, a
custom `#message` / `#to_s` is not called for the report, and there is no
backtrace. Both are opt-in; without `SP_EXC_TERSE` nothing changes.

## The design questions

1. Is `-S` the right gate for `--exceptions=abort` outside wasm, or should
   bare metal be a named target (`--target=baremetal-rv32`, ...) that
   implies it, the way `--target=wasm32-wasi` implies its runtime?
2. Should `SP_EXC_TERSE` stay a C define the build passes, or become a
   compiler option (`--exceptions=abort-terse`) so the generated C says
   which runtime it needs?
