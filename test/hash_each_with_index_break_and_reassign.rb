# Hash#each.with_index with a block preserves receiver identity on reassignment
# and preserves break values (valued break, bare break, conditional no-break).

h = {a: 1, b: 2}
r = h.each.with_index { |(k, v), i| h = {c: 3} }
p r
p h

h2 = {a: 1, b: 2}
p(h2.each.with_index { |(k, v), i| break 42 })

h3 = {a: 1, b: 2}
p(h3.each.with_index { |(k, v), i| break })

h4 = {a: 1, b: 2}
p(h4.each.with_index(10) { |(k, v), i| break [k, v, i] if k == :b })

h5 = {a: 1, b: 2}
r5 = h5.each.with_index { |(k, v), i| h5 = {}; break 99 if k == :z }
p r5
p h5

calls = 0
make_h = -> { calls += 1; {x: calls} }
r6 = make_h.call.each.with_index { |(k, v), i| break v * 10 }
p [calls, r6]

r7 = make_h.call.each.with_index { |(k, v), i| [k, v, i] }
p [calls, r7]

# Cloned method (proc-form via method(:walk)) preserves remapped enum_self_result
def walk_hwi(h)
  h.each.with_index { |(k, v), i| yield(k, v, i) }
end
p walk_hwi({a: 1, b: 2}) { |k, v, i| v }
mw = method(:walk_hwi)
p mw.call({a: 1, b: 2}) { |k, v, i| v }

# Blockless still returns an Enumerator
p({a: 1, b: 2}.each.with_index.to_a)

# Forwarded block preserves original Hash on normal completion and break value on break
def run_hwi(h, &b)
  h.each.with_index(&b)
end
p run_hwi({a: 1, b: 2}) { |(k, v), i| [k, v, i] }
p run_hwi({a: 1, b: 2}) { |(k, v), i| break [k, i] if k == :b }

# Statically-nil block arg strips block and clears enum_self_result -> returns Enumerator
# without corrupting method_missing calls carrying written_name.
nil_pr = nil
p({a: 1, b: 2}.each.with_index(&nil_pr).to_a)
class HwiMM
  def method_missing(m, *a); [m, a]; end
end
p HwiMM.new.foo(1, 2, &nil_pr)

# Tail-position hash.each.with_index with a user to_a class present still returns receiver / break value
class HwiToABox
  def to_a; [1, 2]; end
end
def tail_hwi(h, stop)
  h.each.with_index { |(k, v), i| break [k, v, i] if stop && k == :b }
end
p tail_hwi({a: 1, b: 2}, false)
p tail_hwi({a: 1, b: 2}, true)
p HwiToABox.new.to_a
