# a method the program adds to Random or Enumerator runs in place of the builtin's
class Random
  def seed = :mine
  def dup = :copy
  def inspect = "I"
  def bytes(n) = "b" * n
end
class Enumerator
  def with_index(offset = 0) = [:wi, offset]
  def next = :nx
  def inspect = "E"
end

r = Random.new(1)
p r.seed, r.dup, r.inspect, r.bytes(2)
x = [Random.new(2), 1][0]
p x.seed, x.bytes(3), x.send(:seed)
p Random.new(1).method(:seed).call
def seed_of(r) = r.seed
p seed_of(Random.new(3))

e = [1].each
p e.with_index, [1].map.with_index(1), e.next, e.inspect

# a block is ignored by a method that does not yield
ran = []
p e.with_index { |v| ran << v }, e.with_index(2) { |v| ran << v }, ran
p r.bytes(1) { ran << 1 }, ran
