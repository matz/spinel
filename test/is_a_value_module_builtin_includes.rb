# is_a? on a builtin's value, given a module held in a variable, finds a
# module of the program's that the reopened builtin includes.
module DeepMergeable
end
class Hash
  include DeepMergeable
end
m = DeepMergeable
m = nil if ARGV.size > 99
p({ b: 1 }.is_a?(m), { b: 1 }.kind_of?(m), { b: 1 }.instance_of?(m))
p [1].is_a?(m), 5.is_a?(m), "s".is_a?(m), nil.is_a?(m)
k = Comparable
k = nil if ARGV.size > 99
p 5.is_a?(k), "s".is_a?(k), [1].is_a?(k), 1.5.is_a?(k)
e = Enumerable
e = nil if ARGV.size > 99
p({ a: 1 }.is_a?(e), [1].is_a?(e), (1..2).is_a?(e), 1.is_a?(e))
o = Object
o = nil if ARGV.size > 99
p 1.is_a?(o), nil.is_a?(o), :s.is_a?(o)
i = Integer
i = nil if ARGV.size > 99
p 1.is_a?(i), 1.instance_of?(i), 1.5.is_a?(i)
