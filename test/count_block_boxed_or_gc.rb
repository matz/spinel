# `x.count { }` where x may be an object with its own count, an Array or the
# module GC, which has a `count` too: each arm answers its own kind of value.
class Rel
  def count(*a) = a.empty? ? "rel" : a
end

def kind(x) = x.class.to_s

def counted(x, &b) = x.count(&b)

[Rel.new, GC].each { |x| puts kind(x.count { |v| v == 1 }) }
[Rel.new, GC, [1, 2]].each { |x| puts kind(x.count { |v| v == 1 }) }
[Rel.new, GC, [1, 2]].each { |x| puts kind(x.count) }
[Rel.new, GC, [1, 2, 3]].each { |x| puts kind(counted(x)) }
puts counted([1, 2, 3]) { |v| v > 1 }
puts counted(Rel.new) { |v| v > 1 }

m = [Rel.new, GC, [4, 5, 6]].map { |x| x.method(:count) }
puts m[0].call
puts kind(m[1].call)
puts m[2].call
