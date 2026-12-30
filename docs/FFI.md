# Spinel FFI

Call C functions from Spinel Ruby programs. No extension compiler, no
`require "ffi"`: declarations go straight into the source and the AOT
compiler generates direct C call sites with the right externs and
linker flags.

## Example

```ruby
module LibC
  ffi_func :strlen, [:str], :size_t
  ffi_func :getpid, [],     :int
end

puts LibC.strlen("hello, world")   # 12
puts LibC.getpid
```

Compile and run:

```sh
bin/spinel prog.rb && ./prog
```

`libc` and `libm` are always linked; anything else needs `ffi_lib`.

## DSL reference

All FFI declarations go inside a `module` body. The module name becomes
the namespace for the functions (`RAY.InitWindow`, `LibC.strlen`, …).
Inside the module's singleton methods, `strlen(s)` and `self.strlen(s)`
also work. A Ruby method defined on the module takes precedence.

### `ffi_lib "name"`

Declares that this module needs `-lname` on the link command line. May
appear multiple times per module.

```ruby
module SQL
  ffi_lib "sqlite3"
end
```

The name may also be a library file name, a path, or an Array of
candidates, as the ffi gem takes them:

- a file name (`"libturbojpeg.so.0"`, `"libz.1.dylib"`) links that file:
  `-l:<file>` for GNU ld and lld, which reaches a library installed
  without its development link; on macOS, whose system libraries link from
  the SDK's stubs, the `-l` of its base name (`-lz`);
- a path (`"/opt/x/lib/libfoo.so"`) goes to the linker as it is;
- an Array (`["libz.1.dylib", "z"]`) links the first candidate this machine
  has a library file for, or the first one when it has none.

Each name is a compile-time string, folded as `ffi_cflags` folds its
argument: a literal, adjacent literals, `String#+`, `__dir__`, or
`File.expand_path` of those, so a library beside the source is
`ffi_lib File.expand_path("lib/libfoo.so", __dir__)`; with no base,
`File.expand_path` is relative to the working directory of the compile,
where the link runs. A name that does not fold (one read from a variable or
`ENV`) is a compile error, every candidate of an Array included; under
`require "ffi"` a module that `extend`s `FFI::Library` takes such a name at
run time instead. The ffi gem's constants (`FFI::Library::LIBC`) name
what every program links already, alone or as an Array's only candidates.

### `ffi_cflags "..."`

Declares cflags (include dirs, defines, link-search paths) needed for
this module's externs. Rarely needed -- externs use standard C types
only, so headers don't have to be included in the generated code -- but
useful when a library is installed somewhere non-standard.

```ruby
ffi_cflags "-I/usr/local/include"
ffi_cflags "-Wl,-rpath,/usr/local/lib"
```

### `ffi_source "..."`

Embeds a compile-time C source fragment directly into Spinel's generated
translation unit. This is intended for small adapters that should travel in a
single Ruby source file; normal package C should still use carried `.c` files so
it can be compiled and cached independently.

```ruby
module Tiny
  ffi_source <<~C
    #include <stdint.h>
    intptr_t tiny_double(intptr_t n) { return n * 2; }
  C
  ffi_func :tiny_double, [:long], :long
end
```

The argument must be a compile-time string (a literal/heredoc, adjacent
literals, `String#+`, `__dir__`, or `File.expand_path` over those forms). The
fragment is emitted after `spinel_rt.h` and FFI declarations but before the
generated program's function bodies. The fragments stand in the order the
program loads them, so one may use the types, macros and functions of a file its
own file requires ahead of it, or of a module written ahead of it in the same
file. Only a `require` that always runs counts: do not rely on one under a
condition, or in a method or a block, nor on the fragments of the requiring
file. Use `ffi_cflags` and `ffi_lib` for any
headers and libraries it needs. Because this is native C, it has the same trust
and portability implications as a package-carried `.c` file.

Under `SP_USE_FLOAT32` (a Float as a C float, `lib/sp_types.h`), a `<math.h>`
function the fragment calls with a float is its float version, as `<tgmath.h>`
has it (`lib/sp_float32_math.h`); with a double it is the double one. The specs
keep their C types: `:double` is a double, `:float_array` a `const double *`
(there a double copy of the Array, made for the call).

