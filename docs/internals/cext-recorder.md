# C extension recorder (step 4 of #7210)

The recorder executes an extension's `Init_*` during an explicitly requested
build step. It records definitions, not Ruby execution. This is a foundation
for the later compiler bridge: it does not yet make `require` load extensions.

```
ruby tools/cext-record.rb --name sample --init Init_sample \
  --output build/sample.json --declarations build/cext_sample.rb \
  --object-archive build/sample.a \
  test/cext/recorder/definitions.c
```

The output directories must exist. The tool needs a host Ruby, a native C11
compiler, `nm` and `ar`. `--cc` (or `CC`) chooses the compiler; repeat
`--cflag -Ipath`, `--cflag -DNAME=value` or `--cflag -UNAME` for include paths
and preprocessor settings. Arguments are passed directly, without a shell.
Other flags and native library imports are outside this initial subset.
`make cext-recorder` also builds the standalone `libspinel_cext_rec.a`.
Neither archive nor recorder sources enter the regular Spinel runtime.

## Build sequence

1. Preprocess each source with the restricted header and scan the resulting C
   tokens. This sees macro-expanded calls and adjacent string literals, and
   skips system/restricted-header declarations. Literal `rb_intern` names and
   literal `rb_funcall` argument counts form the future send-table inputs.
   `SYM2ID` of a Symbol the program made is a computed ID: a call through it is
   sent as Ruby sends a computed name (`recv.__send__(name, ...)`, over the
   methods the program defines), after the literal names. So is `rb_intern` of a
   name that is no literal, and `rb_intern2` of such a name or length.
   Beside one, `rb_ivar_get`, `rb_ivar_set` and `rb_const_get` take a literal
   ID, or in C a variable (no struct member) only literal IDs are assigned to:
   an ivar or a constant has a stub by its name alone.
   `rb_to_id`, `rb_check_id` and taking these API function
   addresses refuse. This collects dispatch inputs; full ID-flow checking is
   part of the later send-table bridge.
2. Compile every extension translation unit once. Check its external imports
   against the recorder's definitions, cross-unit extension definitions and a
   small list of deterministic memory/string helpers. Environment, files,
   clocks, dynamic loading, unknown Ruby/native APIs and inline assembly refuse.
   This conservative check also applies to unexecuted method bodies. Additional
   APIs/native dependencies must be deliberately integrated in later steps.
   With the libraries of the extension given, a function of theirs is replaced
   by one that refuses during `Init_*`, and data (`extern const options_T
   defaults`) is read where a linked archive or object defines it. Data of a
   shared library refuses, and so does data whose pointers lead to a function
   (`import-scan.c` follows them) that `init_imports` does not list, `Init_*`
   could call it with no stand-in to refuse, or to memory or code the scan
   cannot name.
3. Link those objects with `libspinel_cext_rec.a` and a generated `Init_*`
   launcher. Run it in a child process, with a ten-second limit. Ruby execution
   (`rb_funcall`, `rb_const_get`, `rb_eval_string`, protection/exception APIs,
   error-state reads) refuses when reached during initialization. Such calls in
   registered method bodies are not executed by the recorder.
4. Only after success, publish JSON and optional generated Ruby declarations.
   A refused/crashed/timed-out initializer leaves existing artifacts intact.
   `--object-archive` retains the exact extension objects for later program
   linking. Remaining scratch objects, recorder archive and launcher are
   removed on either outcome.

This executes opted-in native source, as building native source already does;
it is not a security sandbox for untrusted C. The import check is a restricted
API boundary, not a proof about arbitrary C or undefined behavior. The compiler
bridge must reuse the retained extension object archive and registration order, rather than
recompile initialization with different settings or add a startup mismatch
abort. Ordinary builds never invoke this tool.

## Manifest version 1

The top-level fields are `version`, `extension`, `init`, `definitions`,
`literal_ids` and `funcall_arities`. Definition events preserve execution
order. No temporary paths, timestamps, pointer addresses or platform ABI names
are stored. Function references are zero-based registration slots, including
allocator registrations. Module functions produce a private instance-method
registration and a public singleton-method registration.

