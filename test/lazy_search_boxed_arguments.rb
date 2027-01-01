# any?, all?, none? and one? right after `lazy` take the values of a step one
# by one; past a stage, and in find, they come as the one Array.
def source(f) = f ? Enumerator.new { |y| y.yield(1, "a"); y.yield(2, "b") } : 5
e = source(true)
p e.lazy.any? { |x| x == 1 }, e.lazy.all? { |x| x.is_a?(Integer) }, e.lazy.none? { |x| x == 2 }, e.lazy.one? { |x| x == 2 }
p e.lazy.find { |x| x == [2, "b"] }, e.lazy.any? { |_, s| s == "b" }, e.lazy.any? { |*a| a == [2, "b"] }
p e.lazy.select { true }.any? { |x| x == 1 }, e.lazy.take(2).all? { |x| x.is_a?(Array) }, e.lazy.with_index.any? { |x, i| i == 1 }
l = e.lazy
p l.any? { |x| x == 2 }, l.all? { |x| next true if x == 1; x > 1 }

def endless(f) = f ? Enumerator.new { |y| n = 0; loop { y.yield(n += 1, -n) } } : 5
en = endless(true)
p en.lazy.any? { |x| x == 3 }, en.lazy.all? { |x| x < 4 }, en.lazy.none? { |_, m| m == -5 }

# a step without a value binds none, and an empty block is nil
def none(f) = f ? Enumerator.new { |y| y.yield; y.yield(1) } : 5
n = none(true)
p n.lazy.any? { |*a| a.empty? }, n.lazy.all? { |*a| a == [] || a == [1] }, n.lazy.one? { |*a| a == [] }, n.lazy.any? { |a = 5| a == 5 }
p n.lazy.map { |*a| a }.first(2), n.lazy.find { }, n.lazy.any? { }, n.lazy.none? { }, n.lazy.all? { }