An `ffi_func` does not declare its function for the fragment: its `extern` is
under a private name (see below). A fragment that calls a C function, an
`ffi_func`'s included, declares it itself or includes the header that does,
and may use the header's own types (`FILE *`, `char *`) whatever the specs say.
A call to a function nothing declares is a build error, not a call C would
take to return `int`, which cuts a returned pointer to its lower half.

### `ffi_func :name, [arg_types], ret_type`

Declares a C function callable as `Module.name(...)`.

```ruby
ffi_func :sqlite3_open,        [:str, :ptr],                   :int
ffi_func :sqlite3_close,       [:ptr],                         :int
ffi_func :sqlite3_exec,        [:ptr, :str, :ptr, :ptr, :ptr], :int
ffi_func :sqlite3_errmsg,      [:ptr],                         :str
```

Recognized type specs:

| spec | C type | Spinel type |
|---|---|---|
| `:int` | `int` | `int` |
| `:uint32` | `uint32_t` | `int` |
| `:int32` | `int32_t` | `int` |
| `:uint16` | `uint16_t` | `int` |
| `:int16` | `int16_t` | `int` |
| `:uint8` | `uint8_t` | `int` |
| `:int8` | `int8_t` | `int` |
| `:size_t` | `size_t` | `int` |
| `:long` | `long` | `int` |
| `:float` | `float` | `float` |
| `:double` | `double` | `float` |
| `:bool` | `int` | `bool` |
| `:str` | `const char *` | `string` (NUL-terminated) |
| `:binstr` | `const char *` | `string` (a return is binary-safe) |
| `:ptr` | `void *` | `ptr`; an argument also takes an `IO::Buffer` (its base address) |
| `:float_array` | `const double *` | `Array<Float>` (`.data` pointer) |
| `:int_array` | `const int64_t *` | `Array<Int>` (`.data` pointer) |
| `:void` | `void` | `void` (return only) |

All integer types collapse to `sp_int` (int64) inside Spinel and are
cast to the declared C type at the call boundary. Floats collapse to
`double` the same way. A nullable Integer passed where a C integer type
is declared goes through `sp_oint_arg`, which raises the
`no implicit conversion from nil to integer` TypeError for nil and passes
every other value, `INT64_MIN` included.

The other direction, the C contract header `--ext-entry` emits for a
kernel's exported methods (see [spin.md](spin.md)), spells a nullable
Integer or Float -- a parameter the kernel is also called with `nil`, a
return that can be `nil` -- as `sp_oint` / `sp_ofloat` rather than
`sp_int` / `sp_float`: a struct of the machine word and a nil flag
(`{ sp_int v; sp_bool nil; }`), built with `sp_oint_of(v)` or
`sp_oint_nil()` and read through `.nil` and `.v`. No bit pattern of the
word means nil, so `INT64_MIN` and a NaN of any payload cross the
boundary as values. A parameter or return the analysis never sees `nil`
reach stays a plain `sp_int` / `sp_float`.

The function's `extern` is built from these C types and declared under a
private name that an asm label binds to the real symbol, so it can't
conflict with a header that declares the same function with other types.
`fopen`, which `<stdio.h>` declares returning `FILE *`, can be bound as
`ffi_func :fopen, %i[str str], :ptr`; so can a function whose own header
an `ffi_source` fragment includes. A variadic function with fixed
arguments is declared the same way, with a trailing `...`.

The label names the raw symbol, the one `dlsym` would find for the ffi
gem, not a name a header redirects it to: glibc's `fopen64` under
`_FILE_OFFSET_BITS=64`, `__isoc99_sscanf`, or a `_FORTIFY_SOURCE`
`__*_chk` wrapper. The specs describe that raw symbol's ABI. To call the
redirected variant, name it with the ffi gem's rename form,
`attach_function :fopen, :fopen64, [:string, :string], :pointer`.

`:str` builds the result String by `strlen`, so it stops at the first
embedded NUL. As a return, `:binstr` builds a binary-safe String of an
exact byte count instead (it reads `sp_ffi_bin_len`, which the callee
sets to the exact byte count just before returning), so embedded NUL
bytes are preserved. Use it for binary socket reads or raw digests where
`:str` would truncate.

