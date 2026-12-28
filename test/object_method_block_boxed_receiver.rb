# A block given to the program's method on Object reaches it from a boxed receiver, also where a builtin class
# the receiver is not has a method of the name that leaves a block unused (Set#add)
class Object
  def add(x) = block_given? ? yield(x) : x
  def include_all(x, &b) = b ? b.call(x) : x
  def superset(x) = yield(x)
end
class A; end
class B; end
[1, "a", :b, nil, 2.5].each { |o| p o.add(3) { |v| v + 1 } }
[1, "a"].each { |o| p o.add(3) }
[A.new, B.new, 1].each { |o| p o.add(3) { |v| v * 2 } }
[1, "a"].each { |o| p o.include_all(3) { |v| v + 1 }, o.superset(5) { |v| v - 1 } }

def pass(o, &b) = o.add(7, &b)
p pass(1) { |v| v + 1 }, pass("a"), pass(nil, &:to_s)

module Kernel
  def subtract(x) = yield(x)
  def push(x, &b) = [x, b&.call(x)]
end
[1, "a"].each { |o| p o.subtract(3) { |v| v - 1 } }
[1, :s].each { |o| p o.push(3) { |v| v - 1 }, o.push(4) }
[1, [2]].each { |o| p o.push(3) { |v| v - 1 } }

require "set"
s = [Set[1], 1].first
p s.add(2).size
[Set[1], 1].each { |o| r = o.add(2) { |v| v + 40 }; p r.is_a?(Set) ? r.size : r }
