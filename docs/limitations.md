# Spinel limitations: what an AOT compiler can and cannot do

Spinel is a whole-program **ahead-of-time** compiler: it reads the entire
program, infers a static type for every value, emits C, compiles it, and runs
the binary. There is no Ruby interpreter, parser, or type-inference engine in
the running program -- it is just C. That model is what buys the speedup, and it
is also the source of every limitation below.

This document is the honest catalogue. It is organized by *kind* of limit:

- **Fundamental** -- incompatible with whole-program AOT; will not change without
  abandoning the model (e.g. bundling an interpreter).
- **Partial / relaxable** -- genuinely limited today, but additively fixable.
- **By design** -- a deliberate, documented choice; the intentional CRuby
  deviations are catalogued under [By design](#by-design-deliberate-choices)
  below.
- **Now supported** -- things that are *not* limits (corrects older write-ups
  that described an earlier version of the compiler).

A construct rejected at compile time is a *refusal*: a
`spinel: FILE:LINE: ...` line on stderr naming the construct. By default, one
run reports every refusal it encounters in the program
(each abandons the method it is in and the compile goes on to the next), then
fails once with the count and writes no binary. `--emit-types` carries the same
refusals in its `diagnostics` array with `"severity":"error"`.

Some unsupported constructs compile and fail only when reached at runtime.
For example, `send` with a computed name that resolves to none of the names
the program uses raises `NoMethodError` at the dispatch, and a computed
`instance_variable_set` on a String raises `NotImplementedError` (see the
instance variable rows below). `define_method` with a non-literal name, in a class body or a
method body, and `Class.new` with a non-constant superclass other than
`Class.new(self)` in a class method (see [Class.new cases](#classnew-cases))
are refused at compile time; such a `define_method` in a method that only a computed name or
a call on an unknown receiver may reach raises `NotImplementedError` if it
runs, with a warning when the program is compiled. In a `method_added` or
`singleton_method_added` hook that a class
defines, or a singleton method that the same class makes one with `alias`, the
call compiles, runs its arguments and raises `NotImplementedError` where it
runs, so a hook that returns before the call builds and runs. In a hook that
comes from an extended module, or that a subclass aliases from its parent's
method, this holds for a call whose value is not used and that is not in a
`class_eval` block. Still refused at compile time are the call in a hook made
with `alias_method`, through `singleton_class`, by an alias of an alias, or by
an alias in a module that a class extends; the call in a `class_eval` block, or
with `&` of a Proc, in a hook that is itself made with `define_method` or
`define_singleton_method`; and the call with `&` of a Proc that is not a
literal. `Class.new` and `Module.new` blocks that capture outer locals
are refused at compile time unless `--defer-refusals` is supplied, other
than the `Class.new(self)` form below, whose block may capture through a
`define_method` and a `class_eval(&block)`.
A successful compile does not establish CRuby-compatible behavior.
Separately, `--defer-refusals` explicitly turns eligible compile-time
refusals into runtime `NotImplementedError`s. A file does the same for its
own refusals with the magic comment `# spinel: defer-refusals` at its top
(its lines under a `#<SPINEL_SOURCE>` marker included):
a vendored library whose one unsupported method (sqlite3's
`create_aggregate`, which builds a class per call) must not keep a program
that never calls it from building carries it; the program's other files are
refused as before.

---

## Fundamental limits (inherent to AOT)

These need a runtime parser, a runtime metaobject protocol, an allocation
registry, or stack reification -- none of which exist in a flat compiled binary.

| Feature | Behaviour | Why it's fundamental |
|---|---|---|
| `eval` / `instance_eval("str")` / `class_eval("str")` | unsupported; refused at compile time, but for the calls the next column says raise where they run | needs a runtime parser + type system. `self.eval(str)`, `send(:eval, str)` and `class_eval(str)` on a builtin class build and raise NotImplementedError where they run. An `eval` of a String read at run time (no literal or interpolation written at the call) builds, and raises NotImplementedError where it runs. So does an `eval` of an interpolation, or of a literal that is not compiled, in a method that only a `send` of a computed name can call. An `instance_eval` of a String known only at run time, and a `class_eval` or `module_eval` of one on a receiver that is a class or module, build and raise NotImplementedError where they run, when the call can only reach the builtin method. The build still stops for `&.`, for more than three arguments, for a receiver of no known class where the program defines the method, for a receiver that is a bare call with arguments inside a block, for a `class_eval` or `module_eval` of a run-time String on `self` or bare in a class method (but in one that no call the compiler resolves reaches, only a computed `send` to a receiver of no known class or a `method` of a computed name: there it builds and raises NotImplementedError where it runs), and for an `instance_eval` whose text the compiler does not type as a String (it may be nil or of another type) or whose file argument is typed only at run time. (Block forms -- `instance_eval { }` -- DO work; the block is compiled. A `def` in an `instance_eval` / `instance_exec` block defines a class method when the receiver is a class or module the program names, or `self` directly in a class body, beside any other statements of the block and with instance_exec's arguments; a `def` in such a block on any other receiver (a local, a constant holding a value, a path that does not resolve) is refused. A `K.class_eval(&b)` (or `module_eval`, `class_exec`, `module_exec`) as a statement, K a constant, where b is a local assigned once, by a statement ahead of the call, a `proc { }` or `Proc.new { }` whose block holds only defs, defines them as K's instance methods, as the literal block does; any other `class_eval` / `module_eval` / `class_exec` / `module_exec` given a Proc (a block parameter, a local read elsewhere) is refused at compile time in a program with a def in a block that may become a Proc (a lambda literal, or the block of `proc`, `lambda`, `Proc.new` or of a call of a method the program defines), since such a def would be defined where the block is written, not in K. A literal block of `K.class_eval` / `module_eval` / `class_exec` / `module_exec` with no argument, as a statement of the program's top level on a class or module the top level declares ahead of it, that holds definitions or declarations (`def`, `attr_*`, `include`, a visibility word) beside other statements runs where the call stands with self K, its definitions reopening K; such a block that reads a local from outside it, writes a constant or class variable, reads a constant a class or module body defines or no code defines, or holds a `yield`, `return` or `super` outside a def, is refused, as is one elsewhere than the top level.) One String form is expanded at compile time: `class_eval` / `module_eval` on self in a class or module body with a literal String, whose interpolations are only the loop variable of an enclosing `each` over a literal array (or its `to_s` / `upcase` / `downcase` / `capitalize`). Any other String `class_eval` or `module_eval` on self in a class or module, and an `instance_eval` of a literal String, is refused. On another receiver that is a class or module, a String `class_eval` or `module_eval` builds and raises NotImplementedError where it runs; on a receiver that is neither, it raises NoMethodError, as in CRuby. Code in a branch ruled out by a provably fixed compile-time guard (`RUBY_ENGINE`, `RUBY_PLATFORM`, `RUBY_VERSION`, target-fixed `defined?` / `Object.const_defined?`, or `-D NAME[=VALUE]`, combined with `==`, `!=`, `<`, `<=`, `>`, `>=`, `.include?`, `.start_with?`, `.end_with?`, `.empty?`, `.nil?`, `!`, `&&`, `\|\|`) is pruned before `require` resolution and type inference while preserving Ruby's lexical local-variable declarations and `nil` return values, so cross-runtime libraries can keep CRuby/server-only `require`s and `eval` backends without external preprocessors. `defined?(Const)` is conservative and never folds to `nil` when a reachable `require` or later definition could define `Const`. |
| `method_missing` | dispatched where analysis knows a receiver class that has a hook and lacks the requested method. A split between a method and a hook holds a computed receiver once, before the arguments. Receiverless calls use self's class and its subclasses, including when self is known in an `instance_eval` block; in a block an `instance_eval` or `instance_exec` runs where no trace follows it to its literal (an Array a method appends its `&block` to, a global), a variable-like call such as `list` can reach the bound object’s hook, including inside an iterator or a block called later. A hook of `Object`, `Kernel`, `BasicObject` or a module mixed into one of them also takes a call on an Integer, Float, String, Symbol, Array, Hash, Range, nil, true or false; on a value of another builtin class (a Regexp, a Time, a Method, a Rational, an exception) such a call raises NoMethodError or is refused at compile time, and so does a call on any value but self where the hook is a top-level `def method_missing`. When the receiver class is unknown, this split is skipped if more than 16 classes of the program need the hook or more than 16 singleton classes answer the name. In that case the call can raise `NameError` instead of reaching the hook; in a method of a reopened `Object` or `Kernel`, or of a module `Object` includes, they use every class of the program, and a call no hook takes raises naming self, in a block or a lambda too. A base String can also reach its hook when an `undef` removes a builtin. That lookup uses the versions the load record can resolve, including supported conditional definitions. A `super` from the hook that reaches BasicObject#method_missing raises the error CRuby's does for the call that ran the hook, which that call leaves in a reason as CRuby's dispatch does (per fiber and thread, the last one set): NameError for a variable-like call (`x` with no receiver or arguments), `super: no superclass method` for a `super` no method answers, NoMethodError for any other. A call that finds no method on an object without a hook of the program's does not set the reason, where CRuby's does, and neither does a call of a private or protected method from outside, though its hook's `super` raises the private-method or protected-method error CRuby's does: for a def under a run-time condition, of the class, a superclass, a module its chain mixes in or a subclass, once the def ran, as the run's version cells tell (a visibility call under a run-time condition, `private :m if c`, leaves the `undefined method` error; a singleton method `method_missing`'s `super` raises `super: no superclass method`). Where a class's own hook is defined, under no condition, after a call may first run, a variable-like call raises its NameError before the def and after it, and any other call reaches the hook before the def too; a hook of `Object`, or one under a run-time condition, is reached only once its def has run. A hook with `...`, one defined in a module, or one with a `super` among another `super`'s arguments is not split to when it calls `super`. Splitting calls with literal blocks remains limited | each call site is a direct C call or dispatch over known targets. Analysis includes the hook's result wherever the call can reach it. Defining the hook can warn at compile time. The hook is also callable explicitly. |
| `send` / `__send__` of one of Kernel's private functions (`o.send(:format, "%d", 1)`, `5.send(:rand, 3)`) | runs Kernel's function where the receiver's class has no method of the name: an object of a program class, whose subclasses that may have instances are asked too (an instance of one with a method of the name runs that), nil, and a value of a builtin type, whose class is asked by CRuby's method tables and the program's own methods; the receiver runs first, once. A receiver typed only at run time (a local that holds values of several classes, or only nil), and nil in a receiver that may be nil whose class has a method of the name, raise the private-method NoMethodError instead, as does a send with a block; a send of `block_given?`, `proc` or another function that reads the caller's frame raises NotImplementedError | the call plan names Kernel's function as the target where it knows the receiver's class; for a boxed receiver that class is known only at run time |
| `send` / `__send__` / `public_send` of a builtin method whose name only the run makes (`o.send("METH".downcase + "od", :x)`, a name read from a file) | runs the method where the program's code holds the name anywhere (a literal Symbol or String, a def, a call the compiler lists); a few common ones (`inspect`, `dup`, `hash`, `frozen?`) always run. Any other builtin the receiver has (`method`, `methods`, `send`, `then`, `instance_variable_get`, ...) raises NotImplementedError naming the method, though `respond_to?` answers true; a name the receiver does not have raises NoMethodError as in CRuby. A receiver whose class has a `method_missing` hands it such a name instead | each send holds an arm for every name it may be sent, and one for every builtin of every class would grow with each such send |
| `WeakRef` (`require "weakref"`, packages/weakref) | keeps its object alive, `weakref_alive?` is true (CRuby's word for a true, false or nil) as long as the WeakRef lives | the collector hands out no weak references |
| `class_eval` of a string | compiled when the string is a literal or a heredoc with no interpolation, or one whose interpolations are the loop variable of the `CONST.each` / `%w().each` around it (in a class or module body or a `class << self` body; `CONST` a literal list the same body writes, or one a module around it or the top level writes once, ahead of the loop), or a constant in call position (racc's `#{Racc_Main_Parsing_Routine}(_racc_setup(), false)`, the send of the method the constant names); a text of definitions alone, with no interpolation, on a class the source names (`A.class_eval "def m = 1"`, `[A, B].each { |k| k.class_eval <<~RUBY }`), as a statement of the top level or of a class or module body, unless a constant in it may be the class's own; a class-body macro's, where the call's arguments give the text: the macro may fill a local Array or String with `<<`, loop over a known Array with `each` or `each_with_index`, take the call's file and line from `caller_locations(1, 1).first`, and set a class variable with `class_variable_set`, of a value or block of the call too, which run where the call stands, the value once and the block once for each `yield` the macro reaches (a method of the shape of Active Support's `mattr_accessor`). A loop that prints, or that reaches a `raise`, a `next` or a `break`, a block of the call that takes parameters or writes a local, and a program that redefines a core method the macro calls, are refused; any other string is refused (but a run-time String handed to `class_eval` on a builtin class raises NotImplementedError where it runs) | the text has to be known at compile time |
| An Array a method yields to a C extension's block through a name the extension computes (`rb_block_call(recv, SYM2ID(mid), ...)`, racc's `yyparse(recv, mid)`) | reaches C as a poly Array copy of its elements, with its Strings shared; a change the C side makes to that Array does not reach the typed Array the method yielded | the analysis widens the Arrays that reach an extension by the routes it sees (an argument, an ivar's); a block handed to a method by a computed name reaches any method |
| `define_method` with a runtime-computed name/body | calls with a non-literal name, in a class body or in a method body (instance or class method), are refused in reachable code, even when the defined method is never called; an unreachable method and pruned code are not refused. Nor is a method that only a `send` or `method` of a computed name can reach, or a class method that only calls on a receiver the compiler knows nothing of can reach (`t.column :data` in a block the program stores, beside a `def self.column` macro): the `define_method` compiles with a warning and raises NotImplementedError if it runs. A program that defines or aliases its own `define_method` keeps those calls as ordinary calls; that check is program-wide, so a `def define_method` in an unrelated class turns the refusal off everywhere, and a computed-name class-building call then raises `NoMethodError` at run time as it always did. `send(:define_method, name)` is not refused either. Literal Symbol/String names and existing literal-list unrolling work (a list whose element is itself the name must hold Symbols or Strings: `[1].each { \|n\| define_method(n) { } }` is refused, where CRuby raises TypeError), and so does a class method, or a method of a module the class extends, that the class body calls with literal arguments (or a constant, or one as a parameter's default, `type: String`: a builtin class the program writes no constant of the name of, or a constant written once and never removed that the class body and the method both read alike; in an options Hash or a list of the call's as well, and as the value the macro itself writes where it was given none, `opts[:type] \|\| String`, `type \|\|= String`, `opts.fetch(:type, String)`, whose constant is no path, `A::B`) and that hands `define_method` a block or a lambda under a name it builds from them (`def self.flag(name) = define_method("#{name}?") { ... }`, then `flag :color`; `define_singleton_method`, or `singleton_class.send(:define_method, ...)`, as well, `Gen.define_method(name) { ... }` or its `send` on a class or module of the program's that the method names by its constant and that has no `define_method` of its own, a definition under `unless respond_to?(:name)`, and one for each name of a list the call gives, `names.each { \|n\| define_method("#{n}?") { @flags[n] } }` with `*names`, `each_with_index` too, over a constant's list, a Hash's pairs (`each_pair` too) or Arrays that several parameters take apart, with a `next` or `break` that has no value and with other calls beside the `define_method` (`fields << n`, which runs as written in each round, but not one that is handed an Array, a Hash or a String the round goes on to read, unless it only stores the Array or Hash, or what it holds, into an object the class or a constant holds: `table[name] = list`, `@seen << list`, `fields.concat(names)`, `LIST << names`, in a program that writes no method of the store's name, `def concat`, in any class), where the block reads the loop's parameters and the locals of the loop's block as nil, true, false, an Integer, a Float, a Symbol, a frozen String literal, a String it interpolates or an object the call's own arguments gave, and nothing in the round writes them after the `define_method`): each call is expanded into the `def`s it makes; a class or a module the call names (`field :id, Integer`) may decide what it makes, by `==`, `!=`, `equal?`, `<`, `<=`, `===`, `is_a?`, `nil?`, `include?` of an Array, a `case` or its name, unless the program defines that method for the class, a constant holds the class under another name, or the answer turns on a module mixed into it; the block may call a lambda or a proc the macro wrote in a local (`conv ||= ->(v) { v }` beside `&conv`, too), outside a loop; the class's own name (`self.name`, `to_s`, `inspect`, in a `class X` or `module X` body spelled by its path) is followed too, unless the program gives those names a method of its own anywhere, or runs code in a class's scope or singleton class anywhere (`class_eval`, `module_eval`, `class_exec`, `instance_eval`, `instance_exec`, `singleton_class`, `define_singleton_method`, a Forwardable `def_delegator`, or an `extend`, `prepend` or `include` of something that is not a constant). A name a constant holds (`NAME = :value; define_method(NAME) { }`, `define_method("#{PREFIX}_x") { }` with a Symbol, a String or, in an interpolation, an Integer literal), and a class body's loop over a constant table (`NAMES.each { \|n\| define_method(n) { } }`, `each_with_index` over an Array too, and over an Array of tuples, Array literals of one length, 2 to 8, taken apart into as many variables, `T.each { \|n, v\| ... }`, where a place that holds an Array or a Hash is read only as a splat; a place's Hash may hold an Array or Hash literal of its own (`{default: []}`) where a constant holds the table, the program leaves `Array#[]` and `Hash#[]` as they are, and the block's own statements read the place, not a block, a def or a loop of the block's: each copy reads that one object where the table holds it (`T[1][2][:default]`), as CRuby's tuple hands it to every reader, and a method the class body's call runs knows it as that object, not its value (a test of it, `if opts[:default]`, or of a value holding it, `opts == {default: []}`, leaves the call as written); the table may be written as tables of tuples joined by `+` (`FULL = [[..]] + BASE`), and a place's Hash may hold `TYPES.map(&:to_sym)` of an Array of Strings or Symbols the source alone tells, in a tuple no other read reaches; it is read nowhere else, or only by another `each` that takes the tuples apart likewise and whose value is thrown away, or as an operand of `+` whose result a constant holds that is read so in turn, and a table holding a String is read nowhere else; a constant Hash the same body writes may hold values of any kind (`{path: %w[. lib], check: ->(s) { s.size < 4 }}`) where the block defines methods, calls `attr_*` or a method the program defines on a class or a module, sets no constant, the program leaves `Hash#[]` as it is and, unless the Hash is frozen, no iteration of a constant of its name hands the Hash itself on (`def self.all = T.each { }`, `T.each_pair { }[:a] = v`): each copy reads such a value where the table holds it (`T[:path]`); a table read through a method the program defines again on Array or Hash, `def map` that clears its receiver, stays as written, and so does a loop whose block writes a local of its own, unless the block holds only plain writes of such locals, one each, and `define_method` calls with a name and a block, the names are literals once the locals are read as written (`w = "get_#{n}"; define_method(w) { w }`), and no other code can run in between and change them (a call in a value written after the first `define_method`, `new.x`, or a `method_added`, `singleton_method_added` or `define_method` the program names): each copy then has its own `w`; a loop in a `class << self` body of a class, a module or a `def self.m` defines class methods the same way; `defined?(n)` of the block's variable in a copy answers `"local-variable"`), work where the source alone tells the constant's value: every write of the name in the program is a plain `NAME = literal` statement of a class body, a module body or a file's top level, and the one the read reaches (the class's own, a module's around it, the top level's, or the one a path such as `Names::KEY` names) is written ahead of the read, in the same file or in one a top-level `require` loads ahead; a constant that only a superclass or an included module holds, one written in a method, a block or a branch, one written twice, a program that calls `const_set` or `remove_const` with a computed name, and a name computed any other way (`NAME.to_s + "x"`) are refused as before. A body given as a Proc value, by `&` or as the second argument (a Proc literal, a local, a constant, a global, a call's result such as `Delegator.delegating_block(:size)`, a parameter or the block of the class method that makes the call), runs on the method's receiver as a lambda, as in CRuby: `self` and receiverless calls in it are the receiver's, a call the receiver does not answer raises NoMethodError (NameError for a variable-like one), the argument count is checked, and `arity` and `parameters` answer the Proc's (`Method#inspect` still lists `*` and `&`). So does `instance_exec(&pr)`, `instance_eval(&pr)` or `class_exec(&pr)` of such a value, and a `define_singleton_method` on another receiver a constant or a variable names, a statement at the top level or of a class body (`K.define_singleton_method(:m, &pr)`). A Method handed by `&` to a `define_singleton_method` there or on self in a class body (`K.define_singleton_method(:m, &K.method(:x))`) runs on the receiver it was made on, as the lambda its `to_proc` makes does. In a method body the call is a definer whose block reads the method's locals (see the next row). A Method passed as the body (`define_method(name, obj.method(:m))`) that the compiler cannot follow raises NotImplementedError when the defined method runs | the compiled method table cannot acquire a runtime-built method |
| A def in a block that a method hands to `class_eval(&block)` (`def self.helpers(&block) = class_eval(&block)`, `helpers do def m ... end end`) | compiled where a call in a class or module body (not in a block or a method) names the method on self or on a class the program defines: the defs are the class's the call runs on, from where it runs. The method may do other work around the `class_eval` of self but uses its block for nothing else than `if block` and `block_given?`; the block takes no parameter, reads no local around it, and holds defs, visibility words and plain statements, not `attr_*`, `include`, `define_method`, a constant or a def under a condition. A def of a name the core answers in a way the version cells do not follow (`send`, `method`, `extend`, `instance_eval`, `define_singleton_method`, `singleton_class`, `instance_variable_set`, `to_enum`, `display`, `!~`, and `loop`, `catch`, `raise`, `block_given?` and the like of Kernel; any core name in a class under a builtin one, and Enumerable's or Comparable's in a program that includes the module) is taken only ahead of anything else than defs and literal constants in the class's only body. Any other such call is refused at compile time, as is a `class_eval(&block)` in a program where a def stands in a `proc`, a `lambda`, or a block given to a method that does more with it than run it (`yield`, `block.call`, `&block` to a method of which the same is true) | a Proc is compiled once, where it is written, and its def is of the class around it |
| `define_method`, `define_singleton_method` and `attr_*` in a method body (`def self.make_fancy! = define_method(:show) { ... }`) | a call on self with literal names (and, for the two `define_method`s, a literal block) in a class method (including one inherited and called on a subclass, where the version cell write is guarded by the receiving class, leaving the superclass and sibling subclasses untouched), or a `define_singleton_method`'s block of a class no subclass may run it on, or in a block or a `class << self` such a body runs, defines its method when the body runs, as in CRuby: a call before it reaches the method the class had under that name, or raises NoMethodError where it had none, and `respond_to?`, `method_defined?` and the lists say so. Such a call is refused at compile time where a reader that does not follow it yet reads the method (a `method`, `instance_method` or their kin naming it, a method list or a reflection reader of a name only the run tells, any presence reader of the name where the program defines `respond_to_missing?`, a `method_missing` on the class's chain, a `method_added` or `singleton_method_added` hook of the program on its chain, a name Ruby calls by itself such as `to_s`, `<=>` or `coerce`, a name every object has such as `tap` or `dup`, whose builtin answers until the body runs, a call through a subclass of a class whose `attr_*` method the `define_method` replaces, a `super` from a prepended module's method unless the class has no subclasses and each such call dispatches only to an unconditional class definition and its one `define_method` replacement, a class method's call from another class method where a `define_method`'s or `define_singleton_method`'s block makes it), where the block takes named keyword parameters (`**k` alone is taken), is a definer inside another definer's block (a `define_method` or `define_singleton_method` block) and reads or writes a local from outside its own block (the method's or the outer block's), yields to the block of the method around it, reads or writes the method's locals where a run of the definer may define the method on another class or object than the one it is registered on (a `define_method` in a class method a subclass may run, which includes one the record cannot tell from a same-named method of an unrelated class that is called, a definer whose self is an object, a class with a chain the record does not hold, or with an anonymous subclass or a superclass the tree does not fix, and a `define_singleton_method` there whose block has a parameter with a default or whose method the program removes or undefines), or reads or writes the method's locals where the program aliases the name it defines (an alias keeps the closure of the run it found, and the compiled method reads the environment of the run that came last), and the program calls the name it defines or spells it where it may be run (an alias, `alias_method`, `method`, `instance_method`, `send`; not `respond_to?` or `method_defined?`), and where the call's own value is read (`x = attr_reader(:a)`, or the enclosing method's value where a caller reads it). A block that reads or writes the parameters and locals of the method it is written in closes over them as in CRuby: the method keeps them in heap cells, as for a proc, the statement of the definer stores the environment that holds them, and the method it defines reads and writes them there, so a write after the definer, one the defined method makes, and a second run of the definer (an environment of its own, the first one going with the method it replaced) answer as in CRuby, in a loop or an iterator's block too. A `define_singleton_method` in a class method a subclass may run keeps an environment per class: each run stores its own for the class it runs on, and the method a subclass that has not run it inherits reads the one of the nearest superclass whose run did, as CRuby's lookup finds that superclass's method. So does a `define_singleton_method` that defines the name of the module method it stands in (`def memo; map = {}; define_singleton_method(:memo) { map }; map; end`, a statement of that method's body, with a literal block of no parameters), where every copy of the method is the one an `extend` makes on a class's or module's singleton (from an `included` hook too): each class answers the module's method until it, or the nearest superclass, has run the call, and the block's method from then on. That form is refused where its block reads none of the method's locals, the method takes parameters, yields or asks `block_given?`, the module is included or prepended (its copy runs on an object), another class method of the name is defined, the program lists singleton methods, it defines its own `define_singleton_method` or `singleton_method_added` (which the run would call), a signature declares the method's return, a class with a copy of the method has classes made from it at run time (`Class.new(A)`: those of one site would share one environment), the program copies any value typed a Class (`dup` or `clone`, of that class or an unrelated one: a copy would share its class's environment), the program lists a receiver's own methods (`methods(false)`, which would not see the run), the method is private or protected (on the module, or a class side's `private_class_method`), the program removes or undefines the name, or the block calls `super`. The method's value is boxed there, so it holds both its own and the block's, and on a frozen class or module the call raises FrozenError before defining anything. A local of a type that a closure cell cannot hold is refused as it is for a proc, and so is an `each` over a literal list whose block closes over the method's locals (`[:a, :b].each { \|v\| define_method("m_#{v}") { n } }`), as a name Spinel does not know. A `define_method` or `attr_*` on self in a `define_method`'s block of an ordinary class, whose self is an object, raises NoMethodError, as in CRuby, and defines nothing, unless the program defines its own method of that name or a `method_missing`. A `define_singleton_method` on self where self is an object (an instance method's body, a `define_method`'s block, a method of a module that only instances have, or a block `instance_eval` or `instance_exec` runs on a `K.new` or a local that holds one), also through a literal `send`, `__send__` or `public_send`, defines nothing, except where the object is given the method (see the row of singleton methods): the call raises where it runs, FrozenError for a frozen object and NotImplementedError otherwise, and a program that never runs it builds. A module that is also extended, or handed to a call other than `include`, may have a class as self and keeps the reading of a class method. Elsewhere (an instance method's body, a module, a `define_singleton_method`'s block a subclass may run, a class method of a class with an anonymous or dynamic subclass, a name not public where it runs, an `attr_*` name longer than 254 bytes, a program that defines its own method of the definer's name, and on the instance side a program that gives an object a singleton method or module, `def o.m`, `class << o`, `o.extend(M)` or `o.instance_eval`) the method is defined from the start, not when the enclosing method runs. That is right only for a method the class does not answer yet, so a `define_method` in a method body there is refused where it would replace the class's own method, and so is a `define_singleton_method` in a module's method that a class extends where the class already answers the name as a class method (one a def makes, other than the form above) (so is a `define_method` or `define_singleton_method` in a method another definer's block makes, such as a `class_attribute` writer that redefines its reader, which is also refused where its block reads that outer block's locals), one up its chain, a module's or a subclass's, for a method every object has, a name a Symbol or String spells elsewhere (an attr, alias, Struct member, `respond_to?`), and a method object as the body. A `define_singleton_method` on a class or module a constant names (`K.define_singleton_method(:m) { }`) in a method body, a class method of K itself included, is defined from the start too, so it is refused where K, a class up its chain or a subclass has another class method of the name (a def, or another definer's block) or K answers it from the core classes (`Module#name`), and where its body is a Proc or a Method (`&pr`, `&K.method(:x)`), whose parameters the method would not take. In a program that defines or aliases its own `define_method` that the call may reach instead (one its self answers: up the class's chain, or a reopened Module, Class, Object, Kernel or BasicObject), so is a name that any call spells; one of an unrelated class, an options object's accessor named `define_method`, is not the one the call reaches. A method nothing names defines nothing, which includes one only Ruby calls (a class's `inherited` or `===`), and neither does a call in an `if` or `unless` arm whose condition is a literal that never selects it (`if false`); other code that never runs (`while false`, after a `return`) still defines its method. The refusal is raised at compile time even with `--defer-refusals`, since the earlier calls would already have gone wrong | the compiled method table is fixed before the program runs. A `define_method` that hands on a block or Proc the enclosing method receives (`def self.step(&block) = define_method(:m, &block)`, or under a name a local holds or an interpolation builds, `define_method("on_#{name}", &block)`) runs it as the row above says, and so does a `define_singleton_method` in a class method (under such a built name these are still refused: an anonymous block, `&`; a block that reads a local of the class body or calls `super`; and a method that also stores the block or calls it itself) |
| `ObjectSpace` (`each_object`, `count_objects`) | unsupported | no class-keyed allocation registry; the GC tracks bytes, not a live-object index. `define_finalizer` / `undefine_finalizer` *are* supported (the collector watches the object; the callable runs at the first safe point after the collection that frees it -- a method entry, a loop back-edge, `GC.start` -- or at exit) |
| `TracePoint` / `set_trace_func` | unsupported in compiled code | Fluxpinel supports `TracePoint` for Ruby method and block events (`:call`, `:return`, `:b_call`, `:b_return`). With no event names, Fluxpinel traces these four. |
| `warn(msg, uplevel: n)` with n of 1 or more | prints the location n frames up, for a warn with an Integer literal n or a level computed at run time in a `def`'s body, at the top level, or in blocks given to Array#each, #map and #select, Integer#times and #upto, Hash#each, #fetch and #delete of an Array, a Hash, ENV or an untyped value, or Kernel#loop (each counting as CRuby does: the block's frame and the iterator's), and in `for` bodies, which count the same way: each call of that method, a `super` into it, and the calls of the defs that call it, as far as n counts, record their location as the program runs, per thread. A literal level is resolved at compile time; a level computed at run time is resolved where the warning runs, and the defs and call sites that can reach it record their frames whether or not that run needs them. Raises NotImplementedError where a frame on the way was entered through a Method object, a call in a lambda or another block, a required file's top level, or another call that records nothing, once the level passes the frames that call records. A warn in a lambda, a class body, a block given to another method (Enumerable's, such as each_slice or Hash#map, add a frame of #each), or a method that yields is refused, and so is a warn computed at run time in those frames, a warn rendered through a `$stderr` whose class has its own `write` with a level that is not an Integer literal, and a literal count that passes a call in such a frame or a required file's top level. A warn whose level comes through a `**opts` Hash compiles, but raises `NotImplementedError` when the warning runs with an uplevel other than 0, regardless of frame count | no runtime stack of source lines; a frame the count passes has to record its call as the program runs |
| `binding` as an object | unsupported | reifying the local scope needs a runtime name->slot table; locals are C stack slots. `binding.local_variable_get(:x)` with a **literal** name *is* supported -- it resolves to the known slot at compile time. So is `proc.binding.receiver` written as one chain: the self the proc's block was made in, which the proc carries (ArgumentError for a proc no block made, as in CRuby; NotImplementedError for a proc made from a Method that keeps no receiver: a class method's, a top level def's, nil's). In such a program a proc literal nested in a block that an `instance_exec` runs, where the compiler cannot trace which block that is (one read out of a Hash), is a `self` read of that block, and the `instance_exec` raises NotImplementedError, as it does for any `self` read nested there. A `binding`, `Kernel.binding` or a proc's `binding` used as an object builds, and raises NotImplementedError where it runs. A `binding.eval` of a proc, and a string `eval` of `"binding"`, stay refused: an AOT binary has no evaluator to run the string in. A `send(name)` on self, with no arguments, whose run-time name turns out to be `binding` raises there (NotImplementedError, or NoMethodError where the send splats its arguments); the program is not refused for it |
| Refinements (`refine` / `using`) | no-op / unresolved; a `refine X do ... end` statement of a module's body whose value nothing reads, whose block only defines methods (`def m`, no receiver), whose X, written `X` or `::X`, is a core class or module or one the program opens with `class` or `module` and writes no other way (a constant write or a `const_set` of its name), in a module that is no core one, opened once, in bodies of modules, classes and files alone (no loop, block, def or branch around it; no `load`), and given a value no other way, with nothing but such refines and `X` or `::X` reads before it in its body, in a program that defines no `method_added`, `const_added` or `const_missing` hook (nor spells one as a Symbol or String, `define_method(:method_added)`), sets no constant and defines no singleton method under a name the source does not tell, defines no method so where a module's `refine` call may find it (on `Module`, `Object`, `Kernel` or `BasicObject`, in a singleton class body, in a block that may run with another self, or through a receiver it does not name, a mixin hook's parameter among them) and mixes nothing into those classes (a hook's parameter is the includer only in a program that calls no hook by name), and that names no `using` (written, sent or as a Symbol or String) and asks of no refinement (`refinements`, `used_modules`, `import_methods`, `Refinement`, `ObjectSpace`, by any path), sends no name the source does not tell outside a method's body (a `using` a method runs raises; a def's receiver is not its body) and runs no text by `class_eval` or `module_eval`, has no effect, as in CRuby: it is a read of X and its methods are no one's. Where every `refine` of the program is a statement of a module's body under an `if`, `unless` or `case` (a library's fallback for an older Ruby), each raises NotImplementedError where it runs, and a `using M`, M a module the program opens, does nothing. Any other refinement is refused | scope-keyed dispatch is incompatible with direct C calls |
| `callcc` / `Continuation` | unsupported | multi-shot full-stack capture has no flat-C analogue |
| A class whose superclass is a constant that only the run time gives a class (`if x; Base = A; else; Base = B; end; class K < Base`, `Base = x ? A : B`) | refused at compile time; accepted where each write names one class, or where the compiler can tell which write runs (a `begin; require ...; rescue LoadError` pair) | the class graph is baked at compile time |
| `Class.new(parent)` with or without a block | static forms work, and so does `Class.new(self)` in a class method, split over the subclasses the program defines; other non-constant superclass expressions are refused at compile time | the class graph is baked at compile time; see [Class.new cases](#classnew-cases) below |
| `Class.new`, `Module.new` and `Struct.new(..., keyword_init: true)` called on a value that holds the builtin (`k = Class; k.new(Base)`) | supported for a superclass that is a constant of the program, `Object` or an exception class, and a block with a `def` or a declaration that reads no locals around it; other forms raise at run time | where the static form is refused, or would give one class for every evaluation, the call raises NotImplementedError: at once for the first, at the second evaluation for the second |
| `dup` and `clone` of a Class or Module (`String.dup`, `mod.clone`) | refused at compile time; on a value whose class only the run time knows (`[String, 1].sample.dup`), raises NotImplementedError where it runs | CRuby answers a new anonymous class or module holding the receiver's methods; the class graph is baked at compile time, and the receiver itself is no copy (`equal?` would be true and `name` the receiver's) |
| A single `def` under an `if` or `unless` only the run time decides, of a name some other method answers that the method by that name cannot call when the branch did not run (a builtin Object, Kernel, Module or Class method other than `to_s` and `inspect` taking no arguments, a builtin superclass's or an included builtin module's method, an `attr_*` accessor of its own class, a Struct or Data member, another `def` a `super` reaches, a superclass's method of another visibility than the def's), also in a `Class.new`, `Module.new`, `Struct.new` or `Data.define` block | refused at compile time, except a class method of a builtin Module or Class name (`def self.name` under `if c`): that is not refused, and when the branch did not run, the builtin method is not reached either, so `C.name` raises NoMethodError where CRuby answers `"C"` | when the branch does not run the call reaches that other method, which is not known at compile time. A name a superclass of the program's, an inherited reader, an included module of the program's, a `method_missing` or nothing else answers is called only when its branch ran, and that other answer otherwise (see the next row). Such a def in code that may not run (an iterator's block, a `case`, a `rescue`), several versions of such a name, and versions of more than one visibility answer as if their last version had run. So does, when nothing else answers it, a method a bare call names (`m`, with no receiver and no arguments), which CRuby answers with NameError for that call when no version ran; under an `if` or `unless` in a `Class.new`, `Module.new`, `Struct.new` or `Data.define` block, such a def is refused. So is such a def of `initialize`, and one in a module that a class includes twice, or holds behind a method of its own that reaches it through `super`. So is such a def of a name a Kernel row answers (`respond_to_missing?`), in a class without Kernel, whose call may run on a subclass that includes Kernel: Kernel's method answers there in front of the def whether its branch ran or not, which the one entry for the def does not choose by the receiver's class. So is a call on a builtin's value (a Rational, a String, an Array; a boxed value that may hold one) of such a def's name in a reopening of the builtin module the value's class includes (`module Comparable; def m = 1 if c; end` beside an Object `def m`): the entries go to the program's classes that include the module, and the builtin's value reached the other method whether the branch ran or not |
| An `attr_*` under an `if` or `unless` only the run time decides, a statement of a class or module body, whose name another version of the class's history makes with another visibility (`private attr_reader :x` in one body, `attr_reader :x if c` in a later one) | refused at compile time | the entry that picks the version by the cells is one method for every call, and a call's visibility check reads that method's visibility, not the live version's. Where every version has one visibility, the accessor is made where its statement runs: its calls, a bare call's NameError, `respond_to?`, `method_defined?` and the method lists read the cell its statement sets |
| `instance_methods` and `public_instance_methods` on a class held in a value (`k = [A, B][i]; k.instance_methods`), where the class it holds has an include or prepend on its chain that may not have run (under a condition, in a rescued `begin` or an iterator's block, or behind a part of its statement that may raise first) | raises NotImplementedError when it runs on such a class, with a compile-time warning, where its list reads methods the mixin may change, as of the load's end, before the call: the whole list does; a class's own list (`(false)`) does only where the class's own defs are not settled there. For a class whose list is settled, and for a value that is no class (nil's NoMethodError), the list is told | the class value's list answers from the compiled method table as the load ends, which would hold the mixin's methods whether or not it ran |
| `k.instance_method(:m)` on a runtime Class value where lookup can reach a builtin method | For a user-defined class, a possible builtin answer (including one exposed by `remove_method`) is refused at compile time. With `--defer-refusals`, only a lookup that reaches the builtin raises `NotImplementedError`. When the dynamic lookup selects a builtin class such as Array or Hash, it raises `NotImplementedError` at run time even without that flag. | The dynamic capture can save a compiled user definition but has no unbound body for the builtin. |
| `instance_method` of a name that only an include or prepend a class body may not run brings (under a condition, in a rescued `begin` or an iterator's block, or behind a part of its statement that may raise first), with no method of the program's behind the mixin's copy, on the class or a class below it: where a builtin's method answers behind it (`to_s`, `inspect`), or, in a program that binds an UnboundMethod held in a value that may also be of another kind (`u = (K.instance_method(:m) rescue nil); u.bind(o)`, a nullable variable, an Array's element, a method's answer), or that asks a class's ancestry that such a mixin changes (`ancestors`, `included_modules`, or the mixin's module named other than in a mixin: `K.include?(M)`, `is_a?(M)`, `M === o`) where one such mixin, of the class's chain or of any module, is one the ancestry cannot tell by a cell (one of a builtin class's reopening, one the record does not place, one outside the statement list it runs in) | refused at compile time | the method is there where the mixin ran, and the capture answers so, but a builtin's method behind the copy has no arm of its own in the capture, and `bind` and `bind_call` on an UnboundMethod held with another kind of value raise NoMethodError. An include or prepend of a class's or a module's body that may not run where its statement does (under a run-time condition, in a rescued `begin`, a loop or an iterator's block) is in the ancestry once it ran, by a cell its statement sets (`include?`, `ancestors`, `included_modules`, `is_a?`, `===`, `<`), with the modules it brings, also in the classes that mix such a module in; any other such mixin answers as if it had not run, so its ancestry stays refused here. A capture bound directly (`K.instance_method(:m).bind_call(o)`) or through a variable of UnboundMethods alone works, and so does one where a method behind the mixin's copy answers the name |
| `source_location` of a Method of a name that only an include or prepend that may not run brings (under a condition in a class body, or in a reopening that may not run), where a builtin's method answers it until the mixin runs: for a class body's mixin always (`K.new.method(:to_s)` with `include M if cond`), and for a reopening's where CRuby writes the builtin in Ruby (`tap`) | refused at compile time | the Method is the builtin's where the mixin has not run. A reopening's answers `nil` where CRuby writes the builtin in C, but CRuby gives an `<internal:...>` pair for one it writes in Ruby, whose line no fact tells. A class body's stays refused as before: its `super_method` and `inspect` would answer as a builtin's Method's do, which is not CRuby's. Its `owner` is the builtin's, and its `call`, `name` and `arity` work |
| A send whose name the run gives (`o.send(n, ...)`) that names `send`, `__send__` or `public_send`, in a program where a class's send, `__send__` or `public_send` comes from an include or prepend that may not run | `NotImplementedError` where it runs, with a compile-time warning | the run-time-name send dispatches over the names the program spells or defines, never the three sends; elsewhere it raises `NoMethodError` for them. A literal name (`o.send(:send, :class)`) answers |
| `respond_to?`, `method_defined?` and its kin, `instance_method`, `method`, `public_method` naming a method that one `def` defines under an `if` or `unless` only the run time decides (`if ENV["X"]; def m ... end; end`) where the def is a class method (`def self.m`), is in a reopened builtin class, overrides a method of a superclass or module, or the program lists an object's `private_methods` or `protected_methods` (an instance method of a program class or module, or a top-level def, otherwise answers whether its branch ran, and so do the method lists), also in a `Class.new`, `Struct.new` or `Data.define` block, or that a `define_method` defines in a `Struct.new` or `Data.define` block in code that may not run, or at the top level in code that may not run (asked off main: on another receiver, or of a class), or naming a method only the run time knows, and `instance_methods` / `methods` and their kin on a receiver whose class, or a class above it, has such a def, or in a program with one at the top level, in Object or BasicObject, or in a module (for such a top-level `define_method`, asked off main, of anything but a module or BasicObject) | refused at compile time except for supported `instance_method` captures | A literal name on a runtime `Class` receiver can be captured when the compiler proves the target or can select the active definition from the recorded versions at lookup time. This includes a `define_method` that runs between two calls to the same lookup. A `respond_to?`, of a literal name or of one only the run knows, tests whether the branch of a lone instance-method def in a reopened builtin class ran, where no other method of the program or of a builtin class can have that name and the program defines no `respond_to?` or `respond_to_missing?`. For the other operations, the method is called only when its branch ran (otherwise NoMethodError, as in CRuby), but its name answers from the start, so these would say true where CRuby says false when the branch did not run. For a method defined in code that may not run (an iterator's block, a `case`, a `rescue`) or by several versions, they answer as if a version had run. On main, a receiverless `respond_to?` of a literal name and flag, and a `defined?` of a bare call, answer whether a top-level def (of any visibility) or a `def self.m` in an expression the run may skip (`ARGV.empty? && (def m = 1)`) has run, from its version cell; in a top-level method's body, on another receiver, and where a `respond_to_missing?` or `respond_to?` of the program's answers on main, they still answer as if it had. A block that never runs defines nothing, as in CRuby: the block a call on self in a class or module body (a statement of the body, under a condition or in an expression there) hands to one of the class's own class methods (its own, an extended module's, a superclass's), where no method the program defines by that name uses its block and the program takes the name away nowhere (`class_methods do ... end` under `def class_methods(&block) = nil`). A call of a method only such a block would have defined is then a call of a method the program defines nowhere, which raises NoMethodError where it runs, as in CRuby (see [an undefined method](#an-undefined-method-raises-nomethoderror-where-it-runs)). Other blocks that never run still answer as if they had: one handed over in a loop, an iterator's block or a `begin` with `rescue` clauses, in a `class << self` body or a `Struct.new` block, on another receiver or to a top-level method, by a name a builtin runs its block by (`loop`, `each`, `tap`, `class_eval`, `define_method`), or to a method that tests its block parameter or keeps the block without calling it. A `class_eval`, `class_exec`, `module_eval` or `module_exec` with a literal block and no argument is read as the defs it holds, under the conditions around its call, as a def directly under them is |
| A call through a Method of an exception's `initialize` (`e.method(:initialize).call("m")`), and of `initialize` and `initialize_copy` of Struct, Data, Set, IO, File, Dir, Thread, Enumerator, Random, MatchData, Module and Class | raises NotImplementedError where it runs | Array's, String's and Hash's `initialize` and their copy family, a plain object's, `respond_to_missing?`, and Range's, Regexp's and Time's `initialize` (which raise as CRuby's do) answer as CRuby's; these re-run a builtin's constructor on a value already built, which the compiled builtins have no entry for |
| A `def to_ary` in a reopened builtin class (`class String`, `class Integer`) under an `if` or `unless` only the run time decides (`unless ARGV.any?; class String; def to_ary = [self, 2]; end; end`) | refused at compile time | the implicit conversions (a block's `\|x, y\|` destructuring) would not call it, answering as if the branch had not run. Define it unconditionally |
| An `include`, `prepend` or `extend` of a builtin module (`Comparable`, `Enumerable`, `Kernel`, one named by its path such as `IO::WaitReadable`) in a class or module body at a place that may not run: under an `if` or `unless` only the run time decides (`include Comparable if ARGV.empty?`), in a loop, in an iterator's block (`[].each { include Enumerable }`) or in a `begin` with `rescue` clauses, where the ancestry does not hold the module already as far as the class records tell | refused at compile time | the ancestry (`include?`, `is_a?`) and the module's methods (`==` through `<=>`, `clamp`, `map`) would answer as if it had not run, or as if it had. Include, prepend or extend it unconditionally. A prepend is refused even where the ancestry holds the module, since it puts the module's methods ahead of the class's own. In a `begin` with `rescue` clauses (or a body with them) a mixin with only defs, classes and modules before it runs whenever the body does, and is allowed. An include of Kernel in a loop, a block or a rescued `begin` is followed: the routes of a class under BasicObject read a cell its statement sets. `K.extend Enumerable` on a class outside its body is refused as any `Object#extend` is. Where the ancestry holds the module already the mixin changes nothing, so it is allowed: Kernel in a class under Object, a module a superclass includes, Enumerable in an Array or Hash subclass, and for an `extend` the singleton side (Kernel always). `include ::Kernel if c` in a class under BasicObject is refused, since Kernel is not in its ancestry. An include of a module of the program under such a condition is told by a cell its statement sets, and refused the same way where the module brings Math, Comparable or Enumerable (`module Mid; include Math; end` with `include Mid if c`) |
| A def of an Enumerable or Comparable method in a class that includes the module, where the class body may not run the def (in a block, a loop, a branch or a method body: `ARGV.each { def map = 1 }`) | where the def has not run, a call reaches the module's method, as in CRuby, except in the cases the next column lists | in those cases the call reaches the class's last def of the name, whether it has run or not. The cases are Enumerable's `lazy`, and any name in a program that reads method owners or method tables, captures, aliases, removes or undefines a method, or defines a `method_added` hook (`owner`, `instance_methods`, `method_defined?`, `method`, `alias_method`, `remove_method`). Until the def has run, the module's method stands in for it as a method of the class, which such a reader would see |
| `super` in a method of a reopened Integer, Float, Symbol, NilClass, TrueClass, FalseClass or Range that reaches Object's or Kernel's method (`class Range; def to_s = "R" + super; end`) | refused at compile time, except the forms in the next column | answered: `==`, `eql?` and `equal?` of Symbol, true, false and nil (the identity test) and `frozen?` (true, and for a Range false on a dup). Refused: `==`, `eql?` or `equal?` of a Float or Integer (CRuby reaches Comparable#== or Numeric#eql?) or of a Range, one whose own method answers other than a boolean, `is_a?` and `instance_of?`, and a name Object or Kernel answers (`to_s`, `hash`, `inspect`, `dup`). Under `--defer-refusals` such a super raises NotImplementedError where it is reached, after its arguments and its block argument run |
| The value of a class or module definition whose body ends in a statement the value cannot be taken from: a write other than a constant's (`v = class K; @x = 1; end`, `proc { module M; X \|\|= 1; end }`), a declaration (`attr_reader`, `alias`, `private`), a body with `rescue`, or a constant's write in a definition nested in another's body or standing as an argument, an operand or a `begin`'s value (`p(class K; X = 1; end)`) | refused at compile time | a definition whose value is taken answers its body's last statement, which leaves the body as a statement the class's own passes read by its shape; a constant's write as the last statement answers the constant, read after the definition (`v = class K; X = 1; end`, `proc { class K; X = 1; end }.call`), where the load walk places the definition: in a block's or a lambda's body, or as the value of a write that is a statement, through parentheses and an `if`'s or `unless`'s branches |
| An `include`, `prepend` or `extend` in a block that a call on self in a class or module body gives to a method of the program (`def self.run = yield; run { include M }`) | an `include` or `prepend` is a mixin of the class once the block has run, where the method (a class method of the class or of a superclass, one from an extended module, another class's class method called on its constant, or a top-level def) runs its block before it returns: by `yield` or by calling its `&blk`. Refused at compile time where the method hands the block on (`def self.run(&b) = wrap(&b)`) or runs it with another receiver as self (`Other.instance_exec(&b)`), and for an `extend`. A program where a `respond_to_missing?` may answer through a singleton (one a singleton class defines, or a module's when the program has an `extend` call) is not refused for a hand-on or another self: an `include` or `prepend` in the block is left out of the class there, as on master. A method that stores the block (`@blk = blk`) is left as it was: the mixin is not applied to the class the block is written in, also where the method yields to the block too or a later `@blk.call` runs it there. A call whose value is used (`p(run { include M })`) does not apply the mixin | the class's methods are fixed at compile time; a block whose run time the compiler cannot place may or may not have added the module |
| `chain`, `chunk` or `lazy` without a block on a Hash, an Array or an Enumerator whose class is not known at compile time, in a program that gives `Object` a method of the name | raises NoMethodError, or NotImplementedError for `lazy` | the compiler has no builtin form of the call for such a value there, and the method on `Object` stands behind the builtin's. Without that method the call works |
| An implicit conversion of a value of a builtin class whose conversion hook (`to_a`, `to_ary`, `to_str`, `to_hash`, `to_proc`) the program redefines in a reopening of the class, or of Object, Kernel or BasicObject, or as a top-level def: a splat (`[*5]` with `Integer#to_a`), a multiple assignment's or a block's destructuring (`a, b = 1.5`, `map { \|a, b\| }` with `Float#to_ary`), a `&` (`&s` of a variable with `Symbol#to_proc`; a literal `&:sym` calls the program's), a `**` (with `Range#to_hash`), a String's `+` (with `Integer#to_str`) and an argument the other String methods and `File.join`, `File.basename`, `Regexp.escape`, `Regexp.union`, `String.new`, `String()` or an element `Array#join` convert to a String (`s.include?(5)`, `File.join("a", :b)`), also on a boxed value where the program redefines the hook for such a class (at a `&`, for any builtin class: a boxed operand is converted through no `to_proc` of the program's, Integer's and String's included) | refused at compile time, at the conversion | the conversion would not call the program's method, answering as if it were not there. Call the hook explicitly there (`[*5.to_a]`). Defining the hook, calling it, `respond_to?`, `Kernel#String` and a `&` of a program's object through `Object#to_proc` are not refused, and neither are the pairs the conversions do call: String's `to_ary`, `to_str` and `to_proc`, Integer's and Float's `to_proc`, Array's `to_a`, `to_ary` and `to_proc`, Hash's `to_a` and `to_hash`, NilClass's `to_a` and `to_hash`. Of those, `<<` and `concat` append an Integer as its codepoint, `String()` calls a Symbol's `to_str` and `Regexp.escape` takes its name, as in CRuby, and interpolation and `format` call `to_s`. `==` and `===` with an Array or a Symbol answer right (false, as their own `==` does) and are not refused |
| Comparing a String (`==`, `!=`, `===`), or searching a String Array (`count`, `delete`, `include?`, `member?`, `index`, `find_index`, `rindex`) or a Hash's String values (`value?`, `has_value?`, `key`), with a value of a builtin class for which the program defines a public `to_str` and `==` (for a Time, `to_str` alone), or with an exception where any one exception class of the program has both | refused at compile time | CRuby's `String#==` asks such an operand for its own `==`; the compare here does not, and would answer false. Call the operand's `==` instead (`x == "a"`) |
| Comparing a number (`==`, `!=`, `===`), or searching an Integer or Float Array (`count`, `delete`, `include?`, `member?`, `index`, `find_index`, `rindex`) or a Hash's Integer or Float values (`value?`, `has_value?`, `key`), with a value of a builtin class for which the program defines `==` (an exception is asked for its own) | refused at compile time | CRuby's `Integer#==` and `Float#==` ask an operand that is no number for its own `==`; the compare here does not, and would answer false. Call the operand's `==` instead (`x == 1`) |
| An implicit conversion of an object of the program's, or of main or `Object.new`, through a `to_int`, `to_str`, `to_path`, `to_ary` or `to_proc` its class lacks but a top-level def or a reopened Object defines, in two forms: through a top-level def that reads `self`, on any object but main; and through a `to_ary` or `to_hash` of that kind where an Array or Hash method converts its argument (`a.zip(obj)`, `h.merge(obj)`, `[*obj]`, `x, y = obj`, `**obj`) | refused at compile time, at the conversion | a top-level def runs with main as its self, and those container conversions call only a method of the object's own class. Define the method in the class or in a reopened Object, or call it explicitly there. The other conversions call it: an Integer or a String argument, `File` paths, String comparisons, `Array#+` and its kin, a `&` block argument, and a boxed object in those slots |
| A class's singleton class (`Foo.singleton_class`, self in a `class << Foo` body, `class << Foo; self; end`): its superclass and ancestors (`superclass`, `ancestors`, `<`, `<=`, `include?`, `included_modules`), and its method table beyond `instance_methods(false)`, `method_defined?(:m)` and `public_method_defined?(:m)` (`instance_methods`, `instance_method`, `private_method_defined?`, ...) | refused at compile time where the receiver is seen to be one; for a singleton class held in a variable they raise NotImplementedError when they run | the singleton class is a value of its own: it prints as `#<Class:Foo>`, its `name` is nil, it is equal only to itself and is a Hash key of its own, `singleton_class?` is true, and `new` raises TypeError as in CRuby. Its ancestry (`#<Class:Foo>`, `#<Class:Object>`, ..., `Class`, `Module`, ...) is not modeled. The singleton class of an object other than a class (`obj.singleton_class`), and that of a singleton class, are still refused |
| `Module.nesting` in a `class << x` body, or under a `class` or `module` whose path starts with an expression (`class foo::Bar`) | refused at compile time | the nesting is lexical and Spinel reads it from the source: each enclosing `class` or `module` by its full path. A singleton class's entry (`#<Class:Foo>`) is not modeled, and an expression's class is not known there |
| An instance variable of a Time (`@x = v` in a method added to Time, `t.instance_variable_set(:@x, v)`) | not supported: `@x = v` in a method added to Time makes the C compile fail (`'sp_Time' has no member named 'iv_x'`), and `instance_variable_set` / `instance_variable_get` on a Time are refused at compile time | a Time is copied by value, so it has no one identity for the variable to live on. A String, an Array, a Hash, a Random, a Proc, an exception and a class value keep their instance variables, in a table keyed by the object (as CRuby's); a String's is keyed by the String object, and its `dup` and `clone` copy them; a class value's own class-level slots stay where its class methods read them, and its `instance_variables` lists those only its class methods wrote after the reflective sets. An Integer, a Float, a Symbol, nil, true, false and a Range read nil and raise FrozenError on a write, as in CRuby. An ivar of a builtin value as a multiple-assignment target (`@a, @b = x, y` in an Array method) is refused: assign each on its own |
| A subclass of a builtin value class: `class Pattern < Regexp`, and likewise Proc, Method, UnboundMethod, Integer, Float, Symbol, Rational, Complex, NilClass, TrueClass, FalseClass, MatchData, Random, Enumerator, IO, File, Dir, Thread, Fiber, Mutex, ConditionVariable, BasicSocket, IPSocket, TCPSocket, TCPServer, UDPSocket, UNIXSocket, UNIXServer, Socket (these eight in a program that requires "socket"), or a class a package binds to C that does not declare `native_subclass` | refused at compile time, naming the class | the subclass would be built as a plain object: none of the parent's methods reach it, its constructor takes none of the parent's arguments, and `p`, `to_s`, `==` and `respond_to?` answer as for an Object. Supporting it needs an instance that IS a Regexp (Integer, ...) with the subclass's methods dispatched on it, as an Array, a Hash, a String, a Time or a Range subclass's is (below); until then, keep the value in an instance variable of a class of your own. A subclass of Object, BasicObject, an exception, Struct / Data, Numeric, or a package class written in Ruby (Set, Date, BigDecimal) works, as does a class of the program's own that shares a builtin's name under a namespace (`Jobs::Queue`). So does a subclass of StringIO, whose instance is a StringIO with its own instance variables after it: StringIO's methods reach it, `super` in its methods reaches StringIO's, and its initialize must call `super` (one that does not is refused, where CRuby raises IOError on the first use). Its `dup` and `clone` answer an instance of the subclass with its instance variables, sharing the String, position, line number and encoding with the receiver, as StringIO's do (a frozen StringIO has no copy: FrozenError, as in CRuby). The `dup` or `clone` of a StringIO that has singleton methods (`def io.m`) is refused at compile time, naming the form. A subclass's `initialize_dup`, `initialize_clone` and `initialize_copy` run on the copy when each takes one parameter (`initialize_clone` may also take `freeze:` with a default of `nil`, `true` or `false`; an instance variable the program never writes counts as `nil`) and calls `super` as its first statement, passing that parameter on. The `dup` or `clone` of a receiver typed as the subclass is refused where a hook has another shape, where `clone` of a subclass with a copy hook is given `freeze:`, where a hook has a second `super` or a block on its `super`, where a subclass of the receiver's class has another hook, where a parent's `initialize_dup` or `initialize_clone` stands above a child's `initialize_copy`, or a copy hook from a module stands beside another copy hook, and at a `super` to `dup` or `clone` in a subclass that has a hook. Where the copied value is boxed (read out of a mixed Array, say) the program compiles and the copy is made as it was before: a hook of another shape may not act as CRuby's does. A boxed frozen StringIO is copied, where CRuby raises FrozenError. These checks are the compiler's: Fluxpinel does not raise for a StringIO subclass used before `super`. So does a subclass of StringScanner, in the same way (its initialize must call `super` too; CRuby raises ArgumentError on the first use of one that does not), and its `dup` and `clone` answer an instance of the subclass with its instance variables |
| A subclass of Queue or SizedQueue (`class Jobs < Queue`, `Thread::Queue`, `Class.new(Queue)`) | supported, except the shapes in the next column, which are refused at compile time | its instance holds a plain queue, and the methods of builtins/queue.rb pass each call on to it, so `super`, a timeout, `close` and a waiting thread work as on a Queue; a plain Queue is unchanged. Refused: a program that also reopens Queue or SizedQueue, `Queue.instance_method(:push).bind(sub)`, and a superclass constant assigned from an `if` or a call. Differences: `methods` leaves out `marshal_dump`, `Marshal.dump` raises TypeError with another message, and a subclass's own `initialize_copy` does not make `dup` work |
| `Numeric.new`, an instance of Numeric itself (not of a subclass) | NoMethodError at run time, "undefined method 'new' for class Numeric" | Numeric has no object of its own here: an Integer or a Float is a machine number, and the methods Numeric defines reach a subclass of the program (`class Money < Numeric`, `Class.new(Numeric)`) from builtins/numeric.rb. An instance of Numeric itself, which can do nothing but answer those methods, is left out; define a subclass instead |
| A subclass of Array (`class Page < Array`, `::Array`, `Class.new(Array) do ... end`) | supported, except the shapes in the next column, which are refused at compile time | its instance IS its Array: the struct starts with the Array, so Array's methods run on it, a boxed one is an Array to the runtime, and its class is read back off its own GC scan function. Refused: `Class.new(Array)` without a block (no class of the program's own stands for it; write `class Name < Array`), and a bare `super` into one of Array's methods from a method with keyword or `**` parameters, where the method's own parameters list no keyword (`push`; pass the arguments explicitly), or from a `(...)` method whose calls pass different positional counts. `Marshal.dump` writes an instance as CRuby does (`C` with the class, the elements, and its ivars under `I`), and `Marshal.load` reads that back as an instance of the class, whether Spinel or CRuby wrote it |
| A subclass of Hash (`class Registry < Hash`, `Class.new(Hash) do ... end`) | supported, except the shapes in the next column, which are refused at compile time | its instance IS its Hash, as an Array subclass's is its Array: Hash's methods run on it (`merge`, `compact`, `dup` and `clone` answer an instance of the class, `select`, `slice`, `to_h` a plain Hash, as in CRuby), `super` in `initialize` takes Hash.new's default and default block, and a reopen of `Hash` beside it (activesupport's core extensions) gives it the reopen's methods. An `alias_method` of one of Hash's methods ahead of the class's own definition (`alias_method :regular_writer, :[]=`) keeps naming Hash's, in an Array subclass too. Refused: `Class.new(Hash)` without a block, and a bare `super` into one of Hash's methods from a method with keyword or `**` parameters, where the method's own parameters list no keyword (`merge`), or from a `(...)` method whose calls pass different positional counts |
| A subclass of String (`class Name < String`, `Class.new(String) do ... end`) | supported, except the shapes in the next column, which are refused at compile time | its instance IS its String: the struct starts with a String handle, so String's methods run on it (the ones that change it, `<<`, `replace`, `upcase!`, `[]=` and the like, in place on the instance; the others on a copy of its bytes, answering a plain String as CRuby does), it is a String wherever one is wanted (`==`, interpolation, `puts`, a String argument), `super` in `initialize` is String.new's, and `dup` and `clone` keep its ivars and, for clone, its frozen state. A boxed one is a String to the runtime, its class read back off its own GC scan function. Refused: `Class.new(String)` without a block, and a bare `super` into one of String's methods from a method with keyword or `**` parameters, where the method's own parameters list no keyword, or from a `(...)` method whose calls pass different positional counts |
| A subclass of Time (`class TimeWithOffset < Time`) | supported. Time's makers (`at`, `now`, `utc`, `gm`, `local`, `mktime`) on a Class value work when it is held in a local, a parameter or an instance variable and no class of the program defines that class method: the value, Time or one of its subclasses, makes its own Time, and any other class value raises NoMethodError, as in CRuby. On another receiver form (a call's answer, a constant path through a value) they are refused, as Time's own are | its instance IS its Time: the struct starts with the Time value, so Time's methods run on it (`utc`, `gmtime` and `localtime` change it in place and answer it, raising FrozenError on a frozen one unless nothing changes, with or without a zone argument; `getutc` and `getlocal` answer a fresh instance of its runtime class without its ivars; the arithmetic and rounding answer a plain Time, as CRuby does), it is a Time wherever one is wanted (`==`, `<=>`, a Time argument), and `super` in `initialize` is Time.new's. `X.at(...)`, `X.now`, `X.utc(...)`, `X.gm(...)`, `X.local(...)` and `X.mktime(...)` make an instance of X. A boxed one is a Time to the runtime, its class read back off its own GC scan function, so its own methods, a `to_s` or `inspect` override included, still run on it |
| A subclass of Range (`class Span < Range`, `Class.new(Range) do ... end`), and `Range.allocate` | supported, except the shapes in the next column | its instance IS its Range: the struct starts with the Range, of the kind its ends make (Integers, Floats, Strings, Times or objects of the program's), so Range's and Enumerable's methods run on it (the iterations with a block and `freeze` answer the instance; the others answer what Range's do), it is a Range wherever one is wanted (`==`, `eql?`, a Hash key, `when`, `for`, `*r`, `a[r]`, `rand(r)`), `super` in `initialize` is Range.new's, and `new`, `dup` and `clone` make an instance that is not frozen, as in CRuby. A boxed one is a Range to the runtime, its class read back off its own GC scan function, so its own methods, a `to_s` or `inspect` override included, still run on it, and a method a reopening of Range adds runs on it with self the instance. `Range#initialize` called by name (`r.send(:initialize, 1, 5)`) gives an instance, or the Range `Range.allocate` made, its ends, and raises CRuby's NameError on a second call and its FrozenError on a frozen Range. `Marshal.dump` writes an instance as CRuby does (an `o` record of the class with the three ends, and its ivars under `I`), and `Marshal.load` reads that back. Refused at compile time: `Class.new(Range)` without a block. `lazy` on an instance raises NoMethodError (use `each_entry.lazy` or the Range in an instance variable). Raising NotImplementedError when it runs: ends that are not Integers given by `initialize` to a Range that some value already held without ends (`r = Range.allocate; r.send(:initialize, "a", "c")`, or an `initialize` that passes self to a builtin before its `super("a", "c")`): a boxed Range says its kind where it is boxed, and one without ends says an Integer Range. |
| Singleton methods (`def obj.m`, `class << obj; def m; end; end`, `obj.define_singleton_method(:m) { }`, `obj.extend(Mod)`) on a receiver whose creation site is **not** visible | unsupported | a class made by `k = Class.new(Base)` takes them, and the `instance_eval` or `class_eval` of such definitions, where they are the statements right after it (only the like for another such class between); they DO work on an object when the receiver is a constant, a local, or an instance variable read in a class's instance method or at the top level, whose only write is `<UserClass>.new(...)` or `Object.new` (any other write counts: an `\|\|=`, a multiple assignment, `rescue => o`, and for an instance variable a write of that name in a class of the same hierarchy or in a module, an `attr_writer` or an `instance_variable_set`): the object gets a synthesized anonymous subclass carrying the methods, which is the AOT form of CRuby's hidden singleton class, and it still answers as its class (`class`, `instance_of?`, `inspect`). A method that an object's own method gives it (`def self.m`, `class << self; def m; end; end` or `define_singleton_method(:m) { }` in an instance method written in a `class` of the program, under no builtin class, Struct or exception) is that object's from where the statement runs, and until then a method the class has under the name answers. It is left out where another such statement in the class, or in one above or below it, defines the name, where every object has a method of the name, where a method of the name in those classes takes other parameters or is an alias, where a builtin module the program mixes in or `Kernel` has the name, where the name ends in `=`, where a `class << self` gives the name in an `attr_*` too, where the method calls `super`, uses a class variable or itself gives an object methods, and where a `define_singleton_method` block uses a local of the method around it: those are refused, or raise as the row of `define_singleton_method` in a method body says. An `Object.new`'s subclass stands on an empty class that answers as Object; its `extend` stays refused, and so does an `Object.new` in a program whose reopened Object or BasicObject defines `initialize`. What is left out is a receiver spinel cannot trace to one `.new` (a method parameter, `r = self.r`, a factory return, a call on the `new` such as `Object.new.freeze`, a loop, a conditional), and one whose class has no subclassable layout: `BasicObject.new` (except for a direct `def obj.m` when the program leaves BasicObject closed), a builtin (String, Array), a Struct or Data, an exception. Those are refused at compile time, naming the Ruby line, as is a `def` whose receiver is an expression (`def (h[1]).m`), a constant that may hold an object (anything but a class's own constant or `Class.new`, `Module.new`, `Struct.new` or `Data.define`, and also `ENV` and `STDOUT`), or `self` inside an instance method of a reopened builtin (`class String; def tag!; def self.size`): no call on the object would reach the method, so it would answer as the object does without it (`str == other` with String's own `==`). On a traced receiver the methods start where the first `def` on the object runs (also in a class body or as a value): before it, a call raises NoMethodError, an override of `inspect`, `to_s`, `==`, `!=`, `===`, `eql?`, `equal?`, `hash`, `frozen?`, `nil?` or `!` answers as Object's own (or raises NoMethodError when the class gets that method from Comparable, a Struct, an exception or a builtin superclass without a supported fallback as described below), and `respond_to?`, `methods` and `singleton_methods` leave them out. A `dup` answers the same way and copies the instance variables; a `def` on a frozen object raises FrozenError (`can't modify frozen Object: #<Object:0x...>`) and `Marshal.dump` raises TypeError (singleton can't be dumped), as in CRuby. An override of another method every object has (`instance_of?`, `send`), or of one above whose answer has another type (a `frozen?` that does not answer true or false, a `to_s` that answers nil), answers from the object's creation instead. `define_singleton_method` takes a Symbol or String name and a block that uses none of the surrounding locals and does not yield; a `class << obj` body takes `def`, `private def`, `protected def`, a bare `public` and `include M` (as `obj.extend(M)`, where the `class << obj` is a statement of the program itself, ahead of the object's first use, M is linked onto the object once, and M has no `self.included` or `self.append_features`); `C.new(...).extend(M)` extends the new object wherever the call stands, where C is a class of the program. `obj.extend(M)` runs M's `self.extended` after it; in an `extend` of more than one module a hook is refused, as is an `extend` of the object in the hook's own body. Still differing: a singleton method's `Method` object renders and reports its owner as the class (`#<Method: Object#m()>`, `owner == Object`) where CRuby names the object, in a program that reopens Object, the reopening's methods are missing from `respond_to?`, `method` and `to_s` on such an object, as they are on any user class's instance, a `dup`'s `inspect` leaves out the instance variables only the singleton methods set, once one `def` or `extend` on an object has run, the methods its later `def`s add already answer (also one whose `def` raised FrozenError), and a module an `extend` adds after a `def` of the same name answers ahead of that `def`, where CRuby keeps the object's own method first. A `class << x` statement of a local, in a method that only a `send` of a computed name can call (or a host, with `--ext-class`), builds with a warning and raises NotImplementedError where it runs. So does a `define_singleton_method` on self in the eval block of a value, not of a class the program names (`k = Class.new(Base); k.instance_eval { define_singleton_method(:m) { }; 1 }`) |
| Copying a traced object of a String, Array, Hash, Range or Time subclass | `dup` drops singleton methods and copies the instance variables. `clone` keeps the methods, including with `freeze: false`. | A `dup` can fall back to the inherited builtin (including `==`, `size` or `Time#year`) when the compiler can lower the corresponding `super`. An override that takes a block still runs on the copy, except for `tap`, `then`, `yield_self`, `instance_eval` and `instance_exec`, which raise `NoMethodError` there. Other overrides of a builtin that accepts a block (such as `count`, `sum`, `split`, `uniq` or `sort`), or that need keyword forwarding or change the argument list, can still raise `NoMethodError` on the copy, even beside a supported override. An optional parameter works when every direct or literal `send` call of that name passes the same plain argument count accepted by the builtin (or when no explicit call is written, for a fixed-arity builtin matching the required count), any omitted default is a literal, and no dynamic `send` or `method`-object maker names the method (an unrelated call with a different count disables this fallback). |
| `class << self` in an instance method (`def scan; class << self; attr_accessor :pos; private :pos; end; ...`) | accessors only | a body of `attr_*` calls and `private` / `protected` / `public` with literal names gives them to the object that runs it, as CRuby does: other objects of the class answer as before, `clone` copies them and `dup` does not. Elsewhere (a class under a builtin, a Struct or an exception, a module's method, a name of Object's or Kernel's other than `hash`, `to_s` and `inspect`, a program's 33rd such statement) an accessor whose name the object answers already, by a method of the program, its `method_missing`, a Struct member or a method of its Array, Hash, String or exception parent, gives the object that ran the statement its own answer; one whose name nothing answers raises NoMethodError. A `clone` keeps it, and a `dup` does not. **A private or protected accessor of such an object also answers a call with a receiver** (`obj.pos`), where CRuby raises NoMethodError. **The older answer is still returned, which is wrong**, for a `clone` of a StringIO or StringScanner subclass's object, or of one whose `initialize_clone` takes more than the original and `freeze:`; for a private accessor that `method_missing` answers; where the program aliases the method; and, over a builtin's method, where the program calls the name with arguments or a block (`first(2)`), asks for method lists or Method objects, or the method is one of Struct's or Object's own (`display`, `methods`) or `hash`, `to_h`, `to_i`, `exception` or `full_message`. A `def` in the body is refused at compile time. |
| `obj.extend(Mod)` where obj is a Hash or an Array | supported where every call on the object can be followed; otherwise refused at compile time, naming the place it is lost | the object keeps its class and gets a mark (an entry in the runtime's side table of builtin values, dropped with the object), and each call it can reach asks for the mark: `h.foo` runs Mod's `foo` on an extended Hash and Hash's own on any other, `super` in it is the builtin's, `is_a?(Mod)`, `Mod === h` and `respond_to?` answer for the module, `method_missing` takes the names left over, and `dup` answers a plain one, as in CRuby. The object is followed from each literal, `Hash.new` or `Array.new` the receiver can hold through locals, instance variables, constants, arguments and return values. Refused: an object that goes into an Array, a Hash, a Struct, a block or a `yield`, a global or class variable, a `Method`, an Enumerator or a splat, or that a `send`, `instance_variable_get` or `eval` of a name known only at run time may read; a second module on the same object (`extend A, B` too); a call with a block of a method whose `super` would take it; a call whose keyword or splat arguments may themselves extend the receiver; a Mod with anything but plain method definitions and constants in its body (an `include`, an `attr_reader`, `private`, a hook such as `extended`), or opened twice; and a method of Mod a builtin would call where the program does not name it (`inspect` under `p`, `to_s` in an interpolation, `each` under `map`). A receiver that is a parameter is refused as in the row above. A receiver that turns out to be nil at run time raises NotImplementedError (CRuby extends nil itself); `h&.extend(Mod)` skips it. Differences: a backtrace names a method of Mod by an internal name, and the NoMethodError for a name neither has says "an instance of Hash", where CRuby says `#<Hash:0x...>`. |
| Singleton definitions (`def Queue.helper`, `class << Queue`) reopening a builtin whose class body is unsupported | refused at compile time | the same reopening limits apply to reachable singleton methods, including Queue, SizedQueue, Mutex, ConditionVariable and Encoding. An unreachable singleton method is ignored; class-body reopenings remain refused. |
| `alias` of an Object / Kernel instance method in a program class that later gets the method itself (`alias old_to_s to_s; def to_s = ...`, a module it includes after the alias, or an ancestor reopened after it) | refused at compile time, except for `dup` and `clone`, for a Kernel function (`alias old puts; def puts(*a) = old(*a)`) and `respond_to?`, and for `inspect`, `to_s`, `==` and `eql?` in a Struct or Data class | the alias keeps the builtin, and a call through it has to run the builtin on a program object past the class's own method, which the emitter serves for `dup` and `clone`, and in a Struct or Data class for the methods it answers from the members. Without the later definition, an alias of `dup`, `clone`, `to_s`, `inspect`, `hash`, `==`, `!=`, `eql?`, `equal?`, `freeze`, `frozen?`, `object_id`, `is_a?`, `kind_of?`, `instance_of?`, `itself` or `respond_to?` calls the builtin (respond_to? answers the alias's name too); an alias of a method an ancestor or an included module defines before the alias names that method. The alias of a Kernel function is refused where Kernel's singleton has one of the program's too (`def Kernel.puts`), and that of `gets`, `readline` and `readlines` where the program reads `$_` |
| `alias` / `alias_method` that rebinds a builtin singleton method an alias captured, other than `Time.at` or by a wrapper whose parameters are all required ones | raises NotImplementedError where the statement runs | `Time.at` takes what a wrapper forwards (`*args`, keywords, a block), as Active Support wraps it. Another builtin class method can be rebound where the wrapper's parameters are all required ones (not `Struct.new` or `Process.clock_gettime`). Another wrapper, and a binding beside a visibility call on the saved name (or one whose name the run computes), raise NotImplementedError and bind nothing. Such a binding is refused instead where another statement binds, removes or undefines the name (a restore, a wrapper of the wrapper, an `extend`). A wrapped `new` is refused at compile time, since a class held as a value would run the builtin's. So are such a rebinding where a later statement, or one in a method or block body, binds, removes or undefines the name, and a capture of a `Kernel` module function a later `def` replaces. An alias of a user singleton method already defined remains supported. |
| A bare call of a Kernel function's name in a method the program adds to a core class or module (`module Comparable; def m = p(2)`), where one core class of its receivers' aliases that name to a builtin method (`class Numeric; alias p div`) and another definition names it too (`class Integer; def p`) | refused at compile time | which of them answers depends on the receiver's class; either one alone is called |
| Such a call of a Kernel function that reads the frame it is called in (`block_given?`, `binding`, `proc`, `lambda`), where the program may run it ahead of another core class's definition of the name (`class Integer; def given = block_given?; end; 1.given { }; class Numeric; def block_given? = 5; end`) | refused at compile time | the function answers until the definition has run, and these have no second spelling for that call; the others (`p`, `format`, `rand`, `loop`) switch at the definition |
| A call of a singleton alias of a builtin's class method through a value that holds the class (`k.root(25)`), of a name two builtin classes alias, made before the alias statement has run | answers the alias | a call that names the class (`Integer.root(25)`, or a bare or `self.` call in one of its class methods), and one on a variable, an attribute or a call's value that holds the class (`def via(k) = k.root(25)`), asks at run time whether the alias statement has run and raises NoMethodError until it has, as CRuby does: from a method body, a block, a lambda or a proc written ahead of the alias, on the alias's line, or beside an alias in a loop or under a condition. A call on an earlier line of the top level or of a class body raises NoMethodError outright. A receiver the compiler only finds to be the class while typing the call is renamed without that test. An alias in a user class is bound for the whole program in the same way: a method body that calls it before the alias statement runs answers where CRuby raises. |
| An instance `alias` in a module (`alias copied original`) that a class `extend`s, where the class defines that method as its own class method (`def self.original`), and it is not plain what the alias names: the module or the class defines the method more than once, the module defines it after the alias, the alias is not public, its name is also given by another module or written elsewhere as a definer's argument (`attr_reader`, `alias_method`, `class << self; alias`), a definer is given a name the compiler cannot read where it may reach the class, the `extend` may not have run (`extend M if c`, a later reopening, a method body), a superclass already has the module, the class extends the module again in a subclass, the method calls `super` and another module of the class has the name, or it takes a block and the alias may be called on a value | refused at compile time | the alias keeps the module's body, which the compiler binds only in the plain case |
| `extend Comparable` on a class or module, for its class side (`class V; extend Comparable; def self.<=>(o) ...; end`, then `V.between?(a, b)`, `V < W` by the class's own `<=>`, `V.clamp(a, b)`) | refused at compile time | Comparable's methods are builtin rows of an instance's `<=>`; the class side has no copy of them. `extend Enumerable` with a class-side `each` works. Define the comparison methods the program calls as class methods (`def self.between?(a, b) = (self <=> a) >= 0 && (self <=> b) <= 0`) |
| A `class << self` `alias` / `alias_method` of an inherited class method whose `super` reaches a module the class extends, behind a later def of the name in the class (`class A; extend Base; def self.m = [:a, *super]; end`, `class B < A; class << self; alias n m; end; end`, then `def self.m` again in A) | refused at compile time | the alias keeps the body in effect where it appears, and the super of that body starts at the extended module's copy, which a later def of the name replaces. An alias of the extended module's own method, whose super reaches another extended module, works |
| An `alias` / `alias_method` of an inherited method (instance or `class << self`) that an ancestor defines again after the alias, where the load record places no version of the original: a `define_method` whose name is computed (`[:m, :o].each { \|nm\| define_method(nm) { nm } }`) | refused at compile time | the alias keeps the ancestor's body in effect where it appears, and the alias is bound by name here, so the later body would take its place. An original the record places (a `def`, a `define_method` or `define_singleton_method` with a literal name, one of a module the parent extends) is a method of the aliasing class made of it, and works |
| `alias` / `alias_method` inside a method body (`def self.setup; alias_method :b, :a; end`, `def install; alias alt orig; end`) | literal names on a fixed class when the alias copies a known user method. An installer can copy a redefined method to a fresh name when the source has one owner and plain definitions with the same visibility. Each run copies the definition then in effect. A `Method` or `UnboundMethod` captured by a literal name keeps that definition across later installations | refused if the target is a builtin, an `attr_*`, absent or subject to an unresolved change of visibility or lookup order. If different bodies can be copied, the result of the alias statement must be unused and the source must fit the version entry limit. The compiler must rule out copying the destination to another alias or capturing it indirectly. A computed send or block argument elsewhere can prevent that proof Refused too where the program runs that body through a send of its name (`C.send(:setup)`) or through an alias of the class method. |
| `alias_method` with a literal new name and an old name only the run gives (`alias_method :head, name`, `alias_method :head, [:first, 2][0]`), in a class body, a `class_eval` block, or on a receiver (`base.alias_method :head, name` in an included hook) | the new method is defined where the statement runs, and calling it raises NotImplementedError | which method the alias copies is known only at run time, and the copy is a body the compiler would have to have compiled under that name |
| A call with a splat argument of an alias of `slice` or `[]` in an Array or String subclass (`alias_method :sl, :slice`, then `x.sl(*args)`) on a receiver that may be of more than one class | a splat of two raises ArgumentError where CRuby slices, and on an Array subclass holding values of several classes the program does not build | the count `slice` takes depends on the receiver's class, so the alias's forwarder hands the splat on whole. A receiver known to be the one class spreads it, as do the aliases of the other builtin methods on any receiver |
| A call with a `**` operand of an alias of an Array, Hash or String subclass's builtin method (`alias_method :s, :sum`, then `r.s(**kw)`; `alias_method :ls, :lines`, then `s.ls(**kw)`) | supported | into a builtin whose row takes no keywords the hash is nothing when it is empty or nil and one more argument when it is not, as CRuby passes it, on a receiver of the one class and of several (a sibling class's own method keeps the `**`); into a row that reads keywords (`lines(chomp:)`) it is the builtin's own call. One that a late change of the receiver's class leaves unlowered is refused at compile time. |
| A call of such an alias on a receiver that may be an instance of a class below the aliasing class that defines the builtin's name itself (`class Q < Params; def fetch(k) = ...; end`) | refused at compile time | the dispatch arm re-emits the call as the builtin's, and the dispatch has the subclass's own method of that name. A receiver known to be the one class works |
| `super` from a singleton override to an inherited builtin singleton method, such as `File.read` or `File.open` reaching `IO`, or `Kernel.puts` reaching the Kernel instance method through Object | refused at compile time | this dispatch has no compiled user method to call. A `super` that resolves to a user singleton method remains supported; a method with no superclass implementation still raises `NoMethodError`. |
| `super` from a class method named `instance_methods`, `public_instance_methods`, `private_instance_methods` or `protected_instance_methods` into the builtin, for a class whose own list holds a method the run redefines (a reopening's second `def`), or with the inherited list of a class whose chain holds a builtin class such as an exception | refused at compile time | the list is made ahead of time for each class the method may run on, which neither knows. Any other such `super` answers the builtin's list of the receiving class (a subclass's too) as an Array the method's body uses, with the argument the run gives; so does `included_modules`'s. |
| A bare `super` into `Module#include?` from a class or module method that takes `(...)`, where a call of that name passes keywords (`def self.include?(...) = super`, then `M.include?(k: Kernel)`) | refused at compile time | the method's parameters hold each keyword's value, where `include?` is handed the one Hash the keywords make; a call that passes the module alone works |
| A `super` list that forwards `...` after a parameter, as `super(m, ...)`, into a builtin's `respond_to?`, `is_a?` or `instance_of?` from an instance method, or any such list, `super(...)` among them, into `include?`, `superclass`, `subclasses` or `ancestors` from a class or module method | refused at compile time | the list forwarded is the method's, which these arms do not read; a bare `super` passes the same arguments and works, except into `include?` where a call passes keywords (the row above) |
| `super` from a `!=` into one that the program gives a builtin class or module above the class, where the class's lookup does not find it. Past a builtin superclass (a String, Array, Hash, Range or Time subclass): Comparable's or Enumerable's, its own or a mixed-in module's (`module Comparable; def !=(o) = ...; end`, then `class K < String; def !=(o) = super; end`); a module's that BasicObject prepends, or that Kernel takes other than by a plain `include M` or `prepend M` (by a path, through another module); and, from a class below another one of the program's (`class B < String; end`, `class K < B`) or from a singleton method, Object's, BasicObject's and a module's that Object or Kernel takes plainly too. In any class: a module's that comes in under a condition and that the class holds no copy of (`module Comparable; include M if c; end`, then `class K; include Comparable; end`; one that Kernel takes so), or that Kernel prepends by a path or through another module | refused at compile time | BasicObject's own `!=` would answer in its place. One from a class or module of the program's own is found, and so are Object's, Kernel's and BasicObject's own from a class directly below the builtin (from the others, Kernel's raises NoMethodError) |
| `Object#singleton_class` as an OBJECT (and `Class#attached_object`) | unsupported | the singleton class above is synthesized, not reified: there is no runtime class object to hand back. `class << obj` as a *definition* form works -- see the row above. `singleton_class.prepend(Mod)` / `singleton_class.include(Mod)` as a statement of a class or module body (activesupport's const_missing hook on Enumerable) is read as `extend Mod`, the precedence between Mod and the class's own singleton methods aside; so is `X.singleton_class.prepend(Mod)` as a statement of the program (X a class or module the program declares, or Process, Kernel, Math, GC, Signal or Warning, whose reopening takes Mod's methods as its own), and from a method the file calls as it loads (sqlite3's `ForkSafety.hook!` prepends its `_fork` hook onto `::Process`), where the mixin is hoisted to the program's start as a define_method in a method body is. `prepend Mod` / `include Mod` in a top-level `class << K` (K a class or module the program declares) is K's own `class << self` mixin; in any other `class << x`, or on any other builtin's singleton class, it is refused. Likewise a declaration told to a class's singleton class -- `attr_*`, `define_method`, `alias_method`, the same through `send` / `public_send`, or a `class_eval` block that reads no outer local -- is a `class << X` body when it is a statement of the program's or a class or module body and the receiver is a constant or self (`Foo.singleton_class.attr_accessor :a`), and so is an attr_* call of Symbols whose value an assignment statement keeps (`names = singleton_class.attr_accessor :a, :b` declares them and assigns `[:a, :a=, :b, :b=]`); in a method, under a condition, or on a value, it stays refused |
| `attr_accessor(*NAMES)` (and `attr_reader` / `attr_writer` / `attr`) with a splat | supported when `NAMES` is an Array literal of Symbols or Strings (frozen or not) written once in the same class or module body ahead of the call and never changed, as a constant or as a local that no statement between the write and the call names; the call may be `singleton_class.attr_accessor(*NAMES)` or stand in the body's `class << self`; a class method the compiler runs with a class body's call (the next row) may hand on the names it is given, `def self.fields(*names) = attr_reader(*names)`; any other splat is refused at compile time | the attributes an attr call declares are fixed at compile time, so its names have to be readable there |
| `attr_accessor name` (and `attr_reader` / `attr_writer` / `attr`) with a name that is not a literal Symbol or String (a block's variable, a parameter, a local, a constant) | a class body's `[:a, "b"].each { \|v\| attr_accessor v }` over an Array literal of Symbols or Strings declares each name; a class body's loop over such a table, or over a table of tuples (as the `define_method` row above describes it), whose block calls `attr_*` or a method the program defines on a class or a module (`TABLE.each { \|name, type, opts\| config_param(name, type, **opts) }`) is one copy of the block per entry, the variables read as the entry's literals and `**opts` of a Hash literal written as its keywords, each call then taken as written there; a class method the compiler runs with the call's values (`def self.idb(name) = attr_accessor(name)`, called as `idb :user` in a class body) declares the name it is given, and so does a loop of such a method over an Array it knows (`names.each { \|name\| attr_accessor name }` with `*names` from the call, ActionCable's `identified_by`, or `each_with_index`), up to 64 elements and a block of `attr_*` and `define_method` calls only (a program that calls `define_method` by a computed name in a method, or an `attr_*` with a local, a call or an interpolation for its name, may have locals and conditions there too, `unless method_defined?(name)` among them). The list may be worked out first, by methods the program leaves as they are: `map`, `flat_map`, `filter_map`, `select` or `reject` with `&:name` or a block of one expression, `flatten`, `uniq`, `compact`, `sort`, `zip`, `+`, `-`, `&`, the in-place `map!`, `uniq!` and their kin, `first, *rest = names`, and a Hash's `merge`, `except` and `fetch` with a default; `names.each(&method(:attr_accessor))` and `for name in names` are such a loop too, the `for` where nothing outside it names its variable, no block that runs later (a `define_method`'s) reads it and its body writes no local; any other `for`, a `while`, and a list worked out by any other method, are still refused. The method's parameters are filled as CRuby fills them: required, optional, `*rest`, keywords, a `**kwargs` Hash of the keywords left over (so `attr_accessor(name) unless kwargs[:skip_accessor]` decides at compile time, and `kwargs[:default]`, `kwargs.fetch`, `kwargs.key?` answer), and a `&block` of nil where the call passes no block. Where the call passes a block literal (`config_param :mode do \|v\| v.to_i(8) end`), a statement left as written that passes the method's `&block` on (once, not inside a block of the method's) passes that block, which runs with the class as self; a block that reads a local of the class body (a `def` on one included) or breaks out of the call, a method that passes its block on twice, asks `block_given?` or yields, or reads the `&block` parameter any other way, leaves the call as written. Such a statement may run the block, so the method reads none of the class's instance variables as known after it. A constant the guard reads answers too (`RESERVED.include?(name.to_s)`, fluentd's `Fluent::Config::Element::RESERVED_PARAMETERS`) when it is written once, before the call, as a literal Array, Hash, Symbol, String or Integer, or as a read-only method's answer on such a constant (`RESERVED_PARAMETERS_COMPAT.keys`, `%w[a b].freeze`), by core methods the program leaves as they are (not with its own `Hash#keys`), and every other use of it that may run before the call is the receiver of a read-only method (one whose answer is the object itself -- `each`, `freeze`, `lazy`, a String's `to_s` -- only as a statement whose value is dropped), none of them one the program defines again on the value's class (`def size; self << ..`); a read-only method whose answer holds elements (`first`, `each`, `map`) is such a use only when the elements are ones the program cannot change (Symbols, Integers, frozen Strings: `RESERVED = [[:safe]]` with a prior `RESERVED.each { }` declines). The constant's writes are counted by leaf name, so a write of another `A::RESERVED` anywhere leaves a guard reading `RESERVED` undecided, and so does a non-literal `const_set` or a `class_eval` / `module_eval` of a String anywhere in the program; an `eval` or `instance_eval` of a String does not, as it is refused where a call may run it; a run the guard leaves defining nothing is still expanded, so a reserved name defines no accessor, as in CRuby. `freeze` of an Array or Hash in the method's body stays a statement of the run time, and an argument frozen at the call (`f [:a].freeze`) is written frozen where the call's statements write it anew. A statement of the method the compiler does not follow -- a write of the class's instance variable (`@defaults \|\|= {}`, `@defaults[name] = kwargs[:default]`, fluentd's `config_param`), a call on another receiver, which may read self's name (`self.name`, `to_s`, `inspect`, Module's) -- runs as written where the call stands (a call on a value whose classes hold no Class object answering the call's name, as an object kept in an instance variable, or in a Hash by the class's name, fluentd's `configure_proxy(self.name).config_param(...)`, reaches that object's method, never a macro of the same name, so the macro's own body is not taken to run later), and a `**kwargs` or `*names` it reads is a local written there once (so a change of the object there, `parts << "x"`, is the run time's, and the compiler decides nothing on the value after it); any other such call is refused at compile time where it may run (a loop over an Array the compiler does not know, or a local in `class << self`). In a program that defines a method of that name itself (`def self.attr_accessor`, a module's `def attr_reader`), the loop and the call stay as written, and so does the loop in a program that defines a method named `each` | the attributes an attr call declares are fixed at compile time, so its names have to be readable there |
| Runtime structural mutation of a class through an explicit receiver (`Klass.include(M)`, `Klass.attr_accessor(...)`, `Klass.define_method(...)` outside the class body) | unsupported | the class graph, ancestor chain, and method/ivar layout are baked at compile time; the same declarations *inside* a `class` body work. `K.include(M)` / `K.prepend(M)` / `K.extend(M)` / `K.attr_*(:x)` as a statement of the program (K a class or module the program declares, every argument a constant or a symbol) is that reopening, `class K; prepend M; end`, and is supported, as are `K.define_method(:m) { ... }` and `K.alias_method :new, :old` with literal names, whose block may read the locals around it, and `K.class_eval { ... }` of such definitions alone (beside `def`s too), as are `Fiber.include(M)` / `Fiber.prepend(M)` and the same on Thread (fiber-annotation), whose reopenings are supported; likewise in K's own body, and through `K.send(:include, M)` / `__send__` / `public_send`. On a builtin class (Object, String, Integer, Array, ...) the include and prepend forms are the builtin's reopening the same way. Such a `K.include(M)` statement whose module defines `def self.append_features(base)` under a condition only the run time decides raises NotImplementedError there when that def ran (the statement mixes M in and would not call the hook); `include M` in K's body calls it. In a method body targeting a fixed program class (no subclasses, constant program-module arguments without `attr_*`, `alias`, or `included`/`prepended`/`append_features`/`prepend_features` hooks, where every constant segment in the receiver and module arguments is final — reassigned constants are refused even when first defined before the method and the call's value is unused — the first definitions of both the target class and each mixin module are unconditional and appear strictly before the enclosing method definition in the same load region — definitions that merely run before the method is called are not sufficient if they follow its definition — the call's value is not read, and no colliding, overlapping-prepend, later class-body, or second distinct method-body mixin site of the same kind with a different module targets the same class), `include M` / `prepend M` (and `self.include M` / `self.prepend M` in a class method, explicit `K.include(M)` / `K.prepend(M)`, or inside `K.class_eval` / `K.module_eval`) takes effect when the method runs via link cells for dispatch, `super`, presence queries (`respond_to?`, `method_defined?`), and ancestry (`include?`, `is_a?`, `===`, `ancestors`). Elsewhere in a method, a block or a condition, through a constant holding a class (`A = Object`), on a Class held in a variable (`[A, B].each { \|k\| k.include(M) }`) and `define_method` it stays refused (a `define_method`, `alias_method` or other definer called on self in a `class_eval` or `instance_eval` block whose receiver is such a value, a hook's `base` read through an element among them, raises NotImplementedError where it runs) (including a method-body `include M` or `prepend M` on a class with subclasses, a module with an `included`/`prepended`/`append_features`/`prepend_features` hook or `attr_*`/`alias`, or multiple/colliding call-order-dependent method-body mixins, until per-class/ordered link cells are added). A receiverless `include` or `prepend` in a method body is also refused where an argument is not a constant (`def self.setup(m) = include(m)`, a module the run picks) (in a reopened builtin's class method only where some module of the program defines an instance method or such a hook: otherwise a constant path through the builtin, `Array::X`, finds the module's constant by its name, but `include?` and `ancestors` do not see the module), names a builtin module other than Kernel (`include Comparable`, `include Enumerable`), or names a module of the program that has a hook of the call's kind, even one that brings no method. An include in a block that `Class.new` or `Module.new` runs as the new class's body is that body's. A `send` of `include`, `prepend`, `extend`, `attr_reader`, `attr_writer`, `attr_accessor` or `define_method` by a name only the run gives raises NotImplementedError where it runs (the word spelled somewhere in the program, which defines no method of that name). In an instance method of a class, whose self is an object, it raises NoMethodError where it runs, as in CRuby A class body's `LIST.each { \|m\| include m }` (or `prepend`), LIST an Array literal of constants or a constant the program writes once, mixes each module in as a statement. LIST may also be a frozen constant looked up as Ruby looks it up, or be built with `.freeze`, `+` and a splat from such lists and module paths (`include(*LIST)`, `extend(*LIST)` and `prepend(*LIST)` as statements of the body read the same lists, and a constant used in those three must be frozen). Such a list is refused when a module hook that runs ahead of a later module of the list, or the block, does more than define methods, define literal `attr_*` names or print, when a name in the list is defined only under a condition, when the program defines a method named `include`, `extend`, `prepend` or `freeze`, or when a definition of the program could stand for Array's: a def, alias, `define_method` or attr named `each` (or `+`, for a list built with it) outside a class that is surely not Array, in a module that may be prepended to something the compiler cannot name (any module, for `+`), of a name only the run tells, or an eval of a String. The search for hooks is not exhaustive: a hook made through some forms of alias or extension, or a hook printing an object whose `to_s` or `inspect` queries a later module, is not seen, and the hook then sees the later module as mixed in. An inherited constant list is refused. The `each` runs as a statement of the body (a block body with more than the mixin, or the mixin nested in a `begin`, a rescue or an `if` there, runs once per module in order), under an `if` there, or as a value (`x = LIST.each { ... }`, an argument, a receiver), where it answers the list. Inside an expression under a condition (`c && LIST.each { ... }`) or after an operand that may have an effect it is refused |
| A mixin hook (`self.included`, `self.prepended`, `append_features`, ...) that defines a method in its base (a `def` in `base.class_eval`, `base.attr_accessor`, `define_method`, `alias_method`), where the mixin may not run and its copy gets no version cells: an include in an iterator's block that may not run it (one that may run no time, or a `next` or `break` in it; `2.times { include M }` compiles), in a `case` arm, in a loop or in a `begin` body with a `rescue` (also into a reopened builtin class); an include that another hook's copy makes; and an `append_features` or `prepend_features` hook under a run-time condition | refused at compile time | the hook's body is copied to where the mixin is, and in these places its method would be defined whether the mixin ran or not. An `include M if c` or `unless c` in a program class's body, a mixin that surely runs, a condition the compiler decides (`if true`, `if RUBY_VERSION >= "3.0"`), and a hook that defines no method (`base.extend(ClassMethods)`) compile |
| A class method of the program named `include`, `prepend` or `extend` (`def self.include(*mods)`, a superclass's, an extended module's) that may reach a builtin mixin (it calls `super`, another mixin, `send`, a bound Module method, or an alias of the builtin), or that a condition defines, reached from a mixin statement | refused at compile time, at the statement | the call runs the program's method, and the builtin mixin it may reach (or the untaken branch) would change the class's ancestors as the program runs; the ancestors are fixed at compile time. Such a method that reaches no builtin mixin runs, and mixes nothing in, as in CRuby. An alias of a builtin mixin under its name (`class << self; alias include prepend; end`) is not followed: the statement mixes in as the builtin of its own name |
| `remove_const` other than of a literal name whose constant the program writes, by assignment or `const_set`, in that one class or module | refused at compile time: a computed name, a `class` or `module` keyword constant, a name that a second class, module or constant also has, a constant written with `||=`, `&&=` or an operator, read through a computed module (`self.class::K`) or owned by a class with a subclass, a `remove_const` or `const_missing` of the program's own. The supported call is a bare or `self.` one in a module or class body or method, or a `send` / `__send__` on a constant | a removal flags the one slot the compiler keeps, and a later read of the name must not find another |
| A class method of the program named `attr_accessor`, `attr_reader`, `attr_writer` or `attr` (`def self.attr_accessor(*names)`, a superclass's, an extended module's) that may reach a builtin definer (it calls `super`, an `attr_*`, `define_method`, `class_eval` or its kin, `send`, a bound Module method or an alias, itself or through the class methods it calls; it `yield`s; or it lets `self` go anywhere but to a method that reaches none of these, as an argument, a stored value or the receiver of a call not followed), one a condition defines, or a call of one given to a visibility word (`private attr_reader :x`) | the method does not run: the builtin's attributes are declared. One whose `super` stands as a statement and gives names the compiler can follow (`@fields.concat(names); super`, `names.each { \|n\| super(n) }`, a call with Symbols and Strings) runs where the class body calls it, and declares what it gives `super`; with a class as an argument or a parameter's default too (`attr_reader :id, Integer`, `type = String`); not one that reads `super`'s answer, has a parameter's default that is another call (`type = pick`), or makes the names with a block (`names.map { ... }`) | the builtin it may reach would declare attributes as the program runs, and a class's attributes are fixed at compile time. Such a method that reaches no definer runs, and declares nothing, as in CRuby |
| `const_set` with a literal name on a receiver whose class or module is known only at run time (a parameter, a local written more than one class, a constant holding a class), of a name constants of more than one module hold | refused at compile time | constants are compile-time globals kept apart by the module they are written in, so which module's constant such a call sets would have to be known where it is compiled. `M.const_set(:N, v)` on a constant naming Object or a class or module the program defines is `M::N = v`, and `const_set(:N, v)` or `self.const_set(:N, v)` in a class or module body is `N = v` there: each defines the constant if it is new. On a local holding one class or module, on `self.class`, or on `self` in a class method of a class without subclasses, the call re-assigns that module's existing constant; on any other receiver it re-assigns the one constant of the name where the receiver is, at run time, the module that holds it, and raises NotImplementedError where it is another one (a subclass, a class `Class.new` made). On a receiver whose module is known, a name that module does not already hold has no storage there and is refused, as is a name no module holds |
| `const_set` with a name known only at run time (`Reg.const_set(name, v)`, a local, a parameter, an interpolated String; also `const_set(name, v)` in a class method or a class or module body, and a splat whose elements the source does not write out, `Reg.const_set(*pair)`), of a name the class or module already holds, or one the program also reads by its name where that read could find it: a bare `X` in a body of the class, of one nested in it, of a class below it or of one that mixes it in (anywhere, for a constant set on Object or Kernel; in a `class << self` body, for one set on any module), any `X` in a String given to `class_eval`, `Reg::X`, `defined?(Reg::X)`, or a `const_get`, `const_defined?` or other reflective call with the literal name on any class; a class or Struct whose name the constant would give where the class cannot take one at run time; a `const_get` or `const_defined?` of a path (`"Reg::X"`) through such a name; a call on a class value in a program that defines a `const_set` of its own | raises NotImplementedError where the call runs, naming the constant | Any other name is set, and `const_get`, `const_defined?` and `constants` with a name known only at run time see it, by CRuby's lookup order. A constant the program writes is a C global, and a read by its name is bound to one when the program is compiled; a constant the run names is kept in a table those reads do not ask, so setting one such a read should find would leave the read with the old constant or none. Setting a name again gives no warning, as for any constant. A receiverless call in an instance method or at the top level, which CRuby answers with NoMethodError, is refused at compile time |
| A constant path through a run-time value (`m::Foo`) whose leaf names classes or modules in more than one scope, one nested under another, in a class or module definition (its name or its superclass); also through a value other than a local, self or `.class` of one (a call's answer) where `defined?` asks of more than the path (`defined?(tr()::Foo.new)`); also a longer path through a value (`m::Nest::Foo`) when a middle name (`Nest`) names classes or modules in more than one scope too | refused at compile time | which of those classes the path names is the one the value's class or module holds, known only at run time. In an expression it is that lookup, done at run time, through any value, which is read once (`token_class::Foo`; a middle `m::Nest` is read again in each step), and `defined?(m::Foo)` answers by it: a holder the value is, inherits or includes, Object's own constant only through Object itself, and CRuby's NameError for any other value. A class or module takes its own Foo first, then the one first along its ancestors, as CRuby does (prepends, includes, also those of a reopening, then the superclass's). The ancestors are read from `include` and `prepend` statements in class and module bodies; when one is not readable (an include under a condition or in a method, a program's own `include` method), holders are tested in a fixed order, where a holder that reaches another holder comes first. A middle name of a longer path that only one class or module has is resolved by that name, not looked up in the value. Write the path with a constant (`Ext::Foo`), or read it into a local first |
| A constant written through a value (`m::X = v`, `m::X, n = 1, 2`, `rescue => m::X`) | supported: the class or module m is gets the constant, and no other | NotImplementedError where the write runs with X a class or module m already has. On a class the program does not write (`String`) or one without a name (`Class.new`) the constant is there for a read through a value (`m::X`) and `defined?(m::X)`; the path by name (`String::X`) and `const_get` raise NameError. `m::X ||= v`, `m::X += v` and `self::X = v` in a block are refused at compile time. A constant that itself holds a value (`K = pick(B); K::X = 5`) raises NameError when B::X is read. Write the path with the class (`B::X = v`) |
| A method a module included or prepended into Rational or Complex adds, called on a Rational or Complex value | refused at compile time, at the call | a Rational or Complex value has no arm for a reopening of its class; a `def` written in the reopening itself works (it becomes an Object method guarded by the class, one branch per class when several of Regexp, Proc, Date, DateTime, Rational and Complex add the name) |
| A method of a prepended module, in class Proc, that names an alias the class made of a builtin | refused at compile time | the alias names the builtin as it was before the prepend, which a method of that module has no way to reach. A redefined `call` itself answers on a Proc typed, boxed, held in a block parameter and through `&:call`, with a splat or without, and `yield` does not send it |
| A method a module included or prepended into Regexp gives that Object has of its own (`frozen?`, `class`, `dup`, `respond_to?`), and a prepended one's override of Regexp's own (`to_s`, `match`, `==`) | the call raises NotImplementedError where codegen would answer by the builtin; a prepended `inspect` or `===` is refused at compile time, as `p` and `case` reach them with no call | codegen answers these by itself for a Regexp; a `def` written in `class Regexp` itself works for `frozen?`, `dup`, `to_s`, `match` and `==`, while `class` and `===` are refused there too |
| A call through an `@ivar` before the method that assigns it has run (`@store[k] = v` ahead of a `reset` that sets `@store = {}`) | a release build raises `NoMethodError` from the fault the read or write through nil makes, rescuable as CRuby's, but its message names no method (`undefined method for nil (a release build does not name the method; --debug does)`) and its `name` and `receiver` are nil; a `-g` / `--debug` build tests the receiver and raises CRuby's own (`undefined method '[]=' for nil`). A call whose value the program drops may not fault at all: the C compiler removes a read nothing uses, so the program goes on where CRuby raises. The fault is turned into the exception only on Linux and FreeBSD (x86-64, AArch64, i386) and macOS, and only in the program's own code and the runtime's: on another architecture, and in a function the C compiler set apart as rarely run (cold) or as startup code, which the linker places ahead of the rest, it stays a crash (SIGSEGV), as does a fault in C from outside the program (a C extension, a `--link` object, a package's C, libc), dynamic or static link alike. A program with an `ffi_source` fragment that holds code (a `{`, or an `#include` beyond `<stdint.h>`, `<stddef.h>` and `<stdbool.h>`) converts nothing: the fragment shares the program's text. The bounds come from three marker objects the driver links in a fixed order around those inputs; a link made without them (a host of an `--ext` library, a link by hand), or one where they came out of that order, converts nothing. Verified with GNU ld and glibc, gcc and clang, without LTO; not verified with musl, lld, gold, mold or `-flto` | the test would stand in front of every call through such an ivar, and state a `reset` or `setup` method assigns is often the hottest there is (optcarrot lost 10-20% to it), so only the debug build carries it; the release build answers from the fault, which costs nothing until it happens. An ivar the program fills only by memoization (`@c \|\|= {}`) is guarded in both builds |
| An ivar write in an Object or Kernel method with boxed `self` | uses the existing reflective setter; refused if a possible receiver has no writable slot, or a possible receiver has no writable slot; the setter carries the String itself | ordinary user-class slots are registered by the existing boxed-receiver analysis, including a class that starts with no ivars; its indexed call sites bound the receiver layouts, while calls it cannot follow remain conservative; an unused setter adds no instance slots; no write is silently dropped |
| `defined?(@x)` in an Object or Kernel method whose receiver is boxed | refused when the existing layout facts cannot track whether a possible receiver's slot has been assigned | an initialized slot, a slot whose value distinguishes unset, or a slot with an explicit presence bit is supported; a slot introduced by a root setter keeps its presence bit even if an unrelated class writes an ivar of the same name; mixed ordinary/reflective nil writes to related layouts can leave presence untracked |
| General reflection (`methods`, `instance_variables`) and `instance_variable_get` / `instance_variable_set` / `instance_variable_defined?` with a **non-literal** name | a non-literal `instance_variable_get` or `instance_variable_set` on a user-class instance (typed, boxed, an exception, main) dispatches by name over the ivars its class declares, each as its literal form does: a read boxes the field and a write stores into it, after the analysis joined the written value's type into every field the write can reach (a field that may take a value of another type widens to a box). A name the class does not declare lives in a table keyed by the object, where the rest of the reflection finds it as CRuby does: `instance_variable_get` (literal or computed), `instance_variable_defined?` (literal or computed), `instance_variables` (after the declared names), the default `inspect`, `dup`, `clone` and `remove_instance_variable`. A name without `@` raises NameError, a frozen receiver (a Data, an immediate) FrozenError. On a class, a computed name is supported in its own class methods (a call on self, also in a block that keeps self), and on a class named by a constant, `self.class` in an instance method or the class that `inherited` is handed, over the variables its bodies and class methods name; any other name is kept apart for each class, where `instance_variables` does not list it. Refused on a class held in any other variable (`k = C; k.instance_variable_get(name)`), when a boxed receiver may be an instance of a class that defines its own `instance_variable_get` / `instance_variable_set`, and for a computed write on a by-value object | user-class ivars are C struct offsets; a literal name resolves to the known offset, a computed one to a switch over the class's names, and the table takes the rest. Builtin reflective paths and ordinary ivar access in Object methods keep working. `instance_variable_defined?` accepts a literal or computed name on Time, Rational, Proc, Method and IO. `instance_variables` can list the declared fields. A **literal** `instance_variable_get(:@x)` / `instance_variable_set(:@x, v)` *is* supported, like `send(:literal)` below. `methods` and `public_methods` (no argument, or `true`) on nil, true, false, an Integer, a Float, a Symbol, a String, an Array, a Hash, a Range, a Regexp, a Rational, a Proc, a Time or an `Object.new` list CRuby's names for its class, with the methods the program's reopenings of the class and its ancestors add; those are listed from the start of the run, before the reopening has run. On a boxed value of another builtin class (Complex, MatchData, ...) they raise NotImplementedError. |
| `require` of stdlib `.rb` that leans on metaprogramming / C extensions (e.g. `json/pure`) | unsupported | such stdlib code runs off the AOT path. A `require` is resolved at parse time by splicing a bundled `lib/X.rb`; the libraries that ship this way -- `set`, `forwardable`, `optparse` (ruby/optparse's release with a few hunks, listed in `packages/optparse/README.md`; no `ARGV.options` or `ARGV.getopts`), `erb`, `csv`, `pathname`, `stringio`, `strscan`, `date` (ruby/date's pure-Ruby Date and DateTime, pinned in `packages/date/README.md`; a Range of Dates is a Range of objects, as below), `ipaddr` (CRuby's ipaddr.rb; an IPv6 address past 2**64 needs `--int-overflow=promote`, and `IPAddr#to_range` is a Range of objects, as below), `getoptlong` (ruby/getoptlong's release, unchanged, pinned in `packages/getoptlong/README.md`), `time` (CRuby's time.rb, unchanged, spliced in only for `Time.parse` / `Time.strptime`, as below), `observer` (ruby/observer's release, unchanged, pinned in `packages/observer/README.md`), `abbrev`, and `tsort` (ruby/tsort's code without its documentation) -- do work. |
| `require` / `require_relative` of a path computed when the program runs, that names a file the program was not compiled with | LoadError | a compiled program has the files its requires name, those a require in a method that takes the path (`def load_it(name) = require(name)`) is given by the literals the method's callers pass included (a caller that passes its own parameter on is followed where it calls the method with the require, or where its call has no receiver, `self` or `self.class`, names the forwarding method's module or class or a `new` of the class, or is on a constant and the forwarding method is a module's instance method), and those a loop over a glob of the source tree names when the program is compiled (`Dir[File.expand_path("x/*.rb", __dir__)].sort.each { |f| require f }`, with or without `sort`, as a statement of a file's top level, its glob one `*` in the last segment of a literal path from `__dir__` or `__FILE__`; a file added after the compile is not loaded, and a file the glob names is compiled like any other, so one that holds what Spinel refuses refuses the program), and a computed path loads the one of them it names, found as CRuby finds a file (an absolute path, `./` from the directory the program runs in, `require_relative`'s from the requiring file's, a bare feature in the directories the program's `$LOAD_PATH` holds as the require runs, in order: it starts with the -I directories, then the libraries, as CRuby's starts with its own), once, answering true and then false; a native library through its feature (true the first time). A `require` by a computed method name (`send(n, path)`, which no literal require of the program places) of a file that defines methods, classes or modules, itself or through a file it loads, raises NotImplementedError while that file's literal require has not run, since the definitions take effect at the literal require. Once the file has loaded it answers false; a file whose load began and raised is run again, as CRuby retries it; and a file of plain statements, which loads no defining file, runs where the call stands. Any other path raises LoadError, though CRuby would find the file on disk and load it. | an AOT program cannot load code it was not compiled with: the files are chosen when it is compiled |
| `load` | compiled for a path the compiler knows, in top-level code outside a loop, block, method or class body, of a file no other call loads or requires; otherwise refused | The file is looked up as CRuby looks it up, with no `.rb` added: an absolute path, or a name in a `$LOAD_PATH` directory; a name found nowhere raises LoadError. It is refused in a program that changes `$LOAD_PATH` after the load, under a condition, in a method, in another file, or by a directory that is relative or computed when the program runs; in a program that calls `autoload`; and in a file other than the entry file, unless a single statement of the top level requires or loads that file. A relative path that names a file only from the current directory (`load "lib/x.rb"`, `load "./x.rb"`) is refused, as that directory is known only when the program runs. A second argument (`wrap`) is refused, and so is a file that runs again |
| `pp` without `require "pp"` called only by a name the run computes (`send(:pp, v)`, `method(:pp)`), or in a program that defines a method named `pp` anywhere; the parts of CRuby's pp that pick a layout by reflection: Set, ENV, File::Stat, MatchData and AST node layouts, `pretty_print_cycle` / `pretty_print_instance_variables` / `pretty_print_inspect` overrides, `PP::PPMethods`, `PP::ObjectMixin`, `PP::SingleLine` and `PP.singleline_pp`, `PP.sharing_detection`, Delegator unwrapping, and a terminal's own width | such a call prints what `p` prints; the listed values print as `inspect` does and the listed names are absent | CRuby's Kernel#pp requires pp the first time it runs: a program that calls `pp` by name (`pp v`, `self.pp`, `Kernel.pp`) gets the package without the require, and one that defines its own pp keeps it out. CRuby's pp.rb chooses each layout through Method#owner, UnboundMethod#bind_call and ObjectSpace, which a compiled program does not have. The `pp` and `prettyprint` packages (prettyprint.rb is CRuby's, unchanged) lay out Array, Hash, String, Range, Struct, Data, numbers and plain objects as CRuby does, through `pp` and `pretty_inspect`: a value wider than the line breaks across lines, an object with the default `inspect` lists its instance variables sorted, a class's own `inspect` or `pretty_print(q)` is used, and a value seen inside itself prints `[...]`, `{...}` or `#<Class:0x... ...>`. The width is `$COLUMNS` or 80, less one, as CRuby's is when the output is not a terminal |
| ERB templates with Ruby code in a tag (`<%= a + b %>`, `<% if %>`), `ERB#result` of a template with code in a tag, `trim_mode` other than `"-"` | unsupported | a template is compiled at runtime, which needs eval. `ERB#result_with_hash` renders `<%= name %>` from the Hash, comment and empty tags, `<%%`, and `trim_mode: "-"`; anything else raises `NotImplementedError` naming the tag. A template with no code in a tag renders through `result` too (and `run` prints it), and `ERB::Util` (`html_escape` / `h`, `url_encode` / `u`) answers as CRuby's, as does `ERB::Escape.html_escape` (`require "erb/escape"`); `require "erb/util"` and `require "erb/version"` load the package too. `ERB#src` answers the Ruby source CRuby's compiler makes, in a program that requires `erb/compiler` (`packages/erb/README.md`); the compiled program cannot eval it. |
| YAML (`require "yaml"` / `"psych"`) that builds a Ruby object other than a String, number, Symbol, true, false, nil, Time, Date (when `date` is required), Array or Hash: loading a Date without `require "date"`, `unsafe_load` of a tagged object (`!ruby/object`, `!ruby/regexp`, `!!set`), `!ruby/encoding`, `!!omap`, `freeze: true`; `Psych.dump` of a Date, Time, Range or a program's own object, or with a collection as a mapping key, or with `canonical: true`; turning nodes back into values or YAML (`Node#to_ruby`, `Node#yaml`, `Psych::Emitter`) | unsupported | the package is Psych and libyaml's emitter written in Ruby. Loading answers as Psych 5.3.1 does for the rest, including DisallowedClass, AliasesNotEnabled, AnchorNotDefined and SyntaxError with Psych's messages; an unpermitted class still raises DisallowedClass; the cases listed raise `NotImplementedError` naming what was reached. `Psych.parse`, `parse_stream`, `Psych::Parser` with its Handler and TreeBuilder, `Psych::Nodes`, `ScalarScanner#tokenize` and `ClassLoader` answer as Psych does, but a document is read whole before its events reach the handler (a SyntaxError comes before any event of its document), and a node under properties on the line above starts at its content. They are in `packages/psych/psych_nodes.rb` and `psych_scalar_scanner.rb`. A compiled program gets them beside psych.rb when it requires psych or yaml and writes one of these names, a call of `Psych.parse` and the others (or of `send`, `method` or `const_get` on Psych), or Psych or YAML as a value; a program that only loads or dumps compiles without them. The interpreter loads both when it requires psych or yaml, as CRuby's psych does. The second requires `date`, so `tokenize` answers a Date. |
| `Time.parse` / `Time.strptime` called only through a receiver not written as `Time` (`k = Time; k.parse(s)`, `Time.send(:parse, s)`, `Time.method(:parse)`) | not spliced, so as without the package: `Time.strptime` and `Time.method(:parse)` refused at compile time; `Time.parse` reads only the numeric ISO 8601 forms and raises NotImplementedError naming any other | with `require "time"`, a program whose code calls `Time.parse` or `Time.strptime` by name gets CRuby's time.rb spliced in (`packages/time`), which reads what CRuby reads, and that program's `iso8601`, `httpdate`, `rfc2822` and `xmlschema` are time.rb's too. The splice sees the call in the text, so a receiver held in a variable or a `send` does not count. A program that does not call them keeps the runtime's `iso8601`, `httpdate`, `rfc2822` and the class methods `Time.iso8601` / `xmlschema` / `httpdate` / `rfc2822` / `rfc822`, which each read one fixed format. Without `require "time"`, `Time.parse` and `Time.strptime` are refused at compile time, as CRuby does not define them. |

**`net/http` / `uri`.** An HTTP/1.1 client. The requests of one
`Net::HTTP.start` block share its connection while both sides keep it alive,
as CRuby's do (`keep_alive_timeout`, and `max_retries` for an idempotent
request whose reused connection fails); a request with no session sends
`Connection: close`. There is no pipelining, no connection pool shared between
sessions, no HTTP/2, no proxy, no cookie jar and no automatic redirect
following (a 3xx comes back as the response it is, with its Location). A request block can consume the body with
`response.read_body`, in bounded chunks for Content-Length, chunked and EOF
framing over HTTP or HTTPS. Without a consumer block, `read_body` caches the body.
Chunked transfer decoding and automatic gzip/deflate content decoding are there.
Content decoding reads the whole body
before inflating it with the bundled one-shot zlib codec; it is not streaming.
The codec can reject incomplete streams or trailing bytes with `Zlib::DataError`
where CRuby's streaming inflater returns a body. An explicit Accept-Encoding
disables automatic decoding, and Content-Range responses retain their wire
bytes. A request's `body_stream` is sent as it is read, and where the stream
and the `Content-Length` the request states disagree it does not do as
CRuby does, on purpose: CRuby writes whatever the stream gives. A stream
longer than the `Content-Length` stops at that length, raises
`ArgumentError` and closes the connection, where CRuby sends the extra
bytes, which a server reads as the start of the next request on a
kept-alive connection. A stream shorter than it raises `ArgumentError` and
closes the connection, where CRuby raises `EOFError` and leaves the server
waiting for the rest. And a request with a `body_stream` is not sent again
after its connection fails, where CRuby sends an idempotent one again
with what is left of the stream. Go's `Transport` and Crystal do the same.
A program whose stream and `Content-Length` agree sees no difference. `URI` parses into URI::HTTP, HTTPS, FTP, File, WS, WSS, MailTo, LDAP, LDAPS
or Generic by scheme, and there is no `URI.parser=`. An https request needs the
`openssl` package below; `require "net/https"` loads both, as in CRuby.

**TLS and DTLS / `openssl`.** The `openssl` package binds the system libssl and
provides `OpenSSL::SSL::SSLContext`, `SSLSocket`, `SSLError` and the
`VERIFY_*` constants used by outbound HTTPS clients. Servers can use a
context given a certificate and an EC or RSA key
(`cert=`, `key=`, `extra_chain_cert=`, `add_certificate`, one certificate at
a time where CRuby keeps one per kind of key), `SSLSocket#accept` /
`#accept_nonblock`, and `SSLServer` over a `TCPServer`, whose `accept`
makes the handshake inline as CRuby's does (`start_immediately = false`
leaves it to the caller). Each accept builds OpenSSL's context from those,
so a session does not resume across two connections. A client sends its
context's certificate and key to a server that asks for one. A server asks
only once the program sets `verify_mode` (or calls `set_params`), and checks
what it gets against its `cert_store`, which is empty unless one is given
(CRuby's `set_params` gives it the system's). `verify_mode` reads
`VERIFY_PEER` and `verify_hostname` true before they are set, and a client's
connect verifies then, where CRuby's read `VERIFY_NONE` and false and does not
verify: a deliberate difference, so that a client that sets nothing never
accepts any certificate silently. `Net::HTTP` and `Net::SMTP` call
`set_params`, and verify the server by default, as in CRuby.
`set_params` reads `verify_mode` and `verify_hostname` from its params, hands
`min_version`, `max_version`, `cert_store`, `cert`, `key`, `extra_chain_cert`,
`alpn_protocols`, `servername_cb`, `verify_depth` and `verify_callback` to their
writers, and reads no other key.

`SSLContext.dtls` and `DTLSSocket` use a connected UDP socket or an IO-like
transport for one peer. They require
OpenSSL 3.2 or later with DTLS enabled. A fresh DTLS context follows the
same peer verification rule as TLS here. Blocking calls service the
retransmission timer within the operation's timeout. Nonblocking callers
use `event_timeout` and `handle_events` themselves. Spinel resolves the
class and version constants statically. On builds without DTLS,
`SSLContext.dtls` raises `SSLError`. The `:DTLS1_3` version name requires
headers defining `DTLS1_3_VERSION`. With SRTP enabled in OpenSSL,
`SSLContext#srtp_profiles=` sets the profile list. `DTLSSocket#srtp_profile`
returns the negotiated name or `nil` if the peers chose none.
To bound handshake datagrams with `DTLSSocket#mtu=`, also set
`OpenSSL::SSL::OP_NO_QUERY_MTU` in the context's `options`.

`SSLSocket.new` and `DTLSSocket.new` also accept a transport without a
file descriptor. It provides `read_nonblock(size, buffer, exception: false)`,
`write_nonblock(bytes, exception: false)`, `wait_readable(timeout)`,
`wait_writable(timeout)`, `close` and `closed?`. For DTLS it must preserve
datagram boundaries. The application can read a shared UDP socket and
pass only the DTLS datagrams through this object.

`OpenSSL::Digest` (`SHA256` / `SHA384` / `SHA512` / `SHA1` / `MD5`, the class-method forms, also
with the algorithm named, and the object: `OpenSSL::Digest.new("SHA256")` or of another Digest,
`update` / `<<`, `digest` / `hexdigest` / `base64digest` and their `!` forms,
`digest_length` / `length` / `size` / `block_length`, `new`, `to_s` / `inspect` / `==`, and
`file` from a path, a File or a Tempfile; not `OpenSSL::Digest.digests`, the
list of libssl's algorithms), `OpenSSL::HMAC` (the algorithm by name or as
a Digest), and `OpenSSL::KDF.hkdf` are there.
The digest and HMAC objects keep the running hash state between updates.
`OpenSSL::KDF.pbkdf2_hmac` and `OpenSSL::PKCS5.pbkdf2_hmac` use the system
libcrypto's PBKDF2 implementation, and `OpenSSL::KDF.scrypt` its scrypt
(LibreSSL has none: `NotImplementedError`). `Cipher` (aes-gcm and
aes-ctr) and `PKey::EC` are subsets,
each described in its file under `packages/openssl/openssl/`. Cipher updates
return each call's bytes. An aes-gcm Cipher's final verifies the
authentication tag; aes-ctr has no tag, so its final answers "" and checks
nothing, and nothing an aes-ctr Cipher decrypts is authenticated, after
final or before it. The optional output-buffer argument is not supported. An aes-gcm Cipher still retains all
input until final, plus a private keystream grown geometrically for linear update
work. This is not bounded-memory streaming. Decrypted update output is unauthenticated until final succeeds.
An aes-ctr Cipher (`aes-128-ctr`, `aes-192-ctr`, `aes-256-ctr`) retains nothing
between updates but the IV and how far into it they are.
`OpenSSL::PKey.read` reads EC keys, private (SEC1 or PKCS#8) or public, from
PEM or DER into a `PKey::EC`, and RSA keys (PKCS#1 or PKCS#8) into a
`PKey::RSA`, which signs with `sign` and `sign_pss` when it has its private
half and has the `n`, `e`, `d`, `p`, `q`, `dmp1`, `dmq1` and `iqmp` BN
readers, and Ed25519 keys, private (PKCS#8) or public (SubjectPublicKeyInfo),
into a `PKey`; any other kind of key raises `PKeyError` naming EC, RSA and
Ed25519 as the kinds it reads, where CRuby answers a DSA or DH object.
`PKey::RSA.new` reads the same RSA keys from PEM or DER, and a bare PKCS#1
public key too, and takes no passphrase. `RSA.new(bits[, exponent])` and
`RSA.generate(bits[, exponent])` generate a key; the BN readers answer `nil`
for a private parameter of a public key. `RSA#to_pem`, `export` and `to_s`
write an unencrypted PKCS#1 private key or a SubjectPublicKeyInfo public
key. Passing a cipher or password raises `NotImplementedError`.
`public_to_der` and `public_to_pem` export the public key in either case.
EC keys expose `group.curve_name`, SPKI `public_to_der`, PKCS#8
`private_to_der` / `private_to_pem`, and `dsa_sign_asn1` / `dsa_verify_asn1`
over an already-computed digest with DER signatures. `sign` / `verify` take the
digest and the data, as CRuby's do, over the same DER signatures; the digest is
SHA1, SHA256, SHA384 or SHA512. `EC::Group` supplies
curve metadata only. `PKey.new_raw_private_key("ED25519", seed)` supports
`sign(nil, data)` with a 32-byte seed on OpenSSL 1.1.1 or later. An Ed25519
key, from a seed or read, answers `verify(nil, signature, data)`, `oid` and
`raw_public_key`; one read from a public key only verifies, and its `sign`
raises `PKeyError` as CRuby's does. `PKey.new_raw_public_key("ED25519", bytes)`
imports a 32-byte public key for verification. Other raw public key algorithms
raise `PKeyError`. `raw_private_key` is not supported.
EC parameters with no key in them raise too, where CRuby answers a `PKey::EC`
with neither half, and so does an encrypted PEM, since there is no passphrase
argument.
`X509::DEFAULT_CERT_AREA`, `DEFAULT_CERT_DIR`, `DEFAULT_CERT_FILE` and
`DEFAULT_PRIVATE_DIR` are the linked library's default paths.
`DEFAULT_CERT_DIR_ENV` and `DEFAULT_CERT_FILE_ENV` are the names of the
environment variables for the certificate directory and file.
`X509::Certificate` reads a certificate from PEM or DER (`new`, and `load`
for every certificate in a chain file) and writes it back (`to_der`,
`to_pem`), and builds one: `new` with no argument, `version=`, `serial=`,
`subject=`, `issuer=`, `not_before=`, `not_after=` and `public_key=` (an EC
or RSA key), then `sign` with an EC or RSA key and `verify`. The same names
read those fields back, from a certificate loaded or built. Its extensions
are read and set with `extensions`, `extensions=` and `add_extension`, and made
by an `X509::ExtensionFactory` (without `subject_request`, `crl` and `config`)
or from their DER. `X509::Name` is built from an Array of entries, `parse` /
`parse_openssl` of `"/CN=x/O=y"` or `"CN=x, O=y"`, its DER or `add_entry`,
and answers `to_s` (with no format argument), `to_a`, `to_der`, `cmp`, `<=>`
and `==`. Beyond that and `X509::Store` (`new`,
`set_default_paths`, `add_cert`, `verify` with no block, `error`,
`error_string`, `chain`), most of
`X509` is not there: a call to a method the package does not define compiles
into CRuby's NoMethodError, raised when it is reached. Spinel
implements no TLS and bundles no trust anchors: the chain is validated against
the operating system's store, so a CA it stops trusting stops being trusted
here on an OS update; a context given a `cert_store` validates against that
store instead. The package exists only where libssl's headers were
present at build time.

The require-only stdlib Spinel *does* provide (`StringIO`, `IO#winsize`,
`Time#iso8601`, ...) requires its `require`, matching CRuby; an unsatisfiable
`require` is a compile error. This is opt-in today via `--strict-require` (or
`SPINEL_STRICT_REQUIRE=1`); `spin build` always compiles with it on.
See [require.md](require.md) for which stdlib needs which `require`.
| Embedded `NUL` in general binary strings | `char *` boundary assumption | most string ops are NUL-terminated at the C boundary |

`send`/`public_send`/`__send__` with a **non-literal** name (`send(meth)`) is
partially supported: an explicit-receiver send lowers to a static dispatch over
the method names that appear as symbol/string **literals** anywhere in the
program -- `recv.send(name) → name == :a ? recv.a : name == :b ? recv.b : … :
raise NoMethodError` -- with the receiver's type and the argument count selecting
which arms resolve (the result is `poly`). A name that is not one of those
literals, or not a method on the receiver, raises `NoMethodError` at runtime. The
names a method list returns count among the literals: `K.instance_methods(false)`
on a constant or in a class body counts K's methods, a list in a class method
(`def self.tests = public_instance_methods(true).grep(/\Atest_/)`) counts the
methods of the method's class and of the classes above and below it, and a list
on a class held in a variable (`klass.public_instance_methods(false)`) counts the
methods of the program's classes. A
**computed** name (an interpolation, `to_sym`, a concatenation, a slice such as
`n[2..]`, a match's `m[1]` or `$1`) sent to a user-class
receiver dispatches over everything that class answers -- its methods, readers and
writers, and the Object methods every instance has -- so the set is complete; sent
to a receiver typed as a builtin class (a String, an Array, ...) it dispatches over
that class's methods, with what it inherits from Object, Comparable, Enumerable or
Numeric and what the program adds by reopening them; on a boxed receiver it covers
every user class, the program's literals, and the methods of the builtin classes a
boxed value can be: Integer, Float, String, Symbol, Array, Hash, Range and nil
always, and Time, File, Regexp, MatchData, Thread, Fiber and Random when some
expression of the program has that type (the classes `builtin_class_of_type`
names, and a Proc, Rational, Complex, Exception, Queue, true or false the
boxed slot may hold). The builtin arms come after the program's, so a send that
would exceed 1024 arms with them keeps the program's arms alone. The program's
own names are all arms however many there are, but each arm costs C code at the
send: on a boxed receiver one send over 4000 names takes about 500 MB and 20
seconds of C compile (much less on a receiver of a known class, whose arms are
direct calls). A computed send
that carries a block, splats its arguments or passes keywords takes the program's
names alone on a boxed receiver, so a builtin's method raises `NoMethodError`
there. A method's parameter is a computed name when a caller hands it one
(`handle(name) = public_send(name)` called with `"on_#{ev}".to_sym`), also
through a method that passes the parameter on; handed only literals, it keeps
the literal arms. An element of a table filled with such names is computed too
(`M = Hash.new { |h, t| h[t] = :"on_#{t}" }` then `send(M[t])`, or a table a
`[]=` stores them into). A caller hands a computed name the same way from an
instance variable a computed name is written into (`@name = name`, then
`dispatch(@name)`). `x[i]` is read as an element of a table when neither `x` nor
`i` has a type the compiler knows, and a computed name handed on by a keyword,
rest or block parameter, a multiple assignment, `||=`, `+=`, a global or class
variable, or an Array or Hash a call filled (`n.split("_")`) is not followed: such
a send keeps the literal arms. So does a slice sent to a class, a module, a Proc
or a Method that a variable holds (`mod.send(n[2..])`), where another computed
name is refused, one that spreads a list of one element type (`o.send(n[2..], *[1])`)
or, on an object with attributes, any list, and one on a boxed receiver where a
class method that does not take the argument count shares its name with a builtin's
method that does. A **literal** name is fully resolved -- see below.
`public_send(*args, &blk)` with the name as the first element of a splatted
variable (activesupport's `Object#try`) dispatches too: the arms take
`*args.drop(1)`. The send's block -- written at the send or a forwarded `&blk`
-- goes to the method the name selects. A receiverless `send` / `public_send`
in a method is the `self.` form. `respond_to?(name)` with a runtime name is
answered over the same closed set (false outside it). A receiverless one in a
class's instance method is the `self.` form, which checks the class's own methods
(`respond_to_missing?` is not consulted); in a `def self.m`, a module method or a
class body it asks the class itself, as `K.respond_to?(name)` does. In a module's
instance method and in a method of a `class << self` body it checks only the
names the program mentions.

A literal `method(:name)` capture on a known user class can use
`respond_to_missing?` when the class uses BasicObject's default
`method_missing`. Calling the captured Method raises NoMethodError
with the receiver and the supplied arguments.

### `Class.new` cases

The assignment target, superclass expression and presence of a block all
matter. Assume an ordinary user-defined `class Base; end` and `base = Base`.
Each row below is a separate program; the blocks shown capture no outer locals.

| Assignment | Compile | Run / subsequent use |
|---|---|---|
| `Foo = Class.new(Base) {}` | succeeds | works |
| `foo = Class.new(Base) {}` | succeeds | `name` is nil until a constant assignment executes; `to_s`/`inspect` use the anonymous class address form |
| `Foo = Class.new(Base)` | succeeds | works |
| `foo = Class.new(Base)` | succeeds | same anonymous naming as the block form |
| `Foo = Class.new(Mod)` or `foo = Class.new(Mod)` with `Mod` a module | succeeds | raises `TypeError` where the call runs, as CRuby does |
| `Foo = Class.new(base) {}` | refused | no binary |
| `foo = Class.new(base) {}` | refused | no binary |
| `Foo = Class.new(base)` | refused | no binary |
| `foo = Class.new(base)` | refused | no binary |
| `Foo = Class.new {}` that may run without a `class Foo` or `module Foo` in the same body, or the header without it (the write under an `if`, a loop, a `rescue`, a block or a `def` that the header is not in) | refused | the header reopens the built class only when the write ran. A write and a header in one list of statements work, and so does `Foo = Class.new {} unless defined?(Foo)` ahead of the header when nothing else names `Foo` |
| A `class Foo` or `module Foo` ahead of `Foo = Class.new {}` (or `Module.new`) in the same body | refused | the header makes its own class, and the write then puts the built class in its place, so the header's methods are not the built class's. A header after the write reopens the built class and works |

An instance of an unnamed class inspects as `#<#<Class:0x...>:0x... @a=1>`,
and as `#<Foo:0x... @a=1>` once a constant assignment names the class.

At top level or in a class body outside a method, loop or block, omitting
the block with a constant superclass is equivalent to an empty block. A local
holding a class is still not a supported superclass expression.

Besides `Class.new(Constant)`, a superclass written as a call may be
`Struct.new(...)`, `Data.define(...)`, or the `new` of a Struct subclass of
the program (`class RetryOptions < Options.new(:max, :interval)`, or
`RetryOptions = Options.new(:max, :interval)`, after `class Options < Struct`,
where no class from Options up to Struct defines its own `new`): the class is
a Struct with those members below Options, and Options' methods answer with
its members. As with `class S < Struct.new(:a)`, its `superclass` and
`ancestors` are refused, since no class object stands for the anonymous
Struct between. In a module's method, `superclass` and `ancestors` on self
are answered where the module is used by `extend` and `include` alone and no
class which extends it is below, or above, a class with an anonymous
superclass. `class S < Class.new(Base) { ... }` works too, with the limits
given below for a block.

A superclass may also be the call of a method that builds it (`class S <
D.make(String)`), where the compiler can write the class out: the method takes
required parameters alone, its body is `Class.new(C)` with or without a block,
a constant or a parameter, or it puts `Class.new(C)` in a local, calls
`define_method`, `class_eval`, `module_eval`, `include`, `extend`, `prepend`,
`attr_*`, `alias_method`, `undef_method` or `remove_method` on it, and returns
the local; the arguments are constants, Symbols, Integers, `true`, `false` or
`nil`; and the header stands in class and module bodies or at the top level.
Each call of a method that builds the class with `Class.new` makes a class of
its own, as in CRuby; a method that returns a constant or a parameter gives
that class itself. So does one whose body is `self`, called on a constant that
names a class (`class S < Base[7.1]` after `def self.[](_version) = self`),
where the arguments may be Floats and plain Strings too. The call is refused where the program may have redefined or
removed the method ahead of it, where the method is private to it, where a
constant that the call or its block reads is not defined yet, where the
method's module may find a constant of the block through its superclass or a
mixin, where the block calls `Module.nesting` or `const_get`, changes the
visibility or mixes in a module by a word that is not a statement of its own
(`private if flag`, `include M if flag`), calls `using`, asks `defined?` of a
parameter or the local, or reads the local in a nested block other than a
`define_method` one, and where the program has its own constant named `Class`.
Any other call, such as one that picks the class at
run time (`class Logger < Filter[debug: 0, info: 1]`), is refused.
For example, the first assignment works, but the second is unsupported:

```ruby
class Base; end
foo = Class.new(Base)             # works
bar = Class.new(foo)
```

Use constants for the superclass expressions to build the chain statically:

```ruby
class Base; end
Foo = Class.new(Base) {}
Bar = Class.new(Foo) {}
p Bar.superclass == Foo           # true
```

Spinel lowers the supported forms to static class definitions when the superclass
is omitted or named by a constant and the block captures no outer locals. A
constant assignment names the class; a local assignment or other expression
uses a synthesized class. A method can return such a class too:

```ruby
class Base; end
k = Class.new(Base) { def hi = 1 }
p k.new.hi                                  # 1

def make = Class.new(Base) { def hi = 1 }
p make.new.hi                               # 1
p make == make                              # false, as in CRuby
```

A `Class.new` or `Module.new` evaluated more than once (in a method, a block,
a lambda or a loop) whose superclass is omitted, `Object` or a class of the
program makes a class of its own at each evaluation, with or without a block,
as CRuby does: its identity, its name (the first constant assigned it), its
`to_s`, `inspect`, `frozen?`, `superclass` and `singleton_class`, its entry
in its superclass's `subclasses`, and the `class` its instances answer, also
inside `initialize`, in the block's class methods and in those it inherits.
The classes one call makes share the block's methods, compiled once. At each
evaluation the block's statements other than its declarations run, in their
order, with the evaluation's class as `self` and as the block's one parameter
(`Class.new { |k| ... }`). Such a class is never freed. These forms still
answer one class for every evaluation, as before:

- a block with a statement that may not run again on each class: one that
  reads or writes a class-level instance variable or a class variable, that
  yields, returns, breaks, calls `super`, opens a class or writes a constant,
  that declares with computed arguments (`define_method`, `attr_reader name`),
  that reads the frame it runs in (`block_given?`, `binding`, `__method__`),
  or, ahead of a declaration, that calls a method the program defines, calls a
  method on the class (`self.foo` before `def foo`) or hands the class to a
  method the program defines (to any method, in a block with a `def self.`);
  a block with parameters other than one; a block whose declarations run a
  hook the program defines (`included`, `extended`, `method_added` and their
  kin). The block runs once, where the call is compiled;
- a superclass whose instances are laid out as a builtin's or as a builder's:
  an exception class, a Struct or Data class, a subclass of Array, Hash, String
  or Time, a native or C-extension class, or a builtin superclass other than
  `Object`; and a superclass whose chain has an `inherited` the program
  defines (its own, an ancestor's or an extended module's), which runs once,
  where the call is compiled, as the block's statements do. Without a block
  such a call is refused at compile time;
- a constant write's value (`Foo = Class.new { ... }` in a block, a lambda
  or a loop), which defines the one class the constant names.

In a program with one of these forms evaluated more than once (a
`Struct.new` or `Data.define` evaluated more than once counts as one), a
`Class.new` or `Module.new` without a block evaluated more than once is
refused at compile time: its classes would be its own while the form's are
one, and a program mixing them would answer some identities right and others
not.

The classes one call makes share one set of class-level instance variables
(`@count` written in a `def self.` method) and the methods `define_method`
adds to any of them at run time, and which branch of a `def` under a
condition (`def m = 1 if c`) ran: the first evaluation's. An evaluation
whose condition takes another branch raises NotImplementedError there,
naming the def. A `Method` taken from such a class
(`k.method(:new)`) answers its readers (`name`, `arity`, `owner`,
`parameters`, `source_location`, `receiver`, `inspect`, `to_s`, `==`,
`hash`, `class`), and is refused at compile time where the program calls any other
method on it (`call`, a bind, `to_proc`, `then`) or hands it where the
compiler cannot follow it, since it would run the call's compiled class.
A `bind_call` on the lookup itself (`k.instance_method(:m).bind_call(o)`)
binds a method a class owns as CRuby does: `o` must be an instance of
that class, else TypeError names it. A method the block defines is owned
by the class `k` holds alone, so an instance of another class the same call
made raises; one `k` inherits from its superclass binds an instance of that
superclass or of any class under it, the classes the same call made among
them. A method a module `k` includes owns is bound only to an instance of
`k`: an object of another class raises TypeError, and a value of a builtin
type (a String, an Integer, nil, an Array) is refused at compile time, where
CRuby binds any object.

A `Class.new` or `Module.new` block that captures outer locals is refused at
compile time for constant assignments, local assignments and reachable method
returns. An unreachable method remains pruned, including any captured
class-building block in its body. A Proc or lambda that nothing reads, whether
held by a local, a constant, an instance variable or a global, does not consume
the capture refusal either. Reachability is approximate in the other
direction: a Proc passed to a method that never calls it, and a method called
only from an uncalled lambda, count as reachable, so a capture inside them is
still refused. With `--defer-refusals`,
it retains the runtime `NotImplementedError` instead. Locals defined inside
the class-building block are not outer captures.

A local that the scope writes once, before the block, with a literal is no
capture: the block reads the literal. A number, Symbol, true, false or nil may
be read anywhere in the block, and a String wherever it is interpolated. An
Array, a Hash or another String must have that one read, not inside a nested
block or loop (`names.each { |n| define_method(n) { n } }` reads `names`
outside the `each` block), and no block or loop may stand between the write
and the `Class.new`, which would then build several classes from one object.
A local under `defined?`, and a `Class.new` in a `begin` whose rescue may
`retry`, are refused as before.

So does a class method that only includes or prepends a module it makes from
its arguments (`def self.fields(*names) = include(Module.new { ... })`), where
a class body calls it with literals (`fields :a, :b`): the call becomes the
`include`. The module may be held in a local first (`m = Module.new { ... }`
and then `prepend m`), and its methods may call `super(...)`. It may answer a
parameter, `self`, `nil`, `true` or a symbol after that, where the class body
does not use the value, and the call may be given a method definition (`memoize
def area = ...`). The method is the class's own, a superclass's or an extended
module's, defined ahead of the call, and the one method of its name in the
program, which nothing removes or undefines; it takes required and rest
parameters only and reads nothing of its own call (`__callee__`, `binding`);
and one defined in another class or module, or in a `class << self`, reads no
constant but `Module`, no class variable and no `Module.nesting`, as each could
mean another there. `extend(Module.new { ... })` in such a method is refused.

A non-constant superclass expression is refused in reachable code, with or
without a block and regardless of the assignment target, other than
`Class.new(self)` in a class method (`def self.define(...)`, a `def` in
`class << self`, or `def Base.define(...)`). That form is split over the
classes self can be that the program defines: the class itself and its
subclasses written as `class Sub < Base` or `Sub = Class.new(Base)`, nested
ones included. Each evaluation makes a class of its own under the class
self is, as CRuby does, so two calls on one class answer different classes
with that superclass, and a call on another subclass answers one under it.
The block may hold the declarations a constant superclass's block may, and
two statements that read the method's locals: a `define_method` with a
literal name whose block closes over them (under an `if` or `unless` on the
locals alone, too, where the method is there only when the condition held),
and a `class_eval(&block)` (or `module_eval`, `class_exec`, `module_exec`
with no argument) of a local, under `if block` or `if block_given?`, whose
block then runs on the class that was made. Where a block handed to the
method may define methods (a `def` or a declaration in some block the
program turns into a Proc), that `class_eval` raises NotImplementedError
where it runs with a block, since the def would not land in the class; a
block of statements alone runs as CRuby's does. A `define_method` block
that returns, breaks at its top, yields, calls `super` or asks about its
frame, one with keyword parameters, a captured local the method also
writes, and any other statement
reading the method's locals keep the capture refusal. A call where self is
a class the program does not define (one `Class.new` made at run time, an
anonymous subclass) raises NotImplementedError where it runs. Pruned scopes
are not refused. Even `base = Base`
aliases are not supported yet; use `Class.new(Base)` instead. A constant alias
of a class (`S = Base; Class.new(S)`) is accepted but loses Base's methods, as
it did before.

Constant builtin parents use the same lowering where supported; for example,
`Err = Class.new(StandardError)` works without a block. Array and Hash retain
the no-block refusals described above.

---

## Partial / relaxable limits

The restricted C extension API provides `rb_obj_class` and
`rb_class2name` at runtime. They read the object's class and its name directly,
so Ruby overrides of `class` and `name` do not affect them. The recorder refuses
these runtime queries during `Init_`; extensions still require source
compilation against the restricted headers rather than loading a CRuby binary.
`rb_const_defined` is answered during `Init_` only, from the extension's own
definitions so far and the builtin classes the recorder knows, never from the
program's Ruby, so the recorded `Init_` and the one the program runs take the
same path: an extension that asks whether its Ruby half already defined a
class (racc's `Racc::Parser`) defines it itself, and the program's class body
reopens it. Outside `Init_` it raises RuntimeError. `rb_const_get_at` looks
in the ancestors too, as `rb_const_get` does.

Limited today, but additively fixable; listed roughly easiest-first.

| Feature | Today | Path to relax |
|---|---|---|
| `private_constant` | a read through a scope the program names (`P::A`, `::P::A`, `Sub::A` for one a superclass holds, a call on a private class read so) raises CRuby's NameError, "private constant P::A referenced", and `defined?(P::A)` is nil; a lexical read and `const_get` read the constant. The declaration is taken as made wherever the read stands, so a path read the program runs ahead of the `private_constant` raises too. A read through a value (`k::A`, with `k` a local holding the class, `self::A`, `self.class::A`) raises the same NameError, naming the class that holds the constant. `public_constant` of the name in the same class makes it public again. `Module#constants` leaves a private constant out. | constants are resolved when the program is compiled; a read the run makes before the `private_constant` would need the visibility kept beside each constant at run time |
| A top-level def that reads self (an instance variable, `self` or `super` in its own body) and that the program also names in an `alias` or `undef` at the top level, or that is written where its value is used (`x = (def m = @a)`), run on another receiver than main: a public one called with an explicit receiver other than `self` (`"s".m`, `Object.new.m`), or any one reached by a `send` on such a receiver (`"s".send(:m)`) | refused at compile time; a call on main runs it. A call with no receiver from a class's method or body runs it with main as self, so it reads main's instance variables. A top-level def of any other kind runs on its caller | such a def is lowered once, with main as self, where any other one that may run on another object is a method of Object |
| `method_defined?` and its kin (`public_`, `protected_`, `private_method_defined?`) on a builtin class or module, or on a class of the program for a name it does not define | answered with a literal class and name from CRuby's own instance methods of each core class and module (`src/core_class_methods.inc`, regenerated by `tools/gen_method_names.rb`), through the builtin classes and modules above the class; a polyfill's `unless method_defined?(:m)` on a builtin class that has `m` drops its def, so a call reaches the builtin (and is refused where Spinel does not implement it). A method a C extension or a library adds to a core class (json's `Object#to_json`) is not in the table, so it answers false unless the program's Ruby defines it; a builtin above the class that the table does not list (`Errno::ENOENT`) is refused | regenerate the table from a CRuby with those libraries loaded, or add the library's classes |
| A def a method's body makes (`def self.setup = App.class_eval { def send(*a) = 1 }`) of one of those names (`send`, `public_send`, `method`, `extend`, `instance_eval`, `define_singleton_method`, `singleton_class`, `instance_variable_set`, `to_enum`, `enum_for`, `display`, `!~`; `loop`, `catch`, `raise`, `block_given?`, `binding`, `caller`, `proc`, `lambda`, `Integer` and its kin called with no receiver), or of a name a Struct has, called before that body has run | the call runs the def as if the body had run, where CRuby runs the core's; every other core name (`open`, `puts`, `format`, `system`, `then`, `dup`, `to_s`) is the core's until the body runs | the core's method of these names is a form the compiler lowers at the call, which the method that chooses by the version cells cannot call for its caller |
| `respond_to?` and the method lists naming a method a method body defines (`def self.setup = (def m = :m)`), before that body has run | answer as CRuby does, false until the body runs, where the program's own readers ask (the version cells tell whether it ran): a `respond_to?` of a name or of one the run computes, `x.methods` and `x.public_methods` on a typed object or a boxed value of several classes, `x.public_methods(false)` on an object with no singleton method, `K.instance_methods` and its `public_` forms on a constant (a class or a module), and `K.instance_methods(false)`, and `instance_methods` or `public_instance_methods` with no receiver or on `self` in a class body, a class method or a block, lambda or proc in either; but true from the start where the reader is reached from the defining body through an unfollowable `super`, a dynamic `send`, or a Proc kept in a constant, where the reader makes a lambda or calls a block it takes, where the body passes its block on to the reader, and where the body calls itself; where the list has a receiver that is neither a constant nor an object (`x.class.instance_methods`) or is a module value held in a variable; where the object that `x.public_methods(false)` lists has a singleton method of its own and is typed (the next row); where the receiverless list is in a `class << self` body or a block that rebinds self (`instance_eval`, or a `class_eval` or `class_exec` other than one on a class a constant names or on a class body's self), which raises NotImplementedError when it runs; where the body also makes a non-public def or a visibility word the next row leaves applied from the start; in a program that defines `respond_to_missing?`, where a `respond_to?` or `method_defined?` names the method (their answer is the table's there; an instance list that does not name it reads the cells), and for a class method also its lists and a Method's maker; and, on a class that extends a module whose method a body defines, where a list that answers from the table may name it | these readers answer from the compiled method table; reading the version cells for them, as the others do, relaxes each |
| `K.singleton_methods` at the top level after a `send` whose name the run computes (`send(["make", "x"].join("_"))`), in a program whose methods define class methods of K (`def make_n = (def K.n = 0)`) | the list names every such class method, also one whose defining method never ran, where CRuby names only those defined so far (`[:n, :x]` for `[:x]`); the same list inside a method, or with no computed send ahead of it, reads the version cells and answers as CRuby does | the record takes a computed send as able to run any method, so the list folded at the top level after it counts every def in a method as run; reading the cells there, as the list in a method does, relaxes it |
| `singleton_methods` of a class of the program under a builtin (`class S < String`), a Struct or an exception, and of main and `ENV` held in a value of several kinds | asked of the class's constant, refused; of a value that may be such a class (`[S, 1].each { \|v\| v.singleton_methods }`), a `NotImplementedError` naming the class when it is one; main and `ENV` in such a value raise `NoMethodError`. An instance of such a class lists its own as CRuby does | the class's list holds the builtin's own singleton methods too, whose rows are not all recorded (`Exception.exception`, `Hash.ruby2_keywords_hash`) |
| `x.public_methods(false)` on an object that has a singleton method (`k = K.new; def k.m = :s`, `k.extend(M)`) of a class with a method a method body defines | lists the class's method from the start, where CRuby lists it once the body ran (`[:cm, :m]` before it, CRuby `[:m]`), when the object is typed; a boxed receiver answers as CRuby does. The methods of a module the object extends are left out of the list, so `k.extend(M)` with a public `e` in `M` does not list `e` | the list reads the cells of the class the object is of, and the singleton class has none of its own for the names it supplies |
| A visibility word with literal names (`private :m`, `protected :a`, `public [:b]`, `private def m`, `private_class_method :m` or `"m"`, `public_class_method def self.m`, `module_function :m`), or a literal `send` of one on self, or a non-public def that a class method's body, a `class << self` it opens or a block a class body runs makes | each call and reader answers with the visibility CRuby gives the method there: the method's own until the body runs, the word's after it. A word under a condition the run decides (`private :m if c`, `c && private(:m)`, one after a statement that may raise) changes a name only where it runs, and one whose names follow a name that a method's body or a `class_eval` block may or may not have made (`private :zz, :tail`, `zz` defined under an `if`, in a rescued begin or in an iterator's block) changes the names after that one only where it is present: the call, `respond_to?`, `public_send`, the lists of a class's own instance methods and the `method_defined?` kin read a visibility cell the word writes name by name, and the word raises NameError at the first name no method has, as CRuby's does (in a class whose chain the record cannot follow, a name made that way counts as present, as it did; a program that defines `method_missing` or `respond_to_missing?` may make the chain one it cannot follow, but the hook alone no longer keeps the word from testing the name). Applied from the start instead in a class method a call may run on a subclass (a class of the program names it its superclass, or a superclass no constant names, a `Class.new` with a superclass or a `dup` or `clone` of a constant may make one, and a call of the method is on another receiver than a constant that holds the class itself (one that no write but its class header may bind anywhere in the program, reached or not, and that names no other class), on self in a method or a block, or through a send, a Method or an alias), in a program that defines `method_missing` or `respond_to_missing?`, for a protected word or def a method body makes, where a call in a block whose self the source does not spell (a block handed to a method of the program, a lambda, a `define_method` block, an `instance_exec` on a local) names the method, where the body's own calls may reach a dynamic `send`, an unfollowable `super`, a `yield`, an eval or an unfollowed definition form, where the source does not spell the class self is at the word (a word in an instance method's body, on an object), or where a class body the load places or the top level also names the method in a visibility word; a class-side word or non-public class method is applied from the start where a list of an object's methods other than a class's own `singleton_methods` on a constant, a `respond_to?` whose name is no literal Symbol or whose include_all is not literal, a `public_method` naming it other than one with a Symbol on a constant, on self or with no receiver, a `send` of one of these readers, or a call of it with a block reads it. A class-side word on another receiver (`K.private_class_method :m`, `K.send(:private_class_method, :m)`) is refused at compile time where a method body names it. A word naming a method the class does not define itself on that side (an inherited method or a module's) is not applied: the method keeps its own visibility, before and after the word runs. A class body's conditional word over an inherited method or a module's is the exception at a call, at `public_send` and at `respond_to?`, where it applies once it runs. A class's own method lists (`public_instance_methods(false)` and the like) hold such a name from the word on, in their own order, not CRuby's. A method body's `private_class_method` or `public_class_method` naming a class method the class does not define itself (an inherited one, an extended module's, or a builtin's such as `inspect`) is refused at compile time, and a `class << self` word in a method body naming one is not applied (the method keeps its own visibility). A Module method (a visibility word, `attr_accessor`) that a class method calls on self or sends to it, where no route the record reads took it (an explicit `self.` word, `self.send(:private, def m)`, or one of the cases above that applies a word from the start), is refused at compile time. A class-side word naming a reader, writer or `attr_accessor` a `class << self` (or `singleton_class`) makes, or a class-side alias of one of these, applies as on a def: each call and reader answers with the word's visibility after it runs. So does a class-side alias of a def, for a call or reader placed in the load; one a method body, a lambda or a block makes answers public. A class-side word whose first name neither a method of the program nor a builtin class method (Object's, Kernel's, Module's or Class's: `inspect`, `puts`) has raises NameError where it runs. `module_function` a method body, a lambda or a block runs copies the def live where it runs; it is refused at compile time (`a module_function that runs after the load ... where more than one def of the method may be live`) where the body may meet two defs of the method there, and applied from the start where the module object has a builtin method of the name (Kernel's private `puts`). A `module_function` of a module body naming a method a mixin that may not have run (`prepend P if c`) may answer is refused at compile time (`a module_function where more than one def of the method may be live`); one naming a method the module has none of copies Object's (a top-level def), as CRuby's does. A non-public def these leave so is public where it is a statement of a class method's body, and refused at compile time (`unsupported call: private`) where it is the value of an endless class method (`def self.setup = (private def m = 1)`) Over a method the class only inherits, a class method's word is followed where the word is a statement of the method (`def self.open! = public(:a)`) and the superclass's definition stands as its class body left it (none is followed in a program that defines `method_missing`); also where it is in the block of a builtin iterator (`each`, `times`, `map`, `tap`; `def self.open! = [1].each { public :a }`), which runs with the method's self; a method `class << self` defines counts as a `def self.x` does. A word in any other block or lambda (a method of the program's, an `instance_eval`, a `proc`), in an iterator's block in a program that defines `method_missing` or a method of the iterator's name, or passes a `&blk` on to such a method, and one run on a subclass (`Lower.open!`), leave the inherited visibility. | the `method_missing` readers and the readers those calls reach do not read a word's version cells yet, and a word on a method the class does not define itself makes the class an entry of its own, which the record does not hold as a version |
| `private`, `protected` or `public` in a class or module body with one argument that names the method only at run time (`private [:m, 1][0]`, `private "fi" + "rst"`, a local written in a branch, a call), or a splat of such a value (`private *instance_methods(false).grep(/\An/)`) | the word changes the method the value names (each the splat's Array names), among those the body defines ahead of it, an Array's names in turn; a value that is no name raises CRuby's TypeError. A name the body does not define ahead (a method defined elsewhere, a name no method has) raises NotImplementedError where the word runs. Where a def is written in the call (`private memoize def m`, a decorator), the def counts among them too, and any other name leaves the visibility as it was; so it does in a word inside a `begin` or an `if`, one with several arguments, one of a constant, and in `private_class_method` / `public_class_method`. | the names a word may change are read where the class is compiled; one the body does not define ahead of it would need the class's whole method table at run time |
| `public_method` of an instance method a visibility word in a block names (`[1].each { private :m }`) | returns the Method, as `method` does, where CRuby raises NameError (`method 'm' for class 'K' is private`) once the word ran. A word in a method body (`def self.hide = private(:m)`) is followed on an object of one class: the capture raises that NameError once the word ran; on a value of several classes the capture is refused at compile time. A word in a class body is followed: the capture raises that NameError on a constant, on self, with no receiver, on an object of one class, on a value of several classes and on one that may be nil, by the class the object has at the run (a subclass that makes the method public captures it). Of a class method whose visibility a method body's word sets, it reads the version cells where it runs, and is refused at compile time where they do not tell it. Of one a class body's conditional word sets (`class << self; private :m if c; end`), it reads them on a constant, and returns the Method where they do not tell it: a name a builtin also answers (`new`, `name`), a class with a `respond_to_missing?`, `self` in a class with subclasses, or a class passed in a variable | the visibility asked where the capture runs, from the version cells |
| A module's visibility word past a name a method's body or a `module_eval` block may make (`module_eval { def zz } if f`, then `private :zz, :tail` in the module's body) | applied as if `zz` were there: no NameError, and `tail` private whether or not it was | a module's instance side takes no version entry, so its presence has no cell to test |
| A bare visibility word (a statement of a class's body) naming a name the class's chain does not define but some other code of the program does (`private :later` in a class with no `later`, where another class or a later line defines one), or one in a `class << self` body | does not raise NameError where CRuby does; the program goes on. A name no code of the program defines raises it, with the names ahead of it changed | the word is read as a declaration of the class's body: a name some code makes may come from a mixin or an attribute under a condition or in a block, which the record cannot place ahead of the word |
| A visibility word naming a method that a mixin or an attribute provides under a condition or in a block (`include M if c`, `prepend M`, `1.times { include M }`, `attr_reader :t if c`, then `private :t, :tail if c2`) | the word is tested as the record places the provider: it raises NameError where the provider did not run only if the record says so (as before); a `prepend`ed module's method is found, where CRuby raises | a mixin or attribute under a condition or in a block has no run-time cell the word's name test could read. (An attribute under a run-time condition of a class or module body is otherwise made where its statement runs: its calls, `respond_to?`, `method_defined?` and the method lists read the cell its statement sets.) |
| A def in a statement of a begin that is a written value, which a raise may cut (`X = begin; raise "no" unless $f; def zz = :zz; 1; rescue RuntimeError; 2; end`), then a visibility word naming it | the def is taken as made: with the raise taken, a bare word passes where CRuby raises NameError at it, and where the def ran, a word inside `begin ... rescue NameError` is not applied (`zz` and `tail` stay public, where CRuby makes both private) | the statements of a begin that is the value of a write are not on the statement path of the load record, so the def has no point the word can be ordered against |
| A visibility word under a condition the run decides on a class method or a module's (`private_class_method :m if c`, `public_class_method :m if c`, `module_function :m if c`), or past a name a method's body may make | applied as if it ran, or as if it stopped at the name | the class side's version cells; the instance side's words read theirs |
| A visibility word under a condition the run decides on an `attr_reader`, `attr_writer` or `attr_accessor` name (`private :tail if c`, `tail` an attribute) | applied as if it ran | an accessor's version has no face entry that reads the visibility cell |
| A visibility word in a method's body that names a name a `class_eval` block makes, or a word a program runs more than once (`def self.hide = private(:zz, :tail)`) | the word is read once for all its runs, not as each run goes (names it changes only in one run answer as in the other) | the word's names depend on the cells of each run, which the body's own version does not hold |
| `def zz = :zz if cond` at a class body (a def under a condition at a load point), then `private :zz, :tail` | the word is applied as if the def ran: where `cond` did not hold it raises no NameError at `zz` and makes `tail` private, where CRuby raises NameError at `zz` and leaves `tail` public | the lowering's selector tells whether the def ran, no version cell the word could test |
| A def a `class_eval` block makes under a condition, whose name a builtin method of the class answers (`def b`, String#b), run with its condition false | a call and `respond_to?` of it answer as if the block ran | such a name gets no version cell; the same shape under any other name is read from its cell |
| A visibility word that takes a def as an argument past a name a method's body or a block may or may not have made (`private :zz, def tail ... end`, `zz` defined under an `if`) | the def is made private where CRuby's NameError at `zz` leaves it public: the word's visibility is applied to it whether or not the word reached it (the NameError itself is raised) | the def's visibility is the word's by construction, with no cell of its own to test |
| A module's method a method body defines later (`def self.setup = (def j = ...)`), in a class that mixes the module in with `prepend`, `include` or `extend` | a call before that body runs finds the method behind the module's copy (the class's own def, the superclass's) or none (`method_missing`, NoMethodError), as does a `super` from a method in front of it, and a Method's `super_method` finds the method behind it or is `nil` (it never calls `method_missing` or raises), for a later prepend's copy and a prepend in the class body in front of its own def, and for an include's copy behind a later mixin's; not covered: an include or an extend in a class body in front of no method of the class's own; a class's own def that is itself a method body's version behind such a prepend; a conditional prepend behind another prepend (the table takes it for a copy that is always there); a `super` that finds no method, which raises NoMethodError where CRuby calls the class's `method_missing`; and a program that defines `respond_to_missing?`, where the body's version is not late (the row above) | the call plan holds one entry for each late position of the class's chain and answers each from its versions' cells (docs/internals/load-model.md, "Late layers of a class's chain"); each gap is a position kind or a `super` target the entries do not read yet |
| A method the syntax calls by itself, redefined while the program runs: a pattern's `deconstruct` or `deconstruct_keys`, an interpolation's `to_s`, a `when` clause's or a pattern's `===` (an object's, or a class's `self.===`), where the call may run both before the name's first definition and after it (a def that follows the call in a loop), where a method body or a `class_eval` block in one makes a definition, where a `when` names a class held as a value (`when k`), or, for `to_s`, where the definitions take optional parameters | the call runs the last definition; elsewhere it runs the definition live where it runs, as a written call does | the state with no definition yet needs an answer of its own per call (no match for a pattern, Kernel#to_s, Object#===); a definition a method body makes, one the class value's run-time dispatch can tell; an optional-parameter `to_s` an entry that takes none |
| `Exception#backtrace` / `Kernel#caller` | a release build's `Exception#backtrace` is the raise point's frame alone, `file:line:in 'label'` as CRuby's first line reads (and so is the first line of `full_message` and of the report of an uncaught exception, with no `from` lines). The raise point is a `raise` / `fail` with arguments, `Hash#fetch`'s KeyError, and the ZeroDivisionError of an Integer `/`, `%`, `div`, `modulo` or `divmod` on an Integer the compiler holds unboxed (`/=` and `%=` too); an exception any other builtin method raises (`nil.foo`'s NoMethodError, `Array#fetch`'s IndexError, a boxed Integer's division, which is every Integer's under `--int-overflow=promote`) has `[]`, as a raise in a `builtins/` method's own code has. A file a program requires is named by its full path, as CRuby's. `Kernel#caller` returns `[]` in a release build, and `--exceptions=abort` reports `Class: message` alone. Two exceptions that one raise point raised have the same backtrace whoever called its method, so `Exception#==` cannot tell their callers apart: an exception class's inherited `==` reads two such (of one class and message) as equal, and the `super` in an `==` of its own as unequal unless one is a copy of the other. A `--debug` build, or `-g` with `-O0` / `-O1`, names each frame `file:line:in 'Class#method'` with the file the method was written in and the line of the call. A frame on a line of a block that runs in its method (a block given to a yielder or an iterator the compiler expands in place) reads `block in Class#method`, or `block (2 levels) in ...`, as CRuby's does; the yielder's or iterator's own frame between them is not shown, and a line holding both a one-line block and other code of the method counts as the block's. The line comes from the build's own debug info, through `addr2line` on Linux (which must be installed) and `atos` on macOS (reading the `.dSYM` the build leaves beside the program); without them a frame has no line. `-g` at the default `-O2` drops the frames the C compiler inlined (a method called from one place usually is), so use `--debug` for a backtrace | a release build keeps no frame stack: its raise point stores its one frame as static data, and every frame would need a pc→line table in every binary (#7658) |
| `Exception#backtrace_locations` | Thread::Backtrace::Location objects of the frames `Exception#backtrace` answers, so a release build's is the raise point's alone (and `[]` where `backtrace` is `[]`); a `--debug` build's are its frames. `absolute_path` is the path expanded against the directory the program runs in | the Locations are made of the frames' Strings when they are read, so a program that never asks keeps none |
| `rescue P::Name` where `P` holds no constant `Name`, in a program that defines `const_missing` or names a constant through `const_set` or `autoload` with a computed name, or where `P` is a native class | the clause matches by the last name: it catches a class `Name` of the top level or of another module, and otherwise passes to the next clause, where CRuby raises NameError from the clause (or calls `const_missing`). Elsewhere the clause looks the path up as CRuby does: a name `P` does not hold raises NameError (under a class or module the program writes, a builtin one, `Errno`, `IO`, `Encoding`, `Socket`, `JSON`, `Zlib` and the like), a constant that holds no class (`Float::INFINITY`, `IO::SEEK_SET`) raises TypeError, and a module that includes `Errno`, `Math` or a package's module reaches their exception classes (`MyErrno::ENOENT`) | resolve the clause's class through the path, not by its last name |
| `Process.daemon` | works as CRuby's (fork, new session, `chdir("/")` and stdio on `/dev/null` unless `nochdir` / `noclose`) in a program that has not started a thread yet, which is where servers call it; after the first `Thread.new` it raises `NotImplementedError`, since the worker pool and the collector's helpers are OS threads a fork leaves behind. It raises `NotImplementedError` on wasm32-wasi and Windows, where there is no fork, as CRuby does | rebuild the scheduler's workers and helpers in the child, keeping only the calling thread, as CRuby does after a fork |
| A receiverless call to a builtin's method (`size`, `reverse`) in a Proc that `instance_eval(&pr)` / `instance_exec(&pr)` binds to a String, an Array or another builtin value at run time | is the bound receiver's, as CRuby's is, where the call is at the Proc's own level. One in a block nested in the Proc (`proc { [1, 2].map { \|i\| size + i } }`) stays main's, and raises NameError. | |
| SIGINT / SIGTERM with no `trap` | raises `Interrupt` (`#signo` 2) / `SignalException` (`#signo` 15) in the main thread, as CRuby does, so `rescue` and `ensure` run; unrescued, it flushes its output and ends by the signal (a parent reads 130). The raise lands between statements, never inside the allocator, the collector or stdio: in a blocking read, wait or sleep at once, elsewhere at the next method on a call cycle or loop back-edge. A loop that counts to a known bound inside another loop, or a builtin iterator such as `map` or `select` over an Array, a Hash or a Range, runs to its end first (a walk of an Enumerator takes the signal at each value it pulls), unless its pass reads what a String holds (a `length`, a `count`, a `split`, ...), which takes it at that pass, and one that counts over a body that runs no code takes it ahead of its next run of up to 1024 passes. In a program that starts a thread the signal is taken as a `trap` is, whichever OS thread it reaches, and the raise lands in the main thread at its next safe point or in its wait (a `sleep`, a `join`, a `Queue#pop`, a read) | a raise from inside a signal handler would leave the allocator, the collector or stdio half-updated |
| `class Thread` / `class Fiber` reopenings, `Thread.attr_accessor :x` / `Fiber.attr_accessor :x` (activesupport's IsolatedExecutionState) | supported | a reopening's instance methods take the runtime handle as self (a yielding one, or one a module it mixes in defines, is called through its proc form with the call's block, as a String reopening's is), and `Thread.current` / `Fiber.current` reach them (also through a class value or a class held in a poly slot). A thread's attribute lives in its thread-local table under a private key; a fiber's in a table of the fiber's own that a new fiber does not inherit (an attribute on a fresh fiber is nil). An instance variable of a reopening's instance method, or of a module only Fiber (or only Thread) includes or prepends, lives in that same store under the attribute's key, so `@x` and an `attr_accessor :x` there agree (fiber-annotation's `Fiber::Annotation`); an `initialize` a module prepended onto Fiber defines runs on each new fiber before its body can start, and its one `super(**opts, &block)` applies the keywords Fiber.new takes (`blocking:`, `storage:`; another raises ArgumentError as in CRuby), where the super names its keywords as a keyword hash and hands on the method's own block; one in a block that runs with another self, or in a module also mixed in elsewhere, is not rewritten. `thread_variable_get` / `_set` / `?` share the store `Thread#[]` / `[]=` / `key?` keep: one table per thread for both, where CRuby's `[]` is fiber-local |
| `Thread` real parallelism | implemented as a true M:N runtime (no GVL): N OS workers (`min(online cores, SPINEL_WORKERS)`) run green threads in parallel over a stop-the-world GC, with real `Mutex`/`Queue`/`SizedQueue`/`ConditionVariable`. A monitor thread timeslices CPU-bound threads (~10ms quantum) so a thread looping without yielding cannot starve its siblings (it signals the worker with `SIGURG`, overridable via `SPINEL_PREEMPT_SIGNAL`). The single-threaded archive is unchanged (a non-`Thread` program is byte-identical) | the N workers run per-worker run queues with work stealing, and `Kernel#sleep` and blocking I/O are scheduler-aware (a sleeping / I/O-blocked thread frees its OS worker). preemption is taken at safepoint polls (loop back-edges), so a thread spending a long time inside a single runtime call with no poll yields only when that call returns, and a nested `while i < a.length` loop that stores no element yields at its enclosing loop's back-edge, up to one pass over the array late, as a builtin iterator such as `map` yields when it returns (a pass that reads what a String holds polls at that pass), and a loop that counts over a body that runs no code yields ahead of its next run of up to 1024 passes; concurrent allocation is thread-safe (heap-lock-protected allocators, atomic heap byte counters, per-worker object pools) but every allocation still crosses one global heap lock; remaining work: fully async (signal-interrupted) preemption of such regions, and per-worker allocation buffers (TLAB) to make allocation-heavy parallel code scale. See [docs/thread.md](thread.md) |
| `Marshal` of user objects | primitives + Array + Hash + Bignum + Complex + Rational + Regexp + a bare `Object.new` + plain user objects work, including cyclic and shared references (`Marshal.dump`/`load`, CRuby 4.8 wire format, byte-compatible for the supported subset) | A user object dumps/loads through a compile-time-generated per-class dispatcher. Supported ivar types: scalars (Integer/Float/String/true/false/Symbol/Bignum), Regexp, `poly` (mixed) ivars, nested user objects, and Arrays and Hashes of any element kind. An ivar typed as an Array or Hash of one element kind loads as a copy of the loaded container, and every other reference the load makes to that container (another such ivar, an untyped ivar, an Array element, a Hash value, the loaded value itself) is to the same copy, so sharing round-trips as in CRuby. An ivar whose type the program's own code fixes takes a value of that type (or a nil, where the type has one): a stream that holds another class for it is a `TypeError` naming the ivar. A container that ivars of two different element kinds hold, or that the load also holds where it cannot be set again (a Hash key or default, an element of another container such an ivar copies, an ivar of a Range subclass instance), is a `TypeError` on load, as the two would come back as two objects. A class with a `marshal_dump` is written as CRuby writes it, a `U` record of the class and what `marshal_dump` answers, and such a record loads as a new object of the class handed to its `marshal_load`. A class with a `_dump` (and no `marshal_dump`) is written as a `u` record of the class and the String `_dump` answers, its encoding beside it unless it is binary, and such a record loads as what the class's `_load` answers for that String. `Marshal.load` takes a Proc and `freeze:`; a Method, or another object with a `call`, in the Proc's place is a `NotImplementedError`. The Proc is handed a container before an ivar of one element kind copies it, so one the Proc keeps, or answers in its place, is not the ivar's object: a later change to either does not show in the other |
| Mixin lifecycle hooks (`def self.included(base)` / `def self.extended(base)` with one required parameter) | fired for `include M` in a class body and `extend M` in a class or module body, with a literal module name; and for `include M` and `prepend M` in a `class << self` or `class << K` body, with the singleton class for `base` (a spliced hook that assigns to `base` is refused there; one called for a `return` of its own is not) | the compiler splices the hook body after the declaration and substitutes the receiving class/module for `base`; this is static expansion, not general runtime hook dispatch. A hook body with a `return` of its own (not one in a `def`, a lambda or a `define_method` block) is not spliced: the declaration calls `M.__send__(:included, self)` (or `:extended`), so `base` is a value there and a call that shapes it (`base.attr_accessor`, `base.extend`, `base.class_eval`) is refused. An `included`, `prepended` or `extended` hook whose body mixes in a module that re-enters an enclosing hook (`base.include M` in `M.included`, directly, through a cycle of modules, or through a `class_eval` / `module_eval` string) is refused as a recursive mixin hook, also when a run-time condition such as a global flag ends the recursion in CRuby. Such a hook that assigns to its parameter in a statement ahead of its `super` (`base = other if c` then `super`) is refused: the `super` mixes the module into the value the parameter holds then, which may be no includer. An `append_features`, `prepend_features` or `extend_object` hook whose body mixes the same module into the same class again (`base.include Feature` in `Feature.append_features`) is refused as a recursive mixin feature hook, also when a run-time condition such as a global flag ends the recursion in CRuby |
| A feature hook (`append_features`, `prepend_features`) of ActiveSupport::Concern's shape (`@_dependencies`, `base.instance_variable_defined?`, `base.class_eval(&@_included_block)`, `base.include(dep)` over a list, a stored block run on the includer), which the compiler does not expand at the mixin | the hook's body is not run as written; what the program sees of it is reproduced: the dependencies a concern records are mixed into the class ahead of it, `ClassMethods` extends the class, and the block given to `included` runs in the class's body, as the hook would make them. A stored block that defines a method and cannot be expanded where the module is mixed in is refused at compile time | the mixin's place in the class's ancestors and the methods the hook makes are fixed at compile time; the record follows the shape of the hook rather than running its statements. A write, call or definition of the hook's own beyond those (a global it sets, a method it defines elsewhere) does not happen. The same holds, silently, for a hook with a parameter beside `base` (`def append_features(base, extra = nil)`) and for one in a program that defines its own `include`: the mixin is made, the rest of the hook is not run. A hook that does more than its super in a block of `Class.new` or `Struct.new`, or one a `remove_method` under a run-time condition may have left in place, raises NotImplementedError where the mixin runs (and where the removal did not run) |
| Inheritance lifecycle hook (`def self.inherited(sub)`, `def inherited` in `class << self`, or `def inherited` in a module the class extends) | fired once per subclass, before its body runs, for `class A < Base` with a constant superclass (one built by `Struct.new(...) do ... end` too), through the nearest ancestor that defines it (a private hook too), with the hook the superclass has where the class is made: a class made before the hook is defined (or before the module that brings it is extended), or after the hook was removed, fires nothing, as in CRuby, and a later reopening of a class fires nothing. A hook under a run-time condition, or one a class method defines, fires once its branch or that method has run | the compiler places `Base.__send__(:inherited, self)` first in the subclass's body; this is static expansion, not runtime hook dispatch. `X = Class.new(Base) do ... end` fires it before the block runs, with the class not yet named, as CRuby does. A class made between two `extend`s that each bring a hook runs the hook in force where it is made. A superclass held in a variable (`class A < k`, `Class.new(k)`) and a module extended through anything but a constant are refused at compile time |
| Method lifecycle hooks (`def self.method_added(name)`, `singleton_method_added`, `method_undefined`, `method_removed` and `singleton_method_removed`, in the class, its singleton class or a module it extends) | fired where CRuby fires them, for the class or module whose body adds, undefines or removes the method: a `def`, `attr_*`, `define_method`, `alias` and `alias_method`, `module_function`, a `def` given to `private` and `undef` / `undef_method`, in a class or module body or in a `class << X` body (the hook is called on the class), and literal `remove_method` declarations in a class or module body (`method_removed`) or a `class << X` body (`singleton_method_removed`), and a visibility word that gives the class an entry of its own for an inherited method and changes its visibility, with the hook the class has at that point (a def before the hook is defined, or after it was removed, fires nothing) | the compiler places the call after the statement that adds the method in the class's body; this is static expansion, not runtime hook dispatch. A `def self.m` in a class method's body, or a `def K.m` in a method body, a lambda or a proc, fires `singleton_method_added` each time it runs, with the hook the class has then. That holds for a def the record can follow as a version of its class (docs/internals/load-model.md, "Versions bodies make"): a def of a name the program also makes a non-public entry of, in any class, or names in a visibility word, fires none. A method added from a method body in another way (a `def m`, a def in a `class << self` there, a def in a block an iterator runs, or one whose value the body keeps: `x = def self.m`), from a `define_method` of a computed name, or by `class_eval` in a frame of its own (a top-level `K.class_eval do ... end`) does not fire it. A removal in a method body remains restricted when the corresponding hook is present |
| Methods added to `Class` (`class Class; include M; end`, `Class.class_eval { include M }`, a `def` in either) | a class method of every class: `Klass.m`, `String.m`, and a bare `m` in any class body. Refused at compile time, naming the line: `Class.class_eval` anywhere but a top-level statement, a `class Class` the top level holds in a block, a lambda or a value, and `class Class < ...`. On a builtin class, a class-level `@ivar` that a method added to `Class` and a method added to `Module` both name is two variables where the two hold values of different types | a nested or conditional addition would need the methods to exist only once it has run; the two reopenings type their variables apart |
| External `Enumerator` -- `.each` with no block is only an Enumerator on `Array` / `Range`, not on an arbitrary user method | mostly supported | `Array#each` / `Range#each`, and `Integer#times` / `#upto` / `#downto`, with no block return a working external Enumerator (`#next` / `#peek` / `#rewind` / `#size`, `loop` stops on `StopIteration`). `Enumerator.new { \|y\| ... }` is a fiber-backed generator (`y << v`, `y.yield(v)`, and the bare `y.yield v` without parentheses, plus `#next` / `#peek` / `#rewind` / `#take` / `#first`, infinite generators work). `Enumerator::Lazy` over an int range (incl. endless) or int array fuses map/select/reject/filter/take_while chains terminated by `first(n)` / `to_a` / `force`, or by `each { }` / `each_with_index { }` after a stage. The chain may be held in a local or answered by a method with no parameters. A chain anywhere else (returned from a method with parameters, passed on, held in an instance, class or global variable, a constant or a container) is an object with the methods of the next row. Written with `&.` at every link from `lazy` to that terminal (`v&.lazy&.map { }&.first(2)`), the chain answers nil where `v` is nil and is fused otherwise, also with the `lazy` held in a local (`m = v&.lazy; m&.map { }&.first(2)`) or a link in parentheses. With a plain `.` after a `&.`, the nil test stays at each `&.`: forced by `.to_a` or `.force` (`v&.lazy&.select { }.to_a`) the chain answers for a value that is not nil, but on nil raises NoMethodError for `lazy`, where CRuby answers nil's `to_a` (`[]`) or raises for `force`; forced by `.first` or `.each { }` (`v&.lazy&.map { }.first(2)`) it raises NoMethodError for `lazy` on a value that is not nil; with the `.` right after `&.lazy` (`v&.lazy.map { }&.first(2)`) its NoMethodError on nil names `lazy` instead of the next call, and with a second `&.` stage after it the program fails to compile. A `v&.lazy` used on its own has no value: `v&.lazy&.class`, or `v&.lazy` returned from a method and forced by its caller, raises NoMethodError for `lazy` on a value that is not nil, and `(v&.lazy).class` answers `Enumerator::Lazy` for nil. Forced through `&.` by a call that is not one of those terminals, `&.size` fails to compile, and `&.each { }` or `&.eager` raises NoMethodError for `lazy` on a value that is not nil. A `v&.lazy&.map { }` held in a local and forced through `&.` (`l&.first(2)`, `l&.to_a`) answers nil for a value that is not nil; one ending in a `select` is fused. Chained block→`.to_a` forms (`each_slice(n).to_a`, `filter_map`, `map{}.to_a`) also work. The block form of `map`, `select`, `reject`, `find_all`, `sum`, `inject`, `each_with_object` or `each_entry` on an Enumerator (`e.map { }`, `e.select { }`) reads one element at a time where the block has a `break`, and where the Enumerator is a generator's (`Enumerator.new { }`) or one with no end (an Array's `cycle`, a blockless `loop`, a call on an endless Range) that the compiler follows from where it is made: through locals, a method's parameters and what a method of the program's answers. On one it does not follow (held in an instance variable, a constant or a container, made by `to_enum`, or the Enumerator of another call on it, `e.each_with_index.map { }`) those read every element before the block runs, where CRuby interleaves them: a block that reads what the Enumerator walks (`f.getc` beside `f.each_char.map { }`) finds it already read, a generator's code between two yields runs before the first block call, and on an endless one the call does not return. `sort_by`, `to_h`, `uniq` and `zip` read every element first on any Enumerator. `e.each { }`, `next`, `find`, `find_index`, `take_while`, `drop_while`, `any?`, `all?`, `none?`, `one?`, `count`, `flat_map`, `filter_map`, `partition`, `group_by`, `min_by`, `max_by` and `minmax_by` read one element at a time, as in CRuby. |
| `each_with_index(*args)` with no block, given a splat that is not empty | `ArgumentError` (`wrong number of arguments (given N, expected 0)`) at the call | CRuby answers an Enumerator and raises the same error only once that Enumerator is iterated. Spinel builds the Enumerator from the elements, so the error comes at the call. An empty splat (the usual `def each_with_index(*args, &b) = @a.each_with_index(*args, &b)`) answers the Enumerator as CRuby does, and every other iterator that takes no argument raises at the call in CRuby as well |
| A method defined again by a later `def` (`class B; def get = 1; end; ...; class B; def get = 2; end`, at the top level, or a module's own `def self.m`) | a call the program makes as it loads (a top-level statement, a class or module body, a required file's top level, a block run there at once) reaches the definition in effect where it runs, on any receiver: a subclass's call before the subclass overrides the method reaches the superclass's, and one after a module is prepended reaches the module's. An alias made between the two names the earlier definition. The earlier definition's own body, which runs only before the next `def`, reaches the definitions in effect there, unless the program names the method by a Symbol or a String or computes a method name (then its receiverless calls of its own name reach that body, and its other calls the last definitions) | any other call in a method body reaches the last definition, whenever it runs: such a body usually runs after the last definition, and which definition is in effect when it runs is a run-time question. A method the language or a builtin calls for a call (`to_s` for interpolation and `puts`, `to_str`, `to_int`, `to_ary` and `to_a` for a conversion, a Range's `succ`, a copy's `initialize_copy`) is the definition in effect where it runs, in a method body too. The last definition is what runs for `initialize` for a `new` in a method body of a class with one definition of it; with two or more, a construction runs the one in effect where it runs, BasicObject's before any has: `new`, `send(:new)` and its spellings, `exception`, `raise K` and `raise k` on a Class value, a bare `new` in a class method, `self.class.new`, `super` in a `self.new`, and `Data#with`. A `def initialize` in a class body a lambda or a proc opens, beside another definition, is not one of them: a construction before the other runs no initialize of the program's, even after the lambda ran. Where the definitions take optional parameters, a `raise` or a `super` in `self.new` where the initialize yields (or passes its block on to a super that yields), when it may run before or after the redefinition, is refused at compile time, naming its line |
| `Array#slice_when`, `Array#chunk_while`, `Array#chunk`, and the block forms of `Array#slice_before` and `Array#slice_after`: Enumerators stored or walked by an `each { }` written on the call | A literal block on a statically typed Integer, Float, String or mixed Array runs when the Enumerator is consumed: an `each { }` takes each group as it closes. An internal walk runs the predicate in the caller's fiber. `next` and `peek` run it in the Enumerator's fiber. | A boxed receiver, a call through `&.`, and the other block calls written on the call (`map { }`) still materialize their groups eagerly. |
| A Method of `new` on a class below Array, Hash, String or another builtin class with a construction of its own, where the class defines no `new` (`class L < Array; end; L.method(:new)`), called (`call`, `.()`, `[]`, `===`, a `when`), passed as a block, handed to a method that calls it, or made a proc that is called | refused at compile time, naming the line, also where the call sits in a branch that never runs | The builtin's construction is made at each call site, so there is no compiled function the Method could bind. A Method that is only read, stored or printed compiles. On a class of the program below Object, an exception class, a Struct or a Data class, `K.method(:new)` (and `method(:new)` in a class method, on the class the call is on or one below it) is a Method as CRuby's: it is called, passed as a block (`map(&K.method(:new))`), stored and called later, curried and composed, and answers `name`, `owner` (Class), `arity` (-1), `parameters`, `inspect`, `==` and `unbind`. Call `new` directly, or wrap it in a lambda |
| `Enumerator::Lazy` as a value: a chain that no call forces where it is written (`def l(a) = a.lazy.map { }`, `@l = (1..).lazy`, `h[:l]`, `f(x.lazy)`), and a stage after `each_slice` or `each_cons` over a source that may not end | supported for `map`, `collect`, `select`, `filter`, `find_all`, `reject`, `filter_map`, `flat_map`, `collect_concat`, `take`, `take_while`, `drop`, `drop_while`, `compact`, `uniq`, `with_index`, `each_with_index`, `each_with_object`, `with_object`, `zip`, `chunk_while`, `slice_when`, `chunk`, `slice_before`, `slice_after`, `grep`, `grep_v`, `cycle`, `each_entry`, `reverse_each`, `+`, `eager`, `next`, `peek`, `rewind`, `first`, `each_slice`, `each_cons`, `each`, `to_a`, `force`, `size`, `lazy`, `inspect` and the methods of Enumerable that force it (`include?`, `sum`, `reduce`, `find`, ...); the others that answer a Lazy (`chain`, `to_enum`, a blockless `chunk`, ...) raise NotImplementedError, or are refused at compile time where the chain is written in place. So does `grep` or `grep_v` in a method that reads what the match left (`$~`, `$1`) | the program is compiled a second time with a Lazy written in Ruby (`builtins/enumerator_lazy.rb`), which only a program that needs it pays for. `is_a?(Enumerator)`, `Enumerator === l` and `when Enumerator` hold for it, but `Enumerator::Lazy.superclass` is Object. An endless one as an argument of an Array's `zip` runs out of memory. A program with an attribute, a singleton method or a Symbol named `lazy` keeps the refusal at compile time; so does one with a `def lazy`, for a `lazy` whose receiver is not an Array, Range or Hash literal or a `to_a` (a `super` in the `def lazy` answers a Lazy, except in a module's where the program has another `def lazy`), and one that defines `method_missing`, for a `lazy` whose receiver is not an Array, Range or Hash literal. A `lazy` called on a value whose class the compiler cannot bound (a parameter of a block that another method yields to) raises NotImplementedError where it is reached, unless another chain of the program brings the class in |
| `redo` in the block of an iterator whose emitter walks the body itself (a lazy pipeline's stages, `chunk_while`, `transform_values`, `Array.new`, ...) | refused at compile time, naming the line | `redo` re-runs the body in place, which needs a label after the block's setup. `each`, `times`, `upto`, `map`, `select`, `reject`, `find`, `flat_map`, `sum`, `inject`, `sort_by`, `uniq`, a comparator for `sort`, `min` or `max`, `bsearch`, `gsub`, `map.with_index`, the in-place filters, `map!`, `fill`, `product`, `tap`, `each_char`, `each_index`, a user `yield` and the other iterators that go through the shared body emitters place one; each remaining emitter would need the same. Compiled as a `continue`, it used to leave the block as `next` does |
| `$_` after `gets` / `readline` on an IO, ARGF or StringIO | set to the line read, when the method holding the call reads `$_` itself; a class's own Ruby `gets` leaves it alone, as in CRuby. A call whose receiver may be either (`[StringIO.new(s), Feed.new].first.gets`) asks at run time which one it is. A `readline` whose receiver may be a StringIO or a subclass of it with its own `gets` and no `readline` is refused at compile time | `$_` is one global here, where CRuby keeps one per method frame: a method that reads `$_` after its own `io.gets` changes the `$_` its caller reads, as a plain `$_ = v` in it does. A call in a method that never reads `$_` does not write it, so a helper's `gets` leaves the caller's alone, as in CRuby |
| `Kernel#global_variables` | answers the globals the program writes (a read or a write, and the new name of an `alias $new $old`), listed whether or not the assignment has run, and the builtin globals spinel supports; the builtin globals a read of which spinel refuses (`$-0`, `$-F`, `$-W`, `$-a`, `$-l`, `$-p`, `$=`) are not listed, where CRuby lists them | the list is fixed at compile time from the program text; a refused global has no storage or reader to name |
| A read-only global (`$$`, `$?`, `$!`, `$*`, `$<`, `$FILENAME`, `$-W`, `$-a`, `$-l`, `$-p`, `$LOAD_PATH`, `$LOADED_FEATURES` and their short names) as the variable of a `for` or a `rescue` (`for $$ in a`, `rescue => $!`) | refused at compile time | CRuby raises NameError at each assignment; every other assignment to one (`=`, `op=`, `\|\|=`, `&&=`, a target of a multiple assignment) raises NameError as in CRuby, after running the value |
| `StringIO#set_encoding_by_bom` on a UTF-16 or UTF-32 byte order mark | the mark is skipped and the encoding answered, and `#external_encoding` reports it; reads answer the bytes as an ASCII-8BIT String, and a write raises `NotImplementedError` | Spinel's Strings are UTF-8 or ASCII-8BIT: CRuby answers UTF-16/32 Strings and transcodes what is written |
| `StringIO.allocate` before `initialize` | an empty StringIO, open both ways; `send(:initialize, ...)` then opens it. `allocate` on another class whose instances are a native struct (a package's `native_struct` class) is refused at compile time, naming the form | IOError ("uninitialized stream") from every call until `initialize` |
| `IO#nonblock?` on the write end of a pipe, or on a listening or datagram socket (`io/nonblock`) | answers `false` until the program sets it, where CRuby answers `true` | CRuby 3.0 and later open them non-blocking for its fiber scheduler, and spinel's IO blocks there. A pipe's read end and a connected stream socket are non-blocking here too (they read through a buffer of their own, see Sockets), so they answer `true`, as in CRuby. `#nonblock=` is exact, and so is the block form `io.nonblock(nb) { }` written as a call; reached another way (`io&.nonblock { }`, `io.send(:nonblock) { }`) the block form raises `NotImplementedError`, as a method of a reopened IO that yields is refused by AOT compilation and the compiler writes the form around the call's block instead |
| `IO::Buffer` | the full in-memory API, CRuby-faithful: `new` (INTERNAL/MAPPED flags), `get_value`/`set_value`/`get_values`/`set_values` over all 18 type symbols (little/big-endian, `u64` round-trips Bignums under `--int-overflow=promote`), `get_string`/`set_string` (NUL-safe binary), `resize`/`clear`/`copy`/`size`, `slice` (live views, safe across a source `resize`), `transfer`/`free`/`dup`, `<=>`/`==`, `hexdump`/`inspect`/`to_s`, the predicates, the tiling bitwise family (`&` `\|` `^` `~` and `and!`/`or!`/`xor!`/`not!`), `locked`, `IO::Buffer.for(string)`/.string/.size_of, the CRuby exception classes (`IO::Buffer::AccessError` etc.), and the IO integration: `#read`/`#write`/`#pread`/`#pwrite` against an IO (one syscall each, answering the count, 0 at EOF or -errno; a blocking read on a socket or pipe parks the green thread, and the buffer is locked for the duration) and `IO::Buffer.map(file, size, offset, flags)` as an mmap view (READONLY / SHARED / PRIVATE, default 0: writable and shared, as in CRuby; munmap'd by the finalizer; `resize` refused as for EXTERNAL). Passed to an `ffi_func` pointer argument, a buffer hands C its base address for the call ([FFI.md](FFI.md)). No `require` needed, as in CRuby. A literal type symbol compiles to a direct typed accessor (the wasm-runtime / binary-protocol hot path) | `#read` serves the bytes the IO's own stream already buffered before reading the descriptor (a `getc` followed by a `read` sees the next bytes); CRuby's reads the descriptor directly and can skip what its buffer holds. The block form of `IO::Buffer.for(string)` borrows the bytes for the duration of the block. Mutable strings are locked during the borrow, and frozen strings give a read-only view. Slices and transferred views retain the String after the block and stay valid while their bytes remain in the original allocation and within the String's current length. The form without a block returns a read-only copy; `each`/`each_byte`/`values` are block-form only (no Enumerator, as with StringIO); `get_string`'s third (encoding) argument is not accepted |
| The value of `super` in `initialize` (`c = super`, `super.frozen?`, `c = if f then super else [] end`) when the parent's `initialize` is the program's own, and the value of an explicit call of the program's `initialize` (`x = o.send(:initialize)`, `p o.initialize(2)` after `public :initialize`, `def reset = o.initialize`) unless that `initialize` answers nil | refused at compile time, naming the line | an `initialize` is compiled to return nothing, since `new` drops its value; one whose value a subclass's `super` or an explicit call asks for would return its last value instead. An explicit call made for its effect (`o.send(:initialize, 5)` as a statement) runs it, and one whose visibility refuses it (a private `initialize` called on another object, a protected one from outside its classes, `public_send(:initialize)`) raises NoMethodError as in CRuby. A call in a method the program never calls is not refused |
| A call the program writes of a method an Array, a Hash, a String, an Integer, a Float, a Symbol or a Range has, on a value of that type, that the compiler has no route for | a warning at compile time, naming the class and the method, and the call raises `NotImplementedError` where it runs (see [an undefined method](#an-undefined-method-raises-nomethoderror-where-it-runs)). It used to raise `NoMethodError`, which CRuby does not | each such call is its own missing route, additive |
| `IO.popen` with a mode that names an encoding to convert to (`"w:UTF-16LE"`; UTF-8 and BINARY are taken) | refused at compile time, naming it, for a literal mode; `NotImplementedError` when the mode is known only at run time | the blockless form, a mode of both (`"r+"`, one stream pair for the child's stdin and stdout) and a mode the run decides work as CRuby's, the close reaping the child. Nothing converts the bytes to an encoding such as UTF-16LE (see *Mixed / non-UTF-8 encodings* under [Fundamental limits](#fundamental-limits-inherent-to-aot)) |
| `File.read` with `open_args:`, transcoding or unsupported option combinations | refused at compile time | Supports UTF-8 and BINARY / ASCII-8BIT encoding options, a standalone literal `mode: "r"` or `mode: "rb"`, and a standalone boolean literal `universal_newline:` for a whole-file read |
| Sockets | TCP / UDP / UNIX-domain, as IO handles -- see below | additive: each missing class and method is its own runtime binding |
| A read-only `File.open` of a named pipe (FIFO) while another thread is alive | the open returns when the writer sends its first byte or (on Linux) closes, where CRuby's returns when the writer opens; on macOS a writer that closes without sending a byte leaves the open waiting | a green thread cannot sit in the blocking `open(2)`: that would stall every thread of its worker. It opens the FIFO non-blocking and sleeps in the scheduler until the descriptor is readable, and Linux reports a writer's open on the reader's descriptor only through the data or the hangup that follows it; macOS reports only the data. The reader is asleep for the whole wait (`Thread#status` is `"sleep"`, `Thread#kill` ends it), and reads nothing while it waits. On Linux a program differs only where the writer waits for the reader's open before it writes (the reader signals after `File.open` returns, the writer writes on that signal): both then wait. On macOS a program also differs where the writer opens and closes without writing (`: > fifo`): the open keeps waiting. With no other thread alive the open is the blocking one and returns as CRuby's does |
| `IO.select`, `IO#wait_readable` and a read with `IO#timeout` set, on a named pipe (FIFO) whose writer has closed, **on macOS** | `IO.select` and `IO#wait_readable` return nil at their timeout, and the read raises `IO::TimeoutError`; CRuby returns the FIFO readable and the read returns nil. Linux returns what CRuby returns | these three wait on `poll(2)` and the scheduler's kqueue, and on macOS neither returns an event at the close of a FIFO's writer once the reader has taken the bytes. `IO#read`, `gets`, `getc`, `each_line`, `readpartial`, `sysread` and `read_nonblock` call `ioctl(FIONREAD)` and a one-byte `read(2)` with `O_NONBLOCK` set between short waits and return at the close |
| `class LoadError` / `class NameError` / `class Exception` … reopenings of a builtin exception class (activesupport's `core_ext/load_error.rb`, `core_ext/name_error.rb`, `Exception#as_json`) | supported | the class stays the runtime's: `raise LoadError, msg`, `LoadError.new(msg)`, `rescue LoadError => e`, `is_a?` and `e.class` behave as before the reopening (they used to build a shadowing user class, so `raise LoadError, msg` was a TypeError). The added methods take the runtime exception as self and are reached on a rescued or constructed exception and on a user subclass's instances; a bare `message` / `key` / `name` / `path` inside one is the exception's own. When several reopenings define one name (`Exception#brief` and `KeyError#brief`), a base-typed receiver is told apart by its runtime class, most-derived first in declaration order; a poly (run-time-typed) receiver does not see these methods yet |
| `Fiber.new(storage: hash)` / `Fiber#storage=` with a Hash that has a default | supported: copies preserve `default` / `default_proc`, including child inheritance and `Fiber#storage` snapshots | default procs use the Hash runtime's callback semantics and receive the storage copy, including Symbol reads from an emptied String-keyed source; writes through the callback update that storage. Assigning nil through `Fiber[:key]=` deletes the entry without changing the default |
| A fiber scheduler (`Fiber.set_scheduler`, `Fiber.schedule`, the `Fiber::Scheduler` hooks) | not supported: `Fiber.scheduler` and `Fiber.current_scheduler` are always nil | blocking IO, `sleep` and the thread primitives park the green thread on Spinel's own scheduler instead (see [thread.md](thread.md)); nothing routes them to a Ruby scheduler object yet. `Fiber#blocking?`, `Fiber.blocking?`, `Fiber.blocking { }` and `Fiber.new(blocking:)` work, and answer what CRuby answers with no scheduler set |
| A splatted call on a boxed value that may be a builtin, beside a user method of the same name (`o.center(*a)`, where `o` holds a String or a user object with its own `center`) | for the names in `bop_generic_rows` (src/builtin_ops.c), the builtin side runs one function per method name, which takes the list's length and its elements boxed and answers boxed. A receiver whose class has no such method raises `NoMethodError` before an argument is read, as in CRuby. (`merge` with no block spreads the whole list instead: any count, objects with `to_hash`, and whatever the program gives a builtin class.) It writes out up to 4 arguments: a longer list into a method that takes any number raises `NotImplementedError`, and so does a list holding an object of a program class (its `to_str` or `<=>` would run in another order than CRuby's). A name that changes its receiver in place (any name ending in `!`, and the String mutators such as `prepend` and `replace`) takes it on any receiver (`[3, 1, 2].sort!` too): the boxed String is shared by reference, so the written-out call changes it. These raise `NoMethodError`, as before: an instance of an Array, Hash or String subclass; a method taking more than two arguments, in a program that gives a builtin class or module that method or one the builtin calls back (`class Array; def to_hash` beside `merge!`; an unrelated `class String; def blank?` changes nothing), or a program that names the method by a Symbol (`alias`, `undef_method`, `private :center`, `send(:center)`); any other name, a count past the most its row allows (`round(*a)` with one argument), and the names whose blockless form answers an Enumerator (`each_slice`, `index`) | a name joins the table once its function, on every builtin receiver class and with each kind of argument, answers as CRuby does or raises. `rpartition`, `byteoffset`, `byteindex` and `byterindex` are included: capture bounds and byte-position boundaries are checked, and regex searches update or clear the last match. Some are out because the written-out call answers wrong too: `o.fill(x)` with a boxed `x` answers `[1.0, 1.0]` on `[1.5, 2.5]`, `o.utc` on a boxed Time and `t.localtime("+09:00")` leave the Time as it was, `assoc` compares keys with `eql?` |
| `Dir.glob` / `Pathname.glob` / `Pathname#glob` with a flags argument | Integer flag words and Float truncation are supported; nonnumeric flags raise `TypeError`. `FNM_NOESCAPE` and `FNM_DOTMATCH` affect matching. As in CRuby, `FNM_CASEFOLD`, `FNM_PATHNAME`, and `FNM_EXTGLOB` are accepted without changing glob semantics: case matching follows the filesystem, components stay within directories, and braces expand without a flag. For a single pattern, `Dir.glob` accepts positional flags and `flags:` alongside `base:` and `sort:`; `flags:` wins over positional flags. Under `**`, `FNM_DOTMATCH` emits `"."` at the top only, with no extra `"<dir>/."` entries after recursive descent | Array patterns with flags currently support the literal `File::FNM_DOTMATCH` positional form |
| A reopened `==` on a builtin class, where a method other than the `==` operator compares | a Struct's or Data's members, an Array's elements and a Hash's values are compared by a reopened `==` of Symbol, Integer, Float, true, false, nil or Range, and so do `include?`, `member?`, `index`, `find_index`, `rindex`, `count(x)`, `delete`, `assoc`, `rassoc`, `Hash#value?`, `#key` and `#rassoc`; as in CRuby, a value is equal to itself before the method runs. These still compare with the builtin `==`: the elements that are Strings, for a reopened `String#==`; a Bignum element; `Hash#assoc`; `<=`, `<`, `>=` and `>` of a Hash whose class is known only at run time; `eql?`, `uniq`, `Array#-`, `Array#&` and `Array#\|` on Integers (CRuby's `Integer#eql?` asks a reopened `Integer#==`); and `case`/`when` and `===` with a nil or true value | each needs a boxed form that asks the program's method |

### Bound Methods read out of poly slots

A callable boxed into a poly container (`[obj.method(:m)][0].call(x)`) is
dispatched at run time, so the call site cannot see the target's C signature.
Spinel stamps that signature on the `Method` at its statically known bind site
(a legacy `sp_int` register ABI, or under `--int-overflow=promote` the boxed
poly ABI) and the poly path calls it through that stamp when the call fits
it. When it does not, the call takes the **thunk** the bind site synthesized
for the target: a per-target C function that reads the boxed arguments,
converts each to the parameter's C type, fills an omitted optional from its
default, packs a rest, calls the target with its real signature and boxes the
result. So a Float parameter or return, a call below full arity, a rest
parameter and a mixed promote signature all answer as CRuby does; a count the
signature cannot bind is CRuby's `ArgumentError`. A parameter such a call may
hand a value of another kind than the method's visible calls pass (a String
where they pass Integers, an Integer where they pass Floats) is boxed, so the
body runs with the value as in CRuby; the same holds for a `Method#to_proc`
lambda read out of a container or a local that may be nil. What is left:

- A bound builtin's `__bam_` wrapper takes the count its visible call sites
  pass, or the builtin's own when none is visible; a call through a poly slot
  with a count the wrapper does not take is `ArgumentError` naming that
  count, where the builtin might take it. The proc ABI packs at most 16
  positional slots, so `Method#to_proc` of a target with more than 16
  positional parameters is not supported.
- A typed-array adapter value the typed array cannot hold (`arr.method(:push)`
  given a String, `arr.method(:[]=)` given a String value) raises the same
  `TypeError` every typed-array store raises for such a value (see "A typed
  array holds one kind of element" below). CRuby's Array is heterogeneous and
  would accept it; the typed array is what cannot. Through a poly slot
  (`[arr.method(:push)][0].call("z")`) the adapter's thunk raises the same
  `TypeError`. An out-of-kind INDEX still raises CRuby's `TypeError`.
  The value refusals can mutate before they raise: `arr.method(:push).call(3,
  "z")` appends `3` and then refuses `"z"`, so a rescued
  `TypeError` leaves the array partially pushed (CRuby's untyped Array
  would have appended both).

A parameter default that WRITES a local the method body READS -- the
`def index_with(default = (no_default = true))` idiom, or
`def m(a, c = (z = a + 1; z)); z; end` -- is run by the callee rather than at
the call site, where the write could not reach the body: the parameter's
default becomes the private symbol `:__sp_absent`, the locals are declared
nil ahead of the body, and a guard binds the parameter from the original
default when it sees the symbol (compared by identity: an argument's own `==`
is not called). A method whose defaults name `$_` runs every default that is
not a literal the same way, in order, since `$_` there is the method's own.
The parameter's inferred type therefore includes Symbol (a scalar parameter
widens to a boxed one), and a caller passing that very symbol is taken as
omitting the argument.

#### `exception` on a class

`K.exception(...)` builds what `K.new(...)` builds, keywords reaching `initialize`
as the positional Hash CRuby hands it. Three forms differ:

- `k.exception(...)` on a class value, in a program with a class method `exception`
  anywhere, reaches only those methods. A class without one raises `NoMethodError`,
  where CRuby's builds it.
- A class with a `self.new` of its own has no `exception`, since `new` is what the
  call is built with: the program is refused.
- `raise obj` on an object that is no exception calls the object's own
  `exception` where the object's class is known at the raise; one held boxed
  raises the TypeError of an object without the method, and an `exception`
  that answers no exception raises that TypeError with the class's wording
  (`exception class/object expected`, CRuby's `exception object expected`).

### Resolv

`require "resolv"` provides `Resolv::DNS::Name` for parsing and comparing
domain names. `Resolv::IPv4` and `Resolv::IPv6` parse numeric addresses and
return the reverse DNS name from `to_name`. Address lookups use the hosts
file and the system resolver.
DNS record queries such as `getresource` are unsupported.

### Sockets

`require "socket"` is mandatory (see [require.md](require.md)); without it the
constants are undefined, as in CRuby.

**Supported classes.** `TCPServer`, `TCPSocket`, `UDPSocket`, `UNIXServer`,
`UNIXSocket`, and the `BasicSocket` / `IPSocket` / `Socket` classes they inherit
from. They sit in CRuby's chain (`TCPServer < TCPSocket < IPSocket <
BasicSocket < IO`), so `#is_a?`, `#class`, `.superclass` and `.ancestors`
answer as CRuby does, IO's own mixins `File::Constants` and `Enumerable`
included. A program class that
subclasses one of them (`class MySock < TCPSocket`, `Class.new(BasicSocket) {}`)
is refused at compile time; a reopen with the builtin's own superclass (`class
Socket < BasicSocket`) is supported. Without `require "socket"`, a class of the
program's own named `Socket` or `TCPSocket` is a plain class, and so is a
subclass of it.

**Constructors.** `TCPServer.new(port)` / `TCPServer.new(host, port)`,
`TCPSocket.new(host, port)`, `UDPSocket.new`, `UNIXServer.new(path)`,
`UNIXSocket.new(path)`. Each class's `.open` is its `.new`, and with a block closes
the socket after it. A host, here and in the methods below, is a String, `nil`,
or an IPv4 address as an Integer, with `""` and `"<any>"` for the wildcard
address and `"<broadcast>"` for the broadcast one; a port is an Integer, a
String of digits, a service's name, or `nil`.
`TCPSocket.new(host, port, local_host, local_port)` binds the local address
before it connects.
`TCPSocket.new(host, port, connect_timeout: seconds)` gives up on a connect
nothing answers after that long and raises `IO::TimeoutError`, as CRuby does;
`nil` is no limit. The seconds are one deadline for every address the name
resolves to, and do not cover the name lookup.

**Methods.** `#accept`, `#sysaccept`, `#addr`, `#peeraddr`, `#local_address`,
`#remote_address`, `#bind`, `#connect`, `#send` (to the connected peer, to a
packed sockaddr as `Socket.sockaddr_in` or `Addrinfo#to_sockaddr` makes it,
to an `Addrinfo`,
or to a host and port, which is resolved on each call), `#recv`, `#recvfrom`
(each with a length, flags and a buffer, as `#recv_nonblock` takes them),
`#listen`, `#shutdown`, `#setsockopt`, `#getsockopt`, and
the whole IO surface a handle carries (`#gets`, `#read`, `#readpartial`,
`#write`, `#puts`, `#print`, `#flush`, `#close`, `#closed?`, `#eof?`,
`#fileno`, `#each_line`, the `IO#wait_*` readiness family, `IO.select`).
`Kernel#select` (bare `select`, `Kernel.select`, or `::Kernel.select`) uses
`IO.select`'s readiness implementation for one to four positional arguments,
including nil or omitted descriptor arrays and a timeout written as nil or
omitted. The timeout converts as CRuby's time interval does, in both: nil
waits, written or held in a variable, a parameter, a keyword or a box (one
that can hold a number too included), and a value that is not a number
raises TypeError ("can't convert String into time interval").
`#addr` / `#peeraddr` return CRuby's 4-element form, with the host's name
where `do_not_reverse_lookup` is false. The numeric host and IP in an address
row, including a row from `recvfrom`, can share the same String. Each lookup produces its own result. `#accept` parks
cooperatively on the green-thread scheduler, so a thread-per-connection server
does not stall its siblings, and socket writes bypass stdio (`#sync` is true,
as in CRuby).

`IO#timeout` and `#timeout=` store a per-handle duration. A timed blocking
wait in `read`, or in a socket or synchronous pipe `write`, raises
`IO::TimeoutError < IOError`; progress starts a new wait, so the duration is
not a deadline for the whole call. `nil` disables it. An omitted readiness
duration uses the handle's duration and returns `nil` on expiry. `nil` has
the same effect for `wait_readable`, `wait_writable` and `wait_priority`;
legacy `wait(nil)` raises `TypeError`. An explicit duration overrides the
handle's duration. Buffered input makes `wait_readable`,
`wait_priority` and `wait` return `true`. Other readers and buffered stdio writes
do not use this duration. `readpartial` stays untimed, matching CRuby 4.0.7.
Socket construction does not use this duration: setting it on a connected
handle cannot bound its earlier connection attempt, which `TCPSocket.new`'s
`connect_timeout:` bounds.

`Socket::` constants (`SOL_SOCKET`, `SO_REUSEADDR`, `AF_INET`, `SOCK_DGRAM`,
`SHUT_RDWR`, `TCP_NODELAY`, ...) resolve at run time from the system headers,
so they carry the right platform-specific values. `Socket.const_defined?(:X)`
and `defined?(Socket::X)` ask the same table.

**Class methods.** `Socket.gethostname`, `Socket.getaddrinfo`, `Socket.pair` /
`.socketpair`, `Socket.new(domain, type, protocol)`,
`Socket.sockaddr_in(port, host)` / `.pack_sockaddr_in`,
`Socket.sockaddr_un(path)` / `.pack_sockaddr_un`, `Socket.unpack_sockaddr_in`,
`Socket.unix(path)` and `Socket.tcp(host, port, local_host, local_port)`, which
answer a `Socket`, as CRuby's do, or with a block close it after the block and
answer the block's value. Of `Socket.tcp`'s options, `connect_timeout:`. The
servers are `Socket.tcp_server_sockets`, `.tcp_server_loop`, `.accept_loop`,
`.unix_server_socket`, `.unix_server_loop`, `.udp_server_sockets`,
`.udp_server_recv`, `.udp_server_loop_on` and `.udp_server_loop`, whose block
gets a `Socket::UDPSource` to reply to.

**Addrinfo.** `Addrinfo.tcp` / `.udp` / `.ip` (a host name resolved to its first address) / `.unix`, and `#ip_address`,
`#ip_port`, `#afamily`, `#pfamily`, `#socktype`, `#protocol`, `#unix_path`,
`#ipv4?`, `#ipv6?`, `#unix?`, `#ip?`, `#to_sockaddr`, `#inspect`, `#ip_unpack`,
`#ipv6_to_ipv4`, `#canonname`, `#getnameinfo`, `#family_addrinfo`, and
`#bind`, `#listen`, `#connect`, `#connect_to` and `#connect_from`, which answer a `Socket`
or, with a block, close it after the block.
`#local_address` and `#remote_address` answer one.

**Socket::Option.** What `#getsockopt` returns: `#int`, `#bool`, `#level`,
`#optname`, `#family`, `#inspect`.

**Non-blocking.** `#accept_nonblock`, `#connect_nonblock`, `#recv_nonblock`,
`#recvfrom_nonblock` (of a `Socket` and a `UDPSocket`), `#recvmsg_nonblock`,
`#sendmsg_nonblock`, `#read_nonblock`, `#write_nonblock`. Would-block raises the CRuby exception --
`IO::EAGAINWaitReadable` and friends, which answer to `IO::WaitReadable`, to
`Errno::EAGAIN` and to `SystemCallError` alike -- or, with `exception: false`,
returns the `:wait_readable` / `:wait_writable` marker.

A connected stream socket's descriptor (TCP or Unix) is non-blocking, as
CRuby's is, and the handle reads through a buffer of its own rather than
stdio: a read that finds nothing parks the thread until the peer sends, and
a write that does not fit parks until it does. An `IO#dup` or `IO.for_fd` of
it does the same. Given to a child (a `spawn` redirect) it turns blocking,
for the child and for the parent, as CRuby's does; the parent's reads still
park, each one asking the kernel not to wait (`MSG_DONTWAIT`), and its
writes wait for the descriptor before each call instead. On every other
socket (listening, datagram) O_NONBLOCK is set for the duration of one call
and put back, so a blocking `#gets` on the same handle still works. An
`IO.pipe`'s read end is non-blocking too, as CRuby's is, and reads through a
buffer of its own the same way; given to a child it turns blocking for the
parent as well, whose reads then ask the kernel whether bytes are there
before each `read(2)`.
`SPINEL_SOCK_STDIO=1` keeps every socket and pipe on the blocking stdio path.

**Divergences and gaps.**

- A C library called through FFI with the `#fileno` of a connected stream
  socket gets `EAGAIN` where the descriptor has nothing to read or no room to
  write, as it would with CRuby's.
- A pipe the parent keeps reading after handing its read end to a child is
  a pipe with two readers: a `read(2)` can sleep in the kernel if the child
  takes the bytes first, as it did before. CRuby does not stop there, since
  it releases its lock around the read.
- Only the **integer-valued** socket options are reachable, so
  `Socket::Option` carries an int rather than a byte string: `#data` and
  `#unpack` are missing, and `SO_LINGER` cannot be read back.
- `Addrinfo.foreach` is missing. The block forms of `Addrinfo#bind`,
  `#listen`, `#connect`, `#connect_to` and `#connect_from` are refused in a
  program that defines a method of the same name, unless the receiver is
  written as an `Addrinfo` constructor's call.
- `#sendmsg` and `#recvmsg` (and their non-blocking forms) raise
  `Errno::ENOSYS` on native Windows and WASI. `Socket::AncillaryData`'s
  `ip_pktinfo` is Linux's, as `struct in_pktinfo` is; elsewhere it raises
  `NotImplementedError`. A `#recvmsg` called by a computed name receives control
  messages only in a program that names `Socket::AncillaryData`.
- `SOCKSSocket` does not exist (CRuby only defines it when built with the
  SOCKS library, so a program cannot rely on it either).
- Missing class method: `Socket.getservbyport`.
- `TCPSocket.gethostbyname`, `Socket.gethostbyname` and `Socket.gethostbyaddr`
  do not print the deprecation warning CRuby writes to stderr at each call.
- `TCPServer.new` takes no backlog argument (the listen backlog is fixed).
- A class Spinel recognizes but has not implemented reports the missing
  **method** (`undefined method 'new' for class ...`), not a missing constant.

### OpenStruct subclasses

The compiler loads builtins/ostruct.rb for a subclass of OpenStruct.
The subclass keeps members in a Hash. A member that would shadow a
method such as `class` or `method` raises NotImplementedError on write.
When a receiver can be either a plain OpenStruct or a subclass,
`delete_field` can raise NoMethodError on the plain OpenStruct.

### OpenStruct members named like methods

An OpenStruct reads a member by any name it does not answer with a method of
its own, on a typed receiver and on a boxed one (an OpenStruct read out of an
Array or a Hash) alike: `row.count`, `row.message`, `row.path`, `row.value`
or `row.valid?` read the member, while the Arrays, exceptions, Files and
other values the same call site may hold answer as their own classes do. In
CRuby a member also shadows a method of the same name, and so it does here
for the methods an OpenStruct answers itself, Object's and Kernel's (`class`,
`hash`, `object_id`, `dup`, `clone`, `freeze`, `frozen?`, `nil?`, `itself`,
`tap`, `then`, `yield_self`, `inspect`, `to_s`, `to_h`, `each_pair`, `send`,
`__send__`, `instance_variables`, `methods`, `is_a?`, `kind_of?` and
`display`) where the program writes the name as a Hash or keyword key
(`OpenStruct.new(class: 1)`), a writer (`o.class = 1`) or a stored element
(`o[:class] = 1`), and for every one of them where it can give an OpenStruct
a member by a name only the run knows (a key that is no literal, an
`OpenStruct.new` of a Hash made elsewhere, a parse with `object_class:`):
the call then tests the member table first. `o.class!` is the method either
way. Spinel does not read the member:

- for a call of one with an argument (`o.send(:x)` beside a member `send`
  calls the method, where CRuby raises ArgumentError), and for the calls
  the run time makes itself (`p o` and `"#{o}"` print the OpenStruct beside
  a member `inspect` or `to_s`);
- where a member of the name is possible, `methods`, `instance_variables`
  and a blockless `tap` on an OpenStruct without the member raise
  NotImplementedError when run, where the program without such a member is
  refused at compile time;
- on a boxed receiver, for a call with a block, a bang name, `enum_for` and
  `to_enum`, which answer as the receiver's other values do (NoMethodError
  where none of them has the method).

`row[:count]` and `row["class"]` read any member.

---

## By design (deliberate choices)

The rows of this table are recorded design decisions (matz), not limits of the
ahead-of-time model:

| Feature | Behaviour | Decision |
|---|---|---|
| A seeded `Random.new(n)` or `srand(n)` | the same seed gives the same sequence on every run, but not the sequence CRuby's Mersenne Twister (MT19937) gives: `Random.new(42).rand(1000)` is `996` where CRuby answers `102` | a design decision (matz, 2026-12-14): the generator is PCG, and reproducing CRuby's random algorithm is not a goal. A program that only needs seeded draws to repeat gets that; one that prints them differs from CRuby |
| `Encoding::Converter` | The flag constants and `.asciicompat_encoding` are available. Constructing a converter raises `NotImplementedError`. | Spinel supports encoding queries without transcoding strings |
| Mixed / non-UTF-8 encodings | UTF-8 / ASCII-8BIT only. `IO#set_encoding` picks between the two (US-ASCII counts as UTF-8) for what a read with no length and `getc` answer; a third encoding, an internal encoding that would convert reads, or `BOM\|` raises `NotImplementedError` at run time, and options (`invalid: :replace`, ...) are refused. `String#encode` / `encode!` convert between UTF-8, ASCII-8BIT and US-ASCII with `invalid:`, `undef:` and `replace:` as CRuby's; with another encoding they answer ASCII text unchanged where both encodings hold it as ASCII (and an empty String as empty) and raise `NotImplementedError` otherwise, as they do for non-ASCII text from US-ASCII to itself without `invalid: :replace`. Direct calls support literal `xml: :text` and `xml: :attr` for UTF-8, US-ASCII and ASCII-8BIT. A computed XML mode, XML with replacement options or a keyword splat, `fallback:` and computed option keys are refused (a `**` hash holding one of those options raises `NotImplementedError`). `encode!` that replaces characters works on a variable or a String shared by reference, where it reaches every name for the String, and raises `NotImplementedError` elsewhere; `s = s.encode(...)` works everywhere | a design decision (matz, 2026-11-15, #11891): one internal representation; transcoding tables are out of scope |
| `Encoding.default_external=` / `Encoding.default_internal=` | The getters and `Encoding.find("external")`, `find("filesystem")` and `find("internal")` return what the program assigned. A read follows the external default between UTF-8 and ASCII-8BIT (US-ASCII counts as UTF-8): `File.read`, `File.readlines`, `File.foreach`, `IO#read` with no length, `gets`, `getc`, `readline`, a pipe, STDIN, ARGF, `IO.popen`, a backtick command, `Dir.pwd`, `Dir.home`, `File.readlink` and the entry names from `Dir`. A handle or call given UTF-8 or BINARY (a mode such as `"r:utf-8"`, `encoding:` on `File.open` or `File.read`, `set_encoding`, `binmode`) has that encoding, except `File.read` with a length (`File.read(path, 2)`, with or without an offset), which returns ASCII-8BIT as in CRuby. With another external default (EUC-JP, ...) a read returns a UTF-8 String. `default_internal` converts nothing: a read returns the file's bytes as the UTF-8 or ASCII-8BIT String the external default gives, where CRuby converts a read to the internal encoding and gives that encoding to `ENV` values, `Dir.glob` results and `String#encode` with no argument. `File.readlines`, `File.foreach` and `IO.popen` with an `encoding:` keyword follow the external default, and so does `File.open` with an `encoding:` value that a call computes (a variable, a constant or a literal is read). A C extension's `rb_default_internal_encoding` returns NULL | a design decision (matz, 2026-11-15, #11891): one internal representation; transcoding tables are out of scope |
| Multi-encoding strings | Strings are UTF-8 or ASCII-8BIT, and one rule says which: a string is ASCII-8BIT when the program ASKED FOR BYTES (`pack`, `String#b`, `Marshal.dump`, `Marshal.load` of a String dumped as ASCII-8BIT, `Random#bytes`, `Integer#chr` naming it, `binread`, `unpack`'s byte directives, the `Base64` decoders, `force_encoding`, `encode` or `encode!` naming it). Everything else is UTF-8, including what CRuby calls US-ASCII (see below). A string carries one bit, not an encoding object; `#length`, `#[]`, `#inspect`, `#encoding` and the comparisons read it. A compiled binary's string paths (indexing, regexp, hashing) assume the two share a byte representation, and that assumption is load-bearing for their performance | a design decision (matz, 2026-11-15, #11891); write UTF-8 and transcode at the boundary before the data enters the program |

- **Integer overflow** -- pick one mode at compile time: `raise` (default,
  `RangeError` on overflow), `wrap`, or `--int-overflow=promote` (auto-bignum).
  Not both in one binary: a design decision (matz, 2026-12-14), which lets
  each mode choose its representation once for the whole program. See
  [int-overflow.md](int-overflow.md).
- **Float `round(ndigits)`** -- the value is always correct; the *return class*
  follows CRuby (Integer for `round` with 0 digits, Float otherwise).
- **`Proc#ruby2_keywords`** -- not supported (rejected at compile time). It is a
  migration shim for the Ruby 2.x-to-3.0 keyword-argument transition, flagging a
  proc so a trailing `Hash` forwarded through `*args` is treated as keywords.
  Spinel targets modern Ruby keyword semantics directly, so the shim has nothing
  to toggle; there is no 2.x behavior to opt back into.
  `Hash.ruby2_keywords_hash` / `Hash.ruby2_keywords_hash?` are the same shim
  from the hash side (marking / reading the flag) and are rejected the same
  way.
- **A bundled library carries only what it uses.** A `require` loads that
  library and nothing else. CRuby's own stdlib files often pull in others as an
  implementation detail -- `require "csv"` loads `stringio` there, so a program
  that requires csv can name `StringIO` without requiring it -- and Spinel's
  version of the same library has no reason to make the same internal choice.
  A program must `require` what it actually uses; the transitive requires of
  CRuby's implementation are not part of a library's interface. (Spinel's
  bundled libraries are listed in [require.md](require.md).)
- **`Comparable` with a non-conforming `#<=>`** -- `<=>` is a protocol method
  returning `Integer` or `nil` (a `Float` is accepted, compared by sign). A
  `<=>` whose result type is statically something else (`String`, `Array`,
  `Hash`, `Symbol`, boolean) is a definite protocol violation: any Comparable
  operator (`<`, `<=`, `>`, `>=`, `==`, `between?`, `clamp`) on such a receiver
  is rejected at compile time rather than raising at run time as CRuby does.
  A `<=>` whose result is only `poly`/unknown statically keeps the CRuby
  runtime behavior (an incomparable pair raises `ArgumentError`).
- **`undef_method` / `remove_method` / `undef` on a class held in a variable,
  or outside the versioned method-body subset** (`k.send(:undef_method, :m)`,
  `k.class_eval { remove_method :m }`, `K.undef_method :m` in a method) --
  rejected at compile time. The call is reported rather than silently ignored.
  (On a class or module named by a constant, or its `singleton_class`,
  `K.undef_method :m`, `K.send(:remove_method, :m)` and a
  `K.class_eval { undef_method :m }` whose block takes no parameter run as in
  the class's body, where they are statements of the top level, or of an `if`
  or `begin` there, whose value nothing reads and whose names are literals.) Interpolated symbol names in `undef`
  and `alias` (`undef :"ab#{"cd"}"`, `alias :"ef#{"gh"}" :abcd`) are folded when
  their value is known at compile time and rejected at compile time when dynamic. `remove_class_variable` with a
  literal name answers the value and leaves the variable unset (a read after
  it raises NameError, as does removing an unset one). (A class that defines its own method by one of these
  names keeps it.) `undef_method`, `undef` and `remove_method` in a class
  body are supported from where they run: a call before them still answers;
  after an undef the call raises NoMethodError, a builtin's method a builtin
  subclass inherits taken away too; after a remove the superclass's method
  (or the builtin's) answers, or the call raises, `respond_to?` and
  `instance_methods` following it, and removing a name the class has no
  method of raises NameError. A builtin class's own method is removed so
  where no class or module above has the name or a def of it follows in the
  same body; elsewhere (`class Array; remove_method :sum; end`, which leaves
  Enumerable's) the remove raises NameError, as it does for a method a value
  is asked without a call of the name (`to_s`, `==`, `each`), for Range#step,
  and for an Integer method the program names ahead of the remove. In a class, module or singleton
  class body,
  `remove_method :a, :b` checks each literal name in the receiver's own
  method table. The hook for `:a` runs before the check for `:b`. A missing
  name or a hook that raises stops the list and keeps earlier removals.
  Undefining `method_missing` takes a
  superclass's hook away from the class: a call no method answers raises
  NoMethodError naming the call. With a rescue modifier, `undef_method
  :method_missing rescue nil` is that undef where no edit of
  `method_missing` up the class's chain may run before it; undef_method calls
  of another name with a rescue modifier remain refused. A class macro
  (`def self.setting(n)`) that the class body calls with literals may give
  `remove_method` the names it takes or computes, where each is a method of
  the class's own by then, the macro defines it again, and no
  `method_removed` of the program's runs. In a class's method body, literal-name
  `remove_method`, `undef_method` (on implicit/`self` when `self` is a fixed
  class) and keyword `undef` (on the lexical class or `class << self` frame)
  update the target history's version cell at run time and raise `NameError`
  if the method is absent when executed; calls, `respond_to?`,
  `method_defined?`, and `instance_methods` observe the change. Forms targeting
  modules, `method_missing` / hook / captured / builtin-only / plain `attr_*` /
  `super`-ed methods, or whose return value is read remain refused.
  `undef_method(name)` in a class method on self (a module's method an
  `extend` copies in too) with a name the run gives undefines it in the class
  the call runs on: a call of the method there and below (direct, with a
  block, by `send`, `&:name` or `super`) raises NoMethodError,
  `respond_to?`, `method_defined?` and its kin and `instance_methods` answer
  without it, a subclass's own definition still answers, and a name no
  method has raises NameError. The names it may give are the ones the
  program's literals spell and its methods' own names; a name no literal
  spells (an interpolation, a method's result) refuses the undef. It is also
  refused where one of those names, on the class or a class below it, is a
  method that is not an instance method of a class whose objects are
  references (a module's, a value class's, a reopened builtin's, a builtin's,
  an `attr_*`), where the program has a `method_missing`, or where the
  program names the method to `method`, `instance_method`, `alias_method`,
  `remove_method`, `define_method` or `try`, or to `respond_to?` and its kin
  on a receiver that is not a plain variable, constant or self, or lists an
  object's methods (`methods`). The call answers the class, as CRuby's does.
  `remove_method(name)` of the same shape (a module's method an `extend`
  copies in too) removes the class's own method of the name: a call of it
  reaches the method behind it, with the arguments it was given, or raises
  NoMethodError where none is there, the reflective calls answer as the
  class's methods now are, and a name the class has no method of (or one an
  undef or a remove already took away) raises NameError. Besides the shapes
  refused for the undef, it is refused where a method it may remove has a
  method behind it that is not an instance method of a class whose objects
  are references (a builtin's, a module's), takes other C types, another
  visibility, optional, keyword or block arguments, or yields, or where the
  program has a `method_removed`. The call answers the class.
  `private(name)`, `public(name)` or `protected(name)` of the same shape, or a
  `send(visibility, name)` whose visibility is a value each of whose sources
  spells one of the three (a literal, a local, a method's answer), sets the
  method's visibility in the class the call runs on: a call of it from
  outside there and below raises NoMethodError in CRuby's words (a protected
  one answers a caller whose self is of the class), a call from inside runs
  it, a subclass's own definition keeps its visibility, the reflective calls
  answer the visibility the run gave, and a name no method has raises
  NameError. Any name is taken, a method of any kind: every call from
  outside (on any receiver, by `&.`, `&:name` or `public_send`, a yielding
  one) checks the visibility the run gave once an edit of its name has run,
  a method declared private that an edit opens is called, an alias the
  class body makes afterwards carries the visibility, a def afterwards
  makes the method anew, and `public_method` and the listers of methods
  answer as the run left them; a call the edit closes on an object whose
  class has a `method_missing` goes to it. The call with one name answers
  that name, as CRuby's does; with several names, and the `send` form, it
  answers nil, where CRuby answers the Array of them or the name.
  `alias_method(new_name, old_name)` of the same shape with names the run
  gives is the method it was where both are one variable
  (`alias_method m, m`), refused where the program has a `remove_method`,
  `undef_method` or `undef`; another gives the class a name that answers the
  reflective calls by a name the run gives as the old method did, refused
  unless every name it may give (read back through locals, parameters and
  interpolations to the program's literals) is one the program's code never
  names and no method has. Either is refused where the program has a
  `method_added`, and a name no method has raises NameError.
  `singleton_class.define_method(name) { ... }` of the same shape defines a
  singleton method by a name the run gives, answering the Symbol, refused
  unless every name it may give (read as an alias's new name is) is one the
  program's code never names and no method or builtin has, or where the
  program has a `singleton_method_added`; nothing in the program can call it.
- **`String#then` / `#yield_self` with a callable block** -- a non-literal
  `&proc` is refused in both builds: the builtin emitter cannot invoke it while
  preserving its returned String's identity. Use a literal block. Literal blocks,
  symbol-to-proc forms that desugar to one, and user-owned methods still compile.

- **`File.pipe?` with an object that defines `#to_io`** -- an IO or File value,
  typed or boxed, is tested by its descriptor, but an object answering `#to_io`
  is not converted: typed, it is refused at compile time; boxed, it raises
  TypeError. The other FileTest predicates take no IO operand at all.

- **`File#pread` with an output buffer** -- returns the converted String
  itself. A zero-length read leaves its contents and encoding intact. A read
  that reaches EOF clears the buffer before raising `EOFError`.

- **`Dir.foreach` and `Dir.each_child` without a block** -- the Enumerator
  reads the directory's entries on its first pull and closes it then, so an
  entry removed between pulls is still listed. A collected entry keeps its
  String identity when fetched from the resulting Array.
  A splatted argument is refused
  at compile time (with a block it fails to build).

- **`File::Stat#rdev_major` and `#rdev_minor`** -- refused at compile time
  ("unsupported call") on a typed File::Stat; a boxed one raises NoMethodError.

- **Frozen literals** -- explicit `.freeze` then mutation raises `FrozenError`,
  including `delete`, `clear`, and `[]=` on a Hash read from a mixed container,
  matching CRuby.
  Hash mutators check frozen state before lookup or writes, even on an empty
  Hash or when a key is absent.
  String literals ARE frozen by default here
  (`frozen_string_literal: true` semantics, with no opt-out) -- see
  "String literals are frozen by default" below for what that changes and
  where mutable strings come from.
- A compiled method returning a String passes the object through direct calls,
  a bound Method, an extension callback, and a return that crosses an ensure.
  Spinel callers and callbacks that receive the handle see the same object,
  including its mutation and freeze state. The CRuby extension shim copies
  the result into a new Ruby String.
- **`nil` meeting a String is a nullable String, not untyped.** Where a
  value can be either nil or a String -- a ternary, an `if` with no else, a
  `return nil if ...` ahead of a String, a `case` with no matching arm, a
  local written nil on one path and a String on another, a `next nil` in a
  block -- the slot stays a String whose C form carries nil as NULL, the
  same representation `v&.upcase`, an ivar written nil and a `String?` seed
  already use, and every String consumer reads it as nil (`nil?`, truth,
  `to_s`, interpolation, boxing, and `NoMethodError` from the rest). It
  used to widen to untyped, and `return nil if v.nil?` at the head of a
  method was the largest single source of the boxed slow path in a real
  tree. A literal `nil` inside an array or hash literal keeps the
  container boxed, as before. `nil` meeting an Integer, Float or bool
  still widens to untyped: the nullable Integer and Float slots that exist
  (an ivar written nil, an `Integer?` seed, a container read that can
  miss) carry their nil beside the value -- `sp_oint` / `sp_ofloat`, the
  machine word and a flag -- so every bit pattern of the word is a number,
  -2**63 and a NaN of any payload included, and a
  comparison on one raises as CRuby does (`nil > 0` is NoMethodError,
  `1 > nil` the Comparable ArgumentError, `nil <=> 1` nil), as does one
  reaching a strict Integer argument -- an index, a count, a width --
  where `s[s.index("z")]` is the same `no implicit conversion from nil to
  integer` CRuby raises rather than a read off the front of the string.
  A Range endpoint is the exception it is in CRuby: `s[ix..]` on a missed
  `index` is the beginless Range, not an error. An operator or a method
  called on such a slot while it holds nil raises CRuby's NoMethodError
  (`n + 1`, `n << 1`, `-n`, `~n`). `&`, `|` and `^` are the ones NilClass
  answers in CRuby (`nil & 3` is false, `nil | 3` true): used as a test
  (`if n & 1`, `(n | m) ? a : b`, `unless`, an operand of `&&` or `||`,
  under `!`) they answer as CRuby. Used as a value, the answer depends on the
  route the nil came by: a nil from an Integer Array's element read past
  its end (`a = [1, 2]; n = a[7]; n | 4`) raises TypeError (`nil receiver of
  | where the answer is used as an Integer`) under --int-overflow=raise and
  wrap, while a nil from a missing Hash key or a missed `index` (`n =
  a.index(5); n & 1`) answers as CRuby (`false`). That failure is by design: the answer of
  an Integer bit operation stays an unboxed Integer, where a boxed type
  wherever the receiver may be nil would box the bit operations of hot
  code (optcarrot's among them). --int-overflow=promote boxes these calls
  already and answers as CRuby. But bool and Symbol have
  no spare value at all.
- **The order of equal elements after a sort is not CRuby's, and need not
  be** -- CRuby does not guarantee it either: its `sort` and `sort_by` are not
  stable, and the order of elements that compare equal is unspecified. Sorts
  here run a deterministic stable merge (identical on every platform, unlike
  libc `qsort`); it matches CRuby's comparison schedule for small arrays, and
  for larger ones (roughly 8 elements and up, where CRuby switches to its
  quicksort) tied elements and which incomparable pair the ArgumentError
  names can come out differently from CRuby's. A program that needs an order
  among equal elements should say it in the comparison (`sort_by { [k, i] }`).
- **Thread data races are observable** -- Spinel runs threads with real
  parallelism and no GVL, a design decision (matz, 2026-12-14), so two
  threads mutating the same `Array`/`Hash`/object
  without a `Mutex` race, similar to `Array`/`Hash` in JRuby and `Array` in
  TruffleRuby. What that costs differs by kind of state, and `docs/thread.md`
  says which: an object never loses an ivar and a word-sized ivar never tears,
  a multi-word ivar (`Range`, `Time`, `Complex`, `Rational`) can be read half
  from one write and half from another, and a shared `Array`/`Hash` can abort
  or SIGSEGV.
  CRuby's GVL makes individual operations appear atomic; Spinel does
  not, and adds no implicit per-object locking -- correctness across threads is the
  program's responsibility via `Mutex`/`Queue`/`ConditionVariable`. Relatedly,
  thread *interleaving* (and so the ordering of `Thread.pass`, `Thread.list`
  membership, and the exact moment a `Thread#raise`/`#kill` is delivered) is
  nondeterministic, where the single-worker model was deterministic.
  `Thread#raise` targeting the **main** thread is delivered at main's next
  wait (a `sleep`, a `Queue#pop`, a `join`, a `Mutex#lock`, an IO wait),
  `Thread.pass` or safe point (a loop iteration): a main that
  runs is asked to its next safe point when the raise is queued, as the
  monitor asks it past a quantum, where CRuby raises at the thread's next
  check. A raise from a `Signal.trap` proc, which the threaded runtime runs
  on a thread of its own, reaches main the same way. An `exit` or `abort`
  that ends another thread reaches main the same way, and so does a
  `Thread#kill` of the main thread, which is an `exit` in the thread that
  asks, as CRuby's is. Raises queued on main are raised each in turn.
  When other threads queue several raises on a thread, the ones after the
  first can arrive at an earlier point than in CRuby: at the thread's next
  safe point or `Thread.pass` as well, where CRuby keeps them until the
  thread's next blocking call or `Thread.handle_interrupt` boundary. Their
  order, and one raise at a time, are the same. A raise that
  `Thread.handle_interrupt` holds with `:never` arrives when an `:immediate`
  block inside it is entered, before the block's body runs, where CRuby
  raises it at the first check in or after the body. A region that must not
  be interrupted is wrapped in `Thread.handle_interrupt`, as CRuby's
  documentation advises.
- **An `--incremental` build is slower code than a release build.** It is a
  development-build mode: the program is compiled as many units, so methods
  are not inlined across units, and short methods lose the inline hint they
  get in a single-unit build. The answers are the same; release builds
  (without `--incremental`) are unchanged.

### Intentional incompatibilities with CRuby

Spinel aims to be a subset of Ruby: programs it accepts should behave the same
as on CRuby. In a few cases CRuby's behavior depends on a feature Spinel does
not implement, and silently returning a wrong value would be worse than a
visible error. Those deliberate divergences are listed here.

#### Method lists name CRuby's methods, not in CRuby's order

`instance_methods`, `public_instance_methods`, `private_instance_methods`,
`methods` and `public_methods` return the same set of names as CRuby, but
not in its order. The builtin classes' and modules' names come in
alphabetical order, and a program's own names in the order of their
definitions. CRuby lists each class's names in the order of its method
table, a hash, which depends on how symbols were interned and is not
specified by the language (`def a; end; def b; end` may list `[:b, :a]`).
A program that depends on the order of such a list should sort it
(`C.instance_methods(false).sort`).

#### Some required-file definitions exist from the start of the program

Spinel compiles every statically reachable file the program requires and runs
each file's top-level statements when its `require` or `require_relative`
executes. Plain `class` and `module` headers (including conditional headers and
headers in required files), as well as path and conditional class builders
(`A::B = Class.new`, `K = Class.new if cond`), are tracked by load point:
reading them before their header or `require` runs raises `NameError`,
`defined?(Foo)` answers `nil`, and the new binding is unavailable to
`const_defined?` (which answers `false` when no binding is available, while
inherited lookup can still find an existing binding such as a superclass's
constant), matching CRuby. A class bound unconditionally by a top-level constant write
(`K = Class.new`, `K = Struct.new(...)`, or a class alias) still answers as
present from the start of the program. A required file's methods are there from
the require on where the require stands in a top-level statement (including
under a run-time condition such as `if`, `unless`, `case`, `&&`, a modifier,
a loop, or an iterator block), in a method, or in a block: a call made before
that require runs, or when it never runs, raises NoMethodError (or NameError
for a bare top-level call), as in CRuby. They still answer as if the file had
loaded where a method body may leave before its require through a raise or a
`throw` in a method it calls, or where a file raises part way (with the raise
rescued) before its later definitions.

#### A core class's reopened method answers from the start of the program

A program that reopens a core class and redefines one of its methods
(`class Integer; def +(o) ... end; end`, `class String; def upcase ... end;
end`) gets the new method for every call, also for a call that runs before
the reopening does. CRuby runs the core method until the reopening has run.
So `p 1 + 2` ahead of the reopening above prints what the new `+` answers,
where CRuby prints `3`. Answering per point would give one name two targets.

#### A constant that takes a class from an `if` or `case` is decided at compile time

`Impl = if ... end` and `Impl = case when ... end` make `Impl` the class of the
branch taken, also as a superclass (`class K < Impl`), when the branches ahead
of it are ruled out by fixed conditions. A condition is fixed when it is a
`RUBY_ENGINE` or `RUBY_VERSION` comparison, or a call with no argument of a
module's method whose body is such a condition (`def on_cruby? = RUBY_ENGINE ==
"ruby"`), joined with `!`, `&&` and `||`. The method is read when the program
defines its name once, with `def self.name`, `module_function`, `extend self`
or an `extend` in the module's body, ahead of the constant. It is not read
where another module, class or constant shares the module's last name, or where
a `define_method`, `alias_method`, `remove_method` or `undef_method` with a
computed name may reach the module's singleton. A file that a branch requires is left out
when the condition is a `RUBY_ENGINE` or `RUBY_VERSION` comparison; a file that
a branch guarded by a method call requires is still loaded. A superclass whose
condition is not fixed is refused.

#### A `RUBY_ENGINE` or `RUBY_VERSION` comparison is decided at compile time

A comparison of `RUBY_ENGINE` or `RUBY_VERSION` with a String literal
(`RUBY_ENGINE == "ruby"`, `RUBY_VERSION >= "3.4"`; the operators are `==`,
`!=`, `<`, `<=`, `>`, `>=` and `start_with?`) is replaced by `true` or `false`
when the program is compiled, and the branch a guard rules out is left out of
the binary. `RUBY_ENGINE` is `"spinel"`. CRuby calls the String method each
time the comparison runs.

The comparison is compiled as a run-time call in a program that changes the
operator where the compiler can read the change: a `def`, `alias` or `undef`
of the operator in a reopened core class, a `prepend` into String,
`define_method`, `alias_method`, `undef_method`, `remove_method` or a
`class_eval` family call on a core class (a `class_eval` or `module_eval` with a
block and no argument that holds only method definitions counts when one of them
is an operator), and
`define_method(:==)` or
`alias_method(:==, ...)` with the literal name on a receiver that may be
String. `private :==` or `protected :==` in a reopened core class is such a
change too: the comparison raises NoMethodError, as in CRuby. Beside a module mixed into a core class by `include` or `extend`
(`Object.include(M)`), `==` between two Strings is the one comparison replaced:
the module is behind String in the ancestors.

Beside such a module, a call that may write `==` under a name the compiler
reads later also makes the comparison a run-time call: `define_method`,
`alias_method`, `undef_method` or `remove_method` with a variable as the name
(`[:==].each { |name| base.define_method(name) { |other| true } }` in an
`included` hook, where the literal list is unrolled at compile time), on a
receiver other than a core class constant or in a block of a method body, and
a `class_eval` family call with an interpolated text
(`base.class_eval "def #{name}(other) = true"`). A block written in the body
of a class or module of the program (`[:x, :y].each { |name|
define_method(name) { ... } }`) has that class as self, and the comparison is
replaced beside it. A `prepend` on a constant written by an assignment
(`Target = String`, then `Target.prepend(M)`) makes the comparison a run-time
call too. So does a reopening through that constant (`class Target; prepend M;
end`, `class Target; def ==(other) ...; end`). A constant written as
`Struct.new`, `Class.new`, `Module.new` or `Data.define` is a class of the
program, and the comparison is replaced beside its reopening.

With a name read at run time (`String.send(:define_method, n) { ... }`, `n`
from `ARGV`) the program is refused at compile time or raises
NotImplementedError at the call, as the `define_method` rows above describe.
A class method that calls `define_method` with its parameter as the name
(`def loosen(name) = define_method(name) { ... }` in a module String extends)
is refused the same way.

#### Other statements of a class method that defines a method

A class method that a class body calls with literal arguments, and that calls
`define_method` with a name built from them, may hold other statements:
they run as written where the call stands. A call on `self` in one of them
must run a `def` of the program's, or a reader the class has at that point:
its own (`class << self; attr_reader :all; end`, then `all[name] = help`), a
superclass's, or that of a module it extends. The class's own built-in `name`,
`to_s` and `inspect` work too. Any other call on `self` leaves the
`define_method` refused.

#### `Set::RecursionGuard`

The Set package reaches the runtime's recursion path through bindings in a
nested, private `Set::RecursionGuard` module. `Set.constants` does not list
it and `defined?(Set::RecursionGuard)` is nil, as in CRuby; a read of it
raises NameError as CRuby does, worded "private constant
Set::RecursionGuard referenced" where CRuby's says "uninitialized constant".
`Set.constants` still differs from CRuby's, which lists `CoreSet`.

#### `alias_method` with computed names

`alias_method` on `self` in a class method that a class body calls with
literal arguments may build both names from them
(`alias_method "#{name}_without_log", name`), in a loop over the arguments
too. The method it renames must be there for certain: made earlier by the
same call, defined before the call in the class or a superclass, or one that
every object has. A method that may be missing or that is defined under a
condition, a call under a condition or whose value is read, a class with a
`method_added` hook, a reopened builtin class and a `Struct.new(...) do`
block are refused.

#### A `nil` read out of an Integer container

A missing key on an Integer-valued Hash, or an out-of-range index on an
Integer array, answers `nil`. Spinel carries that `nil` out of band: the
read answers the machine word plus a nil flag (`sp_oint`; a Float read,
`sp_ofloat`), and an Integer or Float array that holds nils keeps a bitmap
beside its words. The value is `nil` for `nil?`, `inspect`, `class` and
`||`, and every consumer that can see it raises the way CRuby's `nil` does:
arithmetic (`+`, `-`, `*`, `/`, `%`, `abs`) is `NoMethodError` or the
coercion `TypeError`, comparisons and the numeric predicates (`<`, `>`,
`<=>`, `zero?`, `positive?`, ...) are `NoMethodError` or the Comparable
`ArgumentError` (#4567), and a strict Integer argument -- an index, a count,
a width -- is `no implicit conversion from nil to integer` (#4896). The flag
is carried only where the analysis says the value can be nil, so a loop
counting from a literal keeps its bare compare and its bare index, and a
plain Integer slot is a bare word with no test at all.

No bit pattern of the word means nil. An Integer that is exactly -2**63 --
`-9223372036854775807 - 1` computed without overflowing, `~0x7fffffffffffffff`,
a wrapping `+ - *` or `1 << 63` under `--int-overflow=wrap`, a `q` unpack,
an `IO::Buffer` `:s64` read -- is that Integer in every slot (a local, a
parameter, a return, an ivar, an array element, a Hash value or key) and in
every `--int-overflow` mode, printed, tested for nil or truthiness and
computed on as CRuby does; so is a `Float` NaN of any payload. The price is
the flag beside the word: two registers for a nullable parameter or return,
one bit per nullable scalar ivar, the bitmap on an array that holds nils.

#### A `Range` object needs `Integer`/`Float`/`String`/`Time` bounds

An Integer Range is an unboxed value with `sp_int` bounds; a Range of
Times and a Range of objects whose class defines `<=>` are their own
kinds (below). A Range **object** over user objects without `<=>` cannot
be built (`rng = (Ver.new(1)..Ver.new(9))` is a compile
error naming the class). Comparing against such a range does not need one:
`Comparable#clamp` folds the bounds straight into the comparison, so the inline
and one-sided forms work.

```ruby
x.clamp(lo..hi)     # works -- no Range is built
x.clamp(lo, hi)     # works
x.clamp(..hi)       # works (one-sided)
x.clamp(lo..)       # works
rng = (lo..hi)      # compile error: a Range of Ver objects cannot be built
rng = (0..2**70)    # compile error: a Bignum bound does not fit sp_int
(0..2**70) === x    # works -- no Range is built
```

A Range literal with a Bignum end, or with a boxed end that may hold one,
asked `===`, `include?`, `member?` or `cover?` about one number, compares
the ends and the number in place, as `cover?` does. Under `===` the value
may be boxed too.

A Range of Times (`t1..t2`, `since..`, `..till`) is a Range of its own: it
keeps the two Times, and its ends, `cover?` / `include?` / `===` (a Time or
another Range of Times), `==`, `eql?`, `hash`, `min`, `max`, `to_s`,
`inspect` and `case`/`when` answer as CRuby's, typed or boxed. What would
iterate it (`each`, `to_a`, `size`, `count`) raises CRuby's TypeError, as
CRuby does. `overlap?` answers as CRuby's. `step(n)` walks n seconds at a
time: with a block it runs until the end (an endless Range until the block
breaks); without one it answers CRuby's Enumerator, typed or boxed, which
walks as far as it is read (an endless one too). A boxed Range of Times does
not take `step` with a block.

A Range of objects (`d1..d2` over Dates, or any class that defines `<=>`)
walks its members by the class's `succ` while `<=>` keeps them within the
end, as CRuby's does, and a class with no `succ` raises CRuby's TypeError.
`each`, `first(n)` and `take(n)` walk a member at a time, so an endless one
stops where the block breaks (or after n members), and `each` answers the
Range; over a boxed one (a Range of Dates) most Enumerable methods (`find`,
`each_with_index`, `filter_map`, `count`, ...) walk the same way, but `map`,
`select`, `inject`, `each_slice` and `lazy` read the members' Array. Where the
class is known at compile time (`Ver.new(1)..Ver.new(9)`, not a boxed Date)
the Enumerable methods other than `each`, `first(n)` and `take(n)` read the
members' Array. A method
that reads the Array raises RangeError on an endless Range where CRuby runs
until the block breaks, and calls `succ` for every member before its block
runs for the first. An exclusive one's `max`
is the largest member of the walk, as Enumerable#max answers it, and
`overlap?` compares the ends by `<=>` as CRuby's does.

Ends known only at run time (`a[0]..a[1]` over a mixed Array) pick the
Range's kind from their values: Integers an Integer Range, a Float begin a
Float Range, Strings a String Range, Symbols a Range of Symbols, and ends that
cannot be compared CRuby's ArgumentError. Such a Range is a boxed value, so
its methods dispatch at run time. Under `--int-overflow=promote`, where every
Integer is boxed, a Range of boxed ends is an Integer Range only where both
ends are shown to be Integers (literals, arithmetic of such, a variable, a
parameter or a call that is given or answers nothing else), and picks its kind from their values
otherwise, as above. A Range with a Bignum end decided at run time raises
NotImplementedError. A literal
Range of Symbols (`:a..:e`) is such a boxed Range too.

#### A String Range keeps the String objects of its endpoints

A Range of Strings keeps the String objects its endpoints were made from,
wherever the Range is held (a local, an instance variable, a Struct or Data
member, an Array or Hash element, a global, a constant, a class variable):
every read of the Range sees each endpoint as it is now, and `begin` /
`first` / `end` / `last` answer that String itself, so a change through
`r.begin` changes the endpoint's String, as in CRuby. A frozen literal
endpoint stays the frozen literal.

```ruby
first = String.new("aa")
r = (first.."zz")
first << "x"
p r.begin       # "aax", as in CRuby
```

#### A script's value in a typed variable of compiled code

A variable of compiled code has one type, which the compiler finds from the
program. A script that Fluxpinel runs beside the compiled code may give it a
value of any type: an argument of a compiled method, an attr writer, an
assignment of `@x` in a class the script reopens or in a method the
interpreter runs, or `instance_variable_set`. CRuby takes every value. Here:

- A value of the variable's type is stored.
- An Integer for a Float variable is converted, as `Integer#to_f` does, and
  stored: after `obj.ratio = 1` the variable is `1.0`, where CRuby keeps `1`.
  This is a deliberate difference. Only an Integer is converted: a Rational
  for a Float variable raises TypeError, and so does a Float for an Integer
  variable, since the conversion would lose the value.
- Any other value raises TypeError (`no implicit conversion of String into
  Symbol`), and the variable keeps the value it had. So does a value other
  than true or false for a parameter that RBS declares `bool`, nil too.
- nil is stored where the compiled program may have nil there itself.
  Elsewhere it is a TypeError that names the variable (`nil for @list of K,
  which the compiled code holds as Array and never as nil`), since compiled
  calls on the variable do not look for nil. This is so for an attr writer and
  a Struct member too, also in a script that only stores nil and reads it
  back. The way round is to give the variable nil somewhere in the compiled
  program: `@list = nil` in `initialize` before its value, or in a method.
- A variable that holds an object of the program (or a Regexp, an IO or a
  Method) and is first set outside `initialize` has nil until then. An attr
  writer stores nil in it; `@x = nil` in the script and
  `instance_variable_set` with nil raise NotImplementedError. A compiled call
  on that nil, before the variable is first set too, crashes in a binary of
  `xpin`, where a binary of `spinel` raises NoMethodError.
- An Array or a Hash that the compiled code keeps in another representation
  is copied into the variable: `a << 1` in the script after `obj.list = a` is
  not seen in `obj.list`, and `[1]` in an Array of Floats is `[1.0]`. An
  element of another type is a TypeError.
- An instance variable that the compiled code reads and never sets is always
  nil there, so a script's assignment of it raises NotImplementedError. One
  that the compiled code does not name is the script's own, and is stored.
- An instance variable of a class or a module itself, and one of main, is
  another variable in the script: what the script stores in it does not reach
  the compiled code.

Compiled code is the same and as fast whether a script may write the variable
or not: no variable is given a wider type for it.

#### An undefined method raises NoMethodError where it runs

A call of a name that neither the receiver's class nor CRuby's own surface for
it carries raises `NoMethodError` where it runs, with CRuby's message, as in
CRuby, also where the receiver's type is known when the program is compiled
(`[1].nope`, `:s.nope`, `Plain.new.nope`). The program builds, and a
`rescue NoMethodError` around such a call catches it:

```ruby
r = (begin; [1].nope; rescue NoMethodError => e; e.receiver; end)   # => [1]
```

A name CRuby *does* give the receiver's class, at a visibility the call reaches
and an argument count it accepts, which Spinel has no route for, is a different
thing entirely: that is a gap in Spinel, and it is not a `NoMethodError`. The
build warns of it, naming the CRuby method, and the call raises
`NotImplementedError` where it runs, after its receiver and arguments have run:

```ruby
a = 1
p local_variables   # spinel: t.rb:2: warning: Kernel#local_variables is not supported (raises NotImplementedError when reached)
```

`NotImplementedError` is a `ScriptError`, so a `rescue NameError` or
`rescue NoMethodError` around such a call does not catch it. A call in code that
never runs (a branch not taken, a method nothing calls) gets the warning if it
is compiled, and the program builds and answers as before. A call the compiler
copies (into a mixin's copies, or a method it makes behind them) warns once, at
the line the program wrote it, or at the def the method was made from, and
without a line where neither has one.

#### A typed array holds one kind of element

An Array whose every visible element is an Integer, a Float or a String is
compiled as a typed array (`sp_IntArray`, `sp_FloatArray`, `sp_StrArray`),
which is what makes numeric code fast. A store the compiler can see both
sides of widens the array instead (`a = Array.new(0, 0); a << "x"` makes `a` a
general Array), so the typed representation is only kept where every store
agrees. So does a push of a value of another kind onto the typed Array a
builtin call has just built, which no variable holds
(`(s.scan(/\d+/) << 99).join(".")`, `[1, 2].map { |x| x }.push("s")`): the
push answers the general Array that Array becomes. A value whose kind is decided at run time -- an element read out of a
general Array, a boxed parameter, a poly-typed call -- stored through a
parameter or a method's value is held as CRuby holds it: the compiler follows
the array back to where it is built and builds it as a general Array, through
every store route (`<<`, `push`, `unshift`, `insert`, `concat`, `fill`, `[]=`):

```ruby
def collect(out, src)
  i = 0
  while i < src.length
    out << src[i]      # src[i] is decided at run time
    i += 1
  end
end
a = Array.new(0, 0)
collect(a, [1, "z"])
p a                    # => [1, "z"], as in CRuby
```

A store the compiler does not follow so -- a typed-array `Method` adapter
(`n = [1, 2]; n.method(:push).call("z")`) -- cannot store a value of another
kind, and raises `TypeError` at the store (`cannot store String into an
Array[Integer]: a typed array holds one kind of element`), where CRuby's Array
would hold the String. Spinel used to coerce instead (`"z".to_i` into an
Integer array stored `0`), which was a wrong value said nothing about;
refusing is the one answer that never lies about what the array holds. `nil`
is the kind's own nil and is stored, and an Integer stored into a Float
array stays an Integer, as in CRuby (`a = [1.5]; a << 2` is `[1.5, 2]`). A nested store through a
general container (`grid[r][c] = v` where the row is typed) can widen the
row to a general Array: the row becomes that Array where it stands, so each
other holder that reaches it as a boxed value (an element of another
general container, a boxed local or parameter) sees the store and holds the
same object. Two holders do not follow it yet: a local, parameter or ivar
the compiler typed as the array's kind (`Array[Integer]`) goes on reading
the array as it was before the store, and so does a call a boxed holder
makes that is compiled per kind in place (`include?`). If a conditional selects the container for an
element iterator, the compiler follows its possible values to the row
literals and builds them to hold the values the block stores.

#### A typed array the compiler cannot follow is not copied into a parameter the method mutates

A parameter the method stores elements of another kind into is compiled as a
general Array (or a boxed value, when its callers disagree), and a typed
array (`Array[Integer]`) passed to it has to be one too, since the two store
their elements differently. The compiler follows the argument back to where
its arrays are built and builds them as general Arrays: an array literal or
a new array, through locals (their `||=` and the arms of a branch too), the
value of a method (or a chain of them, a method a subclass overrides, or a
method answering its block's value), a `then` block, a multiple assignment
from a literal, a row of a literal table (one a constant, a global, an
ivar or a class variable holds too, whichever of its writes sets it: `N ||=
[s.bytes]`, `@t &&= [...]`, `M::N = [...]`, `$g, z = [...], 0`, but not a
bare `N ||=` or `N &&=` in a class, module or `class << self` body),
a builtin that answers its
receiver (`push`, `concat`, `tap`, an Array's own `to_a`), an ivar (the main
object's too) or attr_reader every write of which (an `||=`, a `&&=`, a
multiple assignment's, beside a splat too) is nil, keeps a parameter of the
method writing it, or is a value followed the same way (`@w = mk`, `@w =
k.v`, a branch, `@w = k.v = x`), or is an `op=`, which builds a new Array
(`@w += [2]`), a Struct member its constructor or its own `initialize`'s
`super` sets (a Data member, the keyword `super` gives) and nothing writes
after, or a global, class variable or constant whose writes (through a
constant's path too, `M::G = [1]`) are followed as an ivar's are, one of
them used as a value too (`def get = ($g ||= [1])`). The method's other
callers then read the general Array too. An attribute's writes include its writer's calls
from outside the class, its `o.v ||=`, `&&=` and `op=`, and a `send`,
`public_send`, `__send__` or `instance_variable_set` that may set it, by a
literal or a computed name, with the value it hands last; a writer handed
nil, and a computed name's value of a kind that is no Array (a keyword Hash
too), are passed over, and a `send` that hands no value sets nothing; an
`instance_variable_set` sets an ivar of a class with no writer too. A slot
reached again through its own writes (`k.v = k.v`, two attributes handed
each other, `$a = $b; $b = $a`) holds what its other writes hold. A writer's or an ivar's value
may itself be a write, of another attribute (`k.v = q.v = x`, `q.send(:v=,
x)` too), of an ivar (`k.v = @w = x`) or by a literal
`instance_variable_set` (`k.v = q.instance_variable_set(:@v, x)`), whose
holder is followed with it, so both keep the one general Array. A new Array
a builtin answers (`s.bytes`, a `map`, a `split`, `entries`, a Range's or a
Hash's `to_a`, an Array subclass's `to_a` or `entries`, `Array.new`) handed
to a writer or to a Struct's constructor, or stored through a multiple
assignment (`w, u = s.bytes, 2`), is held as the general Array; a `to_a` of
a value that may be nil or an Array is taken as such a new Array too, so a
store through where it is kept does not reach the receiver's Array. The read
may be the reader's, on a receiver that may hold objects of any number of
classes when each answers the reader by an attribute (the class and classes
below it, or unrelated classes or Structs whose attributes share the name)
or by nothing at all, and then each attribute's writes are followed, and a
class that answers it by an alias of a method has that method's value
followed; or, for a Struct member, `s[:v]`, `s["v"]` or its place (`s[0]`,
`s[-1]`). Not followed: a `send` that splats its arguments, a `super(*a)` or
`super(**h)` in a Struct's `initialize`, and the `initialize` of a class
below the Struct. A boxed argument -- a local written arrays of two kinds,
an element read out of a general container, a block parameter, a `for`
variable -- is followed the same way, to each typed array the store cannot
fit.

A block or proc parameter that stores another kind into the Array it
receives, or into an Array that is an element of it (`|m| m[0] << 1`), does
the same for the values the sites binding it pass: a yield or a block's
`call` in each method the block is handed to (and on through `&blk`, and a
`super` in a method that takes `&blk`), the calls of a proc or lambda
literal, at an optional, a post, a keyword (also one a `**` of a Hash
literal supplies) or as an element of a rest (a method's rest too, also one
a bare `super` hands on), where the store is in the block's own body. Not
followed: a block a method keeps (stored in an ivar, or answered as a
value) and calls later, one a bare `super` hands on from a method without
`&blk`, a Thread or Fiber body, a proc called from an ivar or a constant,
through `curry`, after a `&` hand-off or more than one method down from
where it is passed, a block given to a `Method` object's `call`, a block's
`**`, a `**` of a Hash built by index writes, a destructuring parameter
(`|(x)|`), an element of what a `define_method` body receives, a store from
a block nested in the body, an Array that is an element of an element, a
rest's element read by `dig`, `values_at` or `first(n)` or stored into by
`[]=`, and a splat of a Hash into a block or of a method's rest into another
method. Such a store raises `TypeError` as above: `<<` and the other
appenders, and `[]=` through a parameter the body does not assign or
through an element of a rest parameter (`|q| q[0] = "x"`, `|*r| r[0][0] =
"x"`), where a typed array takes a value of its own kind or nil in place
and refuses any other.

Where it cannot follow a typed argument, the one conversion left is a copy,
and the mutation would land in the copy where CRuby changes the caller's
array. Such a call is refused at compile time, also where the store is in a
branch that never runs:

```ruby
Box = Struct.new(:a)            # the member keeps the caller's array
def add(out) = out << "z"
src = [1, 2]
add(Box.new(src).a)
# spinel: t.rb:4: an Array[Integer] is passed to `add`'s parameter `out`, which the method mutates: ...
```

What it does not follow: a Struct member, or an ivar an attr_writer writes,
that keeps an array handed in from outside; an array an rbs seed declares
typed (a parameter or a return); a call through a receiver of no one class;
the value of a lambda or proc; a new array (`Array.new(2, 0)`) a multiple
assignment binds. Build the array as a general Array where it is created, or
give the parameter the argument's kind (an rbs seed, or call sites that all
pass the same kind).

A typed Hash is handled the same way. A parameter the method stores keys or
values of another kind into, by `[]=`, `store`, a `merge!`, `update` or
`replace` of another of its parameters, or a conflict block's value beside
one, widens a hash literal the call passes, or one it follows back to through
locals, method values and the builtin calls that answer a Hash of their
receiver's kind (`h.dup`, `h.merge(x)`, `h.slice(:a)`). A new Hash such a call
makes in the argument itself (`into(obj.h.dup, x)`) is converted where its
source cannot be followed, as nothing else holds it. Any other typed Hash the
call cannot follow back to a literal, such as a getter's, is refused:

```ruby
class Holder
  attr_reader :h
  def initialize = @h = { "a" => 1 }
end
def into(obj, source) = obj.merge!(source)
into(Holder.new.h, { "d" => [1] })
# spinel: t.rb:6: a typed Hash is passed to `into`'s parameter `obj`, which the method stores keys or values of other types into: ...
```

A boxed key or value -- one only the run decides, such as a value read out
of a poly-valued Hash or an element of a general Array -- stored by `[]=`
into such a parameter counts as one of another kind, so the caller's hash is
widened to hold any key and value. The other hash's boxed keys and values in
a merge are left to the store, which raises `TypeError` for one the hash
cannot hold, as for a typed array. A conflict block
with a default, keyword or post-rest parameter, into a Hash a call widened for
such a merge, is refused.

#### ENV as a value

`ENV` used as a value is ENV itself, held alone (`x = ENV`,
`def m(env = ENV)`, `@env = ENV`) or beside values of other classes
(`params["e"] = ENV`, `[ENV].first`, a method that answers ENV or a Hash):
reads see the variables set later, writes through it change the process
environment, and it is `equal?` to ENV. A call on ENV through an
expression that runs code to find it (a method that answers ENV and
nothing else, called and used on the spot: `def env = ENV`, then
`env.fetch("X")`) runs that expression once, in its place, and answers as
on ENV.

Where ENV shares a place with other values, a call on that place reads
ENV through a String Hash of the environment taken at the call, whose
stores and deletes (`[]=`, `store`, `update`, `delete`, `reject!`,
`replace`, `clear`, `shift` and the rest) go on to the environment.

#### A reassigned block parameter, and `yield` inside a proc literal

Assigning to a method's `&block` parameter used to be refused where it was
written. It now compiles as the rewrite that used to be asked for, done by
the compiler: the parameter's value moves to a fresh local at the top of the
body, the writes and later reads use that local, and `yield` and
`block_given?` keep seeing the block the caller passed, which is CRuby's
split too.

```ruby
def fetch(key, &blk)
  blk ||= proc { |k| raise KeyError, k }   # works
  blk.call(key)
end

def dispatch(*args, &block)                 # activesupport's BroadcastLogger
  if block_given?
    called, result = false, nil
    block = proc { |*a| called ? result : (called = true; result = yield(*a)) }
  end
  targets.map { |t| t.send(:log, *args, &block) }
end
```

A `yield` inside a `proc` or `lambda` literal is the other half of that
shape. The literal is a real closure, its own C function, with no inlined
caller's block to reach, so the yield raised LocalJumpError at run time. It
now calls the method's block parameter as a value, `blk.call(args)`, and a
def with no named block parameter is given `&__blk` for the purpose. A
block attached to any other call (`each { yield }`) is inlined with its
method and keeps its `yield`, unless the method called keeps its block as a
real proc (an `&blk` it calls or stores, or a yielding method emitted as a
function): that block is a closure too, and the method whose `yield` it holds
is emitted as one function taking its block as a proc, whatever order the
methods are defined in. A shape the compiler does not see this way is refused
at compile time, naming the `yield`, rather than raising LocalJumpError at run
time.

A method whose block use is `block_given?` plus a value use of the parameter
(`x = blk`, a capture in a proc, a `&blk` forward) takes the same lowering a
method with a literal `yield` and a value use does: it is emitted as one
function with the block as a real parameter rather than inlined per call
site.

#### A nested numeric table or an object array is boxed by reference

`Array[Array[Integer]]`, `Array[Array[Float]]` and an Array of one class's
objects are compiled to an unboxed pointer array when every use supports it
(see docs/rbs-extract.md). Reaching a slot that holds any kind of value -- a
method whose value is the table on one path and `nil` on another, an element
of a general Array, a Hash value, a boxed parameter -- boxes the array by
reference, stamped with what its elements are, so the boxed value is the same
array (a mutation through either side is seen by both) and reads, `inspect`,
`==`, iteration and the rest answer as they would for a general Array:

```ruby
def run(flag)
  run_bcf if flag      # the table on one path, nil on the other
end
p run(true)            # [[0.0, 0.0, 0.0], [0.0, 0.0, 0.0]]
```

The typed-array rule above applies through the box: a store of another kind
(`t << "x"`, `t.push(1)`, `t.insert(0, :s)`, `t.concat(["q"])`) raises
`TypeError`, where CRuby's Array would take the element. An object array of
one class takes that class and its subclasses.

A one-class hash's `values` is an object array of that class whatever is done
with it. A call on it outside the set the pointer array compiles (`find { }`,
`count { }`, `last(n)`, `any?`) runs on the array boxed by reference, as
above, when it takes a block, and on its elements boxed otherwise; a mutator
outside that set is refused.

#### A `String`-bounded range materializes its elements to iterate

A `String`-bounded range (`("a".."e")`) is its own value type, so it keeps its
class, `#to_s` and `#inspect` whether it is used inline or held in a variable.
Its endpoint and membership methods (`begin`/`end`/`min`/`max`/`cover?`/`===`)
answer directly; every traversal (`each`, `map`, `to_a`, ...) materializes the
element array through `String#succ`, so an unbounded string range cannot be
iterated. `#size` is `nil`, as in CRuby, since a string range has no integer
element count.

#### `Time` below the nanosecond

A `Time` holds a second count, a nanosecond count and, beside them, what a
`Float` or `Rational` argument leaves below the nanosecond as an exact
fraction of one, so `Time.at(12345.678).to_f` is `12345.678`, `subsec` and
`to_r` are exact, `inspect` writes the Rational form CRuby does
(`1970-01-01 00:00:00 1/3 UTC`), and `==`, `<=>`, `hash`, `+`, `-`, `round`,
`floor`, `ceil`, `%N` with a width and `iso8601(n)` read it. The fraction's
terms are `int64`s. CRuby's are unbounded, and these differ:

- A remainder whose denominator does not fit (a `Float` below about 2**-10
  in size carries bits past 2**-63 of a nanosecond; two remainders with no
  common denominator in a word) is dropped: the instant is floored to the
  nanosecond.
- `subsec` or `to_r` whose reduced terms do not fit raises `RangeError`
  (`Time.at(1e-5).subsec`, whose denominator is 2**69).
- A time parsed from text (`Time.new("... .1234567891")`, `strptime`'s
  `%N`) keeps nine fraction digits.

#### Unboxed value types: identity IS the value

`Complex`, `Rational`, and `Range` values are unboxed C structs with no
internal pointers, so there is no per-object address to observe: `equal?`
(and `object_id` comparisons) are component equality. `x.equal?(x)` is `true`
as in CRuby, but two separately-constructed equal values also compare
`equal?` (CRuby: `false`). This extends the treatment CRuby itself applies to
its immediate values -- `1.equal?(1)`, `:s.equal?(:s)`, and (on 64-bit)
`1.0.equal?(1.0)` are all `true` there because the value is the identity.
The same applies to `freeze` on these values: they are value-frozen already
(`frozen?` is `true`), and `freeze` is an identity no-op.

So it is for the numbers CRuby keeps as objects while Spinel holds them by
value in a machine word: an Integer outside the fixnum range that still
fits 64 bits (2**62 up to 2**63, and below -2**62), and a Float that is no
flonum (`-0.0`, a NaN, an infinity, a magnitude past 2**256 or below
2**-254). Two equal ones are `equal?`, where CRuby answers `false` for two
separately made objects and `true` for one, and a Hash or a Set under
`compare_by_identity` keeps two equal such keys made apart as one entry
(CRuby keeps two). A NaN is so a value too: an Array's `include?`,
`index`, `rindex`, `count`, `delete`, `uniq` and the set operations, a Hash key and a Hash's `value?`,
`key` and `rassoc` find a NaN of the same bits, which finds the one NaN
object CRuby finds and also a NaN computed apart (`0.0 / 0.0` twice),
which CRuby misses. `Array#==`, `Array#eql?`, `Hash#==` and `Hash#eql?`
compare their elements the same way: with one NaN `x` held twice,
`[x] == [x]` is `true` as in CRuby, and two Arrays holding NaNs computed
apart are `==` too, where CRuby answers `false`. `Float#==`, `Float#eql?`,
`===` and `<=>` on a NaN itself answer as CRuby does.
A larger Integer is a Bignum object here as there, and
a boxed Rational, Complex, Range or Time keeps its own box, so an identity
Hash or Set keeps those apart as CRuby does. Every other value's identity
is CRuby's: an object of the program's, an Array, a Hash, a String (a
literal is one object per content, as under frozen string literals; one
made afresh is a new one; `-s` answers the literal of its content), a
Symbol, an Integer in the fixnum range, a flonum, nil, true and false.

**`/i` folds several codepoints only in a literal run.** Case-insensitive
matching uses Unicode case folding, so `/ä/i` matches "Ä", `/k/i` matches "K"
(U+212A), and a character whose full folding spells several (`ß` to "ss",
`ﬁ` to "fi") matches them both ways within the characters a pattern spells
out in a row, as in CRuby: `"ß" =~ /ss/i` and `"SS" =~ /ß/i` are `0`. Inside
a character class the folding is one codepoint to one, so `"ss" =~ /[ß]/i` is
`nil` where CRuby answers `0`, and so are a repeat Onigmo spells out as a
string (`"sßs" =~ /ß{2}/i`) and a folding that ends partway into the next
character's (`"Sﬆ" =~ /ẞt/i`), both of which CRuby matches.
Building the regexp engine with `-DRE_NO_UNICODE_CASE` or
`-DRE_NO_UNICODE_CTYPE` (`make RE_CASE_FLAGS=-DRE_NO_UNICODE_CASE`) is mruby's
`MRB_USE_ASCII_CTYPE` build: it leaves the case tables and the type table out
together, folds ASCII alone, and a non-ASCII literal then matches literally
under `/i` too.

**A pattern has at most 10,000 capture groups.** CRuby takes 32,767, where a
match here would need gigabytes of memory. A larger pattern is refused with
`too many capture groups are specified`. A group that a `\g` call runs, and
each group of a name given to several that a `\k` reads, has to be numbered
below 32; CRuby has no such bound, and the message is `too many capture groups
for a \g call`, or `... for a backreference to a name of several groups`. The
refusals are made at compile time for a literal and at run time for a pattern
built there.

**A regexp literal is compiled when the program is.** A pattern the engine
cannot read is refused at compile time rather than raising `RegexpError` when
the built program reaches the literal, which is where CRuby reports it too
(as a `SyntaxError` from the parse). A pattern built at run time -- an
interpolated literal, `Regexp.new` on anything but a constant -- is still a
runtime question and still raises `RegexpError`.

**A search that backtracks is bounded by the state it holds.** A pattern with
a backreference, a lookaround or an atomic group runs on the backtracking
engine, whose choice points and undo records are capped together by
`MRB_REGEXP_STACK_LIMIT` (32768 entries). A greedy repetition leaves one
choice point per iteration, so what a search holds grows with the length of
the subject: `"a" * n + "b" + "a" * n =~ /\A(a+)b\1\z/` is answered for n up
to roughly 30000 and gives up above it, where CRuby keeps going. Giving up
raises `RegexpError` (`stack limit over (MRB_REGEXP_STACK_LIMIT)`) rather than
answering `nil`: a search stopped at the limit has not shown that there is no
match, and a `nil` there would be a wrong answer whenever the match lay past
it. The step ceiling (`MRB_REGEXP_STEP_LIMIT`) bounds the catastrophic shapes
the same way: such a search raises `RegexpError` rather than running for
years.

**A counted repeat is its copies.** `X{2}` is `XX` and `X{1,2}` is
`X(?:X)?`, whatever `X` is. CRuby's Onigmo lays a larger body out as a
counted loop that an empty iteration leaves at once, so where `X` can match
empty CRuby's answer follows the size of `X`: `/(|a){2}b/` leaves `"a"` in the
group against `"ab"` in both, and with an unused sixty-character alternative
added to the group CRuby leaves `""`. `/(?:(?:|a)*?b*){1,2}b/` matches `"ab"`
of `"abab"` here, as CRuby's own `/(?:(?:|a)*?b*)(?:(?:|a)*?b*)?b/` does,
where CRuby matches all four. Matching it exactly would need Onigmo's
bytecode-size threshold, which CRuby 3.2 and 4.0 already draw differently.

**A POSIX bracket and a word boundary read Unicode above ASCII.**
`[[:alpha:]]` and its ten siblings hold what CRuby's brackets hold in every
script, and `\b` / `\B` sit beside a character of any script, both read off
the type table in `lib/regexp/re_ctype.h`. `\d`, `\w` and `\s` are ASCII in
Ruby's syntax and stay so, exactly as in CRuby, so `/\w/` and `/\b/` answer
different questions about the same character on purpose. The ASCII build
(see the fold note above) leaves the type table out, and a bracket then holds
its ASCII set alone, which the boundary reads too.

**Unicode properties are the POSIX names, the general categories, the scripts
and some of the binary properties.** `\p{name}` holds the characters with the
property, and `\P{name}` or `\p{^name}` the ones without it, inside a class or
outside one.
The POSIX names (`Alpha`, `Alnum`, `Word`, `Space`, `Upper`, `Lower`, `Digit`,
`Punct`, `Graph`, `Print`, `Blank`, `Cntrl`, `XDigit`, `ASCII`) are the brackets
under another spelling, `/i` included, except that `\p{Punct}` leaves out the
nine ASCII symbols `$`, `+`, `<`, `=`, `>`, `^`, `` ` ``, `|` and `~` that
`[[:punct:]]` holds, as CRuby does. `Alphabetic`, `Uppercase`, `Lowercase` and
`White_Space` are `Alpha`, `Upper`, `Lower` and `Space` by their Unicode names.
`ASCII_Hex_Digit` (`AHex`) is `XDigit`. `Noncharacter_Code_Point` (`NChar`)
holds U+FDD0 through U+FDEF and the last two code points of each plane.
The general categories are the thirty two-letter ones (`\p{Lu}` .. `\p{Cn}`) and
the first letter alone for a group (`\p{L}`, `\p{M}`, `\p{N}`, `\p{P}`,
`\p{S}`, `\p{Z}`, `\p{C}`), with `Any` for all of them and `Assigned` for all
but `Cn`. The emoji properties are `Emoji`, `Emoji_Presentation` (`EPres`),
`Extended_Pictographic` (`ExtPict`), `Emoji_Modifier` (`EMod`),
`Emoji_Modifier_Base` (`EBase`) and `Emoji_Component` (`EComp`).
`ID_Start`, `ID_Continue`, `XID_Start` and
`XID_Continue` are the identifier properties. Names match as CRuby matches them: case, `_`, `-` and spaces make no difference. Under `/i` a
property folds as the class of its members would (`/\p{Lu}/i` holds "e"), and
a negated one follows CRuby: `\P{Lu}` under `/i` holds no cased letter, while
`[\P{Lu}]` holds them all. A block such as `\p{In_Arrows}` holds the code points
in the block, including unassigned ones. `\p{In_No_Block}` holds the
gaps between blocks. An unsupported binary property (`\p{Math}`), an age
or an unknown name raises `RegexpError` naming the property. A property
cannot end a range (`[a-\p{L}]`). The tables come from the Unicode 17.0.0
database (`lib/regexp/re_prop.h` and `lib/regexp/re_block.h`). The ASCII
build leaves the tables out, answers the POSIX names from ASCII as its
brackets do, and refuses categories, blocks and emoji properties.

**A regexp construct the engine does not carry is refused, not read as its
letters.** Inside a character class CRuby reads `\K`, `\R` and `\X` as the
letter, and so does the class parser here, so `[\R]` still matches an `R`.
`\R` (any linebreak, CRuby's `(?>\r\n|[\n\v\f\r\u0085  ])`, and in a
look-behind the same `RegexpError` as CRuby's), `\G`, `\g<name>` and `\K`
(drop what was matched before it) ARE carried and behave as CRuby does,
except that a `\K` inside a lookaround or an absent operator `(?~...)`, or in
a pattern that also calls a group with `\g`, raises `RegexpError` too. `\X`
(an extended grapheme cluster) is carried as far as the engine reads one
without the grapheme tables: CRLF, a lone CR or LF, a control, a pair of regional indicators (a flag); an emoji
with the combining marks (`\p{M}`), emoji modifiers and the joiner
sequences (a ZWJ and the emoji after it) that follow it; a Hangul syllable
of conjoining jamo; or any other character with the marks, emoji modifiers or joiners that follow it, atomic, so a
quantifier after it binds the whole cluster; on a binary string, CRLF or one byte. Prepend
characters, Indic conjuncts and the other rules of UAX #29 count per code
point here, where CRuby joins them; and as CRuby, a `\X` in a look-behind
raises `RegexpError`.

The same applies inside a character class, where a `[` never stands for
itself: `[[.a.]]` (a collating element) and `[[=a=]]` (an equivalence class)
each raise `RegexpError` rather than compile a different pattern than the one
written. A nested class is read as CRuby reads it, the union of its members
(`[[a][b]]` is `[ab]`), and so are `[[:alpha:]]` and `&&`; `[\[]` holds the
bracket itself as it does in CRuby.

**A byte escape that starts no character is that byte.** The engine has no
encodings: `/[\x80]/` matches the byte 0x80, where CRuby refuses a UTF-8
pattern with `invalid multibyte escape`. It reads the same byte inside a
nested class or a `&&` intersection, where CRuby answers differently again.

RBS container annotations accept builtin runtime classes such as `Array[Time]`,
`Array[Regexp]`, and `Hash[Symbol, Time]` using boxed elements. They do not
check each element's Ruby class; top-level builtin pin limitations still apply
(see [RBS type vocabulary](rbs-extract.md#type-vocabulary)).

**A value that breaks an `--rbs` parameter type raises TypeError where it is
passed.** A signature is taken as the type of the slot. When a value whose
class is known only at run time reaches a parameter the signature types
(`Hash[String, String]`, say) and is not of that type (an Integer), the call
raises TypeError at the boundary. CRuby ignores the signature, so it runs the
method with the value and raises only when the body first uses it the wrong
way (`undefined method 'each' for an instance of Integer`), or never, if the
body only stores it. Without the signature, Spinel behaves as CRuby does.

**RBS return pins across class overrides require agreement.** Every definition
in the family must declare the same mapped return type and nilability, through
inline RBS or `--rbs`. Otherwise the returns remain inferred, with a warning;
parameter pins still apply. Module copies retain their existing limitations
(see [inline RBS diagnostics](inline-rbs.md#diagnostics-and-limitations)).

**An `--rbs` Hash type gives way to a Hash whose keys are boxed.** A
parameter, instance variable, attribute, Struct or Data member, or return
that a signature types as a Hash keyed by one class (`Hash[Symbol, untyped]`,
`Hash[String, Integer]`) and that is handed a Hash whose keys inference holds
boxed (a key read out of an Array of mixed values, say) takes that Hash as it
is, as with no signature: the keys are not checked against the declared type,
and the caller and the callee hold the same Hash, as in CRuby, which ignores
the signature. The slot then compiles as one without a signature does, so the
signature buys nothing there. An instance variable so typed also takes a boxed
value stored into it as it is (a parameter that holds such a Hash, say), where
it would otherwise have to rebuild the Hash in the declared form. A parameter,
keyword or return typed `Hash[Symbol, untyped]` likewise takes a boxed value
as it is, where the Hash read out of an Array of mixed values may have keys
that are not Symbols. A Symbol-keyed Hash signature keeps no value type:
`Hash[Symbol, Integer]` and `Hash[Symbol, String]` type the slot as
`Hash[Symbol, untyped]` does, with the values boxed.

**Regexp literals share one compiled object.** Each pattern is compiled once
at startup and every textually-equal literal names that one object, so
`/ab/.equal?(/ab/)` is `true` (CRuby allocates per literal: `false`). Same
shared-immutable-storage treatment as above; `==`/`eql?`/matching are
unaffected.

**String literals are frozen by default (`frozen_string_literal: true`
semantics).** Spinel's baseline is the direction Ruby itself is headed
(plain CRuby already warns "literal string will be frozen in the future"):
a literal is frozen (`"lit".frozen?` is `true`), mutating one raises
FrozenError, and mutable strings come from `+"lit"`, `String.new`,
interpolation, or `dup` -- exactly as under CRuby's
`--enable=frozen-string-literal`. There is no opt-out: a
`# frozen_string_literal: false` magic comment warns at compile time and
is ignored, and `--disable=frozen-string-literal` is rejected. This is a
design decision (matz, 2026-12-14). (The whole-program shared-mutable-string
machinery relies on the frozen-literal
guarantee; a chilled mode would be a second, subtly different mutation
semantics.)

**`Symbol#to_s` answers a frozen String.** CRuby 4.0 answers a chilled
String (not frozen; its first mutation warns, under `-W:deprecated`, that
it "will be frozen in the future"); Spinel answers it frozen, as it does
literals: `:a.to_s.frozen?`, `:a.id2name.frozen?` and `String(:a).frozen?`
are `true`. Appending to either `:a.to_s` or `:a.id2name` raises
FrozenError. Use unary `+` or `dup` for a mutable copy. Each call still answers its own object
(`:a.to_s.equal?(:a.to_s)` is `false`), as in CRuby. Unary `-` and
`dedup` return the canonical frozen String, distinct from the conversion
result.
Repeated `Symbol#name` calls through the same dispatch path return the
same frozen spelling. The native extension API `rb_sym2str` shares the
typed call's String. A boxed Ruby call can choose a different object when
its spelling also occurs in the frozen String pool.

**Strings are UTF-8, whatever the source encoding.** An `# encoding:` (or
`coding:`) magic comment naming another encoding warns at compile time,
naming the file and line, in the entry file and in every required file.
The file's literals keep the bytes they are written with (`"\x89PNG"`
under `# encoding: binary` is those four bytes, as in CRuby), but they
take UTF-8 as their encoding, and so does `__ENCODING__`: `"abc".encoding`
answers UTF-8 where CRuby answers the comment's encoding, and a literal
whose bytes are not UTF-8 answers `false` to `valid_encoding?`. A required
file's own comment does not reach the program's parse, so a byte only its
encoding allows in a literal is a parse error there; in the entry file it
parses.

A note on identity: equal frozen literals are one object, as in CRuby
with frozen string literals. `"abc".equal?("abc")` is `true`, the same
text in two methods (or in two parts of a `--jobs=N` split build, or in two
units of an `--incremental` build) is the same object, an adjacent-literal
fold (`"ab" "c"`) is the object the plain `"abc"` is, and a literal in a
loop yields one object on every pass. An interpolated string (`"#{x}"`) is
built anew each time, in CRuby too.

`String#-@` / `dedup` answer the literal of the same content where the
program has one, whichever is deduped first (`(-("ab" + "c")).equal?("abc")`
is `true`), and two run-time strings dedup to one object. `str.dup.freeze`
is never deduplicated, in CRuby either.

**Aliased in-place mutation is observed.** A mutable string (from
`String.new`, `+"lit"`, interpolation, or `dup`) that is both aliased and mutated in
place shares one mutable buffer, matching CRuby's mutable String objects:
the mutation is visible through every reference and `equal?` across the
alias set is `true`. This covers the full in-place mutator surface --
`<<`, `concat`, `prepend`, `replace`, `insert`, `clear`, `slice!`, index
assignment (`s[i] = x`), `setbyte`, `bytesplice`, `append_as_bytes`, and
the transforming bang methods (`upcase!`, `gsub!`, `strip!`, `reverse!`,
...) -- across every storage shape: local aliases, array elements and hash
values (stored or read back, including mutation THROUGH a container read
like `arr[0].upcase!`), instance variables (with attr and hand-written
readers), method parameters (a callee's mutation stays visible through the
caller's aliases), returned values (including a string the callee also
retained), closure captures, and iteration variables. Frozen strings keep
raising FrozenError through every path; a hash string KEY is
snapshot-frozen on store, exactly CRuby's dup-and-freeze (a String
subclass instance is stored as it is, as in CRuby). Strings never
mutated in place, or mutated but never aliased, keep the plain value
representation (no cost).

#### `Range#step` with a step held as a boxed value

A blockless `(1..10).step(2)`, `(1..10) % 2` or `1.step(5)` answers an
`Enumerator::ArithmeticSequence`, as in CRuby, endless and very long ranges
included, and a step that is no number (`(1..10).step("x")`, a Range's
`step(nil)`) answers CRuby's plain Enumerator, whose walk raises the
`TypeError`. A step the compiler holds as a boxed value (read out of an Array
of mixed values) is decided by its value in the same way, except one that may
be a Rational or a Complex: such a step is walked at the call instead, a
number answering an Array of the values, where CRuby answers an
ArithmeticSequence, and anything else raising the `TypeError` there, where
CRuby's Enumerator raises it when walked.

#### Conditional prepends on String

A placed conditional `prepend` in a String reopening can install a module
whose methods are ordinary program methods or supported String readers.
The first executed prepend of a module determines its place in the chain.
`super` skips layers that have not run. Calls and reflection use the
visibility of the method currently installed. An `undef_method` on String
blocks the builtin fallback while that version is active. A capture of
an absent reader can still use `respond_to_missing?`. A bound `Method`
keeps the String reader selected when the Method was made. A module
with its own mixins, accessors, aliases, or mixin hooks is outside this
conditional path.

#### Embedded NUL bytes: byte-exact core, C-string transforms

Strings store embedded NUL bytes, and the byte-exact core matches CRuby:
literals (`"a\0b"`), `length` / `bytesize` / `bytes`, `==` (`"a\0b" == "a"`
is false), Hash keys, slicing (`s[i]`, `s[a, n]`, `s[needle]`, ranges, `byteslice`),
`dup` / `clone`, concatenation, `0.chr`, `File.write` / `File.read`
round-trips, StringIO, pack/unpack, and Marshal. In a decoded Marshal
graph, references to one String share the same object, including its
encoding and any subsequent changes.
Slicing with a String needle produces a fresh mutable String with the
needle's encoding when the needle matches.
The two-argument positional slice keeps its own mutable String through
boxed receivers too, including short and empty results.

The transforms and searches are byte-exact too: the case ops, the `strip`
family, `chomp` / `chop` / `delete_prefix` / `delete_suffix`, `index` /
`rindex` / `include?` / `start_with?` / `end_with?`, `sub` / `gsub` /
`tr` / `delete` / `squeeze` / `count`, `split` / `partition` / `lines` /
`each_line`, `reverse`, `succ`, `sum`, a regexp match position, and
padding (`ljust` / `rjust` / `center`, a `"\0"` pad included).

Interpolation and the `format` family are byte-exact too since #4632:
`"x#{s}y"`, `format` / `sprintf` / `String#%` (with a width or a
precision as well) carry the NUL and its tail, as do `IO#write`,
`#syswrite`, `#print`, `#puts` and `#pwrite`. For `write`, `syswrite` and `pwrite`,
the String returned by an operand's `to_s` supplies its full byte count.
`pwrite` converts the operand before the offset and reads the String
after both conversions, so it sees any mutation made during `to_int`. `test/embedded_nul_method_partition.rb` pins which
method is which, and `test/format_interp_binary.rb` the formatting.

Float directives (`%f`, `%e`, `%E`, `%g`, `%G`, `%a`, `%A`) in `format`,
`sprintf`, `printf` and `String#%` convert a user object through a `to_f`
the program defines with `def` (in the class, a module it includes, or on
the object itself), `define_method`, `alias`, `alias_method` or
`attr_reader`. The method must return a Float; a missing method or another
return type raises `TypeError`, and an exception raised by the method
propagates. A `to_f` only `method_missing` answers is not called: the
directive raises `TypeError` where CRuby formats the hook's answer.

#### Modules named after a builtin class

`module Encoding` at the top level is CRuby's `TypeError` (`Encoding is not a
module`) and Spinel reports the same error at compile time. A *nested*
`module Foo::Encoding` (or `class Foo; module Encoding; end; end`) is legal
CRuby -- it names a fresh constant -- and compiles: Spinel's generated C type
for a class or module is its bare tail name, which would collide with the
runtime's own `sp_Encoding`, so the nested definition and every reference to
it are qualified by their module path before the collision can happen, the
way a nested `class Array` already was. activesupport's
`ActiveSupport::JSON::Encoding` is the shape. Builtin *modules*
(`Comparable`, `Kernel`, `Math`, …) reopen normally at any nesting level.
A *class* named after a builtin module is CRuby's `TypeError` (`Comparable is
not a class`) at the top level, as `class ::Comparable` anywhere and a
`class Kernel` in a `Class.new` block are, and Spinel reports it at compile
time; a nested or path-qualified one (`Reports::Warning`, `Text::Comparable`)
is a class of its own and compiles.
The methods a top-level `module Kernel` reopening defines are modelled as
top-level defs and as methods of a reopened `Object` (Kernel is mixed into
Object): a call of such a name, bare or on an explicit receiver
(`obj.twice(2)`), runs the `Object` one with the caller's self, and a
`Kernel.m(...)` naming one runs it with the Kernel module as self, a
`module_function` one too; activesupport's `silence_warnings { ... }` is
the shape.
A top-level `def` named like a Kernel function (`loop`, `open`, `eval`,
`format`) whose body reads `self` runs with main as self. A bare call of it
from code whose self may be another object than main (a class's method,
a block) runs Kernel's function or the def with main as self, except a
`loop` with a block in a top-level `instance_eval` or `instance_exec`
block where a class of the program has (or later gains) its own `loop`:
that call runs the class's method where the receiver is known to be of
that class once the method is defined, and raises `NotImplementedError`
for any other receiver.

#### String-named `Struct` (the `Struct::Name` form)

The legacy form `Struct.new("Foo", :a, :b)` registers the new class as the
constant `Struct::Foo`. Spinel does not support this: a class is a compile-time
entity here, and the whole point of the string name -- a class installed under
the `Struct::` namespace and reached through `Struct::Foo` -- has no analogue in
the ahead-of-time model. Spinel refuses both the string-named definition and any
`Struct::Name` reference at compile time with `Struct.new with a string name …
is not supported; use \`Name = Struct.new(...)\``. Use the modern constant-
assignment form, which is equivalent and idiomatic:

```ruby
Foo = Struct.new(:a, :b)   # not Struct.new("Foo", :a, :b)
```

#### `Struct` and `Data` member names known only at run time

The members of a class `Struct.new` or `Data.define` makes are fixed at
compile time, so each member name has to be one the compiler can compute: a
Symbol or String literal, an expression over literals the compiler runs
ahead of time (`[:x, 1][0]`, `"ab".to_sym`, a conditional over literals), a
local whose every write in the scope is the same such name, a call at the top
level of a method of main that answers such a name (`def name = :n`, written
ahead of the call and the program's only method of the name), or a splat of a
list it can read (an Array literal of Symbols, `%w[a b].map(&:to_sym)`,
directly or through a constant or a local). A member argument it cannot
compute, a single name (`m = :x; m = nil if ARGV.size > 99; Struct.new(m,
:y)`) or a splat of a list built at run time (`Struct.new(*ARGV.map(&:to_sym))`),
is refused at compile time, for the positional and `keyword_init: true` forms
of `Struct.new` and for `Data.define` alike, rather than compiling to a class
with fewer members than the program asks for. Write the names, or a constant
of literal symbols:

```ruby
MEMBERS = %i[x y]
Point = Struct.new(*MEMBERS)
```

#### `Rational` precision and `Complex` components

`Rational` is stored as a pair of fixed `sp_int` numerator/denominator. The
arithmetic is exact while the reduced terms fit in `sp_int`; an operation whose
result would overflow raises `RangeError` rather than promoting to a Bigint as
CRuby does:

```ruby
Rational(10**18, 1) * Rational(10**18, 1)   # RangeError (CRuby: a Bigint Rational)
1.0e-23.to_r                                # RangeError (CRuby: 6805647338418769/2**129)
```

`Float#to_r` and `String#to_r` follow the same rule: a Float whose exact
denominator does not fit `sp_int`, or a text whose value does not, raises
`RangeError`. Under `--int-overflow=promote` all three answer CRuby's Bignum
Rational. A Rational made from a Bignum (`Rational(1, 2**70)`)
is a Bignum Rational in every mode.

`Complex` holds each part as its kind, an `Integer`, a `Float` or a
`Rational`, and its arithmetic follows CRuby's (`f_add`, `f_mul`, `f_quo`,
`f_divide`, `rb_complex_pow`), so parts print, compare, hash and `eql?` as
CRuby's do: `Complex(1, 2) / Complex(3, -1)` is `((1/10)+(7/10)*i)`,
`Complex(1, 2) ** -1` is `((1/5)-(2/5)*i)` and `Rational(3, 4).i` is
`(0+(3/4)*i)`. An `Integer` or `Rational` part is held in `sp_int`, as a
`Rational` is, and the rule above applies to it: a part an operation carries
past `sp_int` raises `RangeError` (`Complex part out of sp_int range`, or the
`Rational` message), where CRuby answers a Bignum part. This holds under
`--int-overflow=promote` too: there an `Integer` or a `Rational` grows past
`sp_int` into a Bignum, but a `Complex` part does not, and raises as in the
default mode:

```ruby
Complex(2**62, 1) * 4                   # RangeError (CRuby: (18446744073709551616+4i))
Complex(2, 0) ** 64                     # RangeError (CRuby: (18446744073709551616+0i))
Complex(1, 2) * 2**70                   # RangeError (CRuby: Bignum parts)
12345678901234567890123i                # RangeError (CRuby: (0+12345678901234567890123i))
Complex(1.0, 2.0) * 2**70               # => (1.1805916207174113e+21+2.3611832414348226e+21i), as CRuby
```

A Float part stays a Float wherever CRuby's does, so a Complex whose parts
are Floats or exact zeros, times or divided by a Bignum, answers as CRuby
does. The exact division works in a wider type before it narrows, so
a quotient whose parts fit `sp_int` is exact even where Smith's method passes
through larger terms (`Complex(0r, 0) / Complex(2**53 - 1, -2)` is `(0+0i)`).

`Rational` and `Complex` values box into heterogeneous (poly) arrays and hashes
normally.

#### Negative Float `**` fractional exponent

CRuby promotes `(-2.0) ** 0.5` to a `Complex`. A boxed base, whose result
is boxed already, returns the `Complex` as CRuby does, and so does a typed
`Rational ** Rational` or `Integer ** Rational`. A typed base with a Float
exponent, or a typed Float base with a Rational exponent, gives a Float, a
C double, so a negative base there raises `Math::DomainError` loudly for a
fractional or NaN exponent (the class `Math.sqrt(-1)` uses) rather than
returning C's silent `NaN` or widening every such power to a boxed union.
Compute via `Complex(x) ** y` where the complex result is really wanted
from a typed base.

#### `const_get` with a runtime name is a static dispatch

Constants are resolved at compile time, and every constant the program
defines is known then, so `const_get` with a name known only at run time
lowers to a dispatch over those names, the way a runtime `send` lowers over
the program's method names: the arm whose name matches answers the constant,
a class or a value, and a name matching none raises the `NameError` CRuby
raises (`uninitialized constant Carts::Nope`, `wrong constant name lower`).

```ruby
module Carts
  TYPES = { 0 => "A", 1 => "B" }
  def self.build(t, x) = const_get(TYPES.fetch(t)).new(x)   # works
  def self.constantize(name) = Object.const_get(name)         # activesupport's shape
end
```

The result is poly (any constant), so what follows is the boxed-value
surface: `.new`, `.name`, `::CONST` on a class value all work. The
candidates are the constants the receiver can reach, by their own name: those
the receiver, its superclasses and the modules they include hold, the
top-level ones, and the paths from the top of nested classes and modules
(`"Outer::Inner"`) and of the value constants they hold (`"Outer::LIMIT"`)
that start at one of them. A receiver known only at run time takes every
constant of the program. A path that starts at a constant the receiver holds
(`Outer.const_get("Inner::MAX")`) answers it, as in CRuby. A path that names
nothing is named whole in the message (`uninitialized constant Inner::NOPE`,
where CRuby names it from the receiver, `Outer::Inner::NOPE`, or names the
first segment it misses). A path that starts with `::` is read on `Object`
(`Object.const_get("::Outer::Inner")`); on another receiver it raises
`NameError`, `wrong constant name`. The call needs a class or module receiver, explicit
or the implicit self of a class method or class body; in an instance method
an instance has no `const_get`, and the call is refused where it is written.

`const_defined?(name)` with a run-time name takes the same arms and answers
`true` or `false` as the literal form would (`wrong constant name lower` for
a name with no leading capital). Only the one-argument form is taken there:
`const_defined?(name, false)` is refused.

#### `defined?(@ivar)` and the other reads of ivar presence

CRuby answers `defined?(@ivar)` from the object's runtime state: `nil` until
the instance variable is first assigned, `"instance-variable"` after -- which
is what makes it usable as a memoization guard for falsy values
(`return @x if defined?(@x)`). `instance_variables`,
`instance_variable_defined?`, the default `inspect` and `Marshal.dump` read
the same state, and `remove_instance_variable` clears it.
The reflection methods answer for main's instance variables as well, called
with no receiver or on `self`, at the top level or in a `def` there:
`instance_variables` lists them in the order they were assigned.
A class or module lists its own the same way, named, on `self` or held in a
variable beside other values. A builtin class's (`class String; @s = 1; end`)
are not listed.

Spinel's instance variables are C struct fields, pre-filled with their type's
nil representation. A field `initialize` always assigns before anything can
look at the object is always present, and one every write of which stores a
non-nil value is present exactly when it is not nil. A field neither answers
for keeps an explicit assigned flag beside it, set by each store after its
value is computed and cleared by `remove_instance_variable`, in the classes
such a read reaches (the receiver's class and those below it, through a
container or another object's ivar for `inspect` and `Marshal.dump`). So
these work as in CRuby:

```ruby
class Foo
  def compute = 42
  def foo
    return @foo if defined?(@foo)
    @foo = compute
  end
end
f = Foo.new
p f.foo, f.foo                    # 42, 42

class Bar
  def initialize(v) = (@v = v if v)
  def has? = defined?(@v)
end
p Bar.new(nil).has?               # nil
```

The flag cannot follow an ivar that a writer reached by name
(`send(:x=, v)`) assigns, or that a class whose ivars
the compiler writes itself holds; nor any ivar once an `instance_variable_set` call with a computed
name can reach a method of the program's own with that name (which may write anything). Such an
ivar, and one whose reads reach it only through a boxed value the analysis cannot bound, is
reported as assigned from the start, as before. A computed `instance_variable_set` that reaches
no such method marks the ivar it names.

A multiple assignment, and a `for` loop with several indexes, marks its
ivar targets assigned after the last target is written. When a later
target's writer raises (`@x, o.v = 1, 2` with a raising `v=`), `@x`
holds its value but `defined?(@x)` still answers nil.

CRuby lists an object's ivars in the order they were first assigned, which
differs between the objects of a class when its `initialize` has more than one
version (a reopening, a `class_eval`, a module's) or assigns some ivars on some
paths only. A listing of a class (`instance_variables`, the default `inspect`,
`Marshal.dump`, `dup`, `clone`) has one of two answers. The order is proven
where one `initialize` assigns every ivar unconditionally, or every version a
`new` may run assigns them in the same order (a `super` standing for the
parent's own, or for an included module's `initialize` where the class has
one), provided nothing before the last of those assignments could assign an
ivar first and no object of the class is made without `initialize`. A
statement before it passes when it calls nothing of the object's own and
writes no ivar: a local assignment, a `puts` or `p` (where the program defines
no method of that name), an `if` or `case` whose branches write no ivar, a
`yield` or a block (the caller's code, which cannot reach an object nothing has
yet handed out); a call without a receiver (other than that print), a call on
`self`, a `super` and an ivar write anywhere inside it do not. The values and
arguments (and the defaults of optional parameters and keywords) of the ivar
writes, multiple assignments and `super`s must call nothing of the object's own
either. An object made without `initialize` is one of a class named by
`K.allocate` (and the classes below it), by an `allocate` in a class method
(the class it runs in), or by a `Marshal.load` of a literal stream (the
classes it names) or of any stream that is not the program's own
`Marshal.dump(...)` written in place as the argument (read from a file or held
in a variable, say: any class), a class with a `marshal_load` or a class
method `_load` has no proven order when the program loads, and keeps ranks
only where its own writes need them, as before (the runtime's loader never
runs the hook, so no order restored from a stream is the hook's); a stream of
the program's own dump, written in place, lists as the dumped objects did; an
`allocate` on a class value the program does not name makes every class's.
Where the order is not proven and a listing (`instance_variables`, `inspect`,
`p`, a format's `%p`, `Marshal.dump`) reaches the class (where the classes a
listing reaches cannot be told, a boxed value the analysis cannot trace or a
method called by a computed name, every class a read of presence reaches
counts), every ivar of its family keeps beside it the rank of its first
assignment (a store to an assigned ivar keeps its rank, a removal clears it
and a later assignment ranks it last), and the listings sort by it; `dup` and
`clone` copy the ranks and `Marshal.load` assigns in the order the stream
gives. A class that would be a value type takes the pointer layout then.
Where no listing reads the order, a class keeps neither. The ivars list in the
order the class lays them out (which differs from CRuby's when a method names
one before `initialize` assigns it, `initialize` calls a method that assigns
one, or it assigns one conditionally first) where the order is not proven, for
a class with an ivar the flag cannot follow (a computed-name
`instance_variable_set` that can reach a method of the program's own), and for a Struct. A name a computed
`instance_variable_set` adds lists after the declared ivars. An exception class keeps ranks
where its ivars are listed, dumped or reflected; its `inspect` shows none (as
CRuby's), so an exception that is only inspected keeps none. A listing through a
receiver typed as a class whose subclasses list other ivars, or the same in
another order, lists as the object's own class does.

#### `Hash#compare_by_identity`

`compare_by_identity` is accepted where Spinel's identity is CRuby's: every
key the hash can see is an object compared by pointer (an instance of a
program class that is not laid out by value, an Array, a Hash, an IO, a
Proc, a Method, a Thread, a Mutex, a Queue, an exception, a Dir, a Class) or
a Symbol, nil, true or false (#9171). Keys are then found by `equal?`: two
instances whose `eql?` and `hash` agree are two keys, and an Array or a Hash
key is its object, not its content. A hash that already holds entries is
rebuilt, and `compare_by_identity?` answers true. A String key is accepted
when Spinel can establish its identity, as with a fresh String made by unary
`+`. The identity Hash retains that object and can still find it after mutation.

A key Spinel holds by value is not refused, and answers differently from
CRuby without an error: a String literal (equal literals are one object here,
so `h["a"] = 1; h["a"]` answers `1` where CRuby answers `nil`), a Float that
is no flonum in CRuby (`h[-0.0] = 3; h[-0.0]` answers `3` where CRuby answers
`nil`) and an Integer between 2**62 and 2**63 are each found by an equal key
made apart, where CRuby keeps them apart (see [unboxed value
types](#unboxed-value-types-identity-is-the-value)). The other way round, a
String key a hash took while it compared by value (`g = {a => 1}`, or
`g[a] = 1` before `g.compare_by_identity`) is a frozen copy in CRuby, one
object with every equal frozen String, so an equal literal (`"k"`) or another
such key (`{b => 7}`) finds it there; here the key is the String given, and
neither does. The mode belongs to the
hash and goes where it goes (another name, an argument, a box, a send of a
name the run gives), and the answers CRuby makes keep it keep it here too
(`dup`, `clone`, `select`, `reject`, `slice`, `except`, `compact`, `merge`,
`transform_values`, and a `Marshal` round trip); `transform_keys`, `to_h`
and `invert` answer a hash that compares by value, as in CRuby. Every hash a
`compare_by_identity` call can reach is built as one that holds any keys; a
hash the compiler cannot follow to the call (the answer of `freeze`, for one)
raises NotImplementedError where the call runs, never going on to compare
its keys by value.

#### `Set#compare_by_identity`

A Set made to compare by identity finds its members by `equal?`, as CRuby
4.0's does, and its copies and the operators that start from a copy (`|`,
`-`, `^`) compare the same way, while `&`, `map!`, `flatten` and `classify`
answer a plain Set. Its members are a Symbol, nil, true, false, an Array, a
Hash, a Proc, a class or an object whose class is defined by the program: in
a program that calls `compare_by_identity` on a value that may be a Set, a
value that may be of another kind -- a String (equal-content Strings may be
one object here, through the frozen literal pool, where CRuby has two), an
Integer or a Float (held by value here, where CRuby makes a new object of
each Bignum and non-flonum Float), a Rational, a Complex, a Range, or a
boxed value of no static kind -- added to a Set, looked up in one, or handed
to one as a collection (`Set.new`, `Set[]`, `merge`, `|`, `to_set`, a
`map!` block's answers, ...) is taken, and answers by Spinel's identity of
the value, which differs from CRuby's for those kinds (see [unboxed value
types](#unboxed-value-types-identity-is-the-value)): equal String literals
are one object, and an Integer or a Float held by value is the value, so
`s << "a"; s.include?("a")` and `s << -0.0; s.include?(-0.0)` are `true`,
where CRuby answers `false`. A boxed value, or a String,
answers as in CRuby when every value that can reach it is one of the kinds above or a
String made afresh (an interpolation, `dup`, `clone`, a unary plus,
`String.new`), each one object here as in CRuby; an identity Set keeps
such a String as itself, as CRuby's does, where a plain one keeps a frozen
copy. What reaches a value is followed through variables, arguments,
returns, containers and blocks; a read under the test of a predicate that
the program's classes answer by a literal `true` or `false` (`if
item.pair?`, or after `return unless item.pair?`) holds only instances of
the classes that may answer it truthily, so their values alone reach it. A
number, a String literal or a builtin's own answer that can reach the value
keeps the refusal. A Set can be made to compare
by identity after it was filled, so the check covers every call on the
place the identity Set lives in: an instance variable or a local assigned
only Sets made there (`@seen = Set.new.compare_by_identity`, `@seen ||=
...`), read only as a Set's receiver, directly or through a method that
answers it (`def seen = @seen ||= ...`, also as the last value of an `if`
or a `begin` in it), or as the dropped value of a block of the `each`
family (one whose methods of the program's own drop it too, of those its
receiver can reach: an Array's or a Hash's `each` reaches no method of a
class of the program's but a reopened builtin's). An `instance_variable_get`
that names the variable, or a name the program computes, is such a read too
(`names.map { |v| instance_variable_get(v).inspect }`). Where an identity
Set cannot be followed so -- it is handed on, its variable is assigned
another Set, it is a parameter, a call answering it is kept, or an
`instance_variable_set` of a value that may be a Set may name its variable
-- every Set shares one class, and the check covers the program's other
Sets too. A `send` or `public_send` of a computed name counts as a
`compare_by_identity` call only in a program that spells that name; a name
listed only in a constant that is read as `K.include?(name)`
(`K = %i[clear compare_by_identity].to_set.freeze`) does not count, since no
computed call can be handed it.

With `--defer-refusals`, a refused member or lookup (`add`, `<<`, `add?`,
`delete`, `delete?`, `include?`, `member?`, `===`, `Set[]`) is not raised
where it is written. Its value is checked when it arrives, and the check
raises the refusal as `NotImplementedError` only when the value is one
whose identity Spinel does not keep: an Integer outside CRuby's fixnum
range (`-2**62 ... 2**62`), a Bignum, a Float that is no flonum in CRuby
(`-0.0`, a NaN, an infinity, or a magnitude of at least `2**257` or at most
`2**-255`), a Rational, a Complex, a Range, a Time, a `Process::Tms`, a
String that `Symbol#to_s` answers or `-@` interned (other than a literal),
or a Regexp literal. Any other value passes, and the Set finds it as CRuby's
does. A refused collection operand (`Set.new(list)`, `merge`, `|`,
`to_set`, a `map!` block, ...) raises where it is written, as any other
deferred refusal does.

#### `String#equal?` and literal identity

`equal?` on strings is pointer identity. Equal frozen literals are one
object, as in CRuby (see the identity note under the frozen-string-literal
section): `"x".equal?("x")` is `true`, and re-evaluating a literal (one in
a loop) yields the same object. Everything else about identity is
truthful: `s.freeze.equal?(s)` is `true` (freeze marks in place), aliasing
compares equal, `-str` dedups interned content to one object (the literal
of that content where the program has one), and distinct-valued strings
compare `false`.

#### `defined?`

`defined?` combines compile-time resolution with runtime checks. Local
variables, known constants, implicit method calls, assignments and literals
usually resolve to a fixed label. A global variable uses a runtime
assignment flag, so it is `nil` until a write of it has run; the names
`alias $a $b` joins share the flag. Class variables use a runtime assignment flag, and
calls with a receiver can check its value and whether it answers the method.
Instance variables use the static or runtime paths described above.

Examples compared with CRuby, with the referenced constant and method defined
and a block supplied for `yield`:

| Operand | CRuby | Spinel |
| --- | --- | --- |
| `Foo::Bar` (constant path) | `"constant"` | `"constant"` |
| `puts` (built-in / Kernel method) | `"method"` | `"method"` |
| `obj.meth` (public method with a receiver) | `"method"` | `"method"` |
| `1 + 1` (operator = method call) | `"method"` | `"method"` |
| `{a: 1}`, `1..3` (hash/range expressions) | `"expression"` | `"expression"` |
| `x = 1` (assignment) | `"assignment"` | `"assignment"` |
| `yield` | `"yield"` | `"yield"` |
| `super` in a subclass method with a parent implementation | `"super"` | `"super"` |

The static instance-variable path can report `"instance-variable"` before a
write on the particular receiver; see the memoization examples above. A class
variable instead reports `nil` before assignment and `"class variable"` after
assignment, including when the assigned value is nil.

#### String line separators

The block forms of `String#lines` and `String#each_line` yield one line at
a time. A non-nil walk snapshots mutable receiver and separator bytes.
Mutating the explicit separator inside the block can alter later yields
on CRuby. The implicit separator in Spinel is newline.

#### `Time` range

The `int64` second count holds instants up to about 2.9e11 years from the
epoch, and CRuby uses a Bignum second count past it. `#to_i`, `#year`,
`#to_s`, `#inspect`, `#strftime` and the other civil readers cover the whole
`int64` range; the week-based directives (`%G`, `%g`, `%U`, `%W`, `%V`) of
a year past a C `int` (after 2147485547, before -2147481748) are not right.
A local Time past the C library's years takes the offset its zone has at
the same place in a year between 2000 and 2400, or for one before them the
zone's first offset, as CRuby does. `Time.at` with an `Integer` second count past `sp_int` (the
machine word: `int64` on a 64-bit target, 32 bits on a 32-bit target) raises
`RangeError` (`bignum too big to convert into 'long'`), `Time.at` with a
`Float` raises `RangeError` when the second count falls outside `int64`
(`Time.at(1e19)` raises
`float 1e+19 out of range of Time`), and `Time#+` / `Time#-` with an
`Integer` or a `Float` raise `RangeError` (`time out of range`) past the
`int64` range.

#### Aliasing the special globals

CRuby's `English` library gives the punctuation globals readable names
(`alias $ERROR_INFO $!`, `alias $MATCH $&`, ...). The special globals aren't
ordinary global-variable storage: codegen reads each by its node kind and
name. So the front end resolves an alias of one before the node table
(`sp_gvar_alias_collect`, src/spinel_parse.c). Every file's `alias $NEW
$special` is collected first, and a read of `$NEW` anywhere in the program is
then a read of `$special` (a write of `$NEW`, a write of `$special`).
`require "English"` works this way.

Every special the English library names reads as in CRuby under its
English name: `$@` (`$ERROR_POSITION`, read as `$!&.backtrace`), `$.`
(`$NR`, `$INPUT_LINE_NUMBER`: the line number of the last line a reader
took, ARGF's count across its files after Kernel#gets), `$>`
(`$DEFAULT_OUTPUT`, which is `$stdout` under another name, so a write of
either sets both), `$<` (`$DEFAULT_INPUT`, ARGF), `$\\` (`$ORS`) and `$*`
(`$ARGV`). A write of `$@` is not supported. An alias between two ordinary
globals still shares one storage slot (`register_globals_consts`).

#### Block returns in required files

A `return` in a builtin `lambda { ... }` or `-> { ... }` leaves the
lambda. In a required file's top-level code, a `return` can leave a
`lambda { ... }` from inlined blocks for Array#each, Array#map,
Array#tap, Hash#each, or Integer Range#each. Spinel refuses top-level
block returns if there is no lambda boundary or if a nested block needs
its own callable.
Redefining or removing the builtin `lambda` by a form the source does
not spell (a `send` or `public_send` of a computed name, `define_method`
of a computed name, or code in a String given to `eval`, `class_eval` or
`instance_eval`) is not supported: Spinel does not look for one, and a
`lambda { ... }` is taken as Kernel's. A `def lambda`, an `alias`, an
`undef`, or a `define_method`, `alias_method` or `remove_method` naming
`lambda` literally, still makes the block return a refusal.
Inside a deferred block, a receiverless `lambda` call with an
unresolved `self` cannot establish a new return boundary. For example,
the inner return in `lambda { inner = lambda { return 2 }; inner.call; 3 }`
is refused because the outer block can run with a different receiver.

#### `autoload`

CRuby's `autoload` defers a file until its constant is first referenced, so
that code a program never touches costs no startup time. In Spinel
`autoload :X, path` is a `require` of `path`, a design decision (matz,
2026-12-10, reconfirmed 2026-12-12): every file is compiled into one binary,
with no load time to save. The call answers `nil`, and
its receiver and its name are evaluated as written. Where the `require`
runs is decided when the program is compiled:

- An `autoload` at file level (a statement of the file, or of a class or
  module body of the file) loads its file just before the first statement
  after it that reaches `X`, or at the end of the file's body when none
  does. So a file that registers its autoloads first and defines below
  them what the autoloaded files build on (a superclass, a module they
  include) works as in CRuby, and so does a script that uses the constant
  right after registering it.
- A statement reaches `X` when it names `X` outside a method body (a class
  body runs where it stands, so `class Base; include X; end` does), or
  calls a method whose body names `X`, followed through the calls of the
  program's own methods. Calls are followed by name: a method of any class
  with that name counts. A call the compiler cannot follow (a `send` of a
  computed name, an `eval` of a String, `const_get` of a computed name) counts as reaching
  `X`, so the file loads earlier rather than later.
- A file-level `autoload` under a condition (`autoload :X, path if cond`)
  loads at the same place, and only when the call ran.
- An `autoload` in a method body, a block, a lambda or a loop, one whose
  name is not a literal, one in a file with a top-level `return`, and one
  whose path does not name one file the compiler reads, loads where the
  call runs.

This is a deliberate, AOT-specific choice; it differs from CRuby in these
ways:

- The file's top-level side effects (output, writes to globals, methods it
  adds to other classes) run at the place above, not at the constant's
  first reference inside a statement, and they run even when the program
  never references the constant.
- A LoadError the file raises (a `require` of a file that is not there, a
  `gem` that is not installed, whose Gem::MissingSpecError is a LoadError)
  does not stop the program where the file loads. It is kept, and raised
  each time the program uses `X`, whether or not the file had defined `X`
  by then; `defined?(X)` is no use and answers `"constant"`. CRuby runs the
  file again at each use, so its side effects ahead of the error happen
  each time; in Spinel they happen once. Where the compiler sees that the
  file or the gem is missing, it says so in a warning. Any other exception
  is raised where the file loads.
- A file that the registering file requires, and that uses `X` at its own
  top level before the registering file reaches the load, finds `X`
  undefined (NameError); in CRuby the reference loads it. Require such a
  file after a statement that names `X`, or name `X` before the `require`.
  The same holds for a use of `X` the compiler does not see behind a call
  it follows by name only to a builtin method.
- `autoload?` answers `nil`, before the load as after it.
- When two `autoload` calls name one file and the file defines only one of
  the constants, the other name is undefined (`defined?` is `nil`, a read
  raises NameError). CRuby reads it as `"constant"` until it is first
  touched.
- `autoload :X, path` when `X` is already defined loads the file. CRuby
  loads nothing.

Like a `require`, the path must name a file the compiler can read when it
compiles. A path that names no file raises LoadError where `X` is used, as
above; one only the run computes raises it where the `autoload` call runs,
even when the constant is never referenced. The load is
Kernel's: a `require` the program redefines is not called for it.

A program may define its own `autoload`. Spinel reads `def autoload` and
`def self.autoload` from the source and decides each `autoload` call by
where it stands:

- A `def autoload` whose body calls `super` (the `ActiveSupport::Autoload`
  shape) wraps the registration. A call it takes loads the file the call
  names as its second argument; the method's own body does not run. A call
  that names no path (`autoload :X`, where the method computes the path) is
  refused.
- A `def autoload` without `super` is an ordinary method. A call that
  reaches it runs it and loads nothing.
- A call that may reach either such a method or the builtin, and that the
  source does not settle (a mixin under a condition, a class made at run
  time, an `alias_method`, `define_method`, `undef` or `remove_method`
  naming `autoload`), is refused.

A method named `autoload` made by a form the source does not spell (a
`define_method` of a computed name, code in a String given to `eval`,
`class_eval` or `instance_eval`) is not looked for: the calls are taken as
the builtin's.

#### `Gem.find_files`

A compiled program does not search the installed gems as it runs
(`Gem.path` is empty). `Gem.find_files("minitest/*_plugin.rb")`, by which a
library loads its plugins, answers the files of the program that the glob
names, and no other. A file of the load path that the glob names and the
program does not require is named in a warning when the program compiles;
`require` it to have it found. The compiler does not look in gem directories
that are not on the load path, so a plugin only there is left out without a
warning. The glob must be a literal with one `*`, in its last part;
any other raises NotImplementedError when the call runs. The same holds for
`Gem.find_latest_files`.

#### Integer literal as an end of a flip-flop

A range as a condition works as in CRuby (`puts i if (i == 3)..(i == 5)`). With
an Integer literal as an end (`puts line if 2..4`), CRuby compares it with `$.`,
the number of the last line read. Spinel refuses that form when the program
compiles; compare a counter of your own instead (`(n == 2)..(n == 4)`).

#### No `US-ASCII`

CRuby has three encodings where spinel has two. A string CRuby generated from
nothing -- `1.to_s`, `nil.to_s`, `:sym.to_s`, `1.chr`, `[1, 2].inspect`,
`Time#to_s` -- is US-ASCII; one derived from source text inherits the source's
encoding. Spinel calls both UTF-8: a String is UTF-8 or ASCII-8BIT, a design
decision (matz, 2026-11-15, #11891).

The reason this costs nothing is that US-ASCII carries exactly one fact, "these
bytes are 7-bit", and nothing else. It is not needed for compatibility:
`rb_enc_compatible` keys on the CONTENT being 7-bit, not on the encoding's
identity, so an ASCII-only UTF-8 string concatenates with a Shift_JIS one
exactly as a US-ASCII string does. Across the operations that can tell two
same-byte strings apart -- `==`, `eql?`, `<=>`, `hash`, Hash keys, `length`,
`[]`, `chars`, `bytes`, `upcase`, `include?`, `index`, `sub`, `split`, regexp
matching, `to_sym`, `ascii_only?`, `valid_encoding?`, `encode`, `unpack`,
`force_encoding`, concatenation in both directions -- US-ASCII and ASCII-only
UTF-8 agree on every one. What differs:

```ruby
1.to_s.encoding      # CRuby: US-ASCII      Spinel: UTF-8
(1.to_s + "x").encoding
                     # CRuby: US-ASCII      Spinel: UTF-8
1.chr.inspect        # CRuby: "\x01"        Spinel: "\u0001"
```

`encode` and `force_encoding` naming US-ASCII give a String that reports it,
and `+`, `sum`, `join`, a slice and the like keep the name as CRuby does. An
interpolation of such Strings alone (`"#{a}#{a}"`) answers UTF-8.

The encoding's name, and `inspect`'s escape form for a non-printable byte.
Normalization can also affect object identity. A boxed `Symbol#name` can
share an object with an equal-byte deduplicated UTF-8 String where CRuby
keeps separate objects for their encodings.
CRuby needs the name because encodings are first-class objects and every string
must report one; a program cannot name an encoding in spinel, so there is
nothing for the third name to distinguish. The 7-bit fact itself is not lost --
spinel keeps it as a bit in the string header, where it makes indexing O(1)
rather than naming anything.

#### No `Encoding::CompatibilityError` from a search for a String

CRuby raises `Encoding::CompatibilityError` when a join or a search (`<<`,
`+`, `include?`, `index`, ...) is handed operands whose encodings are
incompatible and whose bytes are not all ASCII. Spinel raises it for the
operations that join the two strings: `<<`, `concat`, `prepend`, `+` and
interpolation.

```ruby
s = +"é"
s << "\xFF".b            # CRuby and Spinel: Encoding::CompatibilityError
"é" + "\xFF".b           # CRuby and Spinel: Encoding::CompatibilityError
```

A search with a Regexp raises it too, where the pattern has a fixed encoding
and the String has high bytes in the other one: `"\xFF".b =~ /é/`. Spinel
does not know the encoding of a String forced to EUC-JP or Windows-31J, nor of
a literal under a magic comment that names another encoding than UTF-8, so a
`/e` or `/s` pattern does not raise it, nor does a program with such a file.

The search and replace methods (`include?`, `index`, `start_with?`, `sub`,
...) return a byte result for a String argument:

```ruby
"café".include?("é".b)   # CRuby: Encoding::CompatibilityError
                         # Spinel: true
```

The error guards against a byte match that is not a character match, which is
a real hazard when the two operands are, say, Shift_JIS and UTF-8: the same
bytes mean different characters. Spinel has two encodings, UTF-8 and
ASCII-8BIT, and they share one byte representation -- ASCII-8BIT is bytes with
no character interpretation at all, so there is no second interpretation for
the first one to disagree with. So the search methods return a byte result
where CRuby raises. Please note one case: a byte search can match a byte inside
a UTF-8 character: `"é".include?("\xA9".b)` returns true and
`"é".index("\xA9".b)` returns 1; CRuby raises `Encoding::CompatibilityError`
for both.

`String#concat` and `#prepend` given a splat, and `concat` given an Integer
after a String that is not an ASCII-only literal, stage their operands as
CRuby does and raise as it does: `(+"é").concat("é".b, 200)` raises
`Encoding::CompatibilityError`.

Where CRuby produces a *value* rather than an error, Spinel matches it.
`String#==`, `#eql?`, `#<=>` and `#hash` follow CRuby's `rb_str_comparable`:
equal bytes are equal strings only when the encodings are comparable -- the
same encoding, or both operands ASCII only. That matters beyond the comparison
itself, because it decides whether a Hash keeps a binary blob and a text
string as one key or two.

The visible consequence of drawing the line there is an asymmetry:

```ruby
"café".include?("café".b)   # true  -- a byte search
"café" == "café".b          # false -- CRuby's answer, and the Hash-key rule
```

CRuby has the same pair; it just answers the first with an exception rather
than with `true`.

---

## Now supported (older write-ups are stale here)

A `case/in` whose plain array patterns match a typed user object calls its
`#deconstruct` once for the whole case, as CRuby does, also when an arm's
elements or guard fail and a later array arm is tried. A separate case or
one-line match calls it again. Alternative (`|`), find and capture patterns,
and a subject held as a boxed value, still call it in each arm.

A statement `case` whose subject is of another kind than a splatted list of
Integers, Strings or Floats (`case [1, 2] when *ints`, `case "a" when *ints`,
`case :a when *strs`) runs the list and does not match, as CRuby does.

These were limits in an earlier (Ruby self-hosted) version of the compiler and
now work on current master:

| Feature | Status |
|---|---|
| Mutable strings and aliased in-place mutation (`s = +"x"; s << "y"`; literals are frozen by default -- see the String section) | works |
| Hash missing key → `nil` (string- and int-keyed, including `Hash.new(default)`) | works |
| `define_method(:name) { ... }` with a literal name | works (in a method body, see the `define_method` row above) |
| Block-param arity (un-yielded params are `nil`, not a sentinel) | works |
| Closures flowing through containers (`{op: ->(a,b){a+b}}[:op].call(2,3)`) | works |
| `String#oct` (`0x`/`0b`/`0o` prefixes) and `Array#first` on empty → `nil` | works |
| `send(:literal)` / `__send__("literal")` / `public_send(:literal)` on **implicit self** | works (resolved on the AST, so a `send(:` inside a string literal is left untouched) |
| `alias` / `alias_method` inside a reopened `String` / `Integer` / `Float` / `Symbol` (`class String; alias starts_with? start_with?`), naming a builtin method or one the reopen defined | works, on a concretely typed, implicit-self or poly (run-time-typed) receiver |
| A program's own instance methods on `Range`, `Time`, `File` and `Class` (`class Range; def blank? = false`, `def span = last - first`), and class methods on `File` | works on a concretely typed receiver, with `self` the builtin value and a receiverless builtin call (`last`) resolving on it; a poly (run-time-typed) receiver reaches a `Range` / `Time` method too. Used to be a C typedef collision (`sp_Range`) before any call |
| activesupport's `blank.rb` shape: reopens of `Object`, `NilClass`, `TrueClass` / `FalseClass`, `Array`, `Hash`, `Symbol`, `String`, `Numeric` and `Time` each defining `blank?` / `present?`, `present?` calling the reopen's own `blank?` bare, `alias_method :blank?, :empty?` on `Array` / `Hash` / `Symbol`, and `Object#blank?` asking `respond_to?(:empty?)` of a self that may be anything | works: every receiver kind, concretely typed or poly, reaches its own class's definition (nil is blank, `[]` is blank, a user object answers through `Object`'s), and `Integer` / `Float` fall to `Numeric`'s. Inside an `Object` / `Numeric` reopen a bare call goes through `self`, so `present?` inside `Object#presence` reaches `String#present?` for a String as Ruby's lookup does. An `Array` / `Hash` reopen method is reached on a concretely typed receiver and through a poly receiver holding a container of any element kind |
| Hash variant inference (a wrong initial guess widens to poly transparently) | correct (a perf cost, not a correctness limit) |
| A synthesized `attr_writer` inherited by sibling user classes and called through a boxed receiver | works when the candidate classes share one effective attribute family; inherited writer copies use the common ancestor's slot. An explicit writer override and an unrelated same-named attribute stay separate; Spinel does not infer their ivar types from the writer name alone. |
| `return` and `break` in a literal `Dir.chdir` block | `return` leaves the enclosing method and `break` answers the `Dir.chdir` call (not an outer iterator), and the saved working directory is restored on both exits, also from inside a tail `if`/`else` or ternary, and a `retry` in a body that breaks works |
| A user-defined `#hash` / `#eql?` for Hash keys and Set members, and Arrays as Hash keys (`h[[1, 2]]`) | works: lookups, `uniq`, `merge` and `Set` call the program's methods |
| A method that uses its block (`yield`, `&b`) and recurses into itself (`def rec(n, &b) = (rec(n - 1, &b); yield n)`, a tree's `each`) | works |
| A module method's optional parameter default reading an ivar of the including class (`def m(a, b = @o)`) | works: the default answers the ivar's value and type |
| `#message` and `#to_s` of an exception held as a poly value (read out of a mixed Array, a poly `Proc` result) | works |

There is no Ruby self-host "bootstrap fixpoint" constraint: the C compiler is
the master implementation.

---

## Why this still works

Most real programs use the dynamic features above sparingly, in setup code, or
not at all. Spinel targets the large static core of Ruby -- classes, methods,
blocks, the collection protocols, exceptions, mixins -- and compiles it to fast
native code. When a program does need a feature in the *fundamental* table, that
program is not a fit for AOT; for everything else, the limits are either by
design or on the relaxable list.
