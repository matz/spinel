# Bare-metal boards with newlib (`lib/newlib`)

**Community-maintained, best effort.** It is kept working by its users, not
by Spinel's maintainers: it may lag behind `master`, and nothing in CI waits
on it. It lives in `lib/newlib/`, `test/newlib/`, `mk/newlib.mk` and the
newlib branch of `src/main.c`'s build lines, so a maintainer can remove it
cheaply if it stands in the way of a POSIX change.

```sh
spinel --cc="$CC" kernel.rb -c --ext-init kernel_init --ext-entry Kernel.run -o kernel.c
FLAGS=$(spinel --cc="$CC" kernel.rb --print-build | sed -n 's/^cflag //p; s/^define //p; s/^include /-I/p')
$CC -c $FLAGS -Ilib/regexp/shim $BOARD_FLAGS -O2 -ffunction-sections -fdata-sections \
    your_board.c kernel.c lib/*.c lib/regexp/*.c
mkdir -p nosys
$CC -c $FLAGS $BOARD_FLAGS -O2 lib/newlib/sp_newlib.c -o nosys/sp_newlib.o
$AR rcs libspinel_newlib.a nosys/sp_newlib.o
$CC $BOARD_FLAGS -Wl,--gc-sections *.o -lc -lm libspinel_newlib.a -o firmware.elf
```

Spinel emits the C on the host (`-c`, with `--ext-init` and `--ext-entry`
for a library the board's code calls, see [spin.md](spin.md), or without
them for a program), and the board's build compiles it and the runtime
sources together into its firmware with the board's own cross compiler.

## What you need

- A cross compiler whose C library is newlib, such as arm-none-eabi-gcc or
  an ESP32 toolchain's gcc, or picolibc, which defines `__NEWLIB__` too
  (`--specs=picolibc.specs`).
- The system calls any newlib program needs from the board (`_write`,
  `_read`, `_sbrk`, `_gettimeofday`, ...): the board's own, or semihosting
  (`--specs=rdimon.specs`).
- A Spinel checkout: the runtime sources (`lib/*.c`, `lib/regexp/*.c`) are
  compiled from its `lib/`, as `make install` does not copy them.
- `--cc="$CC"` on both `spinel` runs (quoted, for a `$CC` with flags). Spinel takes the Integer width from
  that compiler, and the flags below from that compiler's newlib.
- The `cflag`, `define` and `include` lines of `--print-build` on the
  generated C, the runtime sources, `lib/newlib/sp_newlib.c` and the
  board's files that include the generated header (`kernel.h`) alike, C or
  C++, with the include of `lib/newlib` ahead of the board's and the SDK's
  include directories.
- `-w` on the generated C and the runtime sources in a build that turns
  warnings into errors, as ESP-IDF's does.
- `-Wl,--gc-sections`, and, when the code reaches a call the board leaves
  out (see below), `libspinel_newlib.a` on the link after the C library and
  every library of the board or its SDK.

## Into a firmware

A program is the firmware: without `--ext-init`, the C has a `main`, which
the board's startup or its app calls.

A library is called from the board's C or C++: the board's code calls the
init function `--ext-init` names once, then each entry as the C function
the generated header declares.

```ruby
module Calc
  #: (Integer) -> Integer
  def self.twice(n) = n * 2

  #: (String) -> String
  def self.shout(s) = s.upcase + "!"
end
```

```c
Init_calc();
printf("%d\n", (int)sp_Calc_s_twice(21));
sp_String *s = sp_Calc_s_shout(sp_String_new_shared(sp_str_from_bytes("hi", 2)));
printf("%s\n", sp_String_cstr(s));
```

A library is called from Ruby through an mrbgem of mruby or PicoRuby: the
gem compiles the generated C, and a binding that defines its methods with
mruby's C API, with the lines of `--print-build`.