Supported events:

| Kind | Fields in addition to `kind` and qualified `owner` |
| --- | --- |
| class | `name`, `path`, `superclass` |
| module | `name`, `path` |
| method | `name`, `scope`, `visibility`, `arity`, `function` |
| allocator | `function` |
| constant | `name`, `value` |
| alias | `name`, `original` |
| attribute | `name`, `read`, `write` |
| include / extend | `module` |
| undef_method | `name` |
| undef_allocator | (none) |

Constant values have `type` equal to integer, boolean, nil, symbol, reference
(a qualified class/module name), or string. Strings store arbitrary bytes as
`hex`, an `object` identity slot and `frozen`; their encoding is ASCII-8BIT.
Freeze strings before publishing them as constants. Freezing an already
published mutable string refuses, since its earlier event would otherwise
have stale state. Class/module names are restricted to ASCII constant names; other metadata
names are ASCII, and scanned IDs are printable ASCII.
Reopening the same class/module preserves identity; a kind or superclass
mismatch refuses. Redefining known builtin classes/modules, or defining through
a constant alias or a non-class/module constant, also refuses in this subset. Unsupported constant values and object-layout access refuse.

`__cext_extension`, `__cext_class`, `__cext_module`, `__cext_method`, and the
corresponding event declarations carry these facts as literal Ruby arguments.
`__cext_constant` arguments are owner, name, value type, payload, optional
string identity and optional frozen flag; a string payload is hex. Separate
`__cext_literal_id` / `__cext_funcall_arity` declarations carry scan inputs.
These are a versioned compiler input contract, not executable Ruby APIs. The
next PR adds their consumption and real Ruby-to-C dispatch. There is no automatic
`spin build`/`spin.toml` integration in this stage; that belongs to package building.

## Checks

`make cext-recorder-test` checks deterministic artifacts, macro/loop definitions,
reopening, binary strings/identity, argument scanning, multi-source helpers,
and explicit refusals while preserving artifacts. It is also part of `make test`.
`make cext-recorder-oracle` builds the same fixture as a real CRuby extension
and compares class hierarchy, methods/visibility/arity, constants/encoding,
aliases, attributes, include/extend and shared string identity.

## Later steps, in the same recorder and bridge

Added for sqlite3 and racc/cparse (#7210's closing conditions):

- **Hidden instance variables.** `rb_iv_get` / `rb_iv_set` of a literal name
  without the `@` (`"-instances"`, CRuby's convention for an ivar no Ruby
  code reaches), and `rb_ivar_defined(obj, rb_intern("-name"))`, are
  accepted by the scanner and need no stub: the bridge keeps the value in a
  table of the object's own beside its Ruby ivars (sp_ivtbl_hidden_put),
  which `instance_variables`, `instance_variable_get` and `inspect` do not
  see; the collector marks it while the object lives.
- **Spread sends.** `rb_apply(recv, id, array)`, and `rb_funcallv` /
  `rb_funcall2` whose count the extension computes, set `spread_sends` in
  the manifest: every literal name then has a stub of kind 6
  (`r.name(*a0, &block)`), which the dispatch also takes for a literal
  name's send with a count no stub has; with `computed_ids` as well, a stub
  of kind 7 (`r.__send__(name, *a0, &block)`) answers a computed name.
- **`Class.new` during Init.** sqlite3's aggregator wraps its instances in
  two classes made with `rb_funcall(rb_cClass, rb_intern("new"), 0)`. The
  recorder records each as a class named `SpinelCextAnonymous_<ext>_<n>`,
  in the order of the calls, and the bridge names them the same way;
  `rb_gc_register_mark_object` is a registered root.
- **`_GLOBAL_OFFSET_TABLE_`** is the linker's, named by PIE code for a
  global another unit of the extension defines; the import check ignores it.
- **A bundled package's extension.** `packages/<p>/spin.toml` with a
  `[cext.*]` recipe is built by `make` (bin/spinel-cext-build --bundle):
  the archives go to `packages/<p>/build/cext/`, and the declarations
  beside the package's Ruby as `<p>/<require>.rb`, where the compiler's
  package tier finds them, ending in `__cext_link(<archive>, <libs>)`,
  which the compiler takes as a `native_obj` (the driver and RUN_ONE_TEST
  link it, the `_mt` variant for a threaded program) and `-l` flags.
  sqlite3 is built where libsqlite3 is (`SQLITE3_AVAILABLE`), racc's
  cparse always.
- **Exceptions of the program's classes** made in C (`rb_exc_new2` of a
  class `rb_path2class` found) count as instantiated, so their ivars have
  their slots; `rb_errinfo()` answers nil where Ruby calls a C method, as
  CRuby's does once a rescue is done.

