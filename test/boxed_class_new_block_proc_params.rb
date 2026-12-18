# `k.new { |a| ... }` with k a class value read out of a mixed Array: when k
# is Proc the block is the Proc, and its parameter holds what a call passes,
# whatever the block does with it.
n = [Proc, 2.5][0].new { |a| a << "w" }
p n.call(+"ab")
m = [Proc, 1][0].new { |a| a.insert(1, "w") }
p m.call(+"ab")
u = [Proc, :s][0].new { |a| a.upcase }
p u.call("q")
k = Proc
k = Array if ARGV.size > 99
s = k.new { |x, y| [x, y] }
p s.call(1, "z")
class Box
  attr_reader :v
  def initialize = @v = yield(3)
end
b = [Box, 2][0].new { |i| i * 2 }
p b.v