```ruby
lines = `spinel --cc="#{spec.cc.command}" #{dir}/calc.rb --print-build`
spec.cc.include_paths.concat(lines.scan(/^include (.+)$/).flatten)
spec.cc.flags.concat(lines.scan(/^cflag (.+)$/).flatten)
spec.cc.defines.concat(lines.scan(/^define -D(.+)$/).flatten)
```

`lib/regexp/*.c` reads `lib/regexp/shim`'s `mruby.h` and `mruby/*.h` in
place of mruby's own, so the runtime is compiled apart from the gem, by the
lines at the top, and its objects go into an archive. The firmware links
that archive right after the gem's library and before the SDK's libraries,
which define calls the runtime makes, such as ESP-IDF's `sysconf`. In an
ESP-IDF project, the project's `CMakeLists.txt` adds it to the component
that links `libmruby.a` (`picoruby-esp32` in PicoRuby's ESP32 port):

```cmake
idf_component_get_property(lib picoruby-esp32 COMPONENT_LIB)
target_link_libraries(${lib} INTERFACE /path/to/libspinel_rt_board.a)
```

## Several libraries

One `spinel` run compiles every Spinel library in a firmware: a Ruby file
that requires each of them, and one `--ext-entry` list naming every method
the board calls.

```ruby
require_relative "lib_a"
require_relative "lib_b"
```

```sh
spinel --cc="$CC" firmware.rb -c --ext-init Init_firmware --ext-entry LibA.twice,LibB.label -o firmware.c
```

The firmware then has one runtime and one `Init_firmware`. An entry's C
types come from its signature (`#: (Integer) -> String`); with neither a
signature nor a call in the Ruby, an argument is an `sp_RbVal`. Libraries
compiled by separate runs each define the runtime's globals, and the
firmware does not link.

## What `--print-build` adds

For a compiler whose C library is newlib (`__NEWLIB__` after
`<unistd.h>`) and that predefines none of `__unix__`, `__APPLE__`, `_WIN32`
and `__wasi__`:

| Line | Effect |
|---|---|
| `include .../lib/newlib` | the headers described below |
| `cflag -include .../lib/newlib/sp_newlib_config.h` | the switches and table sizes below |
| `define -DSP_NO_DIRENT` | only when that compiler's `<dirent.h>` does not compile: no directory can be opened |

The lines have no `-falign-functions`, `-falign-loops` or host library.

Spinel refuses to build, or to print the lines for, a program that uses
`Thread`, `Mutex`, `Queue` or `ConditionVariable`: the runtime there is
single-threaded. Its GC roots, exception frames and heap are one set for
the whole firmware, so one call into it runs at a time: a second core,
another task or an interrupt handler calls an entry only after the running
call has returned.

## The headers

Each header in `lib/newlib/` reads the environment's header of the same
name first, the toolchain's or an SDK's, and then adds what it leaves out:
a constant, a type, the declaration of a call that `sp_newlib.c`
defines, or, for four calls, an inline definition (see below). Where the
environment's header is missing, or defines none of its own constants, the
`lib/newlib` header defines them and its calls fail.
Every call is a function, so a board's C++ file or a struct member with the
name of one is untouched; under picolibc, `getline`, `getdelim`, and
`getc_unlocked` and `putc_unlocked` where it has neither, are macros (see
below).

On a bare toolchain, that is sockets, `poll`, `mmap`, `ucontext`, `ioctl`
and `termios`. Without `mmap` the slab allocator is off and every block is
a `malloc`. `IO::Buffer.map` raises `SystemCallError`, and `Socket.new`
`Errno::ENOSYS`; without `ucontext`, `Fiber.new`, or stepping an
`Enumerator.new` block by `next`, raises `FiberError`; `IO#raw` and
`IO#noecho` raise `Errno::ENOTTY`. Where an SDK has the header, as ESP-IDF
has sockets and `termios`, the SDK's calls run, on the SDK's terms: an
ESP-IDF board calls `esp_netif_init()` before a program makes a `Socket`.

A board has no `/dev/urandom` either, so `SecureRandom` and
`Random.urandom` raise `RuntimeError`, and `Random.new_seed` falls back to
the clock. Where the C library's `getentropy` reads a real entropy source,
such as the board's hardware RNG, `-DSP_HAVE_GETENTROPY` on the runtime
sources makes them read it.

## Calls the C library leaves to the board

newlib declares calls whose definition it leaves to the board, such as
`getcwd`, `getuid`, `pipe` and `sigaction`, and leaves out some the
runtime calls, such as `getline`. `lib/newlib/sp_newlib.c`
defines each one the runtime reaches as a weak function: it fails with
`ENOSYS`, or answers as a board with no processes, users or signals does
(`getuid` is 0, `sigprocmask` succeeds, `umask` is 022); `getline`
calls newlib's `__getline`. Under picolibc, `getline`
and `getdelim` name an inline reader of `lib/newlib/stdio.h` instead of
picolibc's, which answers 0 rather than -1 at the end of the stream and can
write a line's NUL one byte past its buffer.

Four calls are inline functions of the `lib/newlib` header that declares
them, where the environment does not declare them, so they need no archive:
`clock_gettime`, `clock_getres` and `nanosleep` where `<time.h>` has no POSIX
timers, and `gai_strerror` where `<netdb.h>` is missing or defines no
`AI_PASSIVE`, or is lwIP's without `LWIP_NETDB_HAS_GAI_STRERROR`. The three
read `gettimeofday`, so every clock is the wall clock and `sleep` spins on
it; `gai_strerror` answers one message. `lstat`, which newlib does not
declare, is one too, and calls `stat`.

Under `SP_NO_SIGNALS`, the runtime calls neither `signal` nor `sigprocmask`
on the paths every library keeps. A library links without the archive under
`-Wl,--gc-sections` unless it reaches a call the board leaves out, such as
`getcwd` for `Dir.pwd` or `sigaction` for `trap`. A program needs the archive
where the board leaves out `sigaction`, which it calls to set its `SIGPIPE`
handler when it starts.

The archive goes after every library that may define one of those names.
The first of its names still undefined there brings in all of them, so a
definition in a library after the archive is not linked. ESP-IDF, for one,
defines `opendir`, `sysconf`, `realpath` and `getcwd`. In an ESP-IDF
project, `target_link_libraries` on the firmware puts the archive among the
components' libraries; the project's `CMakeLists.txt` puts it last with

```cmake
set(CMAKE_CXX_STANDARD_LIBRARIES "${CMAKE_CXX_STANDARD_LIBRARIES} /path/to/libspinel_newlib.a")
```

## Switches and table sizes

`sp_newlib_config.h` sets these; each is a default, and a `-D` on the
command line wins.

| Macro | Here | Host | What it does |
|---|---|---|---|
| `SP_NO_SIGNALS` | 1 | | no signal handler is installed: `trap` is accepted and never runs, and a stack overflow is the board's (a stack canary, a hard fault) |
| `SP_NO_ALLOC_REPORT` | 1 | | no `SPINEL_ALLOC_REPORT` tables |
| `SP_GC_STACK_MAX` | 256 | 65536 | the in-place GC root table; deeper roots spill to the heap |
| `SP_GC_REMEMBERED_MAX` | 256 | 65536 | the remembered set; an overflow takes a full collection |
| `SP_GC_PINNED_MAX` | 128 | 16384 | pinned objects; an overflow takes a full collection |
| `SP_GC_THRESHOLD_INIT` | 16 KB | 256 KB | bytes allocated before the first collection |
| `SP_GC_MARK_STACK_MAX` | 1024 | 65536 | the mark stack's first allocation, in entries; it grows on demand |
| `SP_MAX_WORKERS` | 1 | 256 | per-worker run queues |
| `SP_EXC_STACK_MAX` | 16 | 1024 | nested `begin` frames and `rescue` bodies |
| `SP_CATCH_STACK_MAX` | 16 | 1024 | nested `catch` blocks |
| `SP_FIBER_STACK_CACHE`, `SP_FIBER_STACK_CACHE_MAX` | 1, 1 | 32, 1024 | freed fiber stacks kept for reuse |
| `SP_POOL_DEFAULT_MAX` | 64 | 1048576 | freed objects each class keeps for reuse; a sweep frees the rest back to `malloc` |
| `SP_POLYARR_POOL_MAX` | 64 | 65536 | the same for Arrays of mixed elements |
| `SP_DYN_SYMS_MAX` | 64 | 8192 | Symbols made at run time |
| `SP_IO_RBUF_MIN` | 4096 | 16384 | the read buffer of an open socket, in bytes, allocated at its first read |
| `SP_STR_CHAR_CACHE` | 0 | 1 | the table of one-character Strings |

Past `SP_EXC_STACK_MAX`, a `begin` raises `SystemStackError`, and a
`rescue` body stops the program with "rescue nesting too deep".

`Integer` is the pointer width, 32 bits on a 32-bit board, as on wasm32
([int-overflow.md](int-overflow.md)). A value past it is a Bignum.

`Float` is a C double, as in CRuby. A board whose FPU has single precision
only (Cortex-M4F, M33, ESP32-S3) does every double in software; there
`-DSP_USE_FLOAT32=1`, which `sp_newlib_config.h` does not set, makes it a C
float ([float32.md](float32.md)).

## Tests

`make newlib-test` builds every runtime source and `lib/newlib/sp_newlib.c`
with `NEWLIB_CC` (default `arm-none-eabi-gcc`) for `NEWLIB_ARCH` (default
`-mcpu=cortex-a9 -marm`), with the flags `--print-build` gives, and runs
these under `NEWLIB_RUN` (default `qemu-arm`):

- `test/newlib/kernel.rb`, as an `--ext-init` library that
  `test/newlib/host.c` calls, against `test/newlib/expected`. It is
  linked a second time without `libspinel_newlib.a`, and a call left
  undefined there fails the test.
- Every other `test/newlib/*.rb`, as a program, against its
  `.rb.expected`. `sensor_log.rb` prints what CRuby prints, and
  `differences.rb` prints what the sections above say each method answers.

It also checks that Spinel refuses a `Thread` program.

It skips without the compiler, its newlib or the emulator;
`NEWLIB_REQUIRED=1` makes that a failure. `NEWLIB_AR` (default the
compiler's name with `gcc` replaced by `ar`) builds the archive. An
M-profile core (Cortex-M33, Cortex-M0+) runs as:

```sh
make newlib-test NEWLIB_ARCH="-mcpu=cortex-m33 -mthumb" NEWLIB_RUN="qemu-arm -cpu cortex-m33"
make newlib-test NEWLIB_ARCH="-mcpu=cortex-m0plus -mthumb" NEWLIB_RUN="qemu-arm -cpu cortex-m0"
```

picolibc's startup code does not run under `qemu-arm`; a Cortex-M3 board
under `qemu-system-arm` runs it, with `test/newlib/board.c` for the calls
its semihosting leaves out:

```sh
make newlib-test NEWLIB_CC="arm-none-eabi-gcc --specs=picolibc.specs" \
  NEWLIB_ARCH="-mcpu=cortex-m3 -mthumb" NEWLIB_LDFLAGS="--oslib=semihost --crt0=hosted" \
  NEWLIB_RUN="qemu-system-arm -M mps2-an385 -nographic -monitor none -serial none -semihosting-config enable=on,target=native -kernel"
```