As an argument or an `ffi_callback` parameter, `:binstr` (and the ffi
gem's `:string`) is the same as `:str`: a `const char *`. nil passes
NULL and a non-String raises `TypeError`. The length is not part of it,
so pass the bytesize separately as `:size_t` if the bytes may hold NUL.

`:float_array` / `:int_array` hand the C side a pointer to the Spinel
Array's contiguous storage (`.data`). Length is **not** part of the
spec -- pass it as a separate `:size_t` arg, same way as `:str` +
`strlen`. Lifetime is call-duration only: the GC may free the
underlying Array after the call returns, so the C side must not
stash the pointer (copy if it needs to).

A trailing `blocking: true` (the ffi gem's keyword) marks a call that may
take a while and touches no Ruby object -- a database step, a blocking
read, a sleep:

```ruby
ffi_func :sqlite3_step, [:ptr], :int, blocking: true
```

In a threaded program the worker leaves the world for such a call: its
roots are published on the way out, so a garbage collection raised while
the call runs does not wait for it to return (otherwise every other worker
waits at the barrier until it does), and a collection in progress is
waited out on the way back. The arguments are evaluated before the call
leaves. The bracket costs a scheduler lock round trip, so it is for calls
that block, not for every call; a variadic function keeps the plain call.
The single-threaded runtime ignores the keyword.

The worker itself stays in the call: `blocking: true` frees the other
workers from waiting for it, not the green threads that share it. A thread
stays for life on the worker it first ran on ([thread.md](thread.md)), so
the others there wait while the call runs C, as under `SPINEL_WORKERS=1`.
They run again whenever the call is back in Ruby and that Ruby waits: an
`ffi_callback` (below) that sleeps or waits on I/O parks its thread, and the
worker runs the others until the callback resumes. With
`SPINEL_WORKERS=2`, every thread started by a main that only joins runs on
the one helper, so one long call there (a SQLite
step waiting on a lock, a resolver that does not answer) holds every other
thread for as long. More workers spread the threads over more helpers;
waiting in Ruby instead (a `sleep`, or an I/O wait) parks the thread in the
scheduler and frees the worker, and so does `offload: true` (below).

An `ffi_callback` from inside such a call comes back into the world for the
method and goes out again when it has returned. That holds for one handed to
the call and for one handed to C earlier, as an event loop calls back what was
registered with it, so `[NSApp run]` can be declared blocking while its timers
run Ruby. The method runs like any other: it allocates, starts threads and
raises, and a raise unwinds out of the call as it does from a plain one. A
String result crosses the callback boundary as borrowed bytes. A `:str`
callback returns a C string. A `:binstr` callback also sets `sp_ffi_bin_len`
to the byte length, including any embedded NUL. A nil result returns NULL
and sets the binary length to zero. Keep the Ruby String alive while C uses
the borrowed bytes. An operation that mutates the String can replace its
buffer. Copy the bytes before reentering such an operation if C needs to
retain them, using the reported byte count for `:binstr`.

### `offload: true` (Spinel's own)

A trailing `offload: true` runs the C function on another OS thread, one of
a pool the runtime keeps for these calls, while the calling thread waits for
it as it waits for I/O: its worker runs the other threads meanwhile, as CRuby
runs other threads while a call is outside the GVL.

```ruby
ffi_func :sqlite3_step, [:ptr], :int, offload: true
```

**This is not the ffi gem's or Fiddle's behaviour.** CRuby runs a call that
releases the GVL on the thread that called it; here the C function runs on a
different OS thread from the Ruby thread, and from one call to the next.
Declare a function `offload: true` only when nothing in it depends on the
thread it runs on:

- state C keeps per thread is the offload thread's, not the caller's:
  OpenSSL's error queue (`ERR_get_error` in a later call sees nothing),
  thread-local variables of the library, an OpenGL context, a GUI toolkit
  that must be called from the thread that made its objects;
- a lock taken in one offloaded call and released in another is released by
  another thread;
- the other threads now run while the call runs, so a library object two
  threads share must be safe to use from both (CRuby has the same rule).

`errno` is the exception: the value the call left is set on the caller's
thread when it returns. Each call costs a hand-off to the pool and back, so
it is for calls that wait, not for short ones. `offload: true` implies
`blocking: true` (a collection does not wait for the call). A `#raise` or
`#kill` sent to the waiting thread is delivered once the call has returned.
A variadic function, and a program with an `ffi_callback` (the offload thread
cannot run Ruby), are refused. A callback a bundled package declares counts
only once the program reaches the call that registers it, and one it declares
`package_only: true` (OpenSSL's ALPN, SNI and `verify_callback` callbacks, which
C calls back only inside the package's own handshake) refuses only an offload a
package declares, not the program's own. Without the threaded runtime the call
runs in place.

### Passing an `IO::Buffer`

An `IO::Buffer` passed where the spec says `:ptr` (or the ffi gem's
`:pointer`, `:buffer_in`, `:buffer_out`, `:buffer_inout`) hands C the
buffer's base address. That is how to build a buffer of 8-, 16- or 32-bit
values in Ruby, with `set_value` / `set_values`, and give it to C, or let C
fill one and read it back with `get_value`:

```ruby
module SDL
  ffi_lib "SDL2"
  ffi_func :SDL_UpdateTexture, [:ptr, :ptr, :buffer_in, :int], :int
  ffi_func :SDL_QueueAudio,    [:uint32, :buffer_in, :uint32], :int
end

pixels = IO::Buffer.new(320 * 200 * 4)
pixels.set_value(:u32, (10 * 320 + 20) * 4, 0xff00ff00)   # x 20, y 10
SDL.SDL_UpdateTexture(texture, nil, pixels, 320 * 4)

samples = IO::Buffer.new(735)
samples.set_values([:U8] * 3, 0, [128, 140, 152])
SDL.SDL_QueueAudio(device, samples, samples.size)
```

The address is taken when the call is made, after every argument has been
evaluated, so it reflects a `resize` and a slice's offset into its source.
It follows CRuby's `rb_io_buffer_get_bytes_for_reading` /
`_for_writing`:

- A freed or zero-size buffer (a null buffer) passes `NULL`.
- A slice whose source was freed or shrunk under it raises
  `IO::Buffer::InvalidatedError`.
- A read-only buffer (`IO::Buffer.for(string)`, a `READONLY` mapping, a
  slice of either) raises `IO::Buffer::AccessError` in any slot except
  `:buffer_in`, which is the one that promises C only reads.

A buffer held in a boxed value, such as an element of a mixed Array, is
recognised at run time. An instance of a user-defined class in a pointer
slot is refused while compiling, since it has no address C can use. The length is not
part of the spec: pass `buf.size` (or a count) as a separate argument.

Lifetime is call-duration only, as for `:int_array`: the buffer is kept
alive across the call, including a `blocking: true` call during which
other threads collect, but the C side must not keep the pointer. During a
`blocking: true` call the buffer, and a slice's source, are locked: another
thread that frees or resizes it gets `IO::Buffer::LockedError` instead of
releasing memory C is still using. A zero-size buffer or slice passes
`NULL`, and an instance of a user class held in a boxed value raises
`TypeError` rather than passing its address.

Nothing checks the length C uses. C sees only the base address, so a
function that reads or writes past `buf.size` (because the count passed
beside it is wrong, or because it assumes a larger buffer) overruns the
buffer, exactly as with `:ptr`, `:int_array` or the ffi gem. Pass the
buffer's own `size` (or a count derived from it) as the length argument.

### `ffi_const :NAME, <int>`

Declares an integer constant accessible as `Module::NAME`. Pure
convenience -- the value is inlined at use sites like any other Ruby
integer constant.

```ruby
ffi_const :SQLITE_OK,   0
ffi_const :SQLITE_ROW,  100
ffi_const :SQLITE_DONE, 101
```

### `ffi_buffer :name, <size>`

Declares a static `size`-byte buffer, accessible as `Module.name`
returning a `:ptr`. Useful as scratch space or as an out-parameter for
functions like sqlite3's `sqlite3_open`, which writes the database
handle into a caller-supplied `sqlite3 **`.

```ruby
ffi_buffer :db_out, 8
SQL.sqlite3_open(":memory:", SQL.db_out)
db = SQL.read_ptr(SQL.db_out)  # the actual sqlite3 *
```

Lifetime: static. The buffer lives for the whole program.

### `ffi_read_<width> :name, <offset>` / `ffi_read_ptr`

Declares a field reader: `Module.name(buf)` returns the value at
`offset` bytes into `buf`. Handy for poking into C structs when you
only need a few fields, or for reading back what a C function wrote
into a buffer you handed it.

The width suffix is one of `u8`, `u16`, `u32`, `u64`, `i8`, `i16`,
`i32`, `i64`, `f32`, `f64`, and it is the width of the load: `ffi_read_u8`
reads one byte, not four. A signed suffix sign-extends. `f32` reads a C
`float` and `f64` a `double`, and both answer a Float; every other width
answers an Integer. `ffi_read_ptr` reads a `void *`. Any other suffix is
refused at the call site rather than guessed at.

`ffi_write_<width> :name, <offset>` / `ffi_write_ptr` is the mirror
image: `Module.name(buf, val)` stores `val` at `offset` and returns it,
with the same suffixes and the same widths. `ffi_write_f32` and
`ffi_write_f64` take a Float or an Integer, as a `:double` argument does,
and return the value as stored: `ffi_write_f32` gives back 0.1 rounded to a
`float`.

```ruby
# getloadavg(3) fills an array of three doubles.
module Load
  ffi_func :getloadavg, [:ptr, :int], :int
  ffi_buffer :avg, 24
  ffi_read_f64 :one_minute, 0
end

Load.getloadavg(Load.avg, 3)
puts Load.one_minute(Load.avg)
```

Applied to a declared `ffi_buffer`, the access is bounds-checked while
compiling: `offset + width` past the buffer's size is refused at the call
site, since both terms are known there. A pointer from anywhere else -- a
C return value, a callback parameter, a local holding a `:ptr` -- carries
no size, so it stays unchecked and is yours to get right.

```ruby
# sqlite3_open(path, ppDb) writes the new db handle into *ppDb.
# Pull the pointer out of our scratch buffer at offset 0.
ffi_read_ptr :read_ptr, 0

db = SQL.read_ptr(SQL.db_out)
```

### `ffi_struct :Name, [[:field, :spec], ...]`

Declares a named C struct and generates its accessors: `Module.Name_new`
allocates one and returns a boxed pointer, `Module.Name_get_<field>(ptr)`
reads a field and `Module.Name_set_<field>(ptr, val)` writes one. The C
compiler owns the layout, so the accessors are plain member access and the
offsets are whatever the target ABI says -- unlike `ffi_buffer` +
`ffi_read_*`, where you supply the offsets yourself.

```ruby
module M
  ffi_struct :Point, [[:x, :long], [:y, :long]]
end

pt = M.Point_new
M.Point_set_x(pt, 3)
puts M.Point_get_x(pt)     # => 3
```

A struct pointer is a `:ptr`, so it can be handed to any `ffi_func`
argument declared that way -- which is how a C function fills one in.

An optional third argument names a header declaring an existing C typedef.
For example, `ffi_struct :div_t, [[:rem, :int]], "stdlib.h"` uses the full
layout of `div_t` and exposes only its remainder. Use the exact C types
of the selected fields. The C compiler checks each with C11 `_Generic`,
so a typed pointer cannot be declared as `:ptr` (void pointer).
The header is included in the generated translation unit. Avoid conflicting
extern declarations. As with other structs, free each allocated pointer.

#### Passing a struct by value

An `ffi_func` argument or return spec that names an `ffi_struct` of the
same module passes that struct **by value**, the way raylib takes its
`Color`, `Vector2` and `Rectangle`. The struct may be declared before or
after the function.

```ruby
module RL
  ffi_lib "raylib"
  ffi_struct :Color,   [[:r, :uint8], [:g, :uint8], [:b, :uint8], [:a, :uint8]]
  ffi_struct :Vector2, [[:x, :float], [:y, :float]]
  ffi_func :ClearBackground,  [:Color], :void
  ffi_func :GetMousePosition, [],       :Vector2
end

bg = RL.Color_new
RL.Color_set_a(bg, 255)
RL.ClearBackground(bg)          # C gets the Color itself
pos = RL.GetMousePosition       # a fresh Vector2, read with Vector2_get_x
```

The Ruby side still holds the struct's pointer: an argument is a pointer
as `Name_new` answers it, and C is handed the struct it points at (`nil`
raises `TypeError`). A returned struct is copied into a fresh `malloc`'d
one and its pointer is the answer. Like `Name_new`'s, it is not
GC-tracked; `free` it (an `ffi_func :free, [:ptr], :void`) when a loop
calls such a function every frame. The C compiler lays the struct out and
applies the target ABI (registers, or memory for a large struct), since
the extern is declared with the struct type itself. `offload: true` is
refused on such a function.

### `ffi_callback :name, [arg_types], ret_type`

Declares a C function-pointer type usable as an `ffi_func` argument spec.
Passing `method(:some_method)` to an argument of that type compiles a
trampoline that converts the C arguments, calls the method, and converts the
result back, so a Ruby method can be handed to a C API that takes a callback.
A `:str` parameter reaches the method as a new String holding a copy of the
bytes C passed, or nil for NULL: the method may change it, and C's buffer
stays as it was.

```ruby
module L
  ffi_callback :cmp,   [:ptr, :ptr], :int
  ffi_func     :qsort, [:int_array, :size_t, :size_t, :cmp], :void
  ffi_read_i32 :val,   0
end

def cmp(a, b) = L.val(a) <=> L.val(b)

L.qsort(nums, nums.size, 8, method(:cmp))
```

A function that takes a callback has its `extern` skipped and the header
prototype called directly: the per-argument `const` qualification of such a
prototype (`qsort` takes `void *base`, `bsearch` a `const void *`) is not
something the declaration can reproduce.

## Pointer semantics

`:ptr` maps to C `void *`. Values of this type are **not GC-tracked**:
the Spinel garbage collector never follows them and never frees them.
Foreign memory is the user's responsibility.

Two consequences worth knowing:

1. **Call destroy functions explicitly.** Nothing calls `sqlite3_close`,
   `sqlite3_finalize`, or `free()` for you.
2. **Strings passed into C are only valid for the duration of the
   call.** Spinel strings are GC-managed; if a C function stashes the
   pointer somewhere and the string becomes unreachable afterward, a
   later GC cycle will free it out from under the C code. If you need
   a string to outlive the call, copy it into an `ffi_buffer` first.

`ptr` values compare equal to `nil` when the pointer is NULL:

```ruby
db = SQL.read_ptr(SQL.db_out)
if db == nil
  puts "could not open database"
end
```

## Link-flag plumbing

The codegen emits marker comments into the generated C:

```c
/* SPINEL_LINK: -lsqlite3 */
/* SPINEL_CFLAGS: -I/usr/local/include */
```

The `spinel` compiler scrapes these from the generated C in-process and
appends them to the `cc` invocation. If you want to override (e.g. static
linking or a custom lib path), use `-c` to stop at C and drive the linker
yourself.

A static archive can also be named with `--link`, e.g. `--link
/path/libssl.a --link /path/libcrypto.a`. Such an archive stands in for the
`-l` flag of its name, and it goes after the program's objects and the
packages' objects, so the members they call are taken from it. Name the
archive's own dependencies after it (`--link -lz`, as `pkg-config --static
--libs libcrypto` lists them).

A bundled package's C is linked as `SPINEL_LINK_OBJ` markers name it. A
package whose C is in two objects links the first whenever it is required;
the second, in a module that binds only `native_func`s, is linked with that
module's `ffi_lib`s only when the program calls one of those functions. The
openssl package is the one so split: a program that requires it and opens no
TLS connection (digests, HMAC, KDFs, ciphers, keys, certificates) links
`libcrypto` and not `libssl`.

## Limitations

Scalars, strings, opaque pointers, integer constants, raw byte buffers,
struct declarations (by pointer or by value) and callbacks are covered.
Not supported yet:

- **No variadic C functions** (`printf(...)`). Use Spinel's built-in
  `printf` if you want formatted output.
- **Pointers can't enter polymorphic values.** Don't put a `:ptr` into
  a `poly_array` or a generic `Hash`; keep them as plain locals or
  wrap them in a class with a `ptr`-typed ivar.

## The ffi gem (`require "ffi"`)

The DSL above is compile-time: every name, type and library is written in
the source, and each call is a direct C call. Gems written against CRuby's
`ffi` gem often need more than that -- a library path computed at run
time, `FFI::Struct` layouts, `MemoryPointer`s, callbacks stored and called
later, functions attached under names that come from data. For those,
`require "ffi"` loads the bundled package (`packages/ffi`): the gem's API
in Ruby over `packages/ffi/sp_ffi.c`, which is the libffi and dlopen glue
and nothing else.

- A module that `extend`s `FFI::Library` is then the package's: `ffi_lib`,
  `attach_function`, `callback`, `typedef` and `enum` run when the module
  body runs, as in CRuby, and a symbol that is missing raises
  `FFI::NotFoundError` there.
- A literal `attach_function :name, ...` also gets a method `name` on the
  module (and as an instance method, for a module that is included) at
  compile time, since a method's name has to be known then.
- A call to a function attached under a computed name
  (`SDL.Init(...)`, or a bare `InitWindow(...)` in a class that includes the
  module) goes through the table of attached functions at run time.
- `FFI::Pointer` / `MemoryPointer` / `Buffer`, `FFI::Struct` / `Union`
  (nested, by value and by reference, arrays in layouts), `FFI::Function`,
  enums, typedefs, varargs and `FFI::AutoPointer` are provided.

The package needs the system libffi where spinel is built (like openssl, it
is probed for). Without it, `require "ffi"` stays a no-op and an `extend
FFI::Library` module is read by the compile-time DSL, which accepts the
gem's spellings for the literal cases: `:pointer` (and the `:buffer_*`
kinds) is the DSL's `:ptr`, whose class is `FFI::Pointer` but which has
none of the gem's methods (`null?`, `read_string`), and which is `nil` when
the C function answers NULL. The compile says so once
on its standard error (`spinel: note: require "ffi": packages/ffi/sp_ffi.o
is not built, ...`), so a program written for the gem knows which layer it
got.

## Fiddle (`require "fiddle"`)

The stdlib's `fiddle` is the other dynamic-FFI API a Ruby program meets, and
`require "fiddle"` loads a bundled package (`packages/fiddle`) that provides
it: `Fiddle::Handle` (and `Handle::DEFAULT` / `NEXT`), `Fiddle::Function`,
`Fiddle::Pointer`, `Fiddle::Closure` / `Closure::BlockCaller`, the `TYPE_*`,
`SIZEOF_*` and `ALIGN_*` constants, and `Fiddle.malloc` / `realloc` / `free`.

```ruby
require "fiddle"
libc = Fiddle.dlopen(nil)
strlen = Fiddle::Function.new(libc["strlen"], [Fiddle::TYPE_VOIDP], Fiddle::TYPE_SIZE_T)
strlen.call("hello")   # => 5
```

It is the ffi package's native layer under Fiddle's API, so it carries no C of
its own and exists where the ffi package does: it needs the system libffi. The
library and the symbol are looked up when the program runs, and a function's
signature is whatever it was made with.

Behaviour that follows Fiddle rather than the ffi gem: a `Pointer` checks no
bounds (`ptr[0, 9]` reads nine bytes whatever `ptr.size` says; size 0 means
unknown), `ptr[i]` is a signed byte, `Pointer#free` is the free function (not
a call of it: that is `call_free`), and a variadic function's types end with
`TYPE_VARIADIC` and are called with a (type, value) pair per variadic argument.
A pointer argument that is not a Pointer, String, Integer, nil or something with
`to_ptr` raises `TypeError` (CRuby's Fiddle crashes there).

`require "fiddle/import"` adds `Fiddle::Importer`: a module that `extend`s it
loads libraries with `dlload`, aliases types with `typealias` and declares C
functions from their prototypes with `extern` (the prototype parser is the
gem's own), and calls them on the module -- `LibC.strlen("hello")`. As with an
`extend FFI::Library` module, the compiler sends a call of a name the module has
no method for to the declared function, and a class that includes the module
(which CRuby's Importer does not support) may call them bare. Like the gem,
`dlload nil` searches nothing; pass `Fiddle.dlopen(nil)` for the process.

Not provided, and so refused when the program is compiled: `Importer#struct`,
`union`, `value` and `bind` (they build classes and methods from data), and
`CStruct`, `Pinned`, `MemoryView`, `Fiddle.dlwrap` / `dlunwrap`.

## Examples

Runnable examples live under `examples/ffi/`:

- `examples/ffi/libm/`     -- libc / libm smoke (cos, sqrt, pow, strlen, getpid)
- `examples/ffi/sqlite/`   -- blog system (posts, tags, comments) on sqlite3

Each subdirectory has a `README.md` with build instructions and the
required system packages.