Added for nokogiri (its C extension over libxml2, libxslt and libexslt):

- **More of the C API**: `rb_range_beg_len`,
  `rb_obj_call_init` (a send of `initialize`, with the C method's block,
  whose value is dropped), `rb_funcall_passing_block`,
  `rb_thread_current` / `rb_thread_local_aref` / `aset`
  (`Thread.current[]`), `rb_to_encoding`, `rb_enc_str_new_cstr`,
  `rb_cEncoding`, `ALLOCV` / `ALLOCV_N` / `ALLOCV_END` (the `RB_` forms'
  names), and `st_foreach` and `st_strcasecmp` / `st_strncasecmp` in
  `ruby/st.h`.
- **`rb_call_super`** from a C method reaches the method of its name the
  same extension defined on the nearest ancestor class: the compiler records
  that slot beside the method's (`sp_cext_extension.supers`), and the bridge
  invokes it. A super method written in Ruby is not reached.
- **Init** may call `getenv` when the recipe lists it in `init_imports`; it
  may make an empty Hash for an ivar (`rb_iv_set(mod, "@modules", rb_hash_new())`), a UTF-8
  String through `rb_external_str_new_with_enc`, and an Integer a Fixnum
  holds.
- **A computed `rb_intern`** as the method of a spread send alone (the
  XPath function a handler answers) needs the one computed spread stub
  (`computed_spread`), and as a Symbol value (`ID2SYM`) no stub.
- **Stubs by name and arity.** A send names its method by a literal
  `rb_intern`, or by a variable every assignment of which is one
  (`id_x = rb_intern("x")`, `CONST_ID`): the manifest pairs the names with
  the arities they are sent with (`funcall_pairs`), and only an arity whose
  ID the scan cannot follow (`open_arities`) takes a stub for every literal
  name, as every arity did. A spread send of a literal name
  (`rb_obj_call_init`'s `initialize`) takes that name's spread stub alone
  (`spread_names`). nokogiri's stubs went from 535 to 131.
- **IDs by function and file.** A variable a function declares (`ID name`,
  `char *name`, a parameter) is that function's, and a file's `static`
  variable is that file's, so another function's or file's variable of the
  name does not leave a send open; a member (`cur->parent = x`) is no
  variable. A count a macro parenthesizes (`rb_class_new_instance`'s
  `(argc)`) is a literal's. Computed-name stubs are made for the open
  arities alone.
- **`computed_sends`** (a recipe key: a feature path): the stubs of a name
  the C computes go to that file, which continues the extension's
  declarations (`__cext_extension_continue`) where a program requires it;
  the compiler takes such files after the extension's own. nokogiri's XPath
  function handlers are `nokogiri/xml/xpath_handlers`.
- **`computed_names`** (a recipe key: `[ARITY:]GLOB` entries): a computed
  send of that arity carries only names the glob matches, so its stub is a
  `case` over the program's methods of those names (the `def`s of the
  program, and those of a String it evaluates: a racc parser's
  `module_eval` of each `_reduce_N`), and the dispatch takes it only for a
  name the glob matches. racc's reduces are `2:_reduce_*` and `3:_reduce_*`.
- nokogiri is built where pkg-config finds libxml2 2.13 or later, libxslt
  and libexslt (`LIBXML2_AVAILABLE`).
