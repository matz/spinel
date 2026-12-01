# prime

`require "prime"`: `Prime`, `Integer#prime?`, `#prime_division`,
`Integer.from_prime_division`, `Integer.each_prime` and the pseudo-prime
generators, from ruby/prime, with the changes below.

- Source: the `prime` bundled gem as CRuby 4.0.7 ships it, version 0.1.4
  (<https://github.com/ruby/prime>, `lib/prime.rb`)
- Files: `lib/prime.rb` is `prime.rb` here
- License: Ruby's (`COPYING`) or the 2-clause BSD license (`BSDL`), both
  copied from the gem

Changes from 0.1.4, each giving CRuby's answer unless it says otherwise.
Against ruby/spec `library/prime`, 63 of its 64 examples pass (the other
compares two Method objects).

- **Class-level forwarding written out.** CRuby forwards every instance
  method of `Prime` to `Prime.instance` from a `method_added` hook that calls
  `def_delegator :instance, method` on the singleton class. Here `def
  self.each`, `include?`, `prime?`, `int_from_prime_division` and
  `prime_division` are one-line forwarders, `def self.` rather than inside
  `class << self`. `Prime.each` yields where a forwarded `&block` would be
  more direct: through a Class value held in a variable (`@k = Prime;
  @k.each(10) { }`) a forwarding class method was not found. The singleton
  class still includes `Enumerable`, so `Prime.first(5)` and `Prime.lazy`
  work.
- `Prime#include?` of a Module answers `Prime.ancestors.include?(obj)` in
  place of `Module.instance_method(:include?).bind(Prime).call(obj)`.
- `Integer::MILLER_RABIN_BASES` is not a `private_constant`: a private
  constant of a builtin class read from its own reopened method raised
  NameError. It is readable from outside here.
- `Integer#miller_rabin_test` walks `bases` with an index and a `witness`
  flag where 0.1.4 has `bases.each do |a| ... return false if r.times do ...
  end end`, which generated invalid C in this file's context.
- `PseudoPrimeGenerator` has no `succ` / `next` / `rewind` stubs (0.1.4's
  raise NotImplementedError for subclasses to override). With the stubs, a
  call a subclass answered with an Integer was miscompiled. Calling
  one on a bare `PseudoPrimeGenerator` is a NoMethodError here.
- `PseudoPrimeGenerator#each` loops with `while true` where 0.1.4 has `loop
  do`. The generators' `succ` never raises StopIteration, and a `break` out
  of the caller's block crashed in `loop`'s rescue.
- `#with_index` / `#with_object` without a block return
  `Enumerator.new(Float::INFINITY) { ... }` where 0.1.4 has `enum_for(:m,
  arg) { Float::INFINITY }` (refused: `enum_for` with arguments). They give
  the same values; `#size` of one raises NotImplementedError here, where
  CRuby gives Infinity.
- The generators' `rewind` returns `nil` explicitly (it returned
  `initialize`'s value, nil in CRuby too, used as void in the C).
- `Integer.each_prime` yields where 0.1.4 passes `&block` on to
  `Prime.each`. The forwarded block was refused when it captured a local
  of its caller.

Tests: `test/*.rb`, with snapshots from CRuby 4.0.9 run with
`--enable-frozen-string-literal`. Each snapshot is also identical to CRuby
running its own prime 0.1.4.
