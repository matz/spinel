# delegate

`require "delegate"`: `Delegator` and `SimpleDelegator`, from Ruby 4.0.9's
bundled `delegate.rb` (0.6.1), with the changes below. Each one is marked
`# spinel:` in the source. Against ruby/spec `library/delegate`, 9 of its 54
examples pass. 23 are refused for `DelegateClass`, and most of the rest call
Kernel's reflection methods on a delegator.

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
- `method_missing` and `Delegator.delegating_block` take `**kw` and pass it on,
  where 0.6.1 marks them `ruby2_keywords`.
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
- `DelegateClass(superclass)` is left out. It builds its class by evaluating
  generated source (`class_eval` of a String) and singleton methods that call
  `super`, and `class Foo < DelegateClass(Bar)` needs a method call in
  superclass position.

Known gaps:

- A delegator's target is a boxed value (`__getobj__` is dispatched through
  `Delegator`). Builtin methods reached through it with forwarded arguments
  and a block, such as `SimpleDelegator.new([3, 1, 2]).max`, raise
  `NoMethodError`, because a boxed builtin call has no route that takes a
  forwarded block and splat. Targets that are objects of the program work.
- `DelegateClass`, as above.
- `method(:name)` is not defined on a delegator, and `methods`,
  `public_methods` and `protected_methods` ask the boxed target, which
  raises `NoMethodError` (the gap above).
- The delegator's own part of `methods`, `public_methods` and
  `private_methods` is the written-out list above, so it leaves out the
  methods a `Delegator` subclass defines, which 0.6.1 gets from Kernel's.

Tests: `test/*.rb`, with snapshots from CRuby 4.0.9 run with
`--enable-frozen-string-literal`.
