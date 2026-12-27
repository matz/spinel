# a block handed on with & to a method that the program defines on Object,
# where the builtin of the name takes no block
class Object
  def div(n) = yield(n)
  def fdiv(n, &b) = b ? b.call(n) : :none
end
inc = ->(n) { n + 1 }
[nil, 4, :s, 2.5].each do |v|
  p v.div(2, &inc)
  p v.fdiv(2, &inc)
  p v.fdiv(2)
  p v.fdiv(2, &:succ)
end

# a call on an Enumerator, beside a class that has a method of the name
class Other
  def map(x) = yield(x)
  def with_index(n) = yield(n)
  def with_object(n) = yield(n)
  def flat_map = 4
end
def numbered(x) = x.map.with_index(1) { |a, i = 5| [i, a] }
def pairs(x) = x.each_slice(2).map { |a, b = 9| break [a, b, :end] if b == 9; [b, a] }
def flat(x) = x.each_cons(2).flat_map { |a, b = 9| next [] if a == 2; [b, a] }
[[1, 2, 3], [[1, 2], [3], 4]].each { |v| p numbered(v), pairs(v), flat(v) }
def collected(x) = x.each_slice(2).with_object([]) { |a, b = 9| b << [a, b.size] }
p collected([1, 2, 3])
p numbered(%w[a b]), pairs([1, 2, 3, 4])
p Other.new.map([1, 2]) { |a, b = 3| [a, b] }
