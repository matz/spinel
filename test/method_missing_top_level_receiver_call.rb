# A call with a receiver, made before a top-level method_missing under a
# run-time condition has run, raises NoMethodError for the name it called,
# not for method_missing: typed, maybe nil, in a block, with arguments and
# a block, twice in one statement, and from a method body.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?

class B; end
class C; def go(o) = o.bar(1, 2); end

def t
  p yield
rescue NoMethodError => e
  p [e.message, e.name, e.args]
end

t { B.new.foo }
t { B.new.foo(1) }
t { B.new.foo(1, k: 2) { 3 } }
t { [B.new].map { |o| o.foo(4) } }
t { [(B.new.foo rescue :a), (B.new.baz rescue :b)] }
x = $on ? B.new : nil
t { x.foo(5) }
t { C.new.go(B.new) }

if $on
  def method_missing(n, *a) = [:top_mm, n, a]
end
