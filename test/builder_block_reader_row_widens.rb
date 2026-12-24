# An element store that does not fit into a row a builder's block answers
# through a reader (`Array.new(2) { Box.new(Array.new(2, 0)).v }`) widens the
# row where it is built, and the store reaches it.
class Box
  def initialize(v) = @v = v
  def v = @v
end
m = Array.new(2) { Box.new(Array.new(2, 0)).v }
m[0][1] += 0.5
p m
n = Array.new(2) { Box.new(Array.new(2, 0)).v }
n[1][0] = 1.5
p n
q = [1, 2].map { |i| Box.new(Array.new(i, 0)).v }
q[1][1] += 0.25
p q
