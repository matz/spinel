# delegate

`require "delegate"`: `Delegator` and `SimpleDelegator`, from Ruby 4.0.9's
bundled `delegate.rb` (0.6.1), with the changes below. Each one is marked
`# spinel:` in the source. Against ruby/spec `library/delegate`, 43 of its 54
examples pass. The rest: one `delegate_class` example adds a method to a
`Class.new` at run time; `public_methods` / `protected_methods` asked of the
boxed target (4); `methods` of nil (2, the extractor's: it drops a
`before :all`); the `complain` matcher (2); `@delegate[0] += 2`; one
`private_methods` assertion. 20 more are harness skew (`mock`).

Changes:

- `Delegator` includes `::Kernel` itself. 0.6.1 includes a `::Kernel.dup`
  with most of its methods undefined, a module computed at load time, and
  Spinel resolves mixins at compile time.
- `__raise__` is a private method of `Delegator`. 0.6.1 aliases it inside
  that Kernel copy.
- `target_respond_to?` asks the target's own `respond_to?`. 0.6.1 binds
  `Kernel#respond_to?` to a `BasicObject` target (`UnboundMethod#bind_call`).
- `method_missing` has no `Kernel.instance_method(m).bind_call(self, ...)`
  fallback, so a name the target lacks raises `NoMethodError`.
- `method_missing` takes `**kw` and passes it on, where 0.6.1 marks it
  `ruby2_keywords`.
- No `Delegator.delegating_block`, which 0.6.1 calls from `DelegateClass`.
  Its lambda is written to run with a delegator as self, and a `__send__` of
  a name chosen at run time on a class target compiled it and was refused.
- No `uplevel:` on the private-method `warn`, since Spinel keeps no caller
  locations.
- No `Delegator.public_api`, which 0.6.1 only records for `DelegateClass`.
- `hash`, `to_s`, `inspect`, `!~`, `===` and `<=>` are the target's. 0.6.1
  forwards them through `method_missing`, since its Kernel copy has none of them.
  `=~` is not forwarded: `d =~ /x/` raises NoMethodError, also for a String
  target, while `respond_to?(:=~)` and `method(:=~)` answer as for any
  undefined name. `to_s` and `inspect` are Kernel's, for the delegator, when
  no target is assigned or the target's method is private or protected.
  `respond_to?(:to_s)` is true for such a target, where 0.6.1 says false.
- `methods` and `public_methods` add the delegator's own public methods
  (written out as a list) where 0.6.1 adds `super`, Kernel's. `protected_methods`
  is the target's. `private_methods` is defined on `Delegator`, as a list of
  its own private methods.
- `DelegateClass(superclass)` is no method of the package. 0.6.1 builds its
  class at run time (`define_method` for each of the superclass's public and
  protected instance methods, and singleton methods that call `super`); the
  compiler writes that class out instead, for `class Foo < DelegateClass(Bar)`
  (desugar_delegate_class_superclass): a Delegator subclass with
  `__getobj__` / `__setobj__` over `@delegate_dc_obj` and a method passing
  its arguments on (`...`) for each public and protected method of Bar's
  chain as the program writes it, less Delegator's public methods and
  `to_s`, `inspect`, `=~`, `!~`, `===`. A builtin Bar's methods are the ones
  the program names. Being real methods, they are what `instance_methods`
  lists. `Foo = DelegateClass(Bar) do ... end` and `DelegateClass` anywhere
  else are not taken.

Known gaps:

- A delegator's target is a boxed value (`__getobj__` is dispatched through
  `Delegator`). `SimpleDelegator.new({a: 1})[:b] = 2`, an index assignment
  forwarded by `method_missing` to a Hash, raises TypeError. A DelegateClass
  delegating method (`[]=`, passing `...`) takes it.
- `method(:name)` is not defined on a delegator, and `methods`,
  `public_methods` and `protected_methods` ask the boxed target, which
  raises `NoMethodError` (the gap above).
- The delegator's own part of `methods`, `public_methods` and
  `private_methods` is the written-out list above, so it leaves out the
  methods a `Delegator` subclass defines, which 0.6.1 gets from Kernel's.

Tests: `test/*.rb`, with snapshots from CRuby 4.0.9 run with
`--enable-frozen-string-literal`.
