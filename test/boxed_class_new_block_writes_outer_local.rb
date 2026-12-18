# new with a literal block on a Class value read out of a container: the
# block that initialize runs as the object's, or keeps, writes the outer
# local.
class Machine
  def initialize(&) = instance_eval(&)
end
class Keeper
  attr_reader :b
  def initialize(&b) = (@b = b)
end
m = nil
[Machine, "s"][0].new { m = 1 }
p m
n = 0
k = [Keeper, 1][0].new { n += 1 }
k.b.call
k.b.call
p n
c = Machine
c = nil if ARGV.size > 99
q = 0
c.new { q = 5 }
p q
